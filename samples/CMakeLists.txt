# Spriteryta 샘플. 소스 트리 안과 설치 패키지 밖 (독립 프로젝트) 모두에서 빌드된다.
#   독립 빌드: cmake -S <package>/share/spriteryta/samples -B build -DCMAKE_PREFIX_PATH=<package>
# 모든 샘플은 창 없이 실행되고, 기대한 결과가 아니면 0 이 아닌 종료 코드를 낸다.
if(NOT TARGET Spriteryta::Spriteryta)
    cmake_minimum_required(VERSION 3.28)
    project(SpriterytaSamples LANGUAGES CXX)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
    find_package(Spriteryta 0.1 CONFIG REQUIRED OPTIONAL_COMPONENTS IO)
    enable_testing()
endif()

foreach(_sprt_sample IN ITEMS BasicSprite SpriteSheet AtlasPacking SpriteAnimation DirectionalSprite RTSUnit)
    set(_sprt_target "sample_${_sprt_sample}")
    add_executable(${_sprt_target} ${_sprt_sample}/main.cpp)
    target_include_directories(${_sprt_target} PRIVATE common)
    target_link_libraries(${_sprt_target} PRIVATE Spriteryta::Spriteryta)
    if(TARGET Spriteryta::IO AND _sprt_sample MATCHES "^(AtlasPacking|RTSUnit)$")
        # 인자로 폴더를 주면 결과를 PNG · .spatlas · .spclip 으로 저장한다
        target_link_libraries(${_sprt_target} PRIVATE Spriteryta::IO)
        target_compile_definitions(${_sprt_target} PRIVATE SAMPLE_HAS_IO)
        set(_sprt_args "${CMAKE_CURRENT_BINARY_DIR}/output")
    else()
        set(_sprt_args "")
    endif()
    add_test(NAME ${_sprt_target} COMMAND ${_sprt_target} ${_sprt_args})
    set_tests_properties(${_sprt_target} PROPERTIES LABELS sample)
    if(WIN32 AND Spriteryta_LIBRARY_TYPE STREQUAL "shared")
        add_custom_command(TARGET ${_sprt_target} POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different $<TARGET_RUNTIME_DLLS:${_sprt_target}> $<TARGET_FILE_DIR:${_sprt_target}>
            COMMAND_EXPAND_LISTS)
    endif()
endforeach()
