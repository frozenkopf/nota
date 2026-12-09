# SPDX-License-Identifier: AGPL-3.0-only
#
nota_add_catch2_test(test_io
    SOURCE
        test_io.cpp
        fixtures/FakeAsioDriver.cpp
    LIBRARIES
        nota::core
        nota::dsp
        nota::io
        nota::math)
target_include_directories(test_io PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
