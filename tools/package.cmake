# 바이너리 SDK 패키지를 만든다 (Debug + Release 를 한 패키지에, 심볼은 별도 아카이브).
#
#   cmake -DPRESET=windows-msvc [-DOUTPUT_DIR=out/packages] -P tools/package.cmake
#
# 앞서 빌드되어 있어야 한다: cmake --build --preset <PRESET>-debug / -release (스크립트가 다시 빌드하지 않는다)
# 결과: Spriteryta-<ver>-<platform>[-shared]/ + .zip | .tar.gz, MSVC 는 -symbols.zip, 아카이브마다 .sha256
# 다른 SDK 는 넣지 않는다 — lib/cmake/Spriteryta/sdks.lock.json 이 버전 · SHA-256 을 고정한다.
cmake_minimum_required(VERSION 3.28)

get_filename_component(ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
if(NOT PRESET)
    message(FATAL_ERROR "usage: cmake -DPRESET=<configure preset> -P tools/package.cmake")
endif()
if(NOT OUTPUT_DIR)
    set(OUTPUT_DIR "${ROOT}/out/packages")
endif()
get_filename_component(OUTPUT_DIR "${OUTPUT_DIR}" ABSOLUTE BASE_DIR "${ROOT}")
if(NOT BUILD_DIR)
    set(BUILD_DIR "${ROOT}/build/${PRESET}")
endif()
file(STRINGS "${BUILD_DIR}/CMakeFiles/spriteryta-package-info.txt" info_lines)
foreach(line IN LISTS info_lines)
    if(line MATCHES "^([A-Z_]+)=(.*)$")
        set(INFO_${CMAKE_MATCH_1} "${CMAKE_MATCH_2}")
    endif()
endforeach()
string(REPLACE "-" ";" parts "${INFO_PLATFORM}")
list(GET parts 0 os)
list(GET parts 1 arch)

set(name "Spriteryta-${INFO_VERSION}-${INFO_PLATFORM}")
if(INFO_LIBRARY_TYPE STREQUAL "shared")
    string(APPEND name "-shared")
endif()
set(stage "${OUTPUT_DIR}/${name}")
set(symstage "${OUTPUT_DIR}/${name}-symbols")
file(REMOVE_RECURSE "${stage}" "${symstage}")

foreach(config Debug Release)
    execute_process(COMMAND "${CMAKE_COMMAND}" --install "${BUILD_DIR}" --config ${config} --prefix "${stage}"
        --component Development OUTPUT_QUIET RESULT_VARIABLE rc)
    if(NOT rc EQUAL 0)
        message(FATAL_ERROR "install (${config}) failed — build it first: cmake --build --preset ${PRESET}-<config>")
    endif()
    if(INFO_MSVC)
        execute_process(COMMAND "${CMAKE_COMMAND}" --install "${BUILD_DIR}" --config ${config} --prefix "${symstage}"
            --component Symbols OUTPUT_QUIET RESULT_VARIABLE rc)
        if(NOT rc EQUAL 0)
            message(FATAL_ERROR "symbol install (${config}) failed")
        endif()
    endif()
endforeach()

# 개발 환경의 절대 경로가 남지 않았는가
file(GLOB_RECURSE text_files "${stage}/*.cmake" "${stage}/*.hpp" "${stage}/*.md" "${stage}/*.txt" "${stage}/*.json")
foreach(root_path IN ITEMS "${ROOT}" "${BUILD_DIR}")
    string(REPLACE "/" "\\" root_native "${root_path}")
    foreach(f IN LISTS text_files)
        file(READ "${f}" content)
        string(FIND "${content}" "${root_path}/" p1)
        string(FIND "${content}" "${root_native}\\" p2)
        if(NOT p1 EQUAL -1 OR NOT p2 EQUAL -1)
            message(FATAL_ERROR "absolute development path '${root_path}' found in ${f}")
        endif()
    endforeach()
endforeach()

# 라이브러리 목록 · 체크섬
file(GLOB_RECURSE all_files RELATIVE "${stage}" "${stage}/*")
list(SORT all_files)
set(checksums "")
set(libs_json "")
foreach(f IN LISTS all_files)
    file(SHA256 "${stage}/${f}" h)
    string(APPEND checksums "${h}  ${f}\n")
    if(f MATCHES "^(lib|bin)/[^/]+\\.(lib|a|dll|exe|so[.0-9]*|dylib)$" OR f STREQUAL "bin/spriteryta")
        if(libs_json)
            string(APPEND libs_json ",\n    ")
        endif()
        string(APPEND libs_json "{\"file\": \"${f}\", \"sha256\": \"${h}\"}")
    endif()
endforeach()
file(READ "${ROOT}/sdks.lock.json" lock)
set(deps_json "")
if(INFO_IO)
    foreach(sdk IN ITEMS Axiontela Serivexa Imagoryta)
        string(JSON v GET "${lock}" sdks ${sdk} version)
        if(deps_json)
            string(APPEND deps_json ",\n    ")
        endif()
        if(INFO_LIBRARY_TYPE STREQUAL "shared")
            set(how "embedded")
        else()
            set(how "link")
        endif()
        string(APPEND deps_json "{\"name\": \"${sdk}\", \"version\": \"${v}\", \"requiredBy\": \"IO\", \"kind\": \"${how}\"}")
    endforeach()
    set(targets_json "\"Spriteryta::Spriteryta\", \"Spriteryta::IO\"")
else()
    set(targets_json "\"Spriteryta::Spriteryta\"")
endif()
set(runtime "n/a")
if(INFO_MSVC)
    if(INFO_STATIC_RUNTIME)
        set(runtime "static (/MT, /MTd)")
    else()
        set(runtime "dynamic (/MD, /MDd)")
    endif()
endif()
string(TIMESTAMP now "%Y-%m-%dT%H:%M:%SZ" UTC)
file(WRITE "${stage}/manifest.json" "{
  \"format\": 1,
  \"name\": \"Spriteryta\",
  \"version\": \"${INFO_VERSION}\",
  \"gitCommit\": \"${INFO_GIT_COMMIT}\",
  \"createdUtc\": \"${now}\",
  \"os\": \"${os}\",
  \"architecture\": \"${arch}\",
  \"compiler\": {\"id\": \"${INFO_COMPILER_ID}\", \"version\": \"${INFO_COMPILER_VERSION}\"},
  \"cxxStandard\": 20,
  \"abi\": {\"tag\": \"${INFO_ABI_TAG}\", \"compatibility\": \"same MAJOR.MINOR (0.x)\", \"msvcRuntime\": \"${runtime}\"},
  \"configurations\": [\"Debug\", \"Release\"],
  \"debugPostfix\": \"d\",
  \"libraryType\": \"${INFO_LIBRARY_TYPE}\",
  \"targets\": [${targets_json}],
  \"dependencies\": [
    ${deps_json}
  ],
  \"binaries\": [
    ${libs_json}
  ],
  \"checksums\": \"checksums.sha256\"
}
")
file(SHA256 "${stage}/manifest.json" mh)
file(WRITE "${stage}/checksums.sha256" "${checksums}${mh}  manifest.json\n")

function(make_archive dir)
    get_filename_component(base "${dir}" NAME)
    if(os STREQUAL "windows")
        set(out "${dir}.zip")
        set(args cf "${out}" --format=zip)
    else()
        set(out "${dir}.tar.gz")
        set(args czf "${out}")
    endif()
    file(REMOVE "${out}")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E tar ${args} "${base}" WORKING_DIRECTORY "${OUTPUT_DIR}" RESULT_VARIABLE rc)
    if(NOT rc EQUAL 0)
        message(FATAL_ERROR "archive failed: ${out}")
    endif()
    file(SHA256 "${out}" h)
    get_filename_component(fname "${out}" NAME)
    file(WRITE "${out}.sha256" "${h}  ${fname}\n")
    message(STATUS "package: ${out}")
endfunction()
make_archive("${stage}")
if(INFO_MSVC)
    make_archive("${symstage}")
endif()
