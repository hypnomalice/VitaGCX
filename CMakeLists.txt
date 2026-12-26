# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.16)

if(DEFINED ENV{VITASDK} AND NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "VitaSDK toolchain file")
endif()

project(VitaGX VERSION 1.1.0 LANGUAGES C)

if(NOT VITA)
    message(FATAL_ERROR "VitaGX requires the PS Vita (VitaSDK) toolchain")
endif()

string(COMPARE EQUAL "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}" VITAGX_IS_TOP_LEVEL)

option(VITAGX_BUILD_EXAMPLES "Build VitaGX PS Vita example/self-test VPKs" OFF)
set(VITAGX_VITAGXM_DIR "" CACHE PATH "Optional path to local VitaGXM source checkout if not installed in VitaSDK")

if(NOT TARGET VitaGXM::VitaGXM)
    if(VITAGX_VITAGXM_DIR)
        add_subdirectory("${VITAGX_VITAGXM_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/_vitagxm" EXCLUDE_FROM_ALL)
    else()
        find_package(VitaGXM REQUIRED)
    endif()
endif()

add_library(VitaGX STATIC
    src/vgx_context.c
    src/vgx_state.c
    src/vgx_tex.c
    src/vgx_dl.c
    src/vgx_shadergen.c
    src/vgx_render.c
)
add_library(VitaGX::VitaGX ALIAS VitaGX)

set_target_properties(VitaGX PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF
)

target_include_directories(VitaGX
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_options(VitaGX PRIVATE
    -Wall -Wextra -Wno-unused-parameter
    -ffunction-sections -fdata-sections
    -mcpu=cortex-a9 -mfpu=neon
)

target_link_libraries(VitaGX PUBLIC
    VitaGXM::VitaGXM
    m
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(TARGETS VitaGX
    EXPORT VitaGXTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
)
install(DIRECTORY include/vitagx DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT VitaGXTargets
    FILE VitaGXTargets.cmake
    NAMESPACE VitaGX::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/VitaGX
)
configure_package_config_file(
    cmake/VitaGXConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/VitaGXConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/VitaGX
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/VitaGXConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/VitaGXConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/VitaGXConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/VitaGX
)
configure_file(
    cmake/vitagx.pc.in
    "${CMAKE_CURRENT_BINARY_DIR}/vitagx.pc"
    @ONLY
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/vitagx.pc"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig
)

if(VITAGX_BUILD_EXAMPLES AND VITAGX_IS_TOP_LEVEL)
    add_subdirectory(examples/01_gx_selftest)
endif()
