# 의존성

| 구성 요소 | 필요한 것 |
|---|---|
| `Spriteryta::Spriteryta` | C++20 표준 라이브러리만 |
| `Spriteryta::IO` (정적) | Axiontela 0.3.0 (Base · IO), Serivexa 0.2.0 (Json), Imagoryta 0.1.0 — 정확히 이 버전 |
| `Spriteryta::IO` (공유) · `spriteryta` 실행 파일 | 없음 (안에 포함) |
| `adapters/AxiontelaAdapter.hpp` | C++23, Axiontela::Base |
| `adapters/ThesorytaAdapter.hpp` | C++23, Thesoryta 0.2 (`Thesoryta::Manager`) |

버전 · SHA-256 은 `sdks.lock.json` 이 고정한다 (Windows x64 MSVC).
**주의**: 작성 시점에 Axiontela 0.3.0 · Serivexa 0.2.0 · Imagoryta 0.1.0 의 GitHub 릴리스가 없다. 잠금 파일의 URL 은 릴리스 뒤에 유효해진다.
그 전에는 저장소를 나란히 두거나 `SPRITERYTA_SDK_ARCHIVE_DIRS` 로 압축 파일이 있는 폴더를 알려 준다.

## 기존 SDK 와의 역할

| SDK | 확인한 것 (읽기만 함) | Spriteryta 와의 관계 |
|---|---|---|
| Axiontela 0.3.0 | `Result` = `std::expected`, `writeFileAtomic` | IO 구현이 사용, 오류 변환 어댑터 |
| Serivexa 0.2.0 | 엄격한 JSON 읽기 · 쓰기, 깊이 · 메모리 제한 | IO 의 편집용 JSON 이 사용 |
| Imagoryta 0.1.0 | PNG · JPEG · BMP 코덱 | IO 의 이미지 읽기 · 쓰기가 사용 |
| Thesoryta 0.2.0 | `IAssetLoader`, `AssetManager::addLoader` | 로더 어댑터 **구현 · 시험함** (`SPRITERYTA_TEST_THESORYTA`) |
| Graphoryta 0.3.1 | `Device::createTexture`, `CommandList::copyBufferToTexture` | 어댑터 **없음**. API 는 확인했지만 업로드는 큐 · 동기화 · 스테이징 정책을 정해야 하고 GPU 로 시험해야 한다 |
| Kinetoryta 0.1.0 | 자체 `SpriteSheet` · `SpriteClip` · `SpriteAnimator`, Axiontela **0.1.0** 고정 | 어댑터 **없음**. 두 버전의 Axiontela 를 한 프로그램에 넣어야 해서 보류. 스프라이트 기능이 일부 겹친다 |
| Sandbox · rts | rts 의 `SpriteClip` (프레임 수 · fps · 아래 가운데 기준 Trim) | 요구 사항만 참고. 코드 · 에셋을 가져오지 않았다 |
