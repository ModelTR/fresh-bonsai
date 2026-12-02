#!/usr/bin/env python3
"""benchstats.py - analyse b63 output and gate CI on regressions.

One script, two modes:

    benchstats.py <samples.txt> [--baseline NAME] [--json OUT] [--payload-bytes N]
    benchstats.py gate <baseline.json> <current.json> [--max-slowdown P] [--strict]

Input format (b63 plaintext mode, one line per epoch and counter):

    <benchmark>,<counter>,<iters>,<total_ns>,<per_iter_ns>

Reported metrics, per (benchmark, counter):

    execution time     : per-iteration nanoseconds (time counter)
    iterations/s       : 1e9 / median_ns (time counter only)
    latency            : p50 / p75 / p95 / p99 / p99.9 of the per-iteration samples
    min_observed / max_observed : extremes (not formal WCET/BCET bounds)
    jitter             : CV, MAD, p99/p50 ratio, outlier counts
    stddev / cv        : sample standard deviation and coefficient of variation
    confidence interval: 99% CI of the mean, Student t distribution
    ratio vs baseline  : baseline median / candidate median, worded per counter kind

Input validation (rejected lines are counted and reported, never silently kept):

    - every numeric field must be finite (NaN / inf are rejected)
    - iters must be a positive integer
    - total and per_iter must be >= 0
    - a UTF-8 BOM is stripped

Exit codes:

    0  success, no regression
    1  no parsable samples, or at least one regression
    2  argument, I/O or JSON error
"""

from __future__ import annotations

import argparse
import json
import math
import os
import statistics
import sys
import tempfile
from dataclasses import dataclass, field
from pathlib import Path
from typing import Final

EXIT_OK: Final = 0
EXIT_FAIL: Final = 1
EXIT_USAGE: Final = 2

FIELD_COUNT: Final = 5
PERCENTILES: Final = (50.0, 75.0, 95.0, 99.0, 99.9)
ROBUST_SCALE: Final = 1.4826
ROBUST_CUTOFF: Final = 3.5
SCHEMA_VERSION: Final = 1
DEFAULT_MAX_SLOWDOWN: Final = 5.0
DEFAULT_COUNTER: Final = "time"

# Two-sided 99% Student t critical values, df = 1..30.
_T99_VALUES: Final = (
    63.657,
    9.925,
    5.841,
    4.604,
    4.032,
    3.707,
    3.499,
    3.355,
    3.250,
    3.169,
    3.106,
    3.055,
    3.012,
    2.977,
    2.947,
    2.921,
    2.898,
    2.878,
    2.861,
    2.845,
    2.831,
    2.819,
    2.807,
    2.797,
    2.787,
    2.779,
    2.771,
    2.763,
    2.756,
    2.750,
)
# Interpolation nodes above df = 30, approaching the normal limit smoothly.
_T99_TAIL: Final = ((40, 2.704), (60, 2.660), (120, 2.617), (1000, 2.581))
_T99_NORMAL: Final = 2.576

_UNITS: Final = {
    "time": "ns",
    "cpu_time": "ns",
    "heap_bytes": "bytes",
    "heap_calls": "calls",
}


@dataclass(slots=True)
class Sample:
    """All epochs observed for one (benchmark, counter) pair."""

    benchmark: str
    counter: str
    per_iter: list[float] = field(default_factory=list)
    iters: list[int] = field(default_factory=list)


@dataclass(frozen=True, slots=True)
class Stats:
    """Fully computed statistics for one (benchmark, counter) pair."""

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
    jitter_p99_p50: float
    tukey_outliers: int
    mad_outliers: int | None  # None when MAD == 0 (detector undefined)
    iters_min: int
    iters_max: int
    iterations_per_second: float
    percentiles: dict[str, float]


@dataclass(frozen=True, slots=True)
class LoadResult:
    """Parsed samples plus input-quality counters."""

    samples: dict[tuple[str, str], Sample]
    skipped_lines: int
    extra_columns: int
    first_skipped: str | None


@dataclass(frozen=True, slots=True)
class GateReport:
    """Outcome of a baseline/current comparison."""

    compared: int
    regressions: tuple[str, ...]
    missing: tuple[str, ...]
    new: tuple[str, ...]
    invalid: tuple[str, ...]


