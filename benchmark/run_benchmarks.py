#!/usr/bin/env python3
"""Run the fresh-bonsai benchkit suite and write one report pair.

b63 prints one CSV line per epoch.  Those lines are captured and never echoed:
the terminal only receives the final distribution tables.  Two files are
written under ``benchmark/bench_logs``:

* ``<date>-<preset>-BENCH.md``  - environment, summary, full per-benchmark
  distributions, speedups, derived PMU rates and binary sizes.
* ``<date>-<preset>-BENCH.csv`` - the raw b63 samples
  (suite, benchmark, counter, iters, total_ns, per_iter_ns).

Presets: ``quick`` (5 epochs x 100 iterations), ``full`` (30 epochs, default), ``fixed``
(30 epochs x 100 iterations), or ``custom`` with explicit --epochs/--time/
--iterations.
"""

from __future__ import annotations

import argparse
import csv
import dataclasses
import datetime
import json
import os
import platform
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

EXIT_OK = 0
EXIT_FAIL = 1
EXIT_USAGE = 2

PROJECT_ROOT = Path(__file__).resolve().parent.parent
BENCHSTATS = PROJECT_ROOT / "third_party" / "benchkit" / "tools" / "benchstats.py"
DEFAULT_BUILD_DIR = PROJECT_ROOT / "build"
DEFAULT_LOG_DIR = PROJECT_ROOT / "benchmark" / "bench_logs"
RUN_TIMEOUT_S = 6 * 3600
TOOL_TIMEOUT_S = 60
CSV_HEADER = ("suite", "benchmark", "counter", "iters", "total_ns", "per_iter_ns")
BINARY_TARGETS: tuple[str, ...] = ("fresh-bonsai", "bench-core", "bench-ui", "quick-bench")


@dataclasses.dataclass(frozen=True, slots=True)
class Preset:
    """A named benchmark configuration."""

    name: str
    epochs: int
    time_s: int
    iterations: int


@dataclasses.dataclass(frozen=True, slots=True)
class RunSpec:
    """One benchmark executable and the baseline used for its speedup column."""

    suite: str
    executable: str
    baseline: str


@dataclasses.dataclass(frozen=True, slots=True)
class Options:
    """Effective b63 options for this run."""

    epochs: int
    time_s: int
    iterations: int
    counters: str


@dataclasses.dataclass(frozen=True, slots=True)
class Stats:
    """Distribution fields as written by benchstats' JSON report."""

    n: int
    mean: float
    median: float
    stddev: float
    mad: float
    cv: float
    ci99_half: float
    ci99_pct: float
    min_observed: float
    max_observed: float
    jitter: float
    tukey_outliers: int
    mad_outliers: int | None
    iters_min: int
    iters_max: int
    throughput: float
    percentiles: dict[str, float]


@dataclasses.dataclass(frozen=True, slots=True)
class Entry:
    """One (suite, benchmark, counter) result."""

    suite: str
    benchmark: str
    counter: str
    stats: Stats


@dataclasses.dataclass(frozen=True, slots=True)
class Ratio:
    """Speedup of a candidate against its suite baseline."""

    benchmark: str
    counter: str
    ratio: float


@dataclasses.dataclass(frozen=True, slots=True)
class Analysis:
    """Everything needed to render the report."""

    entries: tuple[Entry, ...]
    ratios: tuple[Ratio, ...]


PRESETS: dict[str, Preset] = {
    "quick": Preset("quick", 5, 1, 100),
    "full": Preset("full", 30, 1, 0),
    "fixed": Preset("fixed", 30, 1, 100),
    "custom": Preset("custom", 30, 1, 0),
}

RUNS: tuple[RunSpec, ...] = (
    RunSpec("core", "bench-core", "prng_next"),
    RunSpec("ui", "bench-ui", "frame_40x120"),
)


def _configure_stdio() -> None:
    for stream in (sys.stdout, sys.stderr):
        reconfigure = getattr(stream, "reconfigure", None)
        if reconfigure is not None:
            reconfigure(encoding="utf-8", errors="replace")


def _exe_name(stem: str) -> str:
    return stem + (".exe" if sys.platform == "win32" else "")


def _run(command: list[str], *, cwd: Path, timeout: int) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        command,
        cwd=cwd,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=timeout,
        check=False,
    )


