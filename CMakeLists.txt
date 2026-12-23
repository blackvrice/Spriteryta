cmake_minimum_required(VERSION 3.28)
file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/VERSION" _sprt_version LIMIT_COUNT 1)
project(Spriteryta VERSION ${_sprt_version} DESCRIPTION "Sprite and texture atlas SDK" LANGUAGES CXX)

# Spriteryta — 독립 스프라이트 · 텍스처 아틀라스 SDK. docs/ARCHITECTURE.md
#
# 타깃
#   Spriteryta::Spriteryta  코어. C++20, 외부 의존성 없음, 헤드리스
#   Spriteryta::IO          파일 · 편집용 JSON · 이미지. 공개 헤더는 C++20, 구현은 C++23 (Axiontela · Serivexa · Imagoryta)
#   spriteryta (실행 파일)  명령줄 도구

set(SPRITERYTA_IS_TOP_LEVEL ${PROJECT_IS_TOP_LEVEL})
option(SPRITERYTA_BUILD_SHARED "Build shared libraries instead of static ones" OFF)
option(SPRITERYTA_BUILD_IO "Build Spriteryta::IO (files, JSON, images)" ON)
option(SPRITERYTA_BUILD_TOOLS "Build the spriteryta command line tool (needs IO)" ${SPRITERYTA_BUILD_IO})
option(SPRITERYTA_BUILD_TESTS "Build tests" ${SPRITERYTA_IS_TOP_LEVEL})
option(SPRITERYTA_BUILD_SAMPLES "Build samples" ${SPRITERYTA_IS_TOP_LEVEL})
option(SPRITERYTA_BUILD_BENCHMARKS "Build benchmarks" ${SPRITERYTA_IS_TOP_LEVEL})
option(SPRITERYTA_TEST_THESORYTA "Test the Thesoryta adapter (needs the Thesoryta package)" OFF)
option(SPRITERYTA_INSTALL "Generate install rules" ON)
option(SPRITERYTA_WARNINGS_AS_ERRORS "Treat warnings as errors" OFF)
option(SPRITERYTA_ENABLE_SANITIZERS "ASan (+UBSan on GCC/Clang)" OFF)
set(SPRITERYTA_SDK_MODE "PACKAGE" CACHE STRING "How to find Axiontela, Serivexa and Imagoryta: PACKAGE | SYSTEM")
set(SPRITERYTA_SDK_ARCHIVE_DIRS "${PROJECT_SOURCE_DIR}/.." CACHE STRING "Folders searched for SDK archives before downloading")
if(SPRITERYTA_BUILD_TOOLS AND NOT SPRITERYTA_BUILD_IO)
    message(FATAL_ERROR "Spriteryta: SPRITERYTA_BUILD_TOOLS needs SPRITERYTA_BUILD_IO")
endif()
if(SPRITERYTA_BUILD_SHARED)
    set(_sprt_type SHARED)
else()
    set(_sprt_type STATIC)
endif()

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
include(cmake/SpriterytaCompilerSettings.cmake)
include(cmake/SdkDependency.cmake)

# --- 버전 헤더 -----------------------------------------------------------------
set(SPRITERYTA_GENERATED_INCLUDE_DIR "${PROJECT_BINARY_DIR}/generated/include")
if(NOT DEFINED SPRITERYTA_GIT_COMMIT)
    set(SPRITERYTA_GIT_COMMIT "unknown")
    find_package(Git QUIET)
    if(GIT_FOUND AND EXISTS "${PROJECT_SOURCE_DIR}/.git")
        execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
            OUTPUT_VARIABLE _sprt_commit OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE _sprt_git)
        if(_sprt_git EQUAL 0)
            set(SPRITERYTA_GIT_COMMIT "${_sprt_commit}")
        endif()
    endif()
endif()
configure_file(cmake/Version.hpp.in "${SPRITERYTA_GENERATED_INCLUDE_DIR}/spriteryta/core/Version.hpp" @ONLY)