def _configure_stdio() -> None:
    """Force UTF-8 on stdout/stderr (Windows console default is cp1252)."""
    for stream in (sys.stdout, sys.stderr):
        reconfigure = getattr(stream, "reconfigure", None)
        if callable(reconfigure):
            reconfigure(encoding="utf-8", errors="replace")


def _percentile(sorted_values: list[float], percent: float) -> float:
    """Linear-interpolated percentile.

    Contract: ``sorted_values`` MUST be sorted in ascending order.
    """
    if not sorted_values:
        return 0.0
    if len(sorted_values) == 1:
        return sorted_values[0]
    position = (len(sorted_values) - 1) * percent / 100.0
    low = math.floor(position)
    high = math.ceil(position)
    if low == high:
        return sorted_values[low]
    weight = position - low
    return sorted_values[low] + (sorted_values[high] - sorted_values[low]) * weight


def _t_critical_99(df: int) -> float:
    """Two-sided 99% Student t critical value (table + piecewise interpolation)."""
    if df <= 0:
        return 0.0
    if df <= len(_T99_VALUES):
        return _T99_VALUES[df - 1]
    previous = (len(_T99_VALUES), _T99_VALUES[-1])
    for limit, value in _T99_TAIL:
        if df <= limit:
            span = limit - previous[0]
            ratio = (df - previous[0]) / span
            return previous[1] + (value - previous[1]) * ratio
        previous = (limit, value)
    return _T99_NORMAL


def _parse_line(raw: str) -> tuple[str, str, int, float, float] | None:
    """Parse and validate one b63 line; None means reject."""
    parts = raw.strip().split(",")
    if len(parts) < FIELD_COUNT:
        return None
    benchmark = parts[0].strip()
    counter = parts[1].strip()
    if not benchmark or not counter:
        return None
    try:
        iters_f = float(parts[2])
        total = float(parts[3])
        per_iter = float(parts[4])
    except ValueError:
        return None
    # Reject NaN / inf before they poison every downstream statistic, and
    # reject physically impossible values.
    if not all(math.isfinite(v) for v in (iters_f, total, per_iter)):
        return None
    if iters_f <= 0 or iters_f != int(iters_f) or total < 0 or per_iter < 0:
        return None
    return benchmark, counter, int(iters_f), total, per_iter


def _load(path: Path) -> LoadResult:
    """Read b63 plaintext output; count and report rejected lines."""
    samples: dict[tuple[str, str], Sample] = {}
    skipped = 0
    extra = 0
    first_skipped: str | None = None
    # utf-8-sig strips a BOM, which would otherwise corrupt the first name.
    with path.open(encoding="utf-8-sig", errors="replace") as handle:
        for raw in handle:
            if not raw.strip():
                continue
            parsed = _parse_line(raw)
            if parsed is None:
                skipped += 1
                if first_skipped is None:
                    first_skipped = raw.rstrip()
                continue
            if raw.strip().count(",") >= FIELD_COUNT:
                extra += 1
            benchmark, counter, iters, _total, per_iter = parsed
            key = (benchmark, counter)
            sample = samples.get(key)
            if sample is None:
                sample = Sample(benchmark=benchmark, counter=counter)
                samples[key] = sample
            sample.per_iter.append(per_iter)
            sample.iters.append(iters)
    return LoadResult(
        samples=samples,
        skipped_lines=skipped,
        extra_columns=extra,
        first_skipped=first_skipped,
    )


def _counter_family(counter: str) -> str:
    """Group a counter into time / cpu / heap / pmu / other."""
    if counter == "time":
        return "time"
    if counter == "cpu_time":
        return "cpu"
    if counter.startswith("heap_"):
        return "heap"
    if counter.startswith("lpe:"):
        return "pmu"
    return "other"


def _unit_for(counter: str) -> str:
    """Human-readable unit for a counter."""
    if counter in _UNITS:
        return _UNITS[counter]
    if counter.startswith("lpe:"):
        return "events"
    return "units"


def _verdict(counter: str, ratio: float) -> str:
    """Word the ratio according to what the counter measures."""
    family = _counter_family(counter)
    better = ratio > 1.0
    if family in ("time", "cpu"):
        return "faster" if better else "slower"
    if family == "heap":
        return "less memory" if better else "more memory"
    if family == "pmu":
        return "fewer events" if better else "more events"
    return "lower" if better else "higher"


