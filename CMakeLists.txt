cmake_minimum_required(VERSION 3.12...4.0)

project(pvz-portable LANGUAGES C CXX)

include(CMake/ProjectVersion.cmake)

option(BUILD_STATIC "Statically link dependencies for a standalone exe (Windows MinGW, Linux)" OFF)
if(BUILD_STATIC)
	if(WIN32 AND NOT MSVC)
		set(CMAKE_FIND_LIBRARY_SUFFIXES ".a")
		set(BUILD_SHARED_LIBS OFF)
		add_link_options(-static)
	elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
		set(CMAKE_FIND_LIBRARY_SUFFIXES ".a")
		set(BUILD_SHARED_LIBS OFF)
	elseif(MSVC)
		message(WARNING "BUILD_STATIC is not supported for MSVC. Use a vcpkg -static triplet instead.")
		set(BUILD_STATIC OFF)
	else()
		message(WARNING "BUILD_STATIC is only supported on Windows with MinGW-based toolchains and on Linux.")
		set(BUILD_STATIC OFF)
	endif()
endif()

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if (CMAKE_GENERATOR MATCHES "Ninja")
	set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
endif()

if(MSVC)
	if(DEFINED VCPKG_TARGET_TRIPLET AND VCPKG_TARGET_TRIPLET MATCHES "-static")
		set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
	elseif(DEFINED VCPKG_TARGET_TRIPLET)
		set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
	endif()
endif()

