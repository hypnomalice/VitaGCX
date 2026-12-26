# SPDX-License-Identifier: MIT
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

add_executable(vitagx_selftest main.c)
set_target_properties(vitagx_selftest PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
)
target_compile_options(vitagx_selftest PRIVATE -Wall -Wextra -Wno-unused-parameter)
target_link_libraries(vitagx_selftest PRIVATE
    VitaGX::VitaGX
    SceCtrl_stub
    SceIofilemgr_stub
)

vita_create_self(vitagx_selftest.self vitagx_selftest)
vita_create_vpk(VitaGX_SelfTest.vpk VGXST0001 vitagx_selftest.self
    VERSION 01.00
    NAME "VitaGX Hardware SelfTest"
)
