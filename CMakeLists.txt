#==============================================================
#  Graphics Programming 1 (2026-2027)
#  Authors : Matthieu Delaere
#  Copyright (c) 2026 Matthieu Delaere. All rights reserved.
#==============================================================
cmake_minimum_required(VERSION 3.25)
# CMP0111: We use OLD behavior as a workaround for Conan 2 + Ninja Multi-Config.
# Conan's CMakeDeps generates IMPORTED_LOCATION only for the active build_type,
# but Ninja Multi-Config expects all configurations to be defined simultaneously.
# Suppress the deprecation warning temporarily until Conan fixes this issue.
# See: https://github.com/conan-io/conan/issues/12077
set(CMAKE_WARN_DEPRECATED OFF CACHE BOOL "" FORCE)
if(POLICY CMP0111)
	cmake_policy(SET CMP0111 OLD)
endif()
set(CMAKE_WARN_DEPRECATED ON CACHE BOOL "" FORCE)
project(GraphicsProgramming VERSION 1.0.0 LANGUAGES CXX C)

# --- C++ standard ---
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_VERBOSE_MAKEFILE ON)

# --- Compiler specific settings where we don't rely on conan ---
# NOTE: warning flags (-Werror / /WX) are NOT added globally anymore; they are applied
# only to our own target further down, so third-party code (source/bvh) is not affected.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
	set(CMAKE_AR "${CMAKE_CXX_COMPILER_AR}")
	set(CMAKE_RANLIB "${CMAKE_CXX_COMPILER_RANLIB}")
	set(GFX_WARNING_FLAGS -Wall -Wextra -Wpedantic -Werror)
	if(UNIX)
		add_compile_options($<$<CONFIG:Debug>:-fsanitize=address>)
		add_link_options($<$<CONFIG:Debug>:-fsanitize=address>)
		add_compile_options($<$<CONFIG:Release>:-flto>)
		add_link_options($<$<CONFIG:Release>:-flto>)
	endif()
	if(WIN32)
		# GCC 15 + MinGW: dependency .a files emit strong libstdc++ symbols that
		# conflict with libstdc++.dll.a at -O2/-O3. Allow duplicates to link.
		add_link_options("LINKER:--allow-multiple-definition")
	endif()
	# Match MSVC's /arch:AVX2 on x86-64. Without this, tiny_bvh.h emits
	# "#pragma GCC warning AVX2 and FMA not enabled", which -Werror turns into an error
	# (#pragma GCC warning is NOT silenced by -isystem, unlike normal warnings).
	if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
		add_compile_options(-mavx2 -mfma)
	endif()
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
	set(GFX_WARNING_FLAGS /W4 /WX)
	add_compile_options(/Zc:preprocessor /arch:AVX2)
endif()

# --- Globally shared compiler options ---
add_compile_definitions($<$<CONFIG:Debug>:GFX_DEBUG>)
if(WIN32)
	add_compile_definitions(GFX_PLATFORM_WINDOWS)
elseif(APPLE)
	add_compile_definitions(GFX_PLATFORM_MACOS)
elseif(UNIX)
	add_compile_definitions(GFX_PLATFORM_LINUX)
	option(GFX_USE_WAYLAND "Use Wayland instead of X11" OFF)
	if(GFX_USE_WAYLAND)
		add_compile_definitions(GFX_PLATFORM_WAYLAND)
	else()
		add_compile_definitions(GFX_PLATFORM_X11)
	endif()
endif()

# --- Set output directories for all projects ---
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/$<CONFIG>")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/$<CONFIG>")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/$<CONFIG>")

# --- Find dependencies ---
find_package(spdlog REQUIRED)
find_package(assimp CONFIG REQUIRED)
find_package(SDL3 CONFIG REQUIRED)
find_package(glad CONFIG REQUIRED)
find_package(OpenGL REQUIRED)
find_package(OpenMP REQUIRED COMPONENTS CXX)
list(APPEND CMAKE_PREFIX_PATH "${CMAKE_CURRENT_SOURCE_DIR}/external/oidn")
find_package(OpenImageDenoise 2 CONFIG REQUIRED)

