cmake_minimum_required(VERSION 4.0.0)

cmake_policy(SET CMP0141 NEW)

set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT
    "$<$<CONFIG:Debug,RelWithDebInfo>:Embedded>")

option(USE_CHACHE ON)

if(USE_CHACHE)
    find_program(SCCACHE_EXECUTABLE NAMES sccache)
    if(SCCACHE_EXECUTABLE)
        set(CMAKE_CXX_COMPILER_LAUNCHER "${SCCACHE_EXECUTABLE}")
        set(CMAKE_C_COMPILER_LAUNCHER "${SCCACHE_EXECUTABLE}")
        message(STATUS "sccache launcher: ${SCCACHE_EXECUTABLE}")
    else()
        find_program(CCACHE_PROGRAM ccache)
        if(CCACHE_PROGRAM AND NOT MSVC)
            set(CMAKE_C_COMPILER_LAUNCHER "${CCACHE_PROGRAM}")
            set(CMAKE_CXX_COMPILER_LAUNCHER "${CCACHE_PROGRAM}")
            message(STATUS "Using ccache: ${CCACHE_PROGRAM}")
        else()
            message(WARNING "Can't find sccache or ccache")
        endif()
    endif()
endif()

project(fresh-bonsai LANGUAGES C)

include(GNUInstallDirs)
include(CTest)

if(NOT DEFINED FRESH_BONSAI_VERSION)
	find_package(Git QUIET)
	if(GIT_FOUND)
		execute_process(
			COMMAND "${GIT_EXECUTABLE}" describe --tags --always --dirty
			WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
			OUTPUT_VARIABLE FRESH_BONSAI_VERSION
			OUTPUT_STRIP_TRAILING_WHITESPACE
			ERROR_QUIET
			RESULT_VARIABLE FRESH_BONSAI_GIT_RESULT)
		if(NOT FRESH_BONSAI_GIT_RESULT EQUAL 0)
			set(FRESH_BONSAI_VERSION "")
		endif()
	endif()
	if(NOT FRESH_BONSAI_VERSION)
		set(FRESH_BONSAI_VERSION "unknown")
	endif()
endif()

