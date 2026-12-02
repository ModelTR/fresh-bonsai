# benchkit.cmake - helper to declare benchmark executables.
#
# Usage:
#   benchkit_add_benchmark(<target>
#       SOURCES <file...>
#       [CPU_TIME] [HEAP] [CACHE_BRANCH]
#       [COMPILE_DEFINITIONS <def...>])
#
# Every target links benchkit_core (include directories + compiler flags).
# HEAP additionally compiles src/bk_heap.c and adds the --wrap link options.

include_guard(GLOBAL)

function(benchkit_add_benchmark target)
  cmake_parse_arguments(BK
    "CPU_TIME;HEAP;CACHE_BRANCH"
    ""
    "SOURCES;COMPILE_DEFINITIONS"
    ${ARGN})

  if(NOT BK_SOURCES)
    message(FATAL_ERROR "benchkit_add_benchmark(${target}): SOURCES is required")
  endif()

  add_executable(${target} ${BK_SOURCES})
  target_link_libraries(${target} PRIVATE benchkit_core)

  if(BK_CPU_TIME)
    target_compile_definitions(${target} PRIVATE BENCHKIT_CPU_TIME)
  endif()

  if(BK_CACHE_BRANCH)
    target_compile_definitions(${target} PRIVATE BENCHKIT_CACHE_BRANCH)
  endif()

  if(BK_HEAP)
    if(MSVC)
      message(FATAL_ERROR
        "benchkit: HEAP uses --wrap and is not supported with MSVC. "
        "Build without HEAP, or use clang/GCC.")
    endif()
    target_sources(${target} PRIVATE "${BENCHKIT_SOURCE_DIR}/src/bk_heap.c")
    target_compile_definitions(${target} PRIVATE BENCHKIT_HEAP)
    # Linker-level interposition: zero source changes in the code under test.
    target_link_options(${target} PRIVATE
      "-Wl,--wrap=malloc"
      "-Wl,--wrap=calloc"
      "-Wl,--wrap=realloc"
      "-Wl,--wrap=free")
  endif()

  if(BK_COMPILE_DEFINITIONS)
    target_compile_definitions(${target} PRIVATE ${BK_COMPILE_DEFINITIONS})
  endif()

  # Benchmarks are meant to run in Release-like mode.
  target_compile_options(${target} PRIVATE
    $<$<C_COMPILER_ID:Clang,GNU>:-O2>
    $<$<C_COMPILER_ID:MSVC>:/O2>)
endfunction()
