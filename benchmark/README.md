# Benchmarks

`fresh-bonsai` uses [benchkit](../third_party/benchkit) (vendored: b63 + link-time
heap counters + `benchstats.py`) for micro-benchmarks. `quick_bench.c` remains
as the original ubench end-to-end smoke benchmark.

## Build

```bash
cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=C:/msys64/ucrt64/bin/clang.exe \
      -DCMAKE_BUILD_TYPE=Release
cmake --build build --target bench-core bench-ui
```

Benchmarks are built by default (`FRESH_BONSAI_BUILD_BENCHMARKS=ON`) with
clang/GCC. `benchkit_add_benchmark()` adds `-O2`. MSVC is skipped: b63 uses
GCC/Clang attributes and the heap counters need linker `--wrap`.

## Run

```bash
python benchmark/run_benchmarks.py                 # preset "full": 30 epochs
python benchmark/run_benchmarks.py --preset quick  # 5 epochs x 100 iterations
python benchmark/run_benchmarks.py --preset fixed  # 30 epochs x 100 iterations
python benchmark/run_benchmarks.py --skip-ui       # headless core only
```

b63's per-epoch CSV is captured and never echoed, so the terminal only shows
the final distribution tables. Each run writes exactly two files:

```
benchmark/bench_logs/<date>-<preset>-BENCH.md    full report
benchmark/bench_logs/<date>-<preset>-BENCH.csv   raw b63 samples
```

The report contains environment/build information, a summary table, the full
distribution of every (benchmark, counter) pair, speedups, derived PMU rates
and binary sizes. The CSV has one row per epoch:
`suite,benchmark,counter,iters,total_ns,per_iter_ns`.

## Coverage

`bench-core` (no screen): `xoshiro256plusplus_next/seed/jump/long_jump`,
`random_below`, `set_deltas` for every branch type, `choose_str` for
trunk/dying/dead (malloc + copy).

`bench-ui` (private NUL-backed 40x120 screen): full frame
(`draw_wins` + `grow_tree`), `draw_wins` alone, `draw_base`, `choose_color`,
and `grow_tree` at lifetimes 16/24/32/48.

Counters: `time`, `cpu_time`, `heap_bytes`, `heap_calls`; on Linux the PMU
family `lpe:cache-references`, `lpe:cache-misses`, `lpe:branches`,
`lpe:branch-misses` is appended. Override with `--counters`.

## Notes

- `bench-ui` needs a terminfo entry (`$TERM`, falling back to `xterm`).
- `cpu_time` on Windows has ~15.6 ms granularity; short benchmarks may report 0.
- PMU counters are Linux-only (b63 has no Windows PMU backend); the report says
  so instead of failing.
- Latency percentiles are distributions of per-epoch means (a b63 limit).

## End-to-end render benchmark

`e2e/run_benchmark.py` measures one real process per sample: it starts
`fresh-bonsai -p --seed N` under a Windows ConPTY and times spawn → exit. The
`-p` flag skips the TUI and the live animation, renders the finished tree once
and exits, so the wall clock covers process start, ncurses initialisation and
one full render.

```bash
python benchmark/e2e/run_benchmark.py   # 120 samples -> benchmark/e2e/BENCHMARK.md
```

Counters match the cbonsai benchmark: wall, CPU user/system, peak working set,
private bytes, peak pagefile, page faults, I/O bytes and operation counts,
context switches, threads, handles and the ConPTY output size. Raw samples are
written in benchkit's b63 format and analysed with
`third_party/benchkit/tools/benchstats.py`; raw samples and statistics are
embedded into the single `benchmark/e2e/BENCHMARK.md` report.

Requirements: `pip install pywinpty psutil`.