# --- 코어 ----------------------------------------------------------------------
function(spriteryta_configure_library target name)
    set_target_properties(${target} PROPERTIES
        OUTPUT_NAME ${name} VERSION ${PROJECT_VERSION} SOVERSION ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR})
    target_include_directories(${target} PUBLIC
        "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>"
        "$<BUILD_INTERFACE:${SPRITERYTA_GENERATED_INCLUDE_DIR}>"
        "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>")
    target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/src")
    target_compile_features(${target} PUBLIC cxx_std_20)
    target_compile_options(${target} PUBLIC "$<$<CXX_COMPILER_ID:MSVC>:/utf-8>") # 공개 헤더의 주석이 UTF-8 이다
    target_link_libraries(${target} PRIVATE $<BUILD_INTERFACE:spriteryta_warnings>)
    if(SPRITERYTA_BUILD_SHARED)
        # 다른 자체 SDK 와 같은 방식: 내보내기 매크로 없이 모든 함수를 내보낸다
        set_target_properties(${target} PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
    endif()
    if(MSVC)
        target_compile_options(${target} PRIVATE "$<$<CONFIG:Release>:/Zi>") # 심볼 패키지용 (코드 생성은 그대로)
        set_target_properties(${target} PROPERTIES COMPILE_PDB_NAME ${name} COMPILE_PDB_NAME_DEBUG ${name}d
            COMPILE_PDB_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/pdb/$<CONFIG>")
    endif()
endfunction()

add_library(Spriteryta ${_sprt_type}
    src/core/Base.cpp
    src/core/Pixels.cpp
    src/sprite/Sprite.cpp
    src/sheet/SpriteSheet.cpp
    src/packing/Packer.cpp
    src/atlas/TextureAtlas.cpp
    src/atlas/AtlasBuilder.cpp
    src/animation/Animation.cpp
    src/direction/Direction.cpp
    src/runtime/DrawData.cpp
    src/serialization/Binary.cpp)
add_library(Spriteryta::Spriteryta ALIAS Spriteryta)
spriteryta_configure_library(Spriteryta Spriteryta)

# --- IO ------------------------------------------------------------------------
if(SPRITERYTA_BUILD_IO)
    foreach(_sdk IN ITEMS Axiontela Serivexa Imagoryta)
        set(_components "")
        if(_sdk STREQUAL "Axiontela")
            set(_components COMPONENTS Base IO)
        elseif(_sdk STREQUAL "Serivexa")
            set(_components COMPONENTS Json)
        endif()
        spriteryta_find_sdk(${_sdk} LOCKFILE "${PROJECT_SOURCE_DIR}/sdks.lock.json" MODE ${SPRITERYTA_SDK_MODE} ${_components})
    endforeach()
    add_library(SpriterytaIO ${_sprt_type} src/io/Files.cpp src/io/Json.cpp)
    add_library(Spriteryta::IO ALIAS SpriterytaIO)
    set_target_properties(SpriterytaIO PROPERTIES EXPORT_NAME IO)
    spriteryta_configure_library(SpriterytaIO SpriterytaIO)
    # 의존 SDK 의 헤더가 std::expected 를 쓴다. 이 요구는 소비자에게 전파되지 않는다
    set_target_properties(SpriterytaIO PROPERTIES CXX_STANDARD 23)
    target_link_libraries(SpriterytaIO PUBLIC Spriteryta PRIVATE Axiontela::IO Serivexa::Json Imagoryta::Imagoryta)
endif()

if(SPRITERYTA_BUILD_TOOLS)
    add_subdirectory(tools/AtlasBuilder)
endif()
if(SPRITERYTA_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
if(SPRITERYTA_BUILD_SAMPLES)
    add_subdirectory(samples)
endif()
if(SPRITERYTA_BUILD_BENCHMARKS)
    add_subdirectory(benchmarks)
endif()
if(SPRITERYTA_INSTALL)
    include(cmake/SpriterytaInstall.cmake)
endif()
