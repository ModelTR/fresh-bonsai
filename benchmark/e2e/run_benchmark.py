#!/usr/bin/env python3
"""Process-level benchmark of fresh-bonsai's final render.

One scenario only: start ``fresh-bonsai -p --seed 1`` under a Windows ConPTY,
let it render the finished tree without the interactive TUI and without
intermediate animation (print mode forces ``live = false``), then exit.  The
wall time covers spawn-to-exit: process start, ncurses initialisation, one full
tree growth and the final screen dump.

Every sample is a fresh process.  Raw samples are written in benchkit's b63
plaintext format and analysed with benchkit's ``tools/benchstats.py``.  The raw
samples and the analyser output are combined into a single Markdown report, so
``BENCHMARK.md`` is self-contained.

Requirements: ``pip install pywinpty psutil``.
"""

from __future__ import annotations

import argparse
import contextlib
import csv
import dataclasses
import hashlib
import io
import os
import platform
import re
import statistics
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path
from typing import TYPE_CHECKING

import psutil
from winpty import PtyProcess  # type: ignore[import-untyped]

if TYPE_CHECKING:
    from collections.abc import Callable

EXIT_OK = 0
EXIT_FAIL = 1
EXIT_USAGE = 2

PROJECT_ROOT = Path(__file__).resolve().parent.parent.parent
DEFAULT_BENCHKIT = PROJECT_ROOT / "third_party" / "benchkit"
DEFAULT_EXE_CANDIDATES = (
    PROJECT_ROOT / "build" / "ucrt64-clang-x64-release-ninja-sccache" / "fresh-bonsai.exe",
    PROJECT_ROOT / "build" / "fresh-bonsai.exe",
)
DEFAULT_OUT = PROJECT_ROOT / "benchmark" / "e2e" / "BENCHMARK.md"

BENCHMARK = "fresh_bonsai_print"
SAMPLE_EVERY = 1
EXIT_POLL_S = 0.001
READ_JOIN_S = 0.2
STREAM_CHUNK = 65536
MIN_RUNS = 1
MIN_LIVE_THREADS = 1
MIN_LIVE_HANDLES = 1
MIN_STDEV_SAMPLES = 2
MIN_RENDER_THREADS = 2
NO_REMAINDER = 0
NS_PER_S = 1e9
UNKNOWN_EXIT_CODE = -1
PERCENTILES = (95.0, 99.0)


@dataclasses.dataclass(frozen=True, slots=True)
class Scenario:
    """One fixed benchmark scenario."""

    exe: Path
    seed: int
    rows: int
    cols: int
    runs: int
    build_note: str


@dataclasses.dataclass(frozen=True, slots=True)
class Snapshot:
    """One valid psutil reading of the running process."""

    cpu_user_s: float
    cpu_system_s: float
    peak_wset_bytes: int
    private_bytes: int
    peak_pagefile_bytes: int
    page_faults: int
    io_read_bytes: int
    io_write_bytes: int
    io_read_count: int
    io_write_count: int
    ctx_voluntary: int
    ctx_involuntary: int
    num_threads: int
    num_handles: int


TABULAR_COUNTERS: tuple[tuple[str, Callable[[Sample], int]], ...] = (
    ("time", lambda sample: sample.wall_ns),
    ("cpu_time", lambda sample: sample.cpu_user_ns + sample.cpu_system_ns),
    ("heap_bytes", lambda sample: sample.peak_wset_bytes),
    ("private_bytes", lambda sample: sample.private_bytes),
    ("peak_pagefile_bytes", lambda sample: sample.peak_pagefile_bytes),
    ("page_faults", lambda sample: sample.page_faults),
    ("io_read_bytes", lambda sample: sample.io_read_bytes),
    ("io_write_bytes", lambda sample: sample.io_write_bytes),
    ("io_read_count", lambda sample: sample.io_read_count),
    ("io_write_count", lambda sample: sample.io_write_count),
    ("ctx_voluntary", lambda sample: sample.ctx_voluntary),
    ("ctx_involuntary", lambda sample: sample.ctx_involuntary),
    ("threads", lambda sample: sample.num_threads),
    ("handles", lambda sample: sample.num_handles),
    ("output_bytes", lambda sample: sample.output_bytes),
)