# --- Set files ---
set(PROJECT_SOURCE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/source")
set(BVH_SOURCE_DIRECTORY "${PROJECT_SOURCE_DIRECTORY}/bvh")
file(GLOB_RECURSE PROJECT_FRAMEWORK_SOURCE_FILES CONFIGURE_DEPENDS
	"${PROJECT_SOURCE_DIRECTORY}/*.h"
	"${PROJECT_SOURCE_DIRECTORY}/*.cpp")
# The bvh folder is third-party: keep it out of the main target, it gets its own library below.
list(FILTER PROJECT_FRAMEWORK_SOURCE_FILES EXCLUDE REGEX "^${BVH_SOURCE_DIRECTORY}/")

# --- Third-party: tinybvh (compiled without warnings-as-errors) ---
file(GLOB_RECURSE BVH_SOURCE_FILES CONFIGURE_DEPENDS "${BVH_SOURCE_DIRECTORY}/*.cpp")
if(BVH_SOURCE_FILES)
	add_library(tinybvh STATIC ${BVH_SOURCE_FILES})
	# SYSTEM PUBLIC: anyone linking tinybvh sees these headers as system headers,
	# so warnings inside them are suppressed in our own code too.
	target_include_directories(tinybvh SYSTEM PUBLIC "${BVH_SOURCE_DIRECTORY}")
	if(MSVC)
		target_compile_options(tinybvh PRIVATE /W0)
	else()
		target_compile_options(tinybvh PRIVATE -w)
	endif()
else()
	# Header-only: nothing to compile, just expose the headers as system headers.
	add_library(tinybvh INTERFACE)
	target_include_directories(tinybvh SYSTEM INTERFACE "${BVH_SOURCE_DIRECTORY}")
endif()

# --- Create project and link accordingly ---
add_executable(${PROJECT_NAME}
	${PROJECT_FRAMEWORK_SOURCE_FILES})

# Warnings-as-errors only for our own code.
target_compile_options(${PROJECT_NAME} PRIVATE ${GFX_WARNING_FLAGS})

# --- Include directories ---
target_include_directories(${PROJECT_NAME}
	PRIVATE
		"${PROJECT_SOURCE_DIRECTORY}"
		"${PROJECT_SOURCE_DIRECTORY}/core"
		"${PROJECT_SOURCE_DIRECTORY}/denoiser"
		"${PROJECT_SOURCE_DIRECTORY}/shading"
		"${PROJECT_SOURCE_DIRECTORY}/scene"
		"${PROJECT_SOURCE_DIRECTORY}/renderers")

if(MSVC)
	target_link_options(${PROJECT_NAME} PRIVATE /ignore:4099)
	# C4702 (unreachable code) is raised by MSVC's optimizer, not its parser, so
	# /external:W0 can't suppress it for inline code from tiny_bvh headers.
	target_compile_options(${PROJECT_NAME} PRIVATE /wd4702)
endif()

# --- Link libraries ---
target_link_libraries(${PROJECT_NAME}
	PRIVATE
		tinybvh
		spdlog::spdlog
		SDL3::SDL3
		assimp::assimp
		glad::glad
		stb::stb
		OpenGL::GL
		OpenMP::OpenMP_CXX)

if(OpenImageDenoise_FOUND)
	target_link_libraries(${PROJECT_NAME} PRIVATE OpenImageDenoise)
	target_compile_definitions(${PROJECT_NAME} PRIVATE GFX_HAS_OIDN)
	if(WIN32)
		file(GLOB OIDN_DLLS "${OpenImageDenoise_DIR}/../../../bin/*.dll")
		add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
			COMMAND ${CMAKE_COMMAND} -E copy_if_different
				${OIDN_DLLS}
				$<TARGET_FILE_DIR:${PROJECT_NAME}>)
	endif()
endif()
# --- Copy resources folder (re-copies when any resource file changes) ---
file(GLOB_RECURSE RESOURCE_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/resources/*")
set(RESOURCE_STAMP "${CMAKE_BINARY_DIR}/resources.stamp")
add_custom_command(
	OUTPUT "${RESOURCE_STAMP}"
	DEPENDS ${RESOURCE_FILES}
	COMMAND ${CMAKE_COMMAND} -E copy_directory
			"${CMAKE_CURRENT_SOURCE_DIR}/resources"
			"$<TARGET_FILE_DIR:${PROJECT_NAME}>/resources"
	COMMAND ${CMAKE_COMMAND} -E touch "${RESOURCE_STAMP}"
	COMMENT "Copying resource folder to output directory"
)
add_custom_target(CopyResources DEPENDS "${RESOURCE_STAMP}")
add_dependencies(${PROJECT_NAME} CopyResources)
