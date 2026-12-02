# benchkit benchmarks for fresh-bonsai.
#
# Expects the parent scope to provide:
#   - benchkit_core (INTERFACE target with third_party/benchkit/include)
#   - benchkit_add_benchmark() from third_party/benchkit/cmake/benchkit.cmake
#
# bench-core covers everything that runs without a curses screen; bench-ui
# draws into a private NUL-backed SCREEN pinned to a fixed 40x120 geometry.

set(FB_BENCH_SOURCES "${PROJECT_SOURCE_DIR}/src/xoshiro256plusplus.c")
set(FB_BENCH_INCLUDES
	"${PROJECT_SOURCE_DIR}/include"
	"${PROJECT_SOURCE_DIR}/src")

# wall time + CPU time + heap volume/count; the PMU family (cycles,
# instructions, cache and branch events) is Linux-only in b63.
set(FB_BENCH_COUNTERS CPU_TIME HEAP)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
	list(APPEND FB_BENCH_COUNTERS CACHE_BRANCH)
endif()

# Headless: PRNG, growth decisions, glyph selection.
benchkit_add_benchmark(bench-core
	SOURCES bench_core.c ${FB_BENCH_SOURCES}
	${FB_BENCH_COUNTERS})
target_include_directories(bench-core PRIVATE ${FB_BENCH_INCLUDES})
target_link_libraries(bench-core PRIVATE ncurses::ncursesw ncurses::panelw)

# With UI: windows, base art, colors and full tree growth.
benchkit_add_benchmark(bench-ui
	SOURCES bench_ui.c ${FB_BENCH_SOURCES}
	${FB_BENCH_COUNTERS})
target_include_directories(bench-ui PRIVATE ${FB_BENCH_INCLUDES})
target_link_libraries(bench-ui PRIVATE ncurses::ncursesw ncurses::panelw)

# Keep the wrapped allocator calls real: without this clang can inline and
# eliminate a small malloc/free pair, which would zero the heap counters.
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
	foreach(target bench-core bench-ui)
		target_compile_options(${target} PRIVATE
			-fno-builtin-malloc -fno-builtin-calloc
			-fno-builtin-realloc -fno-builtin-free)
	endforeach()
endif()