@dataclasses.dataclass(slots=True)
class Sample:
    """One fresh fresh-bonsai process."""

    run: int
    wall_ns: int
    cpu_user_ns: int
    cpu_system_ns: int
    peak_wset_bytes: int
    private_bytes: int
    peak_pagefile_bytes: int
    page_faults: int
    io_read_bytes: int
    io_write_bytes: int
    io_read_count: int
    io_write_count: int
    ctx_voluntary: int
    ctx_involuntary: int
    num_threads: int
    num_handles: int
    output_bytes: int
    exit_code: int


def _tool_version(compiler: str) -> str:
    """Return the first version token printed by ``<compiler> --version``."""
    try:
        result = subprocess.run(
            [compiler, "--version"],
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=10,
            check=False,
        )
    except OSError:
        return "unknown"
    lines = result.stdout.splitlines()
    match = re.search(r"version\s+(\S+)", lines[0]) if lines else None
    return match.group(1) if match else "unknown"


def _build_note(exe: Path) -> str:
    """Describe the build from the adjacent CMakeCache, with the real version."""
    cache = exe.parent / "CMakeCache.txt"
    compiler = "clang"
    if cache.is_file():
        for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
            if line.startswith("CMAKE_C_COMPILER:FILEPATH="):
                compiler = line.split("=", 1)[1] or compiler
                break
    return (
        "CMake Release (`-DCMAKE_BUILD_TYPE=Release`, `-O3 -DNDEBUG`), "
        f"UCRT64 {Path(compiler).stem} {_tool_version(compiler)} + Ninja (sccache); "
        "ncurses 6.6 from the local CPM package"
    )


def _default_exe() -> Path:
    """Pick the release executable that exists, or the expected default path."""
    for candidate in DEFAULT_EXE_CANDIDATES:
        if candidate.is_file():
            return candidate
    return DEFAULT_EXE_CANDIDATES[0]


def _run_once(scenario: Scenario, index: int) -> Sample:
    """Run one fresh process and sample its resources while it is alive."""
    args = [
        str(scenario.exe),
        "-p",
        "--seed",
        str(scenario.seed),
    ]
    chunks: list[str] = []
    start = time.perf_counter_ns()
    proc = PtyProcess.spawn(args, dimensions=(scenario.rows, scenario.cols))

    def reader() -> None:
        while True:
            try:
                data = proc.read(STREAM_CHUNK)
            except (EOFError, OSError):
                break
            if not data:
                break
            chunks.append(data)

    info = psutil.Process(proc.pid)
    thread = threading.Thread(target=reader, daemon=True)
    thread.start()

    last: Snapshot | None = None
    loop = 0
    while info.is_running():
        if loop % SAMPLE_EVERY == NO_REMAINDER:
            last = _fold(last, _poll(info))
        loop += 1
        time.sleep(EXIT_POLL_S)
    exit_at = time.perf_counter_ns()

    thread.join(timeout=READ_JOIN_S)
    output_bytes = len("".join(chunks))
    exit_code = proc.exitstatus if proc.exitstatus is not None else UNKNOWN_EXIT_CODE
    with contextlib.suppress(Exception):
        proc.close()

    values = _sample_values(last)
    return Sample(
        run=index,
        wall_ns=exit_at - start,
        output_bytes=output_bytes,
        exit_code=exit_code,
        **values,
    )


def _poll(info: psutil.Process) -> Snapshot | None:
    """Take one resource snapshot, skipping the torn-down process state."""
    try:
        threads = info.num_threads()
        handles = info.num_handles()
        # Skip the degenerate reading taken while the process is already
        # tearing down (threads/handles drop to 0/1).
        if threads >= MIN_LIVE_THREADS and handles >= MIN_LIVE_HANDLES:
            return _read_snapshot(info, threads, handles)
    except psutil.Error:
        pass
    return None


