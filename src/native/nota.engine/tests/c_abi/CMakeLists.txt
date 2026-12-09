# SPDX-License-Identifier: AGPL-3.0-only

if(NOTA_BUILD_C_ABI)
    nota_add_catch2_test(test_c_abi
        SOURCE
            test_c_abi.cpp
        LIBRARIES
            nota::c_abi)
    target_include_directories(test_c_abi PRIVATE $<TARGET_PROPERTY:nota::math,INTERFACE_INCLUDE_DIRECTORIES>)
endif()
