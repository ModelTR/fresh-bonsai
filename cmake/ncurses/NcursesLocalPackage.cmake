# Export an already-installed ncurses as a CMake CONFIG package.
#
# Rationale: the MSYS2 UCRT64 (and most non-Debian) ncurses installs ship the
# libraries, headers and .pc files but no ncursesConfig.cmake, so the standard
# `find_package(ncurses 6.6 CONFIG)` / CPM local-package lookup cannot resolve
# it.  Rather than rebuilding ncurses from source, this script discovers the
# existing installation and writes a minimal package:
#
#   <prefix>/lib/cmake/ncurses/ncursesConfig.cmake
#   <prefix>/lib/cmake/ncurses/ncursesConfigVersion.cmake
#
# importing ncurses::ncursesw / panelw / menuw / formw as static libraries,
# with NCURSES_STATIC / NCURSES_WIDECHAR and ncurses' private static deps
# (systre, tre, intl, iconv, pcre2, ...) attached.
#
# Discovery order: pkg-config (ncursesw.pc) -> prefixes derived from the C
# compiler / MSYSTEM_PREFIX / CMAKE_PREFIX_PATH -> find_path/find_library.

function(_fresh_bonsai_ncurses_prefix_hints out_var)
	set(_hints "")
	if(FRESH_BONSAI_NCURSES_ROOT)
		list(APPEND _hints "${FRESH_BONSAI_NCURSES_ROOT}")
	endif()
	# C:/msys64/ucrt64/bin/clang.exe -> C:/msys64/ucrt64
	if(CMAKE_C_COMPILER)
		get_filename_component(_cc_bin "${CMAKE_C_COMPILER}" DIRECTORY)
		get_filename_component(_cc_prefix "${_cc_bin}" DIRECTORY)
		list(APPEND _hints "${_cc_prefix}")
	endif()
	foreach(_env_name MSYSTEM_PREFIX MINGW_PREFIX)
		if(DEFINED ENV{${_env_name}} AND NOT "$ENV{${_env_name}}" STREQUAL "")
			list(APPEND _hints "$ENV{${_env_name}}")
		endif()
	endforeach()
	list(APPEND _hints ${CMAKE_PREFIX_PATH})
	list(REMOVE_DUPLICATES _hints)
	set(${out_var} "${_hints}" PARENT_SCOPE)
endfunction()

# Write "major.minor.patch" from curses.h when pkg-config gave no version.
function(_fresh_bonsai_ncurses_version_from_header header out_var)
	set(_version "")
	if(EXISTS "${header}")
		file(STRINGS "${header}" _lines
			REGEX "^#define[ \t]+NCURSES_VERSION_(MAJOR|MINOR|PATCH)[ \t]+[0-9]+")
		set(_major "")
		set(_minor "")
		set(_patch "")
		foreach(_line IN LISTS _lines)
			string(REGEX MATCH "NCURSES_VERSION_([A-Z]+)[ \t]+([0-9]+)" _m "${_line}")
			if(CMAKE_MATCH_1 STREQUAL "MAJOR")
				set(_major "${CMAKE_MATCH_2}")
			elseif(CMAKE_MATCH_1 STREQUAL "MINOR")
				set(_minor "${CMAKE_MATCH_2}")
			elseif(CMAKE_MATCH_1 STREQUAL "PATCH")
				set(_patch "${CMAKE_MATCH_2}")
			endif()
		endforeach()
		if(_major AND _minor)
			set(_version "${_major}.${_minor}")
			if(_patch)
				string(APPEND _version ".${_patch}")
			endif()
		endif()
	endif()
	set(${out_var} "${_version}" PARENT_SCOPE)
endfunction()

# Resolve a static library inside libdir; returns "" when it does not exist.
function(_fresh_bonsai_ncurses_static_lib libdir name out_var)
	set(_lib "")
	foreach(_candidate
			"${libdir}/lib${name}.a"
			"${libdir}/${name}.lib")
		if(EXISTS "${_candidate}")
			set(_lib "${_candidate}")
			break()
		endif()
	endforeach()
	set(${out_var} "${_lib}" PARENT_SCOPE)
endfunction()