def _fold(last: Snapshot | None, current: Snapshot | None) -> Snapshot | None:
    """Keep the observed maximum of every counter.

    Windows timers resolve to ~15.6 ms, so a ~50 ms process yields only a few
    samples.  Folding with ``max`` keeps the peak instead of whatever the final
    (often already tearing down) reading happened to be.
    """
    if current is None:
        return last
    if last is None:
        return current
    return Snapshot(
        cpu_user_s=max(last.cpu_user_s, current.cpu_user_s),
        cpu_system_s=max(last.cpu_system_s, current.cpu_system_s),
        peak_wset_bytes=max(last.peak_wset_bytes, current.peak_wset_bytes),
        private_bytes=max(last.private_bytes, current.private_bytes),
        peak_pagefile_bytes=max(last.peak_pagefile_bytes, current.peak_pagefile_bytes),
        page_faults=max(last.page_faults, current.page_faults),
        io_read_bytes=max(last.io_read_bytes, current.io_read_bytes),
        io_write_bytes=max(last.io_write_bytes, current.io_write_bytes),
        io_read_count=max(last.io_read_count, current.io_read_count),
        io_write_count=max(last.io_write_count, current.io_write_count),
        ctx_voluntary=max(last.ctx_voluntary, current.ctx_voluntary),
        ctx_involuntary=max(last.ctx_involuntary, current.ctx_involuntary),
        num_threads=max(last.num_threads, current.num_threads),
        num_handles=max(last.num_handles, current.num_handles),
    )


def _read_snapshot(
    info: psutil.Process,
    threads: int,
    handles: int,
) -> Snapshot:
    """Read the counters of one live process."""
    times = info.cpu_times()
    memory = info.memory_info()
    io_counters = info.io_counters()
    ctx = info.num_ctx_switches()
    return Snapshot(
        cpu_user_s=float(times.user),
        cpu_system_s=float(times.system),
        peak_wset_bytes=int(getattr(memory, "peak_wset", 0)),
        private_bytes=int(getattr(memory, "private", 0)),
        peak_pagefile_bytes=int(getattr(memory, "peak_pagefile", 0)),
        page_faults=int(getattr(memory, "num_page_faults", 0)),
        io_read_bytes=int(io_counters.read_bytes),
        io_write_bytes=int(io_counters.write_bytes),
        io_read_count=int(io_counters.read_count),
        io_write_count=int(io_counters.write_count),
        ctx_voluntary=int(ctx.voluntary),
        ctx_involuntary=int(ctx.involuntary),
        num_threads=threads,
        num_handles=handles,
    )


def _sample_values(last: Snapshot | None) -> dict[str, int]:
    """Convert the last psutil snapshot into integer sample fields."""
    if last is None:
        return {
            "cpu_user_ns": 0,
            "cpu_system_ns": 0,
            "peak_wset_bytes": 0,
            "private_bytes": 0,
            "peak_pagefile_bytes": 0,
            "page_faults": 0,
            "io_read_bytes": 0,
            "io_write_bytes": 0,
            "io_read_count": 0,
            "io_write_count": 0,
            "ctx_voluntary": 0,
            "ctx_involuntary": 0,
            "num_threads": 0,
            "num_handles": 0,
        }
    return {
        "cpu_user_ns": int(last.cpu_user_s * NS_PER_S),
        "cpu_system_ns": int(last.cpu_system_s * NS_PER_S),
        "peak_wset_bytes": last.peak_wset_bytes,
        "private_bytes": last.private_bytes,
        "peak_pagefile_bytes": last.peak_pagefile_bytes,
        "page_faults": last.page_faults,
        "io_read_bytes": last.io_read_bytes,
        "io_write_bytes": last.io_write_bytes,
        "io_read_count": last.io_read_count,
        "io_write_count": last.io_write_count,
        "ctx_voluntary": last.ctx_voluntary,
        "ctx_involuntary": last.ctx_involuntary,
        "num_threads": last.num_threads,
        "num_handles": last.num_handles,
    }


