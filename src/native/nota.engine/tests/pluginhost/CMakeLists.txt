# SPDX-License-Identifier: AGPL-3.0-only

nota_add_catch2_test(test_pluginhost_clap
    SOURCE
        test_pluginhost_clap.cpp
    LIBRARIES
        nota::core
        nota::dsp
        nota::math
        nota::pluginhost)
nota_add_catch2_test(test_pluginhost_vst2
    SOURCE
        test_pluginhost_vst2.cpp
    LIBRARIES
        nota::core
        nota::dsp
        nota::math
        nota::pluginhost)

# Sur Linux, les erreurs X11 asynchrones des éditeurs natifs (ex. BadWindow) sont piégées
# (fixtures/x11_error_trap.h) et signalées en avertissement au lieu d'arrêter les tests.
if(UNIX AND NOT APPLE)
    find_package(X11 QUIET)
    if(X11_FOUND)
        foreach(_gui_test IN ITEMS test_pluginhost_clap test_pluginhost_vst2)
            target_link_libraries(${_gui_test} PRIVATE X11::X11)
            target_compile_definitions(${_gui_test} PRIVATE NOTA_TEST_HAS_X11=1)
        endforeach()
    endif()
endif()

nota_add_catch2_test(test_pluginhost_vst3
    SOURCE
        test_pluginhost_vst3.cpp
    LIBRARIES
        nota::core
        nota::dsp
        nota::math
        nota::pluginhost)
