cmake_minimum_required(VERSION 4.0.0)

set(CMAKE_POLICY_VERSION_MINIMUM 3.10)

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

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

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
list(REMOVE_ITEM SRC_FILES
	"${CMAKE_CURRENT_SOURCE_DIR}/src/xoshiro256plusplus.c")

set(THIRD_PARTY "third_party")
set(XOSHIRO256PP_ROOT
	"${CMAKE_CURRENT_SOURCE_DIR}/${THIRD_PARTY}/xoshiro256plusplus")
set(XOSHIRO256PP_SOURCE_DIR "${XOSHIRO256PP_ROOT}/src")
set(XOSHIRO256PP_SOURCE "${XOSHIRO256PP_SOURCE_DIR}/xoshiro256plusplus.c")

file(GLOB CORE_FILES *.c)
list(REMOVE_ITEM CORE_FILES "${CMAKE_CURRENT_SOURCE_DIR}/main.c")

if(NOT MSVC AND WIN323 AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
	add_link_options(-fuse-ld=lld)
endif()

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(FRESH_BONSAI_BUILD_APP
	"Build the ncurses interactive application (needs ncurses)" ON)
option(FRESH_BONSAI_STATIC
	"Link the application as a single self-contained executable" ON)

if(MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 4)
	message(STATUS
		"MSVC x86: ncurses DLLs in the UCRT64 prefix are x64; "
		"building thread tests only")
	set(FRESH_BONSAI_BUILD_APP OFF CACHE BOOL
		"Build the ncurses interactive application" FORCE)
endif()

if(NOT MSVC)
	set(THREADS_PREFER_PTHREAD_FLAG ON)
	find_package(Threads REQUIRED)
endif()

add_executable(thread_smoke tests/thread_smoke.c)
target_include_directories(thread_smoke PRIVATE
	${CMAKE_CURRENT_SOURCE_DIR}/include)
if(MSVC)
	target_compile_definitions(thread_smoke PRIVATE _CRT_SECURE_NO_WARNINGS)
	target_compile_options(thread_smoke PRIVATE /W3)
else()
	target_compile_options(thread_smoke PRIVATE
		-Wall -Wextra -Wshadow -Wpointer-arith -Wcast-qual -pedantic)
	target_link_libraries(thread_smoke PRIVATE Threads::Threads)
endif()
add_test(NAME thread_smoke COMMAND thread_smoke)

option(FRESH_BONSAI_BUILD_TESTS
	"Build unit tests with Criterion (clang/gcc only)" ON)

if(FRESH_BONSAI_BUILD_TESTS AND NOT MSVC)
	include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/criterion.cmake")
endif()

if(FRESH_BONSAI_BUILD_APP)

add_executable(fresh-bonsai
	main.c
	${CORE_FILES} ${SRC_FILES}
	${XOSHIRO256PP_SOURCE}
	)
target_include_directories(fresh-bonsai PRIVATE
	${CMAKE_CURRENT_SOURCE_DIR}/include
	${CMAKE_CURRENT_SOURCE_DIR}/src
	${XOSHIRO256PP_ROOT}/include
	${XOSHIRO256PP_ROOT}/src
	)
target_compile_features(fresh-bonsai PRIVATE c_std_11)
target_compile_definitions(fresh-bonsai PRIVATE
	"FRESH_BONSAI_VERSION=\"${FRESH_BONSAI_VERSION}\"")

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
CPMAddPackage(
	NAME cjson
	GIT_REPOSITORY  https://gh-proxy.org/https://github.com/DaveGamble/cJSON.git
	GIT_TAG v1.7.19
	GIT_SHALLOW TRUE
	OPTIONS
		"ENABLE_CJSON_TEST OFF"
		"ENABLE_CJSON_UTILS ON"
		"ENABLE_CJSON_UNINSTALL OFF"
		"BUILD_SHARED_LIBS OFF"
)

include_directories("${cjson_SOURCE_DIR}")

if(MSVC)
	set(FRESH_BONSAI_MSYS2_NCURSES_ROOT "C:/msys64/ucrt64" CACHE PATH
		"MSYS2 UCRT64 prefix providing the ncurses DLLs used by MSVC builds")
	set(_fbnc_msvc_inc "${FRESH_BONSAI_MSYS2_NCURSES_ROOT}/include/ncursesw")
	set(_fbnc_msvc_priv "${CMAKE_BINARY_DIR}/msvc-ncurses")
	file(MAKE_DIRECTORY "${_fbnc_msvc_priv}/ncursesw")
	foreach(_fbnc_header curses.h panel.h ncurses_dll.h unctrl.h)
		if(NOT EXISTS "${_fbnc_msvc_inc}/${_fbnc_header}")
			message(FATAL_ERROR
				"ncurses header '${_fbnc_header}' not found under "
				"'${_fbnc_msvc_inc}'. Set FRESH_BONSAI_MSYS2_NCURSES_ROOT.")
		endif()
		configure_file("${_fbnc_msvc_inc}/${_fbnc_header}"
			"${_fbnc_msvc_priv}/ncursesw/${_fbnc_header}" COPYONLY)
	endforeach()

	add_library(ncurses::ncursesw UNKNOWN IMPORTED)
	set_target_properties(ncurses::ncursesw PROPERTIES
		IMPORTED_LOCATION
			"${FRESH_BONSAI_MSYS2_NCURSES_ROOT}/lib/libncursesw.dll.a"
		INTERFACE_INCLUDE_DIRECTORIES
			"${_fbnc_msvc_priv};${_fbnc_msvc_priv}/ncursesw")
	add_library(ncurses::panelw UNKNOWN IMPORTED)
	set_target_properties(ncurses::panelw PROPERTIES
		IMPORTED_LOCATION
			"${FRESH_BONSAI_MSYS2_NCURSES_ROOT}/lib/libpanelw.dll.a"
		INTERFACE_INCLUDE_DIRECTORIES
			"${_fbnc_msvc_priv};${_fbnc_msvc_priv}/ncursesw")

	set(_fbnc_runtime_dlls
		"${FRESH_BONSAI_MSYS2_NCURSES_ROOT}/bin/libncursesw6.dll"
		"${FRESH_BONSAI_MSYS2_NCURSES_ROOT}/bin/libpanelw6.dll")
else()
	set(FRESH_BONSAI_NCURSES_ROOT "" CACHE PATH
		"prefix of an installed ncurses 6.6 (a CMake package, or plain lib/include)")
	if(FRESH_BONSAI_NCURSES_ROOT)
		list(PREPEND CMAKE_PREFIX_PATH "${FRESH_BONSAI_NCURSES_ROOT}")
	endif()

	find_package(ncurses 6.6 CONFIG QUIET)
	if(NOT ncurses_FOUND)
		include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/ncurses/NcursesLocalPackage.cmake")
		fresh_bonsai_export_ncurses_package(FRESH_BONSAI_NCURSES_PACKAGE_DIR)
		if(FRESH_BONSAI_NCURSES_PACKAGE_DIR)
			unset(ncurses_DIR CACHE)
			list(PREPEND CMAKE_PREFIX_PATH
				"${FRESH_BONSAI_NCURSES_PACKAGE_DIR}")
			find_package(ncurses 6.6 CONFIG QUIET)
		endif()
	endif()
	if(NOT ncurses_FOUND)
		message(FATAL_ERROR
			"ncurses CMake package not found. Install ncurses 6.6 (the build "
			"also accepts a prebuilt ncursesConfig.cmake providing "
			"ncurses::ncursesw and ncurses::panelw) and point "
			"CMAKE_PREFIX_PATH or FRESH_BONSAI_NCURSES_ROOT at its prefix.")
	endif()

	CPMAddPackage(
		NAME ncurses
		VERSION 6.6
	)

	set(_fbnc_runtime_dlls "")
endif()

target_link_libraries(fresh-bonsai PRIVATE
	ncurses::ncursesw ncurses::panelw cjson cjson_utils)

if(FRESH_BONSAI_STATIC AND MINGW)
	target_link_options(fresh-bonsai PRIVATE -static)
endif()

if(MSVC)
	foreach(_fbnc_dll IN LISTS _fbnc_runtime_dlls)
		if(EXISTS "${_fbnc_dll}")
			add_custom_command(TARGET fresh-bonsai POST_BUILD
				COMMAND ${CMAKE_COMMAND} -E copy_if_different
					"${_fbnc_dll}" "$<TARGET_FILE_DIR:fresh-bonsai>"
				VERBATIM)
		endif()
	endforeach()
endif()

if(NOT MSVC)
	target_link_libraries(fresh-bonsai PRIVATE Threads::Threads)
endif()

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

target_link_libraries(quick-bench PRIVATE
	ubench::ubench ncurses::ncursesw ncurses::panelw cjson cjson_utils)

if(NOT MSVC)
	target_link_libraries(quick-bench PRIVATE Threads::Threads)
endif()

option(FRESH_BONSAI_BUILD_BENCHMARKS "Build the benchkit benchmark suite" ON)

if(FRESH_BONSAI_BUILD_BENCHMARKS)
	if(MSVC)
		message(STATUS "benchkit benchmarks skipped: MSVC has no --wrap support")
	else()
		set(BENCHKIT_SOURCE_DIR
			"${CMAKE_CURRENT_SOURCE_DIR}/${THIRD_PARTY}/benchkit")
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

endif()

if(CMAKE_EXPORT_COMPILE_COMMANDS AND NOT CMAKE_GENERATOR MATCHES "Visual Studio"
	AND NOT MSVC AND CMAKE_C_COMPILER_ID MATCHES "Clang")
	set(_fbnc_compile_commands "${CMAKE_BINARY_DIR}/compile_commands.json")
	set(_fbnc_compile_commands_entry
		"${CMAKE_SOURCE_DIR}/build/compile_commands.json")
	if(NOT "${_fbnc_compile_commands}" STREQUAL "${_fbnc_compile_commands_entry}")
		file(MAKE_DIRECTORY "${CMAKE_SOURCE_DIR}/build")
		if(EXISTS "${_fbnc_compile_commands}")
			file(COPY_FILE "${_fbnc_compile_commands}"
				"${_fbnc_compile_commands_entry}")
		endif()
		add_custom_target(compile_commands_entrypoint ALL
			COMMAND ${CMAKE_COMMAND} -E copy
				"${_fbnc_compile_commands}"
				"${_fbnc_compile_commands_entry}"
			COMMAND ${CMAKE_COMMAND}
				"-DFBNC_DB=${_fbnc_compile_commands_entry}"
				"-DFBNC_SOURCE_DIR=${CMAKE_SOURCE_DIR}"
				-P "${CMAKE_SOURCE_DIR}/cmake/compile_commands_headers.cmake"
			COMMENT "Copying compile_commands.json to build/ (clangd entry point)"
			VERBATIM)
	endif()
endif()