def _b63_args(options: Options) -> list[str]:
    args = ["-e", str(options.epochs), "-t", str(options.time_s)]
    if options.iterations > 0:
        args += ["-n", str(options.iterations)]
    if options.counters:
        args += ["-c", options.counters]
    return args


def _find_binaries(build_dir: Path) -> list[tuple[RunSpec, Path]]:
    found: list[tuple[RunSpec, Path]] = []
    for spec in RUNS:
        candidates = (
            build_dir / "benchmark" / _exe_name(spec.executable),
            build_dir / _exe_name(spec.executable),
        )
        binary = next((path for path in candidates if path.is_file()), None)
        if binary is not None:
            found.append((spec, binary))
    return found


def _binary_path(build_dir: Path, stem: str) -> Path | None:
    name = _exe_name(stem)
    for candidate in (build_dir / name, build_dir / "benchmark" / name):
        if candidate.is_file():
            return candidate
    return None


def _run_one(spec: RunSpec, binary: Path, options: Options) -> str | None:
    """Run one benchmark executable, returning its captured b63 stdout."""
    print(f"[{spec.suite}] {binary.name}")
    result = _run([str(binary), *_b63_args(options)], cwd=PROJECT_ROOT, timeout=RUN_TIMEOUT_S)
    if result.stderr.strip():
        print(result.stderr.strip(), file=sys.stderr)
    if result.returncode != 0:
        print(f"  {spec.suite} exited with {result.returncode}", file=sys.stderr)
        return None
    return result.stdout