def _csv_text(samples: list[Sample]) -> str:
    """Render every sample as CSV."""
    fields = [field.name for field in dataclasses.fields(Sample)]
    buffer = io.StringIO()
    writer = csv.writer(buffer)
    writer.writerow(fields)
    for sample in samples:
        writer.writerow([getattr(sample, field) for field in fields])
    return buffer.getvalue()


def _b63_text(samples: list[Sample]) -> str:
    """Render samples in b63 plaintext: benchmark,counter,iters,total_ns,per_iter_ns."""
    lines: list[str] = []
    for sample in samples:
        for counter, getter in TABULAR_COUNTERS:
            value = getter(sample)
            lines.append(f"{BENCHMARK},{counter},1,{value},{value}")
    return "\n".join(lines) + "\n"


def _percentile(values: list[float], percent: float) -> float:
    """Linear-interpolated percentile over ascending values."""
    ordered = sorted(values)
    if not ordered:
        return 0.0
    rank = (len(ordered) - 1) * percent / 100.0
    low = int(rank)
    high = min(low + 1, len(ordered) - 1)
    weight = rank - low
    return ordered[low] * (1.0 - weight) + ordered[high] * weight


def _summary_row(values: list[float]) -> str:
    """One Markdown summary row: median, mean, percentiles, extremes, CV."""
    mean = statistics.fmean(values)
    stddev = statistics.stdev(values) if len(values) >= MIN_STDEV_SAMPLES else 0.0
    cv = (stddev / mean * 100.0) if mean else 0.0
    cells = [f"{statistics.median(values):.3f}", f"{mean:.3f}"]
    cells.extend(f"{_percentile(values, percent):.3f}" for percent in PERCENTILES)
    cells.extend((f"{min(values):.3f}", f"{max(values):.3f}", f"{cv:.2f}"))
    return "| " + " | ".join(cells) + " |"


def _comparison_lines() -> list[str]:
    """Explain how this report lines up with the cbonsai benchmark."""
    return [
        "## Equivalence with the cbonsai benchmark",
        "",
        "Same measurement:",
        "",
        (
            "- Timing span: `spawn` -> process exit, both under a Windows "
            "ConPTY (pywinpty) with a fresh process, including ConPTY and "
            "ncurses startup."
        ),
        (
            "- Statistics: same benchkit `benchstats.py` algorithm (the "
            "vendored copy differs from cbonsai's global copy only in detail "
            "field names; the statistics are identical), same b63 counters "
            "and percentile algorithm, and the same raw CSV fields as cbonsai."
        ),
        (
            "- `peak_wset` / `peak_pagefile` are process peak fields read by "
            "psutil; `page_faults` / I/O / context switches are cumulative "
            "counters and can be compared directly."
        ),
        "",
        "Differences to keep in mind:",
        "",
        (
            "- cbonsai's `-p` calls `printstdscr()` after `endwin()` to repaint "
            "the whole screen character by character, while fresh-bonsai's "
            "`-p` only does one ncurses refresh and exits; the wall clock and "
            "CPU include that difference."
        ),
        (
            "- cbonsai pins the pot with `-g 36,60`, fresh-bonsai lays it out "
            "automatically; the two tree generators and final tree sizes "
            "differ, so the wall-clock difference cannot be attributed to "
            "implementation performance alone."
        ),
        (
            "- Resource sampling: cbonsai keeps the last valid snapshot (about "
            "every 5 ms), fresh-bonsai keeps the observed maximum (1 ms "
            "polling); both reflect the sampling instant only. A short process "
            "may only be observed in its teardown state under the Windows "
            "timer granularity, so `private_bytes` / `threads` / `handles` "
            "min/mean are lower bounds; compare medians."
        ),
        (
            "- The two reports were built with different clang patch versions "
            "(cbonsai 23.1.5, this report uses the actual compiler version "
            "shown above); rebuild both with the same toolchain before a "
            "strict comparison."
        ),
        "",
    ]


