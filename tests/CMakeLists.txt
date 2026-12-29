add_library(spriteryta_doctest_main STATIC main.cpp)
target_include_directories(spriteryta_doctest_main SYSTEM PUBLIC third_party)
target_compile_definitions(spriteryta_doctest_main PUBLIC DOCTEST_CONFIG_USE_STD_HEADERS)

function(spriteryta_add_test name)
    cmake_parse_arguments(ARG "" "LABEL" "SOURCES;LIBRARIES" ${ARGN})
    add_executable(${name} ${ARG_SOURCES})
    target_include_directories(${name} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(${name} PRIVATE Spriteryta::Spriteryta ${ARG_LIBRARIES} spriteryta_doctest_main spriteryta_warnings)
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES LABELS ${ARG_LABEL})
endfunction()

spriteryta_add_test(spriteryta_unit_tests LABEL unit SOURCES
    unit/test_sprite.cpp unit/test_sheet.cpp unit/test_packing.cpp unit/test_atlas.cpp unit/test_animation.cpp
    unit/test_direction.cpp unit/test_drawdata.cpp unit/test_binary.cpp unit/test_v0_2.cpp)
spriteryta_add_test(spriteryta_regression_tests LABEL regression SOURCES
    regression/test_restore.cpp regression/test_properties.cpp regression/test_golden.cpp)
spriteryta_add_test(spriteryta_allocation_tests LABEL unit SOURCES unit/test_allocation.cpp)

if(SPRITERYTA_BUILD_IO)
    spriteryta_add_test(spriteryta_io_tests LABEL integration SOURCES integration/test_io.cpp LIBRARIES Spriteryta::IO)
endif()
if(SPRITERYTA_BUILD_TOOLS)
    add_test(NAME spriteryta_cli_tests COMMAND ${CMAKE_COMMAND} -DCLI=$<TARGET_FILE:spriteryta_cli>
        -DWORK=${CMAKE_CURRENT_BINARY_DIR}/cli-$<CONFIG> -DGENERATOR=$<TARGET_FILE:spriteryta_test_images>
        -P ${CMAKE_CURRENT_SOURCE_DIR}/integration/cli.cmake)
    set_tests_properties(spriteryta_cli_tests PROPERTIES LABELS integration)
    add_executable(spriteryta_test_images integration/make_images.cpp)
    target_link_libraries(spriteryta_test_images PRIVATE Spriteryta::IO spriteryta_warnings)
endif()
if(SPRITERYTA_TEST_THESORYTA)
    spriteryta_find_sdk(Thesoryta LOCKFILE "${PROJECT_SOURCE_DIR}/sdks.lock.json" MODE ${SPRITERYTA_SDK_MODE})
    spriteryta_add_test(spriteryta_thesoryta_tests LABEL integration SOURCES integration/test_thesoryta.cpp LIBRARIES Thesoryta::Manager)
    set_target_properties(spriteryta_thesoryta_tests PROPERTIES CXX_STANDARD 23)
endif()