file(GLOB SRC_FILES src/*.c src/*.cpp)
# src/xoshiro256plusplus.c 与 third_party/xoshiro256plusplus/src/ 是同一份实现。
# fresh-bonsai / quick-bench 统一用 vendored 版本（XOSHIRO256PP_SOURCE），
# 这里把它从 glob 结果里移除，避免同名符号重复定义。
list(REMOVE_ITEM SRC_FILES
	"${CMAKE_CURRENT_SOURCE_DIR}/src/xoshiro256plusplus.c")

set(THIRD_PARTY "third_party")
set(XOSHIRO256PP_ROOT
    "${CMAKE_CURRENT_SOURCE_DIR}/${THIRD_PARTY}/xoshiro256plusplus")

set(XOSHIRO256PP_SOURCE_DIR
    "${XOSHIRO256PP_ROOT}/src")

set(XOSHIRO256PP_SOURCE
    "${XOSHIRO256PP_SOURCE_DIR}/xoshiro256plusplus.c")

# main.c is the application entry point and must never be shared
file(GLOB CORE_FILES *.c)
list(REMOVE_ITEM CORE_FILES "${CMAKE_CURRENT_SOURCE_DIR}/main.c")

set(CMAKE_C_STANDARD 17)

set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

add_executable(fresh-bonsai 
    main.c
    ${CORE_FILES} ${SRC_FILES}
	${XOSHIRO256PP_SOURCE}
    )
target_include_directories(fresh-bonsai PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src
	${XOSHIRO256PP_ROOT}
    ${XOSHIRO256PP_ROOT}/include
)
target_compile_features(fresh-bonsai PRIVATE c_std_11)
target_compile_definitions(fresh-bonsai PRIVATE "FRESH_BONSAI_VERSION=\"${FRESH_BONSAI_VERSION}\"")

if(MSVC)
	target_compile_definitions(fresh-bonsai PRIVATE _CRT_SECURE_NO_WARNINGS)
	target_compile_options(fresh-bonsai PRIVATE /W3)
else()
	target_compile_options(fresh-bonsai PRIVATE
		-Wall -Wextra -Wshadow -Wpointer-arith -Wcast-qual -pedantic)
endif()

set(CPM_USE_LOCAL_PACKAGES ON CACHE BOOL
	"Resolve CPM packages from locally installed CMake packages" FORCE)
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/CPM.cmake")

set(FRESH_BONSAI_NCURSES_ROOT "" CACHE PATH
	"prefix of an installed ncurses 6.6 (a CMake package, or plain lib/include)")
if(FRESH_BONSAI_NCURSES_ROOT)
	list(PREPEND CMAKE_PREFIX_PATH "${FRESH_BONSAI_NCURSES_ROOT}")
endif()

find_package(ncurses 6.6 CONFIG QUIET)
if(NOT ncurses_FOUND)
	# Most MSYS2/MinGW ncurses installs ship the libraries and headers but no
	# ncursesConfig.cmake. Export the existing installation as a CONFIG
	# package instead of requiring a separately built wrapper.
	include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/ncurses/NcursesLocalPackage.cmake")
	fresh_bonsai_export_ncurses_package(FRESH_BONSAI_NCURSES_PACKAGE_DIR)
	if(FRESH_BONSAI_NCURSES_PACKAGE_DIR)
		unset(ncurses_DIR CACHE)
		list(PREPEND CMAKE_PREFIX_PATH "${FRESH_BONSAI_NCURSES_PACKAGE_DIR}")
		find_package(ncurses 6.6 CONFIG QUIET)
	endif()
endif()
if(NOT ncurses_FOUND)
	message(FATAL_ERROR
		"ncurses CMake package not found. Install ncurses 6.6 (the build also "
		"accepts a prebuilt ncursesConfig.cmake providing ncurses::ncursesw and "
		"ncurses::panelw) and point CMAKE_PREFIX_PATH or "
		"FRESH_BONSAI_NCURSES_ROOT at its prefix.")
endif()

CPMAddPackage(
	NAME ncurses
	VERSION 6.6
)

target_link_libraries(fresh-bonsai PRIVATE ncurses::ncursesw ncurses::panelw)

# --- Quick Benchmakr --------------------------------------------------------

add_executable(quick-bench
    benchmark/quick_bench.c
	${CORE_FILES} ${SRC_FILES}
	${XOSHIRO256PP_SOURCE}
    )

target_include_directories(quick-bench PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src
	${XOSHIRO256PP_ROOT}
    ${XOSHIRO256PP_ROOT}/include
)

target_compile_features(quick-bench PRIVATE c_std_11)

CPMAddPackage(
  NAME ubench
  GIT_REPOSITORY https://gh-proxy.com/https://github.com/sheredom/ubench.h.git
  GIT_TAG bd1e82513444d24d6020d8d0acf95fd11b37cab8
  GIT_SHALLOW FALSE
  DOWNLOAD_ONLY YES
)

add_library(ubench INTERFACE)
add_library(ubench::ubench ALIAS ubench)
target_include_directories(ubench INTERFACE "${ubench_SOURCE_DIR}")

if(MSVC)
	target_compile_definitions(quick-bench PRIVATE _CRT_SECURE_NO_WARNINGS)
	target_compile_options(quick-bench PRIVATE /W3)
else()
	target_compile_options(quick-bench PRIVATE
		-Wall -Wextra -Wshadow -Wpointer-arith -Wcast-qual -pedantic)
endif()

if(MINGW)
  target_compile_options(ubench INTERFACE
    -include "${CMAKE_CURRENT_SOURCE_DIR}/benchmark/ubench_mingw_shim.h")
endif()

target_link_libraries(quick-bench PRIVATE ubench::ubench ncurses::ncursesw ncurses::panelw)

# --- benchkit micro-benchmarks ---------------------------------------------

option(FRESH_BONSAI_BUILD_BENCHMARKS "Build the benchkit benchmark suite" ON)

if(FRESH_BONSAI_BUILD_BENCHMARKS)
	if(MSVC)
		message(STATUS "benchkit benchmarks skipped: MSVC has no --wrap support")
	else()
		set(BENCHKIT_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/${THIRD_PARTY}/benchkit")
		add_library(benchkit_core INTERFACE)
		target_include_directories(benchkit_core INTERFACE
			"${BENCHKIT_SOURCE_DIR}/include"
			${XOSHIRO256PP_ROOT}
    		${XOSHIRO256PP_ROOT}/include
			)
		if(UNIX)
			target_link_libraries(benchkit_core INTERFACE m)
		endif()
		include("${BENCHKIT_SOURCE_DIR}/cmake/benchkit.cmake")
		add_subdirectory(benchmark)
	endif()
endif()
