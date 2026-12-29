# Uses the tagged release override or the relay repository's VERSION file.
# Standalone client source trees fall back to git describe. Sets:
#   PVZP_VERSION       full published or development version
#   PVZP_VERSION_PLAIN dotted numeric version (Apple/console version fields)
#   PVZP_BUILD_NUMBER  commit count, grows monotonically on main
#   PVZP_COMMIT_DATE   HEAD commit date
#   PVZP_COMMIT_HASH   full HEAD commit ID, independent of clone depth
# and generates ${PROJECT_BINARY_DIR}/ProjectVersion.h.
set(PVZP_VERSION "0.1")
set(PVZP_VERSION_PLAIN "0.1")
set(PVZP_BUILD_NUMBER "1")
set(PVZP_COMMIT_DATE "unknown")
set(PVZP_COMMIT_HASH "unknown")

find_package(Git QUIET)
if(GIT_FOUND AND EXISTS "${PROJECT_SOURCE_DIR}/.git")
	execute_process(
		COMMAND "${GIT_EXECUTABLE}" describe --tags --abbrev=12
		WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
		OUTPUT_VARIABLE _describe
		OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET
	)
	if(_describe)
		string(REGEX REPLACE "^v" "" PVZP_VERSION "${_describe}")
	endif()

	execute_process(
		COMMAND "${GIT_EXECUTABLE}" rev-list --count HEAD
		WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
		OUTPUT_VARIABLE _count
		OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET
	)
	if(_count)
		set(PVZP_BUILD_NUMBER "${_count}")
	endif()

	execute_process(
		COMMAND "${GIT_EXECUTABLE}" show -s --format=%cs HEAD
		WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
		OUTPUT_VARIABLE _date
		OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET
	)
	if(_date)
		set(PVZP_COMMIT_DATE "${_date}")
	endif()

	execute_process(
		COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD
		WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
		OUTPUT_VARIABLE _hash
		OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET
	)
	if(_hash)
		set(PVZP_COMMIT_HASH "${_hash}")
	endif()

	# Watch HEAD and its reflog so a checkout or commit re-runs configure;
	# reflogs are per-worktree and never packed, unlike branch refs.
	execute_process(
		COMMAND "${GIT_EXECUTABLE}" rev-parse --absolute-git-dir
		WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
		OUTPUT_VARIABLE _git_dir
		OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET
	)
	if(EXISTS "${_git_dir}/HEAD")
		set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
			"${_git_dir}/HEAD" "${_git_dir}/logs/HEAD")
	endif()
	unset(_describe)
	unset(_count)
	unset(_date)
	unset(_hash)
	unset(_git_dir)
endif()

set(PVZ_RELAY_RELEASE_VERSION "" CACHE STRING "Version of a tagged PVZ Relay release")
set(_relay_version "${PVZ_RELAY_RELEASE_VERSION}")
set(_relay_version_file "${PROJECT_SOURCE_DIR}/../VERSION")
if(_relay_version STREQUAL "" AND EXISTS "${PROJECT_SOURCE_DIR}/../server/Cargo.toml")
	if(EXISTS "${_relay_version_file}")
		set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_relay_version_file}")
	endif()
	if(DEFINED ENV{PVZ_RELAY_RELEASE_VERSION} AND NOT "$ENV{PVZ_RELAY_RELEASE_VERSION}" STREQUAL "")
		set(_relay_version "$ENV{PVZ_RELAY_RELEASE_VERSION}")
		string(STRIP "${_relay_version}" _relay_version)
	else()
		file(READ "${_relay_version_file}" _relay_version)
		string(STRIP "${_relay_version}" _relay_version)
		if(_relay_version STREQUAL "")
			message(FATAL_ERROR "Empty PVZ Relay VERSION file: ${_relay_version_file}")
		endif()
	endif()
endif()
if(NOT _relay_version STREQUAL "")
	if(NOT _relay_version MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+(-[0-9A-Za-z-]+(\\.[0-9A-Za-z-]+)*)?$")
		message(FATAL_ERROR "Invalid PVZ Relay release version: ${_relay_version}")
	endif()
	set(PVZP_VERSION "${_relay_version}")
endif()
unset(_relay_version)
unset(_relay_version_file)

string(REGEX MATCH "^[0-9]+(\\.[0-9]+)*" PVZP_VERSION_PLAIN "${PVZP_VERSION}")
if(NOT PVZP_VERSION_PLAIN)
	set(PVZP_VERSION_PLAIN "0.1")
endif()

configure_file("${PROJECT_SOURCE_DIR}/CMake/ProjectVersion.h.in" "${PROJECT_BINARY_DIR}/ProjectVersion.h" @ONLY)