def _raw_table(samples: list[Sample]) -> list[str]:
    """The per-sample table."""
    lines = [
        (
            "| run | wall_ms | cpu_user_ms | cpu_sys_ms | peak_rss_mb | private_mb | "
            "page_faults | threads | handles | io_kb | ctx_sw | out_bytes | rc |"
        ),
        "|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|",
    ]
    lines.extend(
        (
            f"| {sample.run} | {sample.wall_ns / 1e6:.3f} | "
            f"{sample.cpu_user_ns / 1e6:.3f} | {sample.cpu_system_ns / 1e6:.3f} | "
            f"{sample.peak_wset_bytes / (1024 * 1024):.3f} | "
            f"{sample.private_bytes / (1024 * 1024):.3f} | {sample.page_faults} | "
            f"{sample.num_threads} | {sample.num_handles} | "
            f"{(sample.io_read_bytes + sample.io_write_bytes) / 1024:.1f} | "
            f"{sample.ctx_voluntary + sample.ctx_involuntary} | "
            f"{sample.output_bytes} | {sample.exit_code} |"
        )
        for sample in samples
    )
    return lines


def _summary_table(samples: list[Sample]) -> list[str]:
    """The aggregate table covering every counter."""
    wall_ms = [sample.wall_ns / 1e6 for sample in samples]
    cpu_ms = [(sample.cpu_user_ns + sample.cpu_system_ns) / 1e6 for sample in samples]
    rss_mib = [sample.peak_wset_bytes / (1024 * 1024) for sample in samples]
    private_mib = [sample.private_bytes / (1024 * 1024) for sample in samples]
    pagefile_mib = [sample.peak_pagefile_bytes / (1024 * 1024) for sample in samples]
    io_kib = [(sample.io_read_bytes + sample.io_write_bytes) / 1024 for sample in samples]
    return [
        "| metric | median | mean | p95 | p99 | min | max | CV% |",
        "|---|---:|---:|---:|---:|---:|---:|---:|",
        f"| wall (ms) {_summary_row(wall_ms)}",
        f"| cpu total (ms) {_summary_row(cpu_ms)}",
        f"| peak RSS (MiB) {_summary_row(rss_mib)}",
        f"| private (MiB) {_summary_row(private_mib)}",
        f"| peak pagefile (MiB) {_summary_row(pagefile_mib)}",
        f"| IO total (KiB) {_summary_row(io_kib)}",
        f"| page faults {_summary_row([float(sample.page_faults) for sample in samples])}",
        f"| io ops {_summary_row([float(sample.io_read_count + sample.io_write_count) for sample in samples])}",
        f"| ctx voluntary {_summary_row([float(sample.ctx_voluntary) for sample in samples])}",
        (
            f"| ctx involuntary "
            f"{_summary_row([float(sample.ctx_involuntary) for sample in samples])}"
        ),
        f"| threads {_summary_row([float(sample.num_threads) for sample in samples])}",
        f"| handles {_summary_row([float(sample.num_handles) for sample in samples])}",
        f"| output bytes {_summary_row([float(sample.output_bytes) for sample in samples])}",
    ]


def _metric_table() -> list[str]:
    """The metric legend."""
    return [
        "| metric | meaning | unit |",
        "|---|---|---|",
        "| wall | process spawn -> exit (`-p` mode, one final render) | ms |",
        "| cpu_user / cpu_system | GetProcessTimes | ms |",
        "| peak_wset | peak working set (GetProcessMemoryInfo) | MiB |",
        "| private | private committed bytes | MiB |",
        "| peak_pagefile | peak pagefile usage | MiB |",
        "| page_faults | page faults | count |",
        "| io_read / io_write | process I/O transfer bytes | KiB |",
        "| io_read_count / io_write_count | I/O operation counts | count |",
        "| ctx_voluntary / ctx_involuntary | context switches | count |",
        "| threads / handles | process threads / handles | count |",
        "| output_bytes | final tree bytes read from the ConPTY | bytes |",
    ]


