find_package(Qt6 6.10 REQUIRED COMPONENTS Test)

foreach(test_name tst_update_check tst_checker)
    add_executable(${test_name} ${test_name}.cpp)
    set_target_properties(${test_name} PROPERTIES AUTOMOC ON)
    target_link_libraries(${test_name} PRIVATE shared::update_check Qt6::Test)
    # The shared vectors, read in place: tests read only their own module's spec folder.
    target_compile_definitions(${test_name} PRIVATE
        SPEC_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../../spec/update-check")
    # TAP: the plain-text logger prints nothing when stdout is a pipe on Windows.
    add_test(NAME update_check.${test_name} COMMAND ${test_name} -o -,tap)
    if(WIN32)
        set_tests_properties(update_check.${test_name} PROPERTIES
            ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${QT6_INSTALL_PREFIX}/${QT6_INSTALL_BINS}")
    endif()
    set_property(TEST update_check.${test_name} APPEND PROPERTY ENVIRONMENT
        "QT_QPA_PLATFORM=offscreen"
        "QT_PLUGIN_PATH=${QT6_INSTALL_PREFIX}/${QT6_INSTALL_PLUGINS}")
endforeach()
