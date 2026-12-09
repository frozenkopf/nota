# SPDX-License-Identifier: AGPL-3.0-only

include(CTest)
find_package(Catch2 REQUIRED)   # FIXME: check that it's the Catch2 package from CPM that is used
include(Catch)

# helper to create target and add them to TEST_TARGETS list
function(nota_add_catch2_test TARGET)
    cmake_parse_arguments(ARG
    ""
    ""
    "SOURCE;LIBRARIES"
    ${ARGN})

    add_executable(${TARGET}
    ${ARG_SOURCE})
    nota_apply_common_target_settings(${TARGET})
    nota_enable_strict_cxx(${TARGET})
    target_link_libraries(${TARGET} PRIVATE
        ${ARG_LIBRARIES}
        Catch2::Catch2WithMain)
    catch_discover_tests(${TARGET})
    set_property(GLOBAL APPEND PROPERTY TEST_TARGETS ${TARGET})
endfunction()

# add_subdirectory("core")
# add_subdirectory("math")
# add_subdirectory("media")
# add_subdirectory("io")
# add_subdirectory("dsp")
# add_subdirectory("engine_cpp")
# add_subdirectory("devices")
# add_subdirectory("pluginscanner")
# add_subdirectory("pluginhost")
add_subdirectory("c_abi")

get_property(TEST_TARGETS GLOBAL PROPERTY TEST_TARGETS)
add_custom_target(run_tests ALL
    COMMAND ${CMAKE_CTEST_COMMAND} --output-on-failure
    DEPENDS ${TEST_TARGETS}
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR})

# header checks

set(_header_check_dir "${CMAKE_CURRENT_BINARY_DIR}/header_checks")
file(MAKE_DIRECTORY "${_header_check_dir}")

set(_header_targets "")
foreach(_spec IN LISTS NOTA_PUBLIC_HEADER_SPECS)
    string(REPLACE "|" ";" _parts "${_spec}")
    list(GET _parts 0 _tgt)
    list(GET _parts 1 _inc_root)
    list(GET _parts 2 _abs_hdr)

    if(NOT TARGET "${_tgt}")
        continue()
    endif()

    file(RELATIVE_PATH _rel_hdr "${_inc_root}" "${_abs_hdr}")
    string(MAKE_C_IDENTIFIER "${_tgt}_${_rel_hdr}" _id)
    set(_gen_cpp "${_header_check_dir}/${_id}.cpp")
    file(WRITE "${_gen_cpp}" "// Generated standalone public-header compile check\n#include \"${_rel_hdr}\"\n")

    list(APPEND "_hdr_srcs_${_tgt}" "${_gen_cpp}")
    list(APPEND _header_targets "${_tgt}")
endforeach()

list(REMOVE_DUPLICATES _header_targets)

set(_header_main "${_header_check_dir}/main.cpp")
file(WRITE "${_header_main}" "// Generated standalone header check entry point\nint main() { return 0; }\n")

set(_header_objs "")
foreach(_tgt IN LISTS _header_targets)
    set(_obj_tgt "nota_header_check_${_tgt}")
    add_library(${_obj_tgt} OBJECT ${_hdr_srcs_${_tgt}})
    nota_apply_common_target_settings(${_obj_tgt})
    nota_enable_strict_cxx(${_obj_tgt})
    target_link_libraries(${_obj_tgt} PRIVATE ${_tgt})
    list(APPEND _header_objs "$<TARGET_OBJECTS:${_obj_tgt}>")
endforeach()

add_executable(test_headers_compile "${_header_main}" ${_header_objs})
nota_apply_common_target_settings(test_headers_compile)
nota_enable_strict_cxx(test_headers_compile)
add_test(NAME headers_compile COMMAND test_headers_compile)

set(_test_vst2_probe_dir "${CMAKE_BINARY_DIR}/nota-vst2-probe_artefacts/$<CONFIG>/VST2")
set(_test_vst3_probe_dir "${CMAKE_BINARY_DIR}/nota-render-probe_artefacts/$<CONFIG>/VST3")
# NB : test_c_abi n'utilise aucun des défines NOTA_TEST_* ci-dessous — retiré de la liste.
foreach(_probe_test IN ITEMS test_core test_pluginscanner
    test_pluginhost_clap test_pluginhost_vst2 test_pluginhost_vst3)
    if(TARGET ${_probe_test})
        target_compile_definitions(${_probe_test} PRIVATE
            NOTA_TEST_SCANWORKER="$<TARGET_FILE:nota-scanworker>"
            NOTA_TEST_VST2_PROBE_DIR="${_test_vst2_probe_dir}"
            NOTA_TEST_VST3_PROBE_DIR="${_test_vst3_probe_dir}"
        )
        if(TARGET nota-vst2-probe)
            add_dependencies(${_probe_test} nota-vst2-probe)
        endif()
    endif()
endforeach()
if(TARGET test_pluginscanner AND TARGET nota-scanworker)
    add_dependencies(test_pluginscanner nota-scanworker)
endif()