def _write_csv(path: Path, samples: dict[str, str]) -> int:
    rows = 0
    with path.open("w", encoding="utf-8", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(CSV_HEADER)
        for suite, text in samples.items():
            for line in text.splitlines():
                fields = line.strip().split(",")
                if len(fields) < 5 or not fields[2].isdigit():
                    continue
                writer.writerow((suite, *fields[:5]))
                rows += 1
    return rows


def _as_float(value: object, default: float = 0.0) -> float:
    if isinstance(value, bool) or not isinstance(value, int | float):
        return default
    return float(value)


def _as_int(value: object, default: int = 0) -> int:
    if isinstance(value, bool) or not isinstance(value, int | float):
        return default
    return int(value)


def _as_optional_int(value: object) -> int | None:
    if isinstance(value, bool) or not isinstance(value, int | float):
        return None
    return int(value)


def _stats_from_raw(raw: object) -> Stats | None:
    if not isinstance(raw, dict):
        return None
    percentiles_raw = raw.get("percentiles")
    if not isinstance(percentiles_raw, dict):
        return None
    percentiles = {
        str(name): float(value)
        for name, value in percentiles_raw.items()
        if isinstance(value, int | float) and not isinstance(value, bool)
    }
    return Stats(
        n=_as_int(raw.get("n")),
        mean=_as_float(raw.get("mean")),
        median=_as_float(raw.get("median")),
        stddev=_as_float(raw.get("stddev")),
        mad=_as_float(raw.get("mad")),
        cv=_as_float(raw.get("cv")),
        ci99_half=_as_float(raw.get("ci99_half")),
        ci99_pct=_as_float(raw.get("ci99_pct")),
        min_observed=_as_float(raw.get("min_observed")),
        max_observed=_as_float(raw.get("max_observed")),
        jitter=_as_float(raw.get("jitter_p99_p50")),
        tukey_outliers=_as_int(raw.get("tukey_outliers")),
        mad_outliers=_as_optional_int(raw.get("mad_outliers")),
        iters_min=_as_int(raw.get("iters_min")),
        iters_max=_as_int(raw.get("iters_max")),
        throughput=_as_float(raw.get("iterations_per_second")),
        percentiles=percentiles,
    )


def _entries_from_json(path: Path, suite: str) -> list[Entry]:
    payload = json.loads(path.read_text(encoding="utf-8"))
    entries: list[Entry] = []
    items = payload.get("benchmarks") if isinstance(payload, dict) else None
    if not isinstance(items, list):
        return entries
    for item in items:
        if not isinstance(item, dict):
            continue
        benchmark = item.get("benchmark")
        counter = item.get("counter")
        stats = _stats_from_raw(item.get("stats"))
        if isinstance(benchmark, str) and isinstance(counter, str) and stats is not None:
            entries.append(Entry(suite, benchmark, counter, stats))
    return entries


def _ratios_from_json(path: Path) -> list[Ratio]:
    payload = json.loads(path.read_text(encoding="utf-8"))
    ratios: list[Ratio] = []
    items = payload.get("ratio_vs_baseline") if isinstance(payload, dict) else None
    if not isinstance(items, list):
        return ratios
    for item in items:
        if not isinstance(item, dict):
            continue
        benchmark = item.get("benchmark")
        counter = item.get("counter")
        ratio = item.get("ratio")
        if isinstance(benchmark, str) and isinstance(counter, str):
            ratios.append(Ratio(benchmark, counter, _as_float(ratio)))
    return ratios


def _analyze(samples: dict[str, str], specs: dict[str, RunSpec]) -> Analysis:
    entries: list[Entry] = []
    ratios: list[Ratio] = []
    with tempfile.TemporaryDirectory() as temp_dir:
        for suite, text in samples.items():
            raw = Path(temp_dir) / f"{suite}.txt"
            payload = Path(temp_dir) / f"{suite}.json"
            raw.write_text(text, encoding="utf-8")
            command = [
                sys.executable,
                str(BENCHSTATS),
                str(raw),
                "--baseline",
                specs[suite].baseline,
                "--json",
                str(payload),
            ]
            result = _run(command, cwd=PROJECT_ROOT, timeout=TOOL_TIMEOUT_S)
            if result.returncode != 0:
                detail = result.stderr.strip()
                msg = f"benchstats failed for {suite} ({result.returncode}): {detail}"
                raise RuntimeError(msg)
            entries.extend(_entries_from_json(payload, suite))
            ratios.extend(_ratios_from_json(payload))
    return Analysis(tuple(entries), tuple(ratios))


def _fmt(value: float, digits: int = 1) -> str:
    return f"{value:.{digits}f}"


def _outliers(stats: Stats) -> str:
    mad = "undef" if stats.mad_outliers is None else str(stats.mad_outliers)
    return f"{stats.tukey_outliers}/{mad}"


def _terminal_table(entries: list[Entry]) -> list[str]:
    header = (
        f"{'benchmark':28s} {'n':>4s} {'median':>12s} {'mean':>12s} "
        f"{'stddev':>12s} {'cv%':>7s} {'ci99%':>7s} {'p95':>12s} {'p99':>12s} "
        f"{'bcet':>12s} {'wcet':>12s} {'iters/s':>12s}"
    )
    lines = [header, "-" * len(header)]
    for entry in sorted(entries, key=lambda item: item.benchmark):
        stats = entry.stats
        throughput = _fmt(stats.throughput) if stats.throughput > 0 else "-"
        lines.append(
            f"{entry.benchmark:28s} {stats.n:4d} {stats.median:12.1f} "
            f"{stats.mean:12.1f} {stats.stddev:12.1f} {stats.cv:7.2f} "
            f"{stats.ci99_pct:7.2f} {stats.percentiles.get('p95', 0.0):12.1f} "
            f"{stats.percentiles.get('p99', 0.0):12.1f} {stats.min_observed:12.1f} "
            f"{stats.max_observed:12.1f} {throughput:>12s}"
        )
    return lines


def _print_tables(entries: tuple[Entry, ...]) -> None:
    for suite in ("core", "ui"):
        subset = [entry for entry in entries if entry.suite == suite]
        if not subset:
            continue
        print(f"\n=== {suite} ===")
        for counter in sorted({entry.counter for entry in subset}):
            rows = [entry for entry in subset if entry.counter == counter]
            print(f"\n[{counter}]")
            for line in _terminal_table(rows):
                print(line)


def _summary_table(entries: tuple[Entry, ...]) -> list[str]:
    lines = [
        "| suite | counter | benchmark | n | median | mean | stddev | cv% | ci99% "
        "| p95 | p99 | bcet | wcet | iters/s |",
        "|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|",
    ]
    for entry in sorted(entries, key=lambda item: (item.suite, item.counter, item.benchmark)):
        stats = entry.stats
        throughput = _fmt(stats.throughput) if stats.throughput > 0 else "-"
        lines.append(
            f"| {entry.suite} | {entry.counter} | {entry.benchmark} | {stats.n} "
            f"| {_fmt(stats.median)} | {_fmt(stats.mean)} | {_fmt(stats.stddev)} "
            f"| {_fmt(stats.cv, 2)} | {_fmt(stats.ci99_pct, 2)} "
            f"| {_fmt(stats.percentiles.get('p95', 0.0))} "
            f"| {_fmt(stats.percentiles.get('p99', 0.0))} "
            f"| {_fmt(stats.min_observed)} | {_fmt(stats.max_observed)} | {throughput} |"
        )
    return lines


def _detail_table(rows: list[Entry]) -> list[str]:
    lines = [
        "| counter | n | iters/epoch | median | mean | stddev | mad | cv% | ci99 "
        "| p50 | p75 | p95 | p99 | p99.9 | bcet | wcet | jitter | outliers | iters/s |",
        "|---|---:|---|---:|---:|---:|---:|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|---|---:|",
    ]
    for entry in sorted(rows, key=lambda item: item.counter):
        stats = entry.stats
        percentiles = stats.percentiles
        throughput = _fmt(stats.throughput) if stats.throughput > 0 else "-"
        lines.append(
            f"| {entry.counter} | {stats.n} "
            f"| {stats.iters_min}..{stats.iters_max} "
            f"| {_fmt(stats.median)} | {_fmt(stats.mean)} | {_fmt(stats.stddev)} "
            f"| {_fmt(stats.mad)} | {_fmt(stats.cv, 2)} "
            f"| ±{_fmt(stats.ci99_half)} ({_fmt(stats.ci99_pct, 2)}%) "
            f"| {_fmt(percentiles.get('p50', 0.0))} "
            f"| {_fmt(percentiles.get('p75', 0.0))} "
            f"| {_fmt(percentiles.get('p95', 0.0))} "
            f"| {_fmt(percentiles.get('p99', 0.0))} "
            f"| {_fmt(percentiles.get('p99.9', 0.0))} "
            f"| {_fmt(stats.min_observed)} | {_fmt(stats.max_observed)} "
            f"| {_fmt(stats.jitter, 3)} | {_outliers(stats)} | {throughput} |"
        )
    return lines


def _verdict(counter: str, ratio: float) -> str:
    if counter in ("time", "cpu_time"):
        return "faster" if ratio > 1.0 else "slower"
    if counter.startswith("heap_"):
        return "less memory" if ratio > 1.0 else "more memory"
    if counter.startswith("lpe:"):
        return "fewer events" if ratio > 1.0 else "more events"
    return "lower" if ratio > 1.0 else "higher"


def _ratio_table(analysis: Analysis) -> list[str]:
    suite_of = {entry.benchmark: entry.suite for entry in analysis.entries}
    lines = [
        "| suite | counter | benchmark | ratio | verdict |",
        "|---|---|---|---:|---|",
    ]
    for ratio in sorted(analysis.ratios, key=lambda item: (item.counter, item.benchmark)):
        lines.append(
            f"| {suite_of.get(ratio.benchmark, '-')} | {ratio.counter} "
            f"| {ratio.benchmark} | {_fmt(ratio.ratio, 2)}x "
            f"| {_verdict(ratio.counter, ratio.ratio)} |"
        )
    return lines


def _ratio(value: float | None, denominator: float | None) -> float | None:
    if value is None or denominator is None or denominator <= 0:
        return None
    return value / denominator


def _pct(value: float | None) -> str:
    return "n/a" if value is None else _fmt(value, 2)


def _derived_table(entries: tuple[Entry, ...]) -> list[str]:
    medians = {
        (entry.suite, entry.benchmark, entry.counter): entry.stats.median
        for entry in entries
    }
    pairs = sorted({(suite, benchmark) for suite, benchmark, _ in medians})
    pmu = [pair for pair in pairs if any(key[2].startswith("lpe:") for key in medians)]
    if not pmu:
        return [
            "PMU counters unavailable on this platform (b63 has no Windows PMU backend).",
            "Run on Linux with perf_event access for cache/branch data.",
        ]
    lines = [
        "| suite | benchmark | cache hit % | cache miss % | branch mispred % |",
        "|---|---|---:|---:|---:|",
    ]
    for suite, benchmark in pmu:
        miss_ratio = _ratio(
            medians.get((suite, benchmark, "lpe:cache-misses")),
            medians.get((suite, benchmark, "lpe:cache-references")),
        )
        branch_ratio = _ratio(
            medians.get((suite, benchmark, "lpe:branch-misses")),
            medians.get((suite, benchmark, "lpe:branches")),
        )
        cache_hit = None if miss_ratio is None else 100.0 * (1.0 - miss_ratio)
        cache_miss = None if miss_ratio is None else 100.0 * miss_ratio
        branch_miss = None if branch_ratio is None else 100.0 * branch_ratio
        lines.append(
            f"| {suite} | {benchmark} | {_pct(cache_hit)} | {_pct(cache_miss)} "
            f"| {_pct(branch_miss)} |"
        )
    return lines


def _section_sizes(binary: Path) -> dict[str, int] | None:
    for tool in ("llvm-size", "size"):
        executable = shutil.which(tool)
        if executable is None:
            continue
        result = _run([executable, "-A", str(binary)], cwd=PROJECT_ROOT, timeout=TOOL_TIMEOUT_S)
        if result.returncode != 0:
            continue
        sizes: dict[str, int] = {}
        for line in result.stdout.splitlines():
            fields = line.split()
            if len(fields) >= 2 and fields[1].isdigit():
                sizes[fields[0]] = int(fields[1])
        if sizes:
            return sizes
    return None


def _binary_size_table(build_dir: Path) -> list[str]:
    rows: list[tuple[str, int, dict[str, int] | None]] = []
    for stem in BINARY_TARGETS:
        binary = _binary_path(build_dir, stem)
        if binary is not None:
            rows.append((binary.name, binary.stat().st_size, _section_sizes(binary)))
    lines = [
        "| target | bytes | .text | .data | .bss |",
        "|---|---:|---:|---:|---:|",
    ]
    for name, size, sections in rows:
        sections = sections or {}
        lines.append(
            f"| {name} | {size} | {sections.get('.text', 0)} "
            f"| {sections.get('.data', 0)} | {sections.get('.bss', 0)} |"
        )
    if not rows:
        lines.append("| (no binaries found) | - | - | - | - |")
    return lines


def _cmake_value(build_dir: Path, key: str) -> str:
    path = build_dir / "CMakeCache.txt"
    try:
        for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
            if line.startswith(f"{key}:"):
                return line.split("=", 1)[1] if "=" in line else "n/a"
    except OSError:
        return "n/a"
    return "n/a"


def _git_commit() -> str:
    try:
        result = _run(["git", "rev-parse", "--short", "HEAD"], cwd=PROJECT_ROOT, timeout=10)
    except OSError:
        return "n/a"
    return result.stdout.strip() if result.returncode == 0 else "n/a"


def _environment_lines(build_dir: Path, preset_name: str, options: Options) -> list[str]:
    iterations = "adaptive" if options.iterations == 0 else str(options.iterations)
    return [
        f"generated: {datetime.datetime.now().isoformat(timespec='seconds')}",
        f"platform: {platform.platform()}",
        f"machine: {platform.machine()}",
        f"logical cpus: {os.cpu_count()}",
        f"python: {platform.python_version()}",
        f"build type: {_cmake_value(build_dir, 'CMAKE_BUILD_TYPE')}",
        f"c compiler: {_cmake_value(build_dir, 'CMAKE_C_COMPILER')}",
        f"git: {_git_commit()}",
        f"preset: {preset_name} (epochs={options.epochs}, time={options.time_s}s, "
        f"iterations={iterations})",
        f"counters: {options.counters or 'compiled default'}",
        "baselines: core=prng_next, ui=frame_40x120",
    ]


def _markdown_lines(
    analysis: Analysis,
    preset_name: str,
    options: Options,
    build_dir: Path,
    csv_name: str,
    stamp: str,
    csv_rows: int,
) -> list[str]:
    lines = [
        f"# fresh-bonsai benchmark — {preset_name} — {stamp}",
        "",
        "## Environment",
        "",
    ]
    lines += [f"- {item}" for item in _environment_lines(build_dir, preset_name, options)]
    lines += ["", "## Summary", ""]
    lines += _summary_table(analysis.entries)
    lines += ["", "## Full distributions", ""]
    for suite in ("core", "ui"):
        subset = [entry for entry in analysis.entries if entry.suite == suite]
        if not subset:
            continue
        lines += [f"### {suite}", ""]
        for benchmark in sorted({entry.benchmark for entry in subset}):
            rows = [entry for entry in subset if entry.benchmark == benchmark]
            lines += [f"#### {suite} / {benchmark}", ""]
            lines += _detail_table(rows)
            lines.append("")
    lines += ["## Speedup vs baseline", ""]
    lines += _ratio_table(analysis)
    lines += ["", "## Derived rates", ""]
    lines += _derived_table(analysis.entries)
    lines += ["", "## Binary size", ""]
    lines += _binary_size_table(build_dir)
    lines += [
        "",
        "## Raw data",
        "",
        f"- [`{csv_name}`](./{csv_name}) — {csv_rows} b63 sample rows "
        "(suite, benchmark, counter, iters, total_ns, per_iter_ns)",
        "",
    ]
    return lines


def _resolve_options(args: argparse.Namespace) -> tuple[str, Options]:
    overridden = args.epochs is not None or args.time_s is not None or args.iterations is not None
    name = args.preset or ("custom" if overridden else "full")
    preset = PRESETS[name]
    epochs = args.epochs if args.epochs is not None else preset.epochs
    time_s = args.time_s if args.time_s is not None else preset.time_s
    iterations = args.iterations if args.iterations is not None else preset.iterations
    return name, Options(epochs, time_s, iterations, args.counters)


def _parse_args(argv: list[str] | None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--preset", choices=sorted(PRESETS), default=None)
    parser.add_argument("--epochs", type=int, default=None)
    parser.add_argument("--time", type=int, default=None, dest="time_s")
    parser.add_argument("--iterations", type=int, default=None)
    parser.add_argument("--counters", default="")
    parser.add_argument("--build-dir", type=Path, default=DEFAULT_BUILD_DIR)
    parser.add_argument("--log-dir", type=Path, default=DEFAULT_LOG_DIR)
    parser.add_argument("--skip-ui", action="store_true")
    parser.add_argument("--strict", action="store_true", help="treat a skipped bench-ui as a failure")
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    _configure_stdio()
    args = _parse_args(argv)
    preset_name, options = _resolve_options(args)
    if options.epochs <= 0 or options.time_s <= 0:
        print("error: --epochs and --time must be positive", file=sys.stderr)
        return EXIT_USAGE

    binaries = _find_binaries(args.build_dir)
    if not binaries:
        print(
            f"error: no bench targets in {args.build_dir}; "
            "configure with -DFRESH_BONSAI_BUILD_BENCHMARKS=ON and build",
            file=sys.stderr,
        )
        return EXIT_FAIL

    if sys.platform == "win32" and not options.counters:
        print("note: cpu_time is included; Windows updates it in ~15.6 ms steps.")

    samples: dict[str, str] = {}
    skipped_ui = False
    for spec, binary in binaries:
        if spec.suite == "ui" and args.skip_ui:
            continue
        raw = _run_one(spec, binary, options)
        if raw is None:
            if spec.suite == "ui":
                skipped_ui = True
                print(
                    "  hint: bench-ui needs a terminfo entry; run from a terminal "
                    "with TERM set, or pass --skip-ui",
                    file=sys.stderr,
                )
            else:
                return EXIT_FAIL
            continue
        samples[spec.suite] = raw

    if not samples:
        print("error: no benchmark samples were produced", file=sys.stderr)
        return EXIT_FAIL
    if skipped_ui and args.strict:
        return EXIT_FAIL

    try:
        analysis = _analyze(samples, {spec.suite: spec for spec in RUNS})
    except RuntimeError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return EXIT_FAIL

    _print_tables(analysis.entries)

    stamp = datetime.datetime.now().strftime("%Y-%m-%d_%H%M%S")
    args.log_dir.mkdir(parents=True, exist_ok=True)
    base = args.log_dir / f"{stamp}-{preset_name}-BENCH"
    csv_path = base.with_suffix(".csv")
    md_path = base.with_suffix(".md")
    csv_rows = _write_csv(csv_path, samples)
    md_path.write_text(
        "\n".join(
            _markdown_lines(
                analysis, preset_name, options, args.build_dir, csv_path.name, stamp, csv_rows
            )
        )
        + "\n",
        encoding="utf-8",
    )

    print(f"\nreport: {md_path}")
    print(f"raw:    {csv_path} ({csv_rows} rows)")
    return EXIT_OK


if __name__ == "__main__":
    raise SystemExit(main())
