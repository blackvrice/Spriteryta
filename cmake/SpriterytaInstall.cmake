# 설치 · export. 빌드 트리와 설치 트리가 같은 타깃 이름 (Spriteryta::Spriteryta · Spriteryta::IO) 을 쓴다.
# tools/package.cmake 가 이 규칙으로 Debug + Release 를 한 패키지에 담는다.
set(SPRITERYTA_CMAKE_INSTALL_DIR "${CMAKE_INSTALL_LIBDIR}/cmake/Spriteryta")

install(TARGETS Spriteryta EXPORT SpriterytaTargets
    ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}" COMPONENT Development
    LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}" COMPONENT Development
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}" COMPONENT Development)
install(EXPORT SpriterytaTargets NAMESPACE Spriteryta:: DESTINATION "${SPRITERYTA_CMAKE_INSTALL_DIR}" COMPONENT Development)
set(_sprt_libraries Spriteryta)
if(SPRITERYTA_BUILD_IO)
    # 따로 export 한다 — 코어만 쓰는 소비자는 다른 SDK 가 없어도 된다
    install(TARGETS SpriterytaIO EXPORT SpriterytaIOTargets
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}" COMPONENT Development
        LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}" COMPONENT Development
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}" COMPONENT Development)
    install(EXPORT SpriterytaIOTargets NAMESPACE Spriteryta:: DESTINATION "${SPRITERYTA_CMAKE_INSTALL_DIR}" COMPONENT Development)
    list(APPEND _sprt_libraries SpriterytaIO)
endif()
if(NOT WIN32 AND NOT APPLE)
    set_target_properties(${_sprt_libraries} PROPERTIES INSTALL_RPATH "$ORIGIN")
endif()

install(DIRECTORY "${PROJECT_SOURCE_DIR}/include/spriteryta" DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}" COMPONENT Development
    FILES_MATCHING PATTERN "*.hpp")
install(FILES "${SPRITERYTA_GENERATED_INCLUDE_DIR}/spriteryta/core/Version.hpp"
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/spriteryta/core" COMPONENT Development)
if(SPRITERYTA_BUILD_TOOLS)
    # 도구는 Release 하나만 넣는다
    if(NOT WIN32 AND NOT APPLE)
        set_target_properties(spriteryta_cli PROPERTIES INSTALL_RPATH "$ORIGIN/../${CMAKE_INSTALL_LIBDIR}")
    endif()
    install(TARGETS spriteryta_cli CONFIGURATIONS Release RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}" COMPONENT Development)
endif()

# 디버그 심볼 — 별도 컴포넌트 Symbols
if(MSVC)
    install(DIRECTORY "${PROJECT_BINARY_DIR}/pdb/$<CONFIG>/" DESTINATION "${CMAKE_INSTALL_LIBDIR}" COMPONENT Symbols
        FILES_MATCHING PATTERN "*.pdb")
    if(SPRITERYTA_BUILD_SHARED)
        foreach(_t IN LISTS _sprt_libraries)
            install(FILES "$<TARGET_PDB_FILE:${_t}>" DESTINATION "${CMAKE_INSTALL_BINDIR}" COMPONENT Symbols OPTIONAL)
        endforeach()
    endif()
endif()

file(READ "${PROJECT_SOURCE_DIR}/sdks.lock.json" _sprt_lock)
foreach(_sdk IN ITEMS Axiontela Serivexa Imagoryta)
    string(TOUPPER "${_sdk}" _up)
    string(JSON SPRITERYTA_${_up}_VERSION GET "${_sprt_lock}" sdks ${_sdk} version)
endforeach()
string(TOLOWER "${_sprt_type}" SPRITERYTA_LIBRARY_TYPE)
configure_package_config_file(cmake/SpriterytaConfig.cmake.in "${PROJECT_BINARY_DIR}/SpriterytaConfig.cmake"
    INSTALL_DESTINATION "${SPRITERYTA_CMAKE_INSTALL_DIR}")
# 0.x: MINOR 가 같아야 호환 (ABI 가 MINOR 마다 바뀔 수 있다)
write_basic_package_version_file("${PROJECT_BINARY_DIR}/SpriterytaConfigVersion.cmake"
    VERSION ${PROJECT_VERSION} COMPATIBILITY SameMinorVersion)
install(FILES "${PROJECT_BINARY_DIR}/SpriterytaConfig.cmake" "${PROJECT_BINARY_DIR}/SpriterytaConfigVersion.cmake"
    "${PROJECT_SOURCE_DIR}/sdks.lock.json" "${PROJECT_SOURCE_DIR}/cmake/SdkDependency.cmake"
    DESTINATION "${SPRITERYTA_CMAKE_INSTALL_DIR}" COMPONENT Development)

install(FILES LICENSE README.md CHANGELOG.md ROADMAP.md VERSION DESTINATION "." COMPONENT Development)
install(FILES THIRD_PARTY_NOTICES.md DESTINATION "licenses" COMPONENT Development)
install(FILES LICENSE DESTINATION "licenses" RENAME Spriteryta-LICENSE.txt COMPONENT Development)
if(SPRITERYTA_BUILD_IO AND SPRITERYTA_BUILD_SHARED OR SPRITERYTA_BUILD_TOOLS)
    # 이 바이너리에는 Imagoryta 를 거쳐 stb 가 들어 있다. SDK 패키지에 라이선스 파일이 있으면 함께 넣는다
    foreach(_sdk IN ITEMS Axiontela Serivexa Imagoryta)
        get_filename_component(_sdk_licenses "${${_sdk}_DIR}/../../../licenses" ABSOLUTE)
        if(EXISTS "${_sdk_licenses}")
            install(DIRECTORY "${_sdk_licenses}/" DESTINATION "licenses/${_sdk}" COMPONENT Development)
        endif()
    endforeach()
endif()
install(DIRECTORY "${PROJECT_SOURCE_DIR}/docs/" DESTINATION "docs" COMPONENT Development FILES_MATCHING PATTERN "*.md")
# 사용 예제 소스 (패키지만으로 빌드할 수 있는 독립 CMake 프로젝트)
install(DIRECTORY "${PROJECT_SOURCE_DIR}/samples/" DESTINATION "share/spriteryta/samples" COMPONENT Development
    FILES_MATCHING PATTERN "*.cpp" PATTERN "*.hpp" PATTERN "CMakeLists.txt")

# tools/package.cmake 가 읽는 패키지 식별 정보
spriteryta_platform_id(_sprt_platform)
file(WRITE "${PROJECT_BINARY_DIR}/CMakeFiles/spriteryta-package-info.txt"
"VERSION=${PROJECT_VERSION}
PLATFORM=${_sprt_platform}
COMPILER_ID=${CMAKE_CXX_COMPILER_ID}
COMPILER_VERSION=${CMAKE_CXX_COMPILER_VERSION}
ABI_TAG=${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
GIT_COMMIT=${SPRITERYTA_GIT_COMMIT}
LIBRARY_TYPE=${SPRITERYTA_LIBRARY_TYPE}
IO=${SPRITERYTA_BUILD_IO}
MSVC=${MSVC}
STATIC_RUNTIME=${SPRITERYTA_MSVC_STATIC_RUNTIME}
")
