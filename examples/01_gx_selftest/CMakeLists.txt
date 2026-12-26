# SPDX-License-Identifier: MIT
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

add_executable(vitagcx_selftest main.c)
set_target_properties(vitagcx_selftest PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
)
target_compile_options(vitagcx_selftest PRIVATE -Wall -Wextra -Wno-unused-parameter)
target_link_libraries(vitagcx_selftest PRIVATE
    VitaGCX::VitaGCX
    SceCtrl_stub
    SceIofilemgr_stub
)

vita_create_self(vitagcx_selftest.self vitagcx_selftest)
vita_create_vpk(VitaGCX_SelfTest.vpk VGCXS0001 vitagcx_selftest.self
    VERSION 01.00
    NAME "VitaGCX Hardware SelfTest"
)
