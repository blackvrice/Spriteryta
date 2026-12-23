# 패키지

```powershell
.\build.cmd --build --preset windows-msvc-debug
.\build.cmd --build --preset windows-msvc-release
.\build.cmd -DPRESET=windows-msvc -P tools/package.cmake
.\build.cmd -DPACKAGE_DIR=out/packages/Spriteryta-0.1.0-windows-x64-msvc -P tools/test_consumer.cmake
```

공유 패키지는 `windows-msvc-shared` 로 같은 과정을 거친다.

```text
out/packages/Spriteryta-0.1.0-<os>-<arch>-<compiler>[-shared]
  include/spriteryta/      공개 헤더만
  lib/                     Spriteryta[d] · SpriterytaIO[d]
  lib/cmake/Spriteryta/    CMake 설정 · sdks.lock.json
  bin/                     spriteryta 도구, 공유 패키지는 DLL
  docs/  licenses/  share/spriteryta/samples/
  LICENSE  VERSION  README.md  CHANGELOG.md  ROADMAP.md  manifest.json  checksums.sha256
```

압축 파일과 `.sha256`, MSVC 는 PDB 를 담은 `-symbols` 압축 파일이 함께 나온다. 도구가 `tools/` 가 아니라 `bin/` 에, 샘플이 `share/` 아래에 있는 것은 기존 SDK 의 패키지 규칙이다.

## 쓰는 쪽

```cmake
find_package(Spriteryta CONFIG REQUIRED)                 # 코어만. 다른 SDK 가 필요 없다
target_link_libraries(MyGame PRIVATE Spriteryta::Spriteryta)

find_package(Spriteryta CONFIG REQUIRED COMPONENTS IO)   # 파일 · JSON · 이미지
target_link_libraries(MyGame PRIVATE Spriteryta::IO)
```

정적 IO 는 Axiontela · Serivexa · Imagoryta 를 링크해야 한다. `CMAKE_PREFIX_PATH` 에 두거나 `SPRITERYTA_SDK_ARCHIVE_DIRS` 에 압축 파일 폴더를 준다.
공유 패키지는 아무것도 필요 없다. 실행 파일 옆에 DLL 을 두어야 한다 (`$<TARGET_RUNTIME_DLLS:MyGame>`).

버전 호환은 같은 MINOR 까지다. 선언이 `abi_v0_1` 인라인 네임스페이스에 있어 다른 버전의 헤더와 라이브러리를 섞으면 링크 오류가 난다. MSVC 버전 · 런타임도 맞아야 한다.

`test_consumer.cmake` 는 압축 파일을 저장소 밖 임시 폴더에 풀고 코어 소비자 · IO 소비자 · 패키지의 샘플을 빌드 · 실행한다.