def _summarize(sample: Sample) -> Stats:
    """Compute the full metric set once for one sample."""
    values = sorted(sample.per_iter)
    n = len(values)
    mean = statistics.fmean(values)
    median = statistics.median(values)
    stdev = statistics.stdev(values) if n > 1 else 0.0
    mad = statistics.median([abs(v - median) for v in values])
    q1 = _percentile(values, 25.0)
    q3 = _percentile(values, 75.0)
    iqr = q3 - q1
    tukey = sum(1 for v in values if v < q1 - 1.5 * iqr or v > q3 + 1.5 * iqr)

    robust_scale = ROBUST_SCALE * mad
    # When MAD is 0 the modified z-score is undefined; report None rather than 0,
    # otherwise [100,100,100,100,100,1000] would claim "no outliers".
    mad_outliers: int | None = None
    if robust_scale > 0:
        mad_outliers = sum(1 for v in values if abs(v - median) / robust_scale > ROBUST_CUTOFF)

    half_width = 0.0
    if n > 1:
        half_width = _t_critical_99(n - 1) * stdev / math.sqrt(n)

    percentiles = {f"p{percent:g}": _percentile(values, percent) for percent in PERCENTILES}
    p50 = percentiles["p50"]
    p99 = percentiles["p99"]
    iterations_per_second = 0.0
    if _counter_family(sample.counter) == "time" and median > 0:
        iterations_per_second = 1e9 / median

    return Stats(
        n=n,
        mean=mean,
        median=median,
        stddev=stdev,
        mad=mad,
        cv=(stdev / mean * 100.0) if mean else 0.0,
        ci99_half=half_width,
        ci99_pct=(half_width / mean * 100.0) if mean else 0.0,
        min_observed=values[0],
        max_observed=values[-1],
        jitter_p99_p50=(p99 / p50) if p50 else 0.0,
        tukey_outliers=tukey,
        mad_outliers=mad_outliers,
        iters_min=min(sample.iters),
        iters_max=max(sample.iters),
        iterations_per_second=iterations_per_second,
        percentiles=percentiles,
    )


def _fmt_optional_int(value: int | None) -> str:
    """Render an optional integer for the text report."""
    return "undefined" if value is None else str(value)


def _sorted_keys(
    stats_map: dict[tuple[str, str], Stats],
) -> list[tuple[str, str]]:
    """Stable display order: family, counter, benchmark."""
    return sorted(stats_map, key=lambda k: (_counter_family(k[1]), k[1], k[0]))


def _print_summary(stats_map: dict[tuple[str, str], Stats]) -> None:
    """Print one row per (benchmark, counter)."""
    header = (
        f"{'counter':16s} {'benchmark':28s} {'n':>4s} {'median':>14s} "
        f"{'cv%':>7s} {'ci99%':>7s} {'p99':>14s}"
    )
    print("=== summary ===")
    print(header)
    print("-" * len(header))
    for key in _sorted_keys(stats_map):
        stats = stats_map[key]
        print(
            f"{key[1]:16s} {key[0]:28s} {stats.n:4d} "
            f"{stats.median:14.1f} {stats.cv:7.2f} "
            f"{stats.ci99_pct:7.2f} {stats.percentiles['p99']:14.1f}"
        )


def _print_details(stats_map: dict[tuple[str, str], Stats]) -> None:
    """Print the full metric set for every pair."""
    print("\n=== details ===")
    for key in _sorted_keys(stats_map):
        stats = stats_map[key]
        percentiles = " ".join(f"{name}={value:.1f}" for name, value in stats.percentiles.items())
        print(f"\n[{key[1]}] {key[0]}")
        print(
            f"  n={stats.n} iters/epoch={stats.iters_min}..{stats.iters_max} "
            f"bcet(min)={stats.min_observed:.1f} wcet(max)={stats.max_observed:.1f} "
            f"mean={stats.mean:.1f} median={stats.median:.1f}"
        )
        print(f"  {percentiles}")
        print(
            f"  stddev={stats.stddev:.1f} cv={stats.cv:.2f}% "
            f"mad={stats.mad:.1f} ci99=+/-{stats.ci99_half:.1f} "
            f"({stats.ci99_pct:.2f}%)"
        )
        print(
            f"  jitter(p99/p50)={stats.jitter_p99_p50:.3f} "
            f"outliers t/m={stats.tukey_outliers}/"
            f"{_fmt_optional_int(stats.mad_outliers)}"
        )
        if stats.iterations_per_second > 0:
            print(f"  iterations/s={stats.iterations_per_second:.1f}")


