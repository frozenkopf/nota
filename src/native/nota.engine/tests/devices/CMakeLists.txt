# SPDX-License-Identifier: AGPL-3.0-only

nota_add_catch2_test(test_devices
    SOURCE
        test_devices.cpp
    LIBRARIES
        nota::devices
        nota::dsp
        nota::math
        nota::media)
nota_add_catch2_test(test_devices_capabilities
    SOURCE
        test_devices_capabilities.cpp
    LIBRARIES
        nota::devices
        nota::dsp
        nota::math
        nota::media)