# fresh_bonsai_export_ncurses_package(<out-prefix-var>)
#
# On success <out-prefix-var> holds the prefix of the generated package;
# on failure it is "" and the reason is reported via message(WARNING).
function(fresh_bonsai_export_ncurses_package out_var)
	set(${out_var} "" PARENT_SCOPE)

	_fresh_bonsai_ncurses_prefix_hints(_prefix_hints)
	set(_include_hints "")
	set(_lib_hints "")
	foreach(_prefix IN LISTS _prefix_hints)
		list(APPEND _include_hints
			"${_prefix}/include/ncursesw"
			"${_prefix}/include/ncurses"
			"${_prefix}/include")
		list(APPEND _lib_hints "${_prefix}/lib" "${_prefix}/lib64")
	endforeach()

	# ---- 1) pkg-config ------------------------------------------------
	set(_version "")
	set(_include_dir "")
	set(_lib_dir "")
	set(_pkg_libs "")
	find_package(PkgConfig QUIET)
	if(PkgConfig_FOUND)
		pkg_check_modules(_FBNCURSES QUIET ncursesw)
		pkg_check_modules(_FBNCURSES_PANEL QUIET panelw)
		if(_FBNCURSES_FOUND)
			set(_include_dir "${_FBNCURSES_INCLUDEDIR}")
			set(_lib_dir "${_FBNCURSES_LIBDIR}")
			set(_version "${_FBNCURSES_VERSION}")
			list(APPEND _pkg_libs "${_FBNCURSES_STATIC_LIBRARIES}")
			list(APPEND _pkg_libs "${_FBNCURSES_LIBRARIES}")
		endif()
		if(_FBNCURSES_PANEL_FOUND)
			if(NOT _version)
				set(_version "${_FBNCURSES_PANEL_VERSION}")
			endif()
			list(APPEND _pkg_libs "${_FBNCURSES_PANEL_STATIC_LIBRARIES}")
			list(APPEND _pkg_libs "${_FBNCURSES_PANEL_LIBRARIES}")
		endif()
	endif()

	# ---- 2) fall back to a filesystem search --------------------------
	if(NOT _include_dir OR NOT _lib_dir)
		find_path(_FBNCURSES_INCLUDE_DIR
			NAMES curses.h
			HINTS ${_include_hints})
		find_library(_FBNCURSES_LIBRARY
			NAMES ncursesw
			HINTS ${_lib_hints})
		if(_FBNCURSES_INCLUDE_DIR)
			set(_include_dir "${_FBNCURSES_INCLUDE_DIR}")
		endif()
		if(_FBNCURSES_LIBRARY)
			get_filename_component(_lib_dir "${_FBNCURSES_LIBRARY}" DIRECTORY)
		endif()
	endif()

	if(NOT _version AND _include_dir)
		_fresh_bonsai_ncurses_version_from_header(
			"${_include_dir}/curses.h" _version)
	endif()

	if(NOT _include_dir OR NOT _lib_dir)
		message(WARNING
			"ncurses was not found on this machine (looked at: ${_prefix_hints}). "
			"Install ncurses 6.6 or set FRESH_BONSAI_NCURSES_ROOT to its prefix.")
		return()
	endif()

	set(_include_compat_dir "")
if(EXISTS "${_include_dir}/ncurses_dll.h")
    get_filename_component(_include_compat_dir "${_include_dir}" DIRECTORY)
    if(NOT EXISTS "${_include_compat_dir}/ncursesw/ncurses_dll.h")
        set(_include_compat_dir "")
    endif()
endif()

	cmake_path(NORMAL_PATH _include_dir)
	cmake_path(NORMAL_PATH _lib_dir)

	

	# ---- 3) locate the static libraries -------------------------------
	set(_lib_ncursesw "")
	set(_lib_panelw "")
	set(_lib_menuw "")
	set(_lib_formw "")
	_fresh_bonsai_ncurses_static_lib("${_lib_dir}" ncursesw _lib_ncursesw)
	_fresh_bonsai_ncurses_static_lib("${_lib_dir}" panelw _lib_panelw)
	_fresh_bonsai_ncurses_static_lib("${_lib_dir}" menuw _lib_menuw)
	_fresh_bonsai_ncurses_static_lib("${_lib_dir}" formw _lib_formw)

	if(NOT _lib_ncursesw OR NOT _lib_panelw)
		message(WARNING
			"ncurses static libraries are missing under '${_lib_dir}' "
			"(libncursesw.a and libpanelw.a are required).")
		return()
	endif()

	# Private static dependencies: pkg-config's private libs plus the ones
	# MSYS2 ncurses needs when linked statically.
	set(_dep_candidates
		${_pkg_libs}
		systre tre intl iconv pcre2-posix pcre2-8 tinfo)
	set(_dep_names "")
	foreach(_name IN LISTS _dep_candidates)
		if(_name MATCHES "^(ncurses|ncursesw|panel|panelw|menu|menuw|form|formw)$")
			continue()
		endif()
		list(APPEND _dep_names "${_name}")
	endforeach()
	list(REMOVE_DUPLICATES _dep_names)

	set(_static_deps "")
	foreach(_name IN LISTS _dep_names)
		_fresh_bonsai_ncurses_static_lib("${_lib_dir}" "${_name}" _dep_lib)
		if(_dep_lib)
			list(APPEND _static_deps "${_dep_lib}")
		endif()
	endforeach()

	if(NOT _version)
		set(_version "6.6")
	endif()
	set(_version_display "${_version}")

	# ---- 4) generate the CONFIG package -------------------------------
	set(_out_prefix "${CMAKE_BINARY_DIR}/ncurses-prefix")
	set(_package_dir "${_out_prefix}/lib/cmake/ncurses")
	file(MAKE_DIRECTORY "${_package_dir}")

	set(FBNCURSES_VERSION "${_version}")
	set(FBNCURSES_VERSION_DISPLAY "${_version_display}")
	set(FBNCURSES_INCLUDEDIR "${_include_dir}")
set(FBNCURSES_INCLUDE_COMPAT "${_include_compat_dir}")
	set(FBNCURSES_LIBNCURSESW "${_lib_ncursesw}")
	set(FBNCURSES_LIBPANELW "${_lib_panelw}")
	set(FBNCURSES_LIBMENUW "${_lib_menuw}")
	set(FBNCURSES_LIBFORMW "${_lib_formw}")
	set(FBNCURSES_STATIC_DEPS "${_static_deps}")

	configure_file(
		"${CMAKE_CURRENT_FUNCTION_LIST_DIR}/ncursesConfig.cmake.in"
		"${_package_dir}/ncursesConfig.cmake"
		@ONLY)
	configure_file(
		"${CMAKE_CURRENT_FUNCTION_LIST_DIR}/ncursesConfigVersion.cmake.in"
		"${_package_dir}/ncursesConfigVersion.cmake"
		@ONLY)

	message(STATUS
		"Exported local ncurses ${_version_display} package at ${_out_prefix}")
	set(${out_var} "${_out_prefix}" PARENT_SCOPE)
endfunction()