def _print_payload_throughput(stats_map: dict[tuple[str, str], Stats], payload_bytes: int) -> None:
    """Print byte throughput for the wall-clock counter when payload is known."""
    if payload_bytes <= 0:
        return
    print(f"\n=== payload throughput ({payload_bytes} bytes/iteration) ===")
    for key in sorted(stats_map, key=lambda k: k[0]):
        if key[1] != "time":
            continue
        median = stats_map[key].median
        if median <= 0:
            continue
        bytes_per_s = payload_bytes * 1e9 / median
        print(f"  {key[0]:28s} {bytes_per_s / 1e6:10.2f} MB/s ({bytes_per_s / 1e9:.3f} GB/s)")


def _print_ratios(
    stats_map: dict[tuple[str, str], Stats], baseline: str
) -> list[tuple[str, str, float]]:
    """Print ratio-of-medians against a baseline; return the ratios."""
    ratios: list[tuple[str, str, float]] = []
    print(f"\n=== comparison vs {baseline} ===")
    base_counters = sorted({k[1] for k in stats_map if k[0] == baseline})
    if not base_counters:
        print(f"  [error] baseline {baseline!r} not found", file=sys.stderr)
        return ratios
    for counter in base_counters:
        base_stats = stats_map.get((baseline, counter))
        if base_stats is None:
            continue
        base_median = base_stats.median
        if base_median <= 0:
            print(
                f"  [{counter}] baseline median is 0, cannot compare",
                file=sys.stderr,
            )
            continue
        print(f"\n  [{counter}] baseline median = {base_median:.1f} {_unit_for(counter)}")
        for key in sorted(k for k in stats_map if k[1] == counter and k[0] != baseline):
            target = stats_map[key].median
            if target <= 0:
                print(
                    f"    {key[0]:28s} [skip] candidate median is 0",
                    file=sys.stderr,
                )
                continue
            ratio = base_median / target
            print(
                f"    {key[0]:28s} {ratio:6.2f}x "
                f"{_verdict(counter, ratio):13s} "
                f"({base_median:.1f} -> {target:.1f} {_unit_for(counter)})"
            )
            ratios.append((key[0], counter, ratio))
    return ratios


def _json_payload(
    stats_map: dict[tuple[str, str], Stats],
    ratios: list[tuple[str, str, float]],
) -> dict[str, object]:
    """Build the machine-readable payload (lists avoid key collisions)."""
    benchmarks = [
        {
            "benchmark": key[0],
            "counter": key[1],
            "unit": _unit_for(key[1]),
            "stats": {
                "n": stats.n,
                "mean": stats.mean,
                "median": stats.median,
                "stddev": stats.stddev,
                "mad": stats.mad,
                "cv": stats.cv,
                "ci99_half": stats.ci99_half,
                "ci99_pct": stats.ci99_pct,
                "min_observed": stats.min_observed,
                "max_observed": stats.max_observed,
                "jitter_p99_p50": stats.jitter_p99_p50,
                "tukey_outliers": stats.tukey_outliers,
                "mad_outliers": stats.mad_outliers,
                "iters_min": stats.iters_min,
                "iters_max": stats.iters_max,
                "iterations_per_second": stats.iterations_per_second,
                "percentiles": stats.percentiles,
            },
        }
        for key, stats in sorted(stats_map.items())
    ]
    return {
        "schema_version": SCHEMA_VERSION,
        "benchmarks": benchmarks,
        "ratio_vs_baseline": [
            {"benchmark": benchmark, "counter": counter, "ratio": ratio}
            for benchmark, counter, ratio in ratios
        ],
    }


def _write_json_atomic(path: Path, payload: dict[str, object]) -> None:
    """Write JSON via a temporary file, then atomically replace the target."""
    text = json.dumps(payload, indent=2, sort_keys=True, allow_nan=False)
    path.parent.mkdir(parents=True, exist_ok=True)
    handle_fd, temp_name = tempfile.mkstemp(
        dir=str(path.parent), prefix=f"{path.name}.", suffix=".tmp"
    )
    temp_path = Path(temp_name)
    try:
        with os.fdopen(handle_fd, "w", encoding="utf-8", newline="\n") as handle:
            handle.write(text)
            handle.flush()
            os.fsync(handle.fileno())
        temp_path.replace(path)
    finally:
        if temp_path.exists():
            temp_path.unlink()


