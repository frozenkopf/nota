# SPDX-License-Identifier: AGPL-3.0-only

nota_add_catch2_test(catch2_test_media
    PREFIX
        media
    SOURCE
        test_media.cpp
    LIBRARIES
        nota::media
        nota::math)
