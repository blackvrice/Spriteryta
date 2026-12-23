# 빌드

필요한 것: CMake 3.28 이상, Ninja, C++20 컴파일러. IO · 도구는 `std::expected` 가 있는 C++23 컴파일러 (MSVC 19.44, GCC 14 등) 가 필요하다.

## Windows (MSVC)

```powershell
.\build.cmd --preset windows-msvc
.\build.cmd --build --preset windows-msvc-debug
.\build.cmd ctest --preset windows-msvc-debug
```

다른 SDK 의 압축 파일은 저장소를 나란히 두었을 때 `..\<이름>\out\packages` 에서 자동으로 찾는다. 다른 곳에 있으면 `-DSPRITERYTA_SDK_ARCHIVE_DIRS=<폴더>`.

| 프리셋 | 내용 |
|---|---|
| `windows-msvc` · `windows-msvc-shared` | 정적 · 공유 |
| `windows-msvc-core` | 코어만 — 다른 SDK 가 필요 없다 |
| `windows-msvc-asan` | AddressSanitizer |
| `windows-clang-cl` | clang-cl (미검증) |
| `linux-gcc` · `-shared` · `-asan`, `linux-clang` · `-asan`, `macos-clang` | 상태는 TEST_REPORT.md |

## Linux · macOS

플랫폼 패키지가 없으므로 Axiontela · Serivexa · Imagoryta 를 소스에서 설치한 뒤 찾게 한다 (`SYSTEM` 모드가 기본).
공유 라이브러리를 만들려면 세 SDK 모두 `-DCMAKE_POSITION_INDEPENDENT_CODE=ON` 으로 빌드해야 한다 (정적 빌드의 기본값은 꺼짐이고, 빠지면 `libSpriterytaIO.so` 링크가 실패한다).

```sh
cmake --preset linux-gcc -DCMAKE_CXX_COMPILER=g++-14 -DCMAKE_PREFIX_PATH=<설치 폴더>
cmake --build --preset linux-gcc-debug && ctest --preset linux-gcc-debug
```

## 옵션

| 옵션 | 기본 | |
|---|---|---|
| `SPRITERYTA_BUILD_SHARED` | OFF | 공유 라이브러리 |
| `SPRITERYTA_BUILD_IO` · `_TOOLS` | ON | IO · 명령줄 도구 |
| `SPRITERYTA_BUILD_TESTS` · `_SAMPLES` · `_BENCHMARKS` | 최상위일 때 ON | |
| `SPRITERYTA_TEST_THESORYTA` | OFF | Thesoryta 어댑터 시험 |
| `SPRITERYTA_ENABLE_SANITIZERS` | OFF | ASan, GCC · Clang 은 UBSan 도 |
| `SPRITERYTA_SDK_MODE` | PACKAGE | 다른 SDK 찾기: 잠금 파일의 패키지 또는 SYSTEM |
| `SPRITERYTA_MSVC_STATIC_RUNTIME` | OFF | `/MT` (다른 SDK 도 같아야 한다) |

정적 분석: `scripts/tidy.sh build/windows-msvc` (Bash, `CLANG_TIDY` 로 실행 파일 지정).
