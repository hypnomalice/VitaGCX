# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.16)

if(DEFINED ENV{VITASDK} AND NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "VitaSDK toolchain file")
endif()

project(VitaGCX VERSION 1.1.0 LANGUAGES C)

if(NOT VITA)
    message(FATAL_ERROR "VitaGCX requires the PS Vita (VitaSDK) toolchain")
endif()

string(COMPARE EQUAL "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}" VITAGCX_IS_TOP_LEVEL)

option(VITAGCX_BUILD_EXAMPLES "Build VitaGCX PS Vita example/self-test VPKs" OFF)
set(VITAGCX_VITAGXM_DIR "" CACHE PATH "Optional path to local VitaGXM source checkout if not installed in VitaSDK")

if(NOT TARGET VitaGXM::VitaGXM)
    if(VITAGCX_VITAGXM_DIR)
        add_subdirectory("${VITAGCX_VITAGXM_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/_vitagxm" EXCLUDE_FROM_ALL)
    else()
        find_package(VitaGXM REQUIRED)
    endif()
endif()

add_library(VitaGCX STATIC
    src/vgcx_context.c
    src/vgcx_state.c
    src/vgcx_tex.c
    src/vgcx_dl.c
    src/vgcx_shadergen.c
    src/vgcx_render.c
)
add_library(VitaGCX::VitaGCX ALIAS VitaGCX)

set_target_properties(VitaGCX PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF
)

target_include_directories(VitaGCX
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_options(VitaGCX PRIVATE
    -Wall -Wextra -Wno-unused-parameter
    -ffunction-sections -fdata-sections
    -mcpu=cortex-a9 -mfpu=neon
)

target_link_libraries(VitaGCX PUBLIC
    VitaGXM::VitaGXM
    m
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(TARGETS VitaGCX
    EXPORT VitaGCXTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
)
install(DIRECTORY include/vitagcx DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT VitaGCXTargets
    FILE VitaGCXTargets.cmake
    NAMESPACE VitaGCX::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/VitaGCX
)
configure_package_config_file(
    cmake/VitaGCXConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/VitaGCXConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/VitaGCX
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/VitaGCXConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/VitaGCXConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/VitaGCXConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/VitaGCX
)
configure_file(
    cmake/vitagcx.pc.in
    "${CMAKE_CURRENT_BINARY_DIR}/vitagcx.pc"
    @ONLY
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/vitagcx.pc"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig
)

if(VITAGCX_BUILD_EXAMPLES AND VITAGCX_IS_TOP_LEVEL)
    add_subdirectory(examples/01_gx_selftest)
endif()