def _report_main(argv: list[str]) -> int:
    """The analysis mode."""
    parser = argparse.ArgumentParser(
        prog="benchstats.py",
        description="Analyse b63 output ('benchstats.py gate' for CI gating).",
    )
    parser.add_argument("samples", type=Path, help="b63 plaintext output file")
    parser.add_argument("--baseline", default=None, help="benchmark name used as the reference")
    parser.add_argument("--json", type=Path, default=None, help="also write results as JSON")
    parser.add_argument(
        "--payload-bytes",
        type=int,
        default=0,
        help="bytes processed per iteration, for byte throughput (default 0)",
    )
    namespace = parser.parse_args(argv)

    samples_path = Path(namespace.samples)
    json_path: Path | None = None if namespace.json is None else Path(namespace.json)
    if json_path is not None and json_path.resolve() == samples_path.resolve():
        print("error: --json must not overwrite the input file", file=sys.stderr)
        return EXIT_USAGE

    try:
        loaded = _load(samples_path)
    except OSError as exc:
        print(f"error: cannot read {samples_path}: {exc}", file=sys.stderr)
        return EXIT_USAGE

    if loaded.skipped_lines:
        detail = f" (first: {loaded.first_skipped!r})" if loaded.first_skipped else ""
        print(
            f"warning: {loaded.skipped_lines} line(s) rejected as malformed, "
            f"non-finite or out of range{detail}",
            file=sys.stderr,
        )
    if loaded.extra_columns:
        print(
            f"warning: {loaded.extra_columns} line(s) had more than {FIELD_COUNT} "
            "fields; extra columns ignored",
            file=sys.stderr,
        )
    if not loaded.samples:
        print(f"error: no parsable samples in {samples_path}", file=sys.stderr)
        return EXIT_FAIL

    stats_map = {key: _summarize(sample) for key, sample in loaded.samples.items()}
    _print_summary(stats_map)
    _print_details(stats_map)
    _print_payload_throughput(stats_map, int(namespace.payload_bytes))
    ratios: list[tuple[str, str, float]] = []
    if namespace.baseline:
        ratios = _print_ratios(stats_map, str(namespace.baseline))
        if not ratios:
            print("error: baseline produced no comparisons", file=sys.stderr)
            return EXIT_FAIL
    if json_path is not None:
        try:
            _write_json_atomic(json_path, _json_payload(stats_map, ratios))
        except OSError as exc:
            print(f"error: cannot write {json_path}: {exc}", file=sys.stderr)
            return EXIT_USAGE
        print(f"\n[ok] JSON written to {json_path}")
    return EXIT_OK


def _load_gate_entries(path: Path) -> dict[tuple[str, str], dict[str, object]]:
    """Load a benchstats JSON file into {(benchmark, counter): stats}."""
    payload = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(payload, dict):
        msg = f"{path}: top-level JSON value is not an object"
        raise TypeError(msg)
    version = payload.get("schema_version")
    if version != SCHEMA_VERSION:
        msg = f"{path}: unsupported schema_version {version!r}"
        raise ValueError(msg)
    entries = payload.get("benchmarks")
    if not isinstance(entries, list):
        msg = f"{path}: 'benchmarks' must be a list"
        raise TypeError(msg)
    result: dict[tuple[str, str], dict[str, object]] = {}
    for entry in entries:
        if not isinstance(entry, dict):
            continue
        benchmark = entry.get("benchmark")
        counter = entry.get("counter")
        stats = entry.get("stats")
        if isinstance(benchmark, str) and isinstance(counter, str) and isinstance(stats, dict):
            result[(benchmark, counter)] = dict(stats)
    return result


def _median_of(stats: dict[str, object]) -> float | None:
    """Extract a finite median from a stats object."""
    value = stats.get("median")
    if isinstance(value, bool) or not isinstance(value, int | float):
        return None
    result = float(value)
    return result if math.isfinite(result) else None


def _nonnegative_finite(text: str) -> float:
    """argparse type: a finite, non-negative float."""
    try:
        value = float(text)
    except ValueError as exc:
        msg = "must be a number"
        raise argparse.ArgumentTypeError(msg) from exc
    if not math.isfinite(value) or value < 0:
        msg = "must be finite and non-negative"
        raise argparse.ArgumentTypeError(msg)
    return value