def _build_markdown(
    samples: list[Sample],
    benchstats_output: str,
    scenario: Scenario,
) -> str:
    """Render the self-contained Markdown report."""
    exe = scenario.exe
    digest = hashlib.sha256(exe.read_bytes()).hexdigest()[:16]
    lines: list[str] = []
    lines.append("# fresh-bonsai end-to-end render benchmark (benchkit)")
    lines.append("")
    lines.append(f"- Generated: {time.strftime('%Y-%m-%d %H:%M:%S')}")
    lines.append(
        f"- Target: Release `fresh-bonsai.exe` ({exe.stat().st_size} bytes, sha256 `{digest}...`)"
    )
    lines.append(f"- Build: {scenario.build_note}")
    lines.append(
        f"- Scenario: `-p --seed {scenario.seed}`, ConPTY "
        f"{scenario.rows}x{scenario.cols}; print mode skips the TUI and live "
        "animation and renders the final tree once"
    )
    lines.append(f"- Samples: {len(samples)} (one fresh process each)")
    lines.append(
        f"- Environment: {platform.platform()}, {os.cpu_count()} logical "
        f"processors, CPU `{platform.processor() or 'unknown'}`"
    )
    lines.append("")
    lines.extend(_method_lines())
    lines.extend(_metric_table())
    lines.append("")
    lines.extend(_comparison_lines())
    lines.append("## Raw results")
    lines.append("")
    lines.extend(_raw_table(samples))
    lines.append("")
    lines.append("## benchkit statistics (benchstats.py)")
    lines.append("")
    lines.append("```text")
    lines.append(benchstats_output.rstrip())
    lines.append("```")
    lines.append("")
    lines.append("## Summary statistics")
    lines.append("")
    lines.extend(_summary_table(samples))
    lines.append("")
    lines.append("## Raw data (full CSV)")
    lines.append("")
    lines.append("```csv")
    lines.append(_csv_text(samples).rstrip())
    lines.append("```")
    lines.append("")
    lines.extend(_reproduction_lines(scenario))
    lines.extend(_note_lines())
    return "\n".join(lines)


def _method_lines() -> list[str]:
    """The method section."""
    return [
        "## Method",
        "",
        (
            "Each sample starts a fresh fresh-bonsai process under a Windows "
            "ConPTY (pywinpty) with `-p --seed <seed>`, which skips the TUI "
            "and forces live mode off; the seed and terminal size are fixed, "
            "and the wall clock runs from `spawn` to process exit. "
            "CPU/memory/I/O/context switches are sampled with psutil while the "
            "process is alive (1 ms polling, keeping the observed maximum per "
            "counter; Windows timer resolution is ~15.6 ms, so a short process "
            "yields only a few samples). The wall clock includes the ConPTY and "
            "ncurses startup, the complete path in a real terminal."
        ),
        "",
        (
            "Raw samples are written in benchkit's b63 plaintext format and "
            "analysed by benchkit's `tools/benchstats.py` (`time` = wall-clock "
            "ns, `cpu_time` = user+system ns, `heap_bytes` = peak working-set "
            "bytes)."
        ),
        "",
    ]


def _reproduction_lines(scenario: Scenario) -> list[str]:
    """The reproduction section."""
    return [
        "## Reproduction",
        "",
        "```bash",
        (
            "cmake -S . -B build-release -G Ninja "
            "-DCMAKE_BUILD_TYPE=Release "
            "-DCMAKE_C_COMPILER=C:/msys64/ucrt64/bin/clang.exe"
        ),
        "cmake --build build-release",
        (
            "python benchmark/e2e/run_benchmark.py "
            "--exe build-release/fresh-bonsai.exe "
            f"--runs {scenario.runs} "
            f"--seed {scenario.seed} --rows {scenario.rows} --cols {scenario.cols}"
        ),
        "```",
        "",
    ]


