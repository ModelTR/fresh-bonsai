# Criterion unit-test integration.
#
# Criterion has no CMake build system.  CPM fetches its source (through the
# gh-proxy mirror); an ExternalProject then drives Criterion's Meson build.
# Meson's subproject wraps (boxfort/nanomsg/nanopb/klib/debugbreak) are fetched
# through the same mirror with a project-local git configuration, so the host
# git config is never modified.

include_guard(GLOBAL)

find_program(MESON_EXECUTABLE
	NAMES meson meson.exe
	HINTS "$ENV{ProgramFiles}/Meson" "C:/Program Files/Meson")
find_program(GIT_EXECUTABLE NAMES git git.exe)

if(NOT MESON_EXECUTABLE OR NOT GIT_EXECUTABLE)
	message(WARNING
		"Criterion tests skipped: meson and/or git were not found in PATH")
	return()
endif()

set(CPM_USE_LOCAL_PACKAGES ON CACHE BOOL
	"Resolve CPM packages from locally installed CMake packages" FORCE)
include("${CMAKE_CURRENT_LIST_DIR}/CPM.cmake")

CPMAddPackage(
	NAME Criterion
	GIT_REPOSITORY
		https://gh-proxy.com/https://github.com/Snaipe/Criterion.git
	GIT_TAG a4b2a6073404382643f1fb72a61485e0d40f290a
	GIT_SHALLOW FALSE
	DOWNLOAD_ONLY YES
)

set(_criterion_source "")
foreach(_candidate IN ITEMS
		"${Criterion_SOURCE_DIR}"
		"${criterion_SOURCE_DIR}"
		"${CPM_Criterion_SOURCE}")
	if(_candidate AND EXISTS "${_candidate}")
		set(_criterion_source "${_candidate}")
		break()
	endif()
endforeach()
if(NOT _criterion_source)
	message(WARNING "Criterion tests skipped: source download failed")
	return()
endif()

set(_criterion_build "${CMAKE_BINARY_DIR}/criterion-build")
set(_criterion_prefix "${CMAKE_BINARY_DIR}/criterion")
set(_criterion_native "${CMAKE_BINARY_DIR}/criterion-native.ini")
set(_criterion_gitconfig "${CMAKE_BINARY_DIR}/criterion-gitconfig")
file(MAKE_DIRECTORY "${_criterion_prefix}/include")

# Meson writes downloaded wrap subprojects into the source tree.  Give every
# build directory its own copy so parallel preset builds never race on the
# shared CPM checkout (the OSError seen with several presets at once).
set(_criterion_source_local "${CMAKE_BINARY_DIR}/criterion-src")
if(NOT EXISTS "${_criterion_source_local}/meson.build")
	file(COPY "${_criterion_source}/"
		DESTINATION "${_criterion_source_local}"
		PATTERN ".git" EXCLUDE
		PATTERN "__pycache__" EXCLUDE
		PATTERN "build-*" EXCLUDE)
endif()
set(_criterion_source "${_criterion_source_local}")

file(TO_CMAKE_PATH "${CMAKE_C_COMPILER}" _criterion_cc)
file(TO_CMAKE_PATH "${_criterion_source}" _criterion_source_unix)
file(TO_CMAKE_PATH "${_criterion_build}" _criterion_build_unix)
file(TO_CMAKE_PATH "${_criterion_prefix}" _criterion_prefix_unix)
file(TO_CMAKE_PATH "${_criterion_native}" _criterion_native_unix)
file(TO_CMAKE_PATH "${_criterion_gitconfig}" _criterion_gitconfig_unix)

file(WRITE "${_criterion_native}"
	"[binaries]\n"
	"c = '${_criterion_cc}'\n"
	"\n"
	"[built-in options]\n"
	"c_args = ['-Wno-incompatible-pointer-types']\n")
file(WRITE "${_criterion_gitconfig}"
	"[url \"https://v4.gh-proxy.org/https://github.com/\"]\n"
	"\tinsteadOf = https://github.com/\n")

include(ExternalProject)
ExternalProject_Add(criterion_external
	SOURCE_DIR "${_criterion_source}"
	BINARY_DIR "${_criterion_build}"
	INSTALL_DIR "${_criterion_prefix}"
	CONFIGURE_COMMAND
		"${CMAKE_COMMAND}" -E env
		"GIT_CONFIG_GLOBAL=${_criterion_gitconfig_unix}"
		"${MESON_EXECUTABLE}" setup "${_criterion_build_unix}"
		"${_criterion_source_unix}"
		--native-file "${_criterion_native_unix}"
		-Dtests=false -Dsamples=false
		-Dtheories=disabled -Ddiffs=disabled -Di18n=disabled
		-Dcxx-support=disabled
		--prefix=${_criterion_prefix_unix}
	BUILD_COMMAND
		"${MESON_EXECUTABLE}" compile -C "${_criterion_build_unix}"
	INSTALL_COMMAND
		"${MESON_EXECUTABLE}" install -C "${_criterion_build_unix}" --no-rebuild
	BUILD_BYPRODUCTS
		"${_criterion_prefix}/lib/libcriterion.dll.a"
		"${_criterion_prefix}/bin/libcriterion-4.dll"
	USES_TERMINAL_CONFIGURE TRUE
	USES_TERMINAL_BUILD TRUE
	USES_TERMINAL_INSTALL TRUE)

add_library(criterion::criterion UNKNOWN IMPORTED)
set_target_properties(criterion::criterion PROPERTIES
	IMPORTED_LOCATION "${_criterion_prefix}/lib/libcriterion.dll.a"
	INTERFACE_INCLUDE_DIRECTORIES "${_criterion_prefix}/include")

add_executable(criterion_tests
	"${CMAKE_SOURCE_DIR}/tests/criterion/test_units.c"
	"${XOSHIRO256PP_SOURCE}")
target_include_directories(criterion_tests PRIVATE
	"${CMAKE_SOURCE_DIR}/include"
	"${XOSHIRO256PP_ROOT}"
	"${XOSHIRO256PP_ROOT}/include")
target_link_libraries(criterion_tests PRIVATE
	criterion::criterion
	Threads::Threads
	ws2_32 mswsock advapi32 m)
add_dependencies(criterion_tests criterion_external)

add_custom_command(TARGET criterion_tests POST_BUILD
	COMMAND "${CMAKE_COMMAND}" -E copy_if_different
		"${_criterion_prefix}/bin/libcriterion-4.dll"
		"$<TARGET_FILE_DIR:criterion_tests>"
	VERBATIM)

add_test(NAME criterion_tests COMMAND criterion_tests --verbose)