def _compare(
    baseline: dict[tuple[str, str], dict[str, object]],
    current: dict[tuple[str, str], dict[str, object]],
    *,
    limit: float,
    counter: str,
) -> GateReport:
    """Compare two result sets and classify every key."""
    base_keys = {key for key in baseline if key[1] == counter}
    cur_keys = {key for key in current if key[1] == counter}

    regressions: list[str] = []
    invalid: list[str] = []
    compared = 0
    for key in sorted(base_keys & cur_keys):
        before = _median_of(baseline[key])
        after = _median_of(current[key])
        if before is None or after is None:
            invalid.append(f"{key[0]}/{key[1]}: non-finite median")
            continue
        if before <= 0:
            invalid.append(f"{key[0]}/{key[1]}: baseline median is 0")
            continue
        compared += 1
        growth = (after - before) / before
        if growth > limit:
            regressions.append(
                f"{key[0]}/{key[1]}: {before:.1f} -> {after:.1f} "
                f"({growth * 100:+.1f}%, limit {limit * 100:g}%)"
            )

    return GateReport(
        compared=compared,
        regressions=tuple(regressions),
        missing=tuple(f"{k[0]}/{k[1]}" for k in sorted(base_keys - cur_keys)),
        new=tuple(f"{k[0]}/{k[1]}" for k in sorted(cur_keys - base_keys)),
        invalid=tuple(invalid),
    )


def _gate_main(argv: list[str]) -> int:
    """The CI gating mode."""
    parser = argparse.ArgumentParser(
        prog="benchstats.py gate",
        description="Fail when a benchmark regressed beyond a threshold.",
    )
    parser.add_argument("baseline", type=Path, help="reference JSON")
    parser.add_argument("current", type=Path, help="current JSON")
    parser.add_argument(
        "--max-slowdown",
        type=_nonnegative_finite,
        default=DEFAULT_MAX_SLOWDOWN,
        help=f"allowed regression in percent (default {DEFAULT_MAX_SLOWDOWN:g})",
    )
    parser.add_argument(
        "--counter",
        default=DEFAULT_COUNTER,
        help=f"counter to compare (default {DEFAULT_COUNTER!r})",
    )
    parser.add_argument(
        "--strict",
        action="store_true",
        help="also fail when benchmarks are missing, new, or invalid",
    )
    namespace = parser.parse_args(argv)

    try:
        baseline = _load_gate_entries(Path(namespace.baseline))
        current = _load_gate_entries(Path(namespace.current))
    except (OSError, ValueError, TypeError, json.JSONDecodeError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return EXIT_USAGE

    report = _compare(
        baseline,
        current,
        limit=float(namespace.max_slowdown) / 100.0,
        counter=str(namespace.counter),
    )
    print(
        f"gate: compared={report.compared} "
        f"regressions={len(report.regressions)} "
        f"missing={len(report.missing)} new={len(report.new)} "
        f"invalid={len(report.invalid)}"
    )
    for line in report.regressions:
        print(f"  [regression] {line}")
    for line in report.missing:
        print(f"  [missing]    {line}: in baseline, absent in current")
    for line in report.new:
        print(f"  [new]        {line}: absent in baseline, present in current")
    for line in report.invalid:
        print(f"  [invalid]    {line}")

    if report.compared == 0:
        print("gate: nothing comparable", file=sys.stderr)
        return EXIT_FAIL
    # Corrupted measurements (NaN / inf / zero baseline) must never pass:
    # that is what let a NaN median slip through the gate before.
    if report.invalid:
        print(
            "gate: invalid measurements cannot be gated",
            file=sys.stderr,
        )
        return EXIT_FAIL
    if report.regressions:
        return EXIT_FAIL
    if namespace.strict and (report.missing or report.new):
        print(
            "gate: strict mode rejects missing or new entries",
            file=sys.stderr,
        )
        return EXIT_FAIL
    print(f"gate: ok ({report.compared} benchmark(s) within {namespace.max_slowdown:g}%)")
    return EXIT_OK


def main(argv: list[str] | None = None) -> int:
    """Dispatch to the analysis or gating mode."""
    _configure_stdio()
    args = list(sys.argv[1:] if argv is None else argv)
    if args and args[0] == "gate":
        return _gate_main(args[1:])
    return _report_main(args)


if __name__ == "__main__":
    raise SystemExit(main())
