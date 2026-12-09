# SPDX-License-Identifier: AGPL-3.0-only

nota_add_catch2_test(test_pluginscanner_clap
    SOURCE
        test_pluginscanner_clap.cpp
    LIBRARIES
        nota::core
        nota::dsp
        nota::pluginscanner)
nota_add_catch2_test(test_pluginscanner_vst2
    SOURCE
        test_pluginscanner_vst2.cpp
    LIBRARIES
        nota::core
        nota::dsp
        nota::pluginscanner)
nota_add_catch2_test(test_pluginscanner_vst3
    SOURCE
        test_pluginscanner_vst3.cpp
    LIBRARIES
        nota::core
        nota::dsp
        nota::pluginscanner)

# nota_add_catch2_test(test_pluginhost_clap
#     SOURCE
#         test_pluginhost_clap.cpp
#     LIBRARIES
#         nota::core
#         nota::dsp
#         nota::math
#         nota::pluginhost)
# nota_add_catch2_test(test_pluginhost_vst2
#     SOURCE
#         test_pluginhost_vst3.cpp
#     LIBRARIES
#         nota::core
#         nota::dsp
#         nota::math
#         nota::pluginhost)
# nota_add_catch2_test(test_pluginhost_vst3
#     SOURCE
#         test_pluginhost_vst3.cpp
#     LIBRARIES
#         nota::core
#         nota::dsp
#         nota::math
#         nota::pluginhost)
