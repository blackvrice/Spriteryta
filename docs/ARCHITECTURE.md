# 구조

## 구성

```text
Spriteryta::Spriteryta   C++20, 표준 라이브러리만            include/spriteryta/{core,sprite,sheet,packing,atlas,
                                                             animation,direction,runtime,serialization}
        ▲
Spriteryta::IO           공개 헤더 C++20, 구현 C++23         include/spriteryta/io
        ├─(내부) Axiontela::IO · Serivexa::Json · Imagoryta::Imagoryta
        ▲
spriteryta               명령줄 도구                         tools/AtlasBuilder

adapters/*.hpp           헤더 전용, 쓰는 쪽이 골라 포함한다 (C++23)
```

의존은 위에서 아래로만 흐른다. 다른 SDK 가 Spriteryta 를 참조하지 않으므로 순환이 없다.

## 요청서와 다르게 정한 것

| 요청 | 결정 | 이유 |
|---|---|---|
| C++20 + Axiontela 의 공통 자료형 · 오류 처리 | 코어는 자체 `Result` · `Error` | Axiontela 0.3 의 `Result` 는 `std::expected` (C++23) 다. 그대로 쓰면 C++20 을 지킬 수 없다. 오류 코드의 숫자 값은 같고 `adapters/AxiontelaAdapter.hpp` 가 변환한다 |
| `include/Spriteryta/` · 대문자 하위 폴더 | `include/spriteryta/` 소문자 | 기존 SDK 규칙 (요청서도 기존 규칙을 우선한다) |
| `tools/SpriteInspector/` | `spriteryta inspect` 하위 명령 | 같은 로더 · 출력을 쓰는 실행 파일을 둘로 나눌 이유가 없다 |
| `SpriteSheet` · `TextureAtlas` 등과 별도의 `Metadata/` · `Adapters/` 소스 폴더 | 헤더와 해당 모듈에 포함 | 내용 없는 폴더를 만들지 않는다 |

## 오류 처리

- 외부 입력 (파일 · 픽셀 · 옵션) 의 실패는 `Result<T>`. 오류에는 코드 · 원인 · 위치 (파일, 스프라이트 이름, JSON 경로) 가 있다.
- 공개 함수는 예외를 던지지 않는다. 메모리 부족은 `OutOfMemory` 가 된다. 값을 복사 · 이동하는 생성자와 사용자 콜백의 예외는 예외다.
- 오류인 `Result` 에서 값을 읽으면 프로그램을 끝낸다 (프로그래머 오류).

## 소유권과 수명

| 형 | 규칙 |
|---|---|
| `PixelView` · `PackRequest` · `AtlasValidateOptions` | 빌려 온 메모리. 호출하는 동안 유효해야 한다 |
| `PixelBuffer` · `TextureAtlas` · `SpriteSheet` · `SpriteClip` · `DirectionalClip` | 값으로 소유. 아틀라스 · 클립은 만든 뒤 바뀌지 않아 여러 스레드가 함께 읽을 수 있다 |
| `SpriteAnimationPlayer` · `DirectionalAnimationPlayer` | 클립을 **소유하지 않는다.** 재생하는 동안 클립이 살아 있고 옮겨지지 않아야 한다 |
| `SpriteCollection::get` 의 포인터 | 다음 `add` · `remove` · `clear` 까지 유효 |

전역 가변 상태는 없다.

## 결정론

- 아틀라스는 이름의 바이트 순서로 처리한다. 추가한 순서 · 파일 열거 순서가 결과를 바꾸지 않는다.
- 해시맵은 찾기에만 쓰고 순회하지 않는다. 패킹 점수의 동점은 위치 · 회전까지 비교해 하나로 정한다.
- 중복 이미지는 해시로 후보를 고르고 **언제나 픽셀을 비교**해 확정한다.
- 애니메이션은 정수 tick 과 16.16 고정소수점 배속만 쓴다.
- 방향 판정은 미리 정한 경계 벡터와의 외적 부호로 한다. GCC · Clang 은 `-ffp-contract=off` 로 빌드한다.

## C ABI · Nova FFI 를 위한 준비 (아직 구현 없음)

id 는 64비트 정수, 정점 · 재생 상태는 단순 복사 가능한 구조체, 오류 코드는 고정된 숫자다. C 함수 자체는 0.1.0 에 없다.