file(GLOB SOURCES CONFIGURE_DEPENDS
	src/*.cpp
	src/SexyAppFramework/*.cpp
	src/SexyAppFramework/graphics/*.cpp
	src/SexyAppFramework/imagelib/*.cpp
	src/SexyAppFramework/misc/*.cpp
	src/SexyAppFramework/paklib/*.cpp
	src/SexyAppFramework/sound/*.cpp
	src/SexyAppFramework/widget/*.cpp
	src/PvzpLib/*.cpp
	src/Lawn/*.cpp
	src/Lawn/Widget/*.cpp
	src/Lawn/System/*.cpp
)

option(LOW_MEMORY "Enable low memory mode" OFF)
if(VCPKG_TOOLCHAIN)
	find_package(libopenmpt CONFIG REQUIRED)
	set(OPENMPT_LIB libopenmpt::libopenmpt)
else()
	find_library(OPENMPT_LIBRARY NAMES openmpt libopenmpt REQUIRED)
	find_path(OPENMPT_INCLUDE_DIR libopenmpt/libopenmpt.h REQUIRED)
	set(OPENMPT_LIB ${OPENMPT_LIBRARY})
	if(NOT EMSCRIPTEN AND NOT NINTENDO_SWITCH AND OPENMPT_LIBRARY MATCHES "\\${CMAKE_STATIC_LIBRARY_SUFFIX}$")
		include(CheckCXXSourceCompiles)
		include(CMakePushCheckState)
		cmake_push_check_state()
		set(CMAKE_REQUIRED_INCLUDES ${OPENMPT_INCLUDE_DIR})
		set(CMAKE_REQUIRED_LIBRARIES ${OPENMPT_LIBRARY})
		check_cxx_source_compiles("#include <libopenmpt/libopenmpt.h>
int main() {
	return openmpt_module_create_from_memory2(0, 0, 0, 0, 0, 0, 0, 0, 0) != 0;
}" OPENMPT_LINKS_STANDALONE)
		cmake_pop_check_state()
		if(NOT OPENMPT_LINKS_STANDALONE)
			find_library(MPG123_LIBRARY NAMES mpg123 libmpg123)
			find_library(VORBISFILE_LIBRARY NAMES vorbisfile libvorbisfile)
			find_library(VORBIS_LIBRARY NAMES vorbis libvorbis)
			find_library(OGG_LIBRARY NAMES ogg libogg)
			if(NOT MPG123_LIBRARY OR NOT VORBISFILE_LIBRARY OR NOT VORBIS_LIBRARY OR NOT OGG_LIBRARY)
				message(FATAL_ERROR "Static libopenmpt does not link standalone and some of its dependencies were not found (see the configure log for details)")
			endif()
			list(APPEND OPENMPT_LIB ${MPG123_LIBRARY} ${VORBISFILE_LIBRARY} ${VORBIS_LIBRARY} ${OGG_LIBRARY})
		endif()
	endif()
endif()

if(NINTENDO_SWITCH)
	list(APPEND SOURCES
		${CMAKE_CURRENT_SOURCE_DIR}/src/SexyAppFramework/platform/switch/Window.cpp
		${CMAKE_CURRENT_SOURCE_DIR}/src/SexyAppFramework/platform/switch/Input.cpp
	)
	list(APPEND PLAT_INCLUDES
		${CMAKE_CURRENT_SOURCE_DIR}/src/SexyAppFramework/platform/switch
	)
elseif(EMSCRIPTEN)
	list(APPEND SOURCES
		${CMAKE_CURRENT_SOURCE_DIR}/src/SexyAppFramework/platform/emscripten/Window.cpp
		${CMAKE_CURRENT_SOURCE_DIR}/src/SexyAppFramework/platform/default/Input.cpp
	)
	list(APPEND PLAT_INCLUDES
		${CMAKE_CURRENT_SOURCE_DIR}/src/SexyAppFramework/platform/emscripten
	)
else()
	list(APPEND SOURCES
		${CMAKE_CURRENT_SOURCE_DIR}/src/SexyAppFramework/platform/default/Window.cpp
		${CMAKE_CURRENT_SOURCE_DIR}/src/SexyAppFramework/platform/default/Input.cpp
	)
	list(APPEND PLAT_INCLUDES
		${CMAKE_CURRENT_SOURCE_DIR}/src/SexyAppFramework/platform/default
	)
endif()

if(CMAKE_BUILD_TYPE AND CMAKE_BUILD_TYPE MATCHES "^[Dd][Ee][Bb][Uu][Gg]$")
	set(WIN_CONSOLE_DEFAULT ON)
	set(PVZ_DEBUG_DEFAULT ON)
else()
	set(WIN_CONSOLE_DEFAULT OFF)
	set(PVZ_DEBUG_DEFAULT OFF)
endif()

option(PVZ_DEBUG "Enable PVZ_DEBUG macro to enable cheats, hidden features, etc." ${PVZ_DEBUG_DEFAULT})
option(CONSOLE "Show console on Windows" ${WIN_CONSOLE_DEFAULT})
option(DO_FIX_BUGS "Define DO_FIX_BUGS macro (Community fixes for original game bugs of 1.2.0.1073 GOTY Edition)" OFF)
option(PVZ_PERF_PROBE "Enable P4 performance benchmark probes" OFF)
option(PVZ_ENABLE_LTO "Enable Link-Time Optimization for Release builds" ON)

if(EMSCRIPTEN)
	set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -sUSE_FREETYPE=1 -sUSE_ZLIB=1 -sUSE_LIBPNG=1 -sUSE_LIBJPEG=1 -sUSE_VORBIS=1 -sUSE_MPG123=1")
	set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -sUSE_FREETYPE=1 -sUSE_ZLIB=1 -sUSE_LIBPNG=1 -sUSE_LIBJPEG=1 -sUSE_VORBIS=1 -sUSE_MPG123=1 -fexceptions")
else()
	find_package(Threads REQUIRED)
	find_package(Freetype REQUIRED)
	find_package(ZLIB REQUIRED)
	find_package(JPEG REQUIRED)
	find_package(PNG REQUIRED)
endif()
if(EMSCRIPTEN AND PVZP_SDL3_MIXER_SOURCE_DIR)
	include(CMake/EmscriptenSDL3.cmake)
	add_subdirectory("${PVZP_SDL3_MIXER_SOURCE_DIR}" "${PROJECT_BINARY_DIR}/SDL3_mixer")
else()
	find_package(SDL3 3.2.12 CONFIG REQUIRED)
	find_package(SDL3_mixer CONFIG REQUIRED)
endif()

set(PVZP_SDL3_TARGET SDL3::SDL3)
set(PVZP_SDL3_MIXER_TARGET SDL3_mixer::SDL3_mixer)
if(BUILD_STATIC)
	if(TARGET SDL3::SDL3-static)
		set(PVZP_SDL3_TARGET SDL3::SDL3-static)
	endif()
	if(TARGET SDL3_mixer::SDL3_mixer-static)
		set(PVZP_SDL3_MIXER_TARGET SDL3_mixer::SDL3_mixer-static)
	endif()
endif()

# Compile C++ objects in an OBJECT library decoupled from Rust custom targets so
# Ninja and MSBuild compile all C++ sources and the Rust staticlib in parallel.
add_library(pvz-portable-objs OBJECT ${SOURCES})
if(ANDROID)
	set_target_properties(pvz-portable-objs PROPERTIES POSITION_INDEPENDENT_CODE ON)
endif()

# Android requires a shared library loaded by SDLActivity; other platforms use an executable.
if(ANDROID)
	add_library(pvz-portable SHARED $<TARGET_OBJECTS:pvz-portable-objs>)
elseif(IOS)
	add_executable(pvz-portable MACOSX_BUNDLE $<TARGET_OBJECTS:pvz-portable-objs>)
else()
	add_executable(pvz-portable $<TARGET_OBJECTS:pvz-portable-objs>)
endif()

target_include_directories(pvz-portable-objs PRIVATE
	${PLAT_INCLUDES}
	${OPENMPT_INCLUDE_DIR}
	${PROJECT_BINARY_DIR}
	${PROJECT_SOURCE_DIR}/src
	${PROJECT_SOURCE_DIR}/src/SexyAppFramework
)
target_compile_definitions(pvz-portable-objs PRIVATE
	$<$<BOOL:${PVZ_DEBUG}>:PVZ_DEBUG>
	$<$<BOOL:${DO_FIX_BUGS}>:DO_FIX_BUGS>
	PVZ_PERF_PROBE=$<IF:$<BOOL:${PVZ_PERF_PROBE}>,1,0>
)
target_compile_features(pvz-portable-objs PRIVATE cxx_std_20)
set_target_properties(pvz-portable-objs PROPERTIES CXX_EXTENSIONS OFF)

set(PVZ_PREFIX_MAP_ROOT "" CACHE STRING "Source root prefix to normalize for compiler caching")
if(ANDROID AND NOT PVZ_PREFIX_MAP_ROOT STREQUAL "")
	file(TO_CMAKE_PATH "${PVZ_PREFIX_MAP_ROOT}" _pvz_prefix_map_root)
	target_compile_options(pvz-portable-objs PRIVATE "-ffile-prefix-map=${_pvz_prefix_map_root}=.")
	unset(_pvz_prefix_map_root)
endif()

if(PVZ_ENABLE_LTO)
	if(MSVC)
		target_compile_options(pvz-portable-objs PRIVATE $<$<COMPILE_LANGUAGE:C,CXX>:$<$<CONFIG:Release>:/GL>>)
		target_link_options(pvz-portable PRIVATE $<$<CONFIG:Release>:/LTCG;/INCREMENTAL:NO>)
	elseif(ANDROID)
		target_compile_options(pvz-portable-objs PRIVATE $<$<COMPILE_LANGUAGE:C,CXX>:$<$<CONFIG:Release>:-flto=thin>>)
		target_link_options(pvz-portable PRIVATE $<$<CONFIG:Release>:-flto=thin>)
	endif()
endif()

if (LOW_MEMORY)
	target_compile_definitions(pvz-portable-objs PRIVATE LOW_MEMORY)
endif()

target_link_libraries(pvz-portable-objs PRIVATE
	${PVZP_SDL3_TARGET}
	${PVZP_SDL3_MIXER_TARGET}
	${OPENMPT_LIB}
)
target_link_libraries(pvz-portable PRIVATE
	${PVZP_SDL3_TARGET}
	${PVZP_SDL3_MIXER_TARGET}
	${OPENMPT_LIB}
)

if(EMSCRIPTEN)
	set_property(TARGET pvz-portable APPEND PROPERTY LINK_DEPENDS
		"${CMAKE_CURRENT_SOURCE_DIR}/wasm/shell.html"
	)
	target_link_options(pvz-portable PRIVATE
		"SHELL:-sUSE_ZLIB=1"
		"SHELL:-sUSE_LIBPNG=1"
		"SHELL:-sUSE_FREETYPE=1"
		"SHELL:-sUSE_LIBJPEG=1"
		"SHELL:-sUSE_VORBIS=1 -sUSE_MPG123=1"
		"SHELL:-fexceptions"
		"SHELL:-sASYNCIFY"
		"SHELL:-sALLOW_MEMORY_GROWTH=1"
		"SHELL:-sMAXIMUM_MEMORY=1073741824"
		"SHELL:-sGROWABLE_ARRAYBUFFERS=0"
		"SHELL:-sFORCE_FILESYSTEM=1"
		"SHELL:-sEXPORTED_RUNTIME_METHODS=[\"FS\",\"IDBFS\",\"callMain\"]"
		"SHELL:-sINVOKE_RUN=0"
		"SHELL:-lidbfs.js"
		"SHELL:--shell-file ${CMAKE_CURRENT_SOURCE_DIR}/wasm/shell.html"
	)
	set_target_properties(pvz-portable PROPERTIES SUFFIX ".html")
else()
	target_link_libraries(pvz-portable-objs PRIVATE
		Freetype::Freetype
		PNG::PNG
		JPEG::JPEG
		ZLIB::ZLIB
		Threads::Threads
	)
	target_link_libraries(pvz-portable PRIVATE
		Freetype::Freetype
		PNG::PNG
		JPEG::JPEG
		ZLIB::ZLIB
		Threads::Threads
	)
endif()

set(RELAY_SERVER_DIR "${PROJECT_SOURCE_DIR}/../server")
if (WIN32)
	set(_PVZ_ROOT_ASSETS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../assets")
	if(EXISTS "${_PVZ_ROOT_ASSETS_DIR}/mod_assets")
		set(_PVZ_MOD_ASSETS_SRC "${_PVZ_ROOT_ASSETS_DIR}/mod_assets")
	else()
		set(_PVZ_MOD_ASSETS_SRC "${CMAKE_CURRENT_SOURCE_DIR}/assets/mod_assets")
	endif()
	if(EXISTS "${_PVZ_ROOT_ASSETS_DIR}/widescreen_bush")
		set(_PVZ_BUSH_ASSETS_SRC "${_PVZ_ROOT_ASSETS_DIR}/widescreen_bush")
	else()
		set(_PVZ_BUSH_ASSETS_SRC "${CMAKE_CURRENT_SOURCE_DIR}/assets/widescreen_bush")
	endif()
	if(EXISTS "${_PVZ_ROOT_ASSETS_DIR}/ui")
		set(_PVZ_UI_ASSETS_SRC "${_PVZ_ROOT_ASSETS_DIR}/ui")
	else()
		set(_PVZ_UI_ASSETS_SRC "${CMAKE_CURRENT_SOURCE_DIR}/assets/ui")
	endif()
	if(EXISTS "${_PVZ_ROOT_ASSETS_DIR}/vfx")
		set(_PVZ_VFX_ASSETS_SRC "${_PVZ_ROOT_ASSETS_DIR}/vfx")
	elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets/vfx")
		set(_PVZ_VFX_ASSETS_SRC "${CMAKE_CURRENT_SOURCE_DIR}/assets/vfx")
	endif()
	add_custom_command(TARGET pvz-portable POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_directory
			"${_PVZ_MOD_ASSETS_SRC}" "$<TARGET_FILE_DIR:pvz-portable>/mod_assets"
		COMMAND ${CMAKE_COMMAND} -E copy_directory
			"${_PVZ_BUSH_ASSETS_SRC}" "$<TARGET_FILE_DIR:pvz-portable>/assets/widescreen_bush"
		COMMAND ${CMAKE_COMMAND} -E copy_directory
			"${_PVZ_UI_ASSETS_SRC}" "$<TARGET_FILE_DIR:pvz-portable>/assets/ui"
		VERBATIM)
	if(DEFINED _PVZ_VFX_ASSETS_SRC)
		add_custom_command(TARGET pvz-portable POST_BUILD
			COMMAND ${CMAKE_COMMAND} -E copy_directory
				"${_PVZ_VFX_ASSETS_SRC}" "$<TARGET_FILE_DIR:pvz-portable>/assets/vfx"
			VERBATIM)
	endif()
	if(MSVC)
		target_compile_options(pvz-portable-objs PRIVATE /utf-8)
	endif()

	target_sources(pvz-portable PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/SexyAppFramework/LawnProject.rc)

	set_source_files_properties(
		${CMAKE_CURRENT_SOURCE_DIR}/src/SexyAppFramework/LawnProject.rc
		PROPERTIES
			COMPILE_DEFINITIONS "APP_ICON_PATH=\"${CMAKE_CURRENT_SOURCE_DIR}/icon.ico\""
			OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/icon.ico"
	)

	target_link_libraries(pvz-portable PRIVATE ws2_32 user32 gdi32 winmm imm32 shlwapi shell32)
	target_compile_definitions(pvz-portable-objs PRIVATE WINDOWS NOMINMAX)
	if(MSVC AND CMAKE_CXX_COMPILER_ARCHITECTURE_ID STREQUAL "x64"
			AND EXISTS "${RELAY_SERVER_DIR}/Cargo.toml")
		find_program(RELAY_CARGO_EXECUTABLE cargo REQUIRED)
		set(RELAY_RUST_TARGET "x86_64-pc-windows-msvc")
		set(RELAY_CARGO_TARGET_DIR "${CMAKE_CURRENT_BINARY_DIR}/relay-rust")
		set(RELAY_WINDOWS_LIBRARY "${RELAY_CARGO_TARGET_DIR}/${RELAY_RUST_TARGET}/release/pvz_relay.lib")
		set(RELAY_RUST_CRT "-crt-static")
		if(CMAKE_MSVC_RUNTIME_LIBRARY MATCHES "^MultiThreaded" AND NOT CMAKE_MSVC_RUNTIME_LIBRARY MATCHES "DLL$")
			set(RELAY_RUST_CRT "+crt-static")
		endif()
		set(_relay_win_rustflags "-C target-feature=${RELAY_RUST_CRT}")
		if(DEFINED ENV{CARGO_TARGET_X86_64_PC_WINDOWS_MSVC_RUSTFLAGS}
				AND NOT "$ENV{CARGO_TARGET_X86_64_PC_WINDOWS_MSVC_RUSTFLAGS}" STREQUAL "")
			set(_relay_win_env_rustflags "$ENV{CARGO_TARGET_X86_64_PC_WINDOWS_MSVC_RUSTFLAGS}")
			if(_relay_win_env_rustflags MATCHES "target-feature=")
				set(_relay_win_rustflags "${_relay_win_env_rustflags}")
			else()
				set(_relay_win_rustflags "${_relay_win_env_rustflags} ${_relay_win_rustflags}")
			endif()
			unset(_relay_win_env_rustflags)
		endif()
		add_custom_target(pvz-relay-windows-build
			COMMAND "${CMAKE_COMMAND}" -E env
				"CARGO_TARGET_X86_64_PC_WINDOWS_MSVC_RUSTFLAGS=${_relay_win_rustflags}"
				"${RELAY_CARGO_EXECUTABLE}" build --manifest-path "${RELAY_SERVER_DIR}/Cargo.toml"
				--target-dir "${RELAY_CARGO_TARGET_DIR}" --target "${RELAY_RUST_TARGET}"
				--lib --features online-client --release --locked
			BYPRODUCTS "${RELAY_WINDOWS_LIBRARY}"
			VERBATIM
		)
		unset(_relay_win_rustflags)
		add_dependencies(pvz-portable pvz-relay-windows-build)
		# Rust's MSVC target uses the release CRT even when Cargo builds debug code.
		set(RELAY_WINDOWS_ONLINE "$<NOT:$<CONFIG:Debug>>")
		target_compile_definitions(pvz-portable-objs PRIVATE "$<${RELAY_WINDOWS_ONLINE}:PVZ_RELAY_ONLINE=1>")
		target_link_libraries(pvz-portable PRIVATE
			"$<${RELAY_WINDOWS_ONLINE}:${RELAY_WINDOWS_LIBRARY};advapi32;bcrypt;crypt32;dbghelp;iphlpapi;ntdll;userenv;ws2_32>"
		)
	endif()

	if(NOT CONSOLE)
		if(MSVC)
			set_target_properties(pvz-portable PROPERTIES WIN32_EXECUTABLE TRUE)
		else()
			target_link_options(pvz-portable PRIVATE -mwindows)
		endif()
	endif()
elseif (NINTENDO_SWITCH)
	target_link_libraries(pvz-portable PRIVATE GLESv2 EGL glapi drm_nouveau)

	nx_generate_nacp(pvz-portable.nacp
		NAME "PvZ Portable"
		AUTHOR "wszqkzqk, etc., a community-driven port"
		VERSION "${PVZP_VERSION_PLAIN}"
	)

	nx_create_nro(pvz-portable
		NACP pvz-portable.nacp
		ICON ${CMAKE_CURRENT_SOURCE_DIR}/icon-switch.jpg
	)
elseif (ANDROID)
	target_link_libraries(pvz-portable PRIVATE GLESv2 EGL android log)
	set_target_properties(pvz-portable PROPERTIES OUTPUT_NAME "main")

	if((ANDROID_ABI STREQUAL "arm64-v8a" OR CMAKE_ANDROID_ARCH_ABI STREQUAL "arm64-v8a")
			AND EXISTS "${RELAY_SERVER_DIR}/Cargo.toml")
		find_program(RELAY_CARGO_EXECUTABLE cargo REQUIRED)
		set(RELAY_RUST_TARGET "aarch64-linux-android")
		# The NDK legacy toolchain uses CMAKE_SYSTEM_VERSION=1 internally.
		set(RELAY_NDK_TARGET "${CMAKE_C_COMPILER_TARGET}")
		if(NOT RELAY_NDK_TARGET)
			set(RELAY_NDK_TARGET "${RELAY_RUST_TARGET}${CMAKE_SYSTEM_VERSION}")
		endif()
		set(RELAY_CARGO_TARGET_DIR "${CMAKE_CURRENT_BINARY_DIR}/relay-rust")
		set(RELAY_ANDROID_LIBRARY "${RELAY_CARGO_TARGET_DIR}/${RELAY_RUST_TARGET}/release/libpvz_relay.a")
		set(_relay_android_rustflags "-C link-arg=--target=${RELAY_NDK_TARGET}")
		if(DEFINED ENV{CARGO_TARGET_AARCH64_LINUX_ANDROID_RUSTFLAGS}
				AND NOT "$ENV{CARGO_TARGET_AARCH64_LINUX_ANDROID_RUSTFLAGS}" STREQUAL "")
			set(_relay_android_env_rustflags "$ENV{CARGO_TARGET_AARCH64_LINUX_ANDROID_RUSTFLAGS}")
			if(_relay_android_env_rustflags MATCHES "link-arg=--target=")
				set(_relay_android_rustflags "${_relay_android_env_rustflags}")
			else()
				set(_relay_android_rustflags "${_relay_android_env_rustflags} ${_relay_android_rustflags}")
			endif()
			unset(_relay_android_env_rustflags)
		endif()
		add_custom_target(pvz-relay-android-build
			COMMAND "${CMAKE_COMMAND}" -E env
				"CC_aarch64_linux_android=${CMAKE_C_COMPILER}"
				"AR_aarch64_linux_android=${CMAKE_AR}"
				"CFLAGS_aarch64_linux_android=--target=${RELAY_NDK_TARGET}"
				"CARGO_TARGET_AARCH64_LINUX_ANDROID_LINKER=${CMAKE_C_COMPILER}"
				"CARGO_TARGET_AARCH64_LINUX_ANDROID_RUSTFLAGS=${_relay_android_rustflags}"
				"${RELAY_CARGO_EXECUTABLE}" build --manifest-path "${RELAY_SERVER_DIR}/Cargo.toml"
				--target-dir "${RELAY_CARGO_TARGET_DIR}" --target "${RELAY_RUST_TARGET}"
				--lib --features online-client --release --locked
			BYPRODUCTS "${RELAY_ANDROID_LIBRARY}"
			VERBATIM
		)
		unset(_relay_android_rustflags)
		add_dependencies(pvz-portable pvz-relay-android-build)
		target_link_libraries(pvz-portable PRIVATE "${RELAY_ANDROID_LIBRARY}" android log dl m unwind)
		target_compile_definitions(pvz-portable-objs PRIVATE PVZ_RELAY_ONLINE=1)
	endif()
elseif (IOS)
	target_link_libraries(pvz-portable PRIVATE
		"-framework Foundation"
		"-framework UIKit"
		"-framework OpenGLES"
		"-framework QuartzCore"
		"-framework CoreGraphics"
		"-framework CoreMotion"
		"-framework GameController"
		"-framework AVFoundation"
		"-framework AudioToolbox"
		"-framework Metal"
	)

	configure_file(ios/Info.plist.in "${CMAKE_CURRENT_BINARY_DIR}/Info.plist" @ONLY)
	set_target_properties(pvz-portable PROPERTIES
		MACOSX_BUNDLE TRUE
		MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.wszqkzqk.pvz-portable"
		MACOSX_BUNDLE_BUNDLE_NAME "PvZ Portable"
		MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_BINARY_DIR}/Info.plist"
		XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2"
		XCODE_ATTRIBUTE_IPHONEOS_DEPLOYMENT_TARGET "16.4"
		XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "io.github.wszqkzqk.pvz-portable"
		XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY "-"
		XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME "AppIcon"
	)

	# Add launch storyboard to the bundle
	if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/ios/LaunchScreen.storyboard")
		target_sources(pvz-portable PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/ios/LaunchScreen.storyboard")
		set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/ios/LaunchScreen.storyboard"
			PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
	endif()

	# Add asset catalog (app icon)
	if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/ios/Assets.xcassets")
		target_sources(pvz-portable PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/ios/Assets.xcassets")
		set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/ios/Assets.xcassets"
			PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
	endif()
endif()