def _note_lines() -> list[str]:
    """The caveats section."""
    return [
        "## Notes",
        "",
        (
            "- The wall clock includes the fixed ConPTY/process startup cost; the render "
            "increment is approximately the median wall time minus that cost."
        ),
        (
            "- Windows process CPU time has a ~15.6 ms granularity, so CPU figures for a "
            "short process are only indicative."
        ),
        (
            "- The process lives for about 50-60 ms; psutil polling usually yields "
            "only 2-4 samples at Windows timer granularity, and memory/thread/handle "
            "counters are aggregated as observed maxima, so they are lower bounds "
            "rather than exact peaks; a sample may also miss the process entirely "
            "and leave those counters at 0."
        ),
        (
            "- pywinpty may delay the ConPTY EOF read for seconds after the process "
            "exits; this harness waits only 0.2 s before closing the pty, so "
            "`output_bytes` is the amount read and is not used as a completeness "
            "assertion."
        ),
        "",
    ]


def _run_benchstats(benchkit: Path, b63_path: Path) -> str:
    """Run benchkit's analyser and return its stdout."""
    script = benchkit / "tools" / "benchstats.py"
    result = subprocess.run(
        [sys.executable, str(script), str(b63_path)],
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=120,
        check=False,
    )
    if result.returncode != 0:
        print(result.stderr, file=sys.stderr)
        message = result.stderr.strip() or "benchstats.py failed"
        raise RuntimeError(message)
    return result.stdout


def _parse_args(argv: list[str] | None) -> argparse.Namespace:
    """Parse the command line."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, default=None)
    parser.add_argument("--runs", type=int, default=120)
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("--rows", type=int, default=40)
    parser.add_argument("--cols", type=int, default=120)
    parser.add_argument("--benchkit", type=Path, default=DEFAULT_BENCHKIT)
    parser.add_argument("--out", type=Path, default=DEFAULT_OUT)
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    """Run every sample, analyse them and write one Markdown report."""
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")  # type: ignore[union-attr]
    args = _parse_args(argv)
    if args.runs < MIN_RUNS:
        print("error: --runs must be positive", file=sys.stderr)
        return EXIT_USAGE

    exe = (args.exe or _default_exe()).resolve()
    if not exe.is_file():
        print(f"error: executable not found: {exe}", file=sys.stderr)
        return EXIT_FAIL
    benchkit = args.benchkit.resolve()
    if not (benchkit / "tools" / "benchstats.py").is_file():
        print(f"error: benchstats.py not found under {benchkit}", file=sys.stderr)
        return EXIT_FAIL

    scenario = Scenario(
        exe=exe,
        seed=args.seed,
        rows=args.rows,
        cols=args.cols,
        runs=args.runs,
        build_note=_build_note(exe),
    )
    os.environ.pop("TERM", None)

    samples: list[Sample] = []
    for index in range(1, args.runs + 1):
        sample = _run_once(scenario, index)
        if sample.exit_code != EXIT_OK:
            print(f"error: run {index} exited with {sample.exit_code}", file=sys.stderr)
            return EXIT_FAIL
        samples.append(sample)
        print(f"run {index}/{args.runs}: wall={sample.wall_ns / 1e6:.1f} ms", flush=True)

    with tempfile.TemporaryDirectory(prefix="fresh-bonsai-e2e-") as temp_dir:
        b63_path = Path(temp_dir) / "raw-b63.txt"
        b63_path.write_text(_b63_text(samples), encoding="utf-8")
        try:
            benchstats_output = _run_benchstats(benchkit, b63_path)
        except (OSError, subprocess.SubprocessError, RuntimeError) as exc:
            print(f"error: {exc}", file=sys.stderr)
            return EXIT_FAIL

    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(
        _build_markdown(samples, benchstats_output, scenario),
        encoding="utf-8",
    )
    print(f"wrote {args.out} ({len(samples)} samples)")
    return EXIT_OK


if __name__ == "__main__":
    raise SystemExit(main())
