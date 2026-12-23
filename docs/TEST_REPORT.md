# 시험 결과 — 0.1.0 (2026-12-22, Linux 2026-12-23)

환경: Windows 11 Pro 26300, Intel Core i7-14700K, MSVC 19.44.35228, CMake 3.31.
Linux: 같은 PC 의 Docker (Ubuntu 24.04, GCC 14, CMake 3.28, WSL2 커널 6.18.58).

## 실행한 것

| 구성 | 빌드 | 시험 |
|---|---|---|
| `windows-msvc` Debug · Release | 경고 0 (`/W4 /WX`) | 12/12 · 12/12 (Thesoryta 어댑터 포함) |
| `windows-msvc-shared` Debug · Release | 경고 0 | 11/11 · 11/11 |
| `windows-msvc-asan` Debug (AddressSanitizer) | 경고 0 | 11/11 |
| `windows-msvc-core` Debug (다른 SDK 없음) | 경고 0 | 9/9 |
| `linux-gcc` Debug · Release | 경고 0 (`-Werror`) | 11/11 · 11/11 (Debug 는 한 번 10/11 — 아래 "간헐적 실패") |
| `linux-gcc-shared` Debug · Release | 경고 0 | 11/11 · 11/11 |
| `linux-gcc-asan` Debug (ASan + UBSan) | 경고 0 | 11/11 |
| Clang 19 (Android NDK 28.2), MSVC ABI, **코어만** | 경고 0 (`-Wall -Wextra -Wconversion …`) | 단위 · 회귀 · 할당 시험 통과 |
| 위와 같음 + UBSan (`-fsanitize-trap`), **코어만** | 경고 0 | 통과 |
| Clang 19, Android arm64 · armv7 (32비트), 코어와 시험 | 컴파일만 함 | 실행하지 않음 |
| clang-tidy 19 (`.clang-tidy`), `src` · `tools` | — | 경고 0 |

Clang 줄은 CMake 프리셋이 아니라 컴파일러를 직접 불러 확인했다.
`.clang-tidy` 는 이름이 비슷한 매개변수 · 좁히는 변환 · 열거형 크기 · 문자열 이어 붙이기 등 7개 검사를 꺼 두었다.

ctest 한 항목은 여러 시험을 담는다: 단위 78개 (단언 117,340), 회귀 · 속성 7개 (단언 48,954), IO 5개, 런타임 할당 1개, Thesoryta 2개, 명령줄 도구 1개, 샘플 6개.

## 패키지

| 패키지 | 결과 |
|---|---|
| `windows-x64-msvc` (정적) | 저장소 밖에서 코어 소비자 · IO 소비자 (Debug · Release), 패키지의 샘플 · 도구 실행 통과 |
| `windows-x64-msvc-shared` | 같음 |
| `linux-x64-gnu` · `-shared` | 같은 시험 통과. 아래의 이유로 배포하지 않는다 |

## 요구한 시험과 위치

| 항목 | 파일 |
|---|---|
| Sprite 생성 · 제거, 객체 수명 (옛 핸들) | `unit/test_sprite.cpp` |
| 시트 분할, 투명 이미지 | `unit/test_sheet.cpp` |
| 영역 중첩 · 여러 페이지 · 회전 · 최대 크기 | `unit/test_packing.cpp`, `unit/test_atlas.cpp` |
| Trim · Pivot · Extrusion · 중복 이미지 | `unit/test_atlas.cpp`, `unit/test_drawdata.cpp` |
| 아틀라스에서 다시 꺼내 원본과 비교 | `regression/test_restore.cpp` |
| 결정론 (고정 해시) | `regression/test_golden.cpp` — MSVC · Clang · GCC (Linux) 에서 같은 값 |
| 재생 · 이벤트 · 방향 전환 | `unit/test_animation.cpp`, `unit/test_direction.cpp` |
| 왕복 · 잘못된 파일 | `unit/test_binary.cpp`, `integration/test_io.cpp` |
| 무작위 입력 속성 시험 · 대량 데이터 | `regression/test_properties.cpp` |
| 런타임 할당 0 | `unit/test_allocation.cpp` |
| 명령줄 도구 · 종료 코드 | `integration/cli.cmake` |

## 미검증

- **Linux Clang · macOS · clang-cl 프리셋**: 빌드하지 않았다.
- **Linux 성능**: 측정하지 않았다.
- **빅 엔디언**: 바이트 단위로 읽고 쓰지만 기기에서 실행하지 않았다.
- **CI**: 원격에서 실행한 적이 없다.
- **실제 GPU 에서 그린 결과**: 정점 · UV 는 계산으로만 확인했다.

## 간헐적 실패 — 시험한 PC 의 WSL2/Docker 환경

Linux 에서 `restore: 무작위 옵션의…` 시험이 실행 100번에 2 ~ 3번꼴로 실패했다 (첫 측정 400번 중 9번, 진단판 700번 중 19번). 원인을 이렇게 좁혔다.

- 실패한 순간 같은 메모리 · 같은 함수로 다시 계산하면 결과가 달라진다. 실패하는 시드와 스프라이트도 매번 다르다.
- **Spriteryta 를 전혀 쓰지 않는** 40줄 프로그램 (4바이트 색을 쓰고 읽어 비교) 도 같은 컨테이너에서 1,334만 회 중 쓰기 3,612회, 비교 4,042회를 틀렸다.
- 같은 프로그램은 Windows 에서 919만 회 중 0회, 회귀 시험은 논리 CPU 28개에 나눠 고정해 1,064회 중 0회 실패했다.

따라서 SDK 결함이 아니라 이 PC 의 WSL2/Docker 에서 계산이 가끔 틀리는 문제로 본다. 근본 원인 (커널 · 가상화 · CPU) 은 밝히지 못했다.
같은 환경에서 어셈블러가 멈추거나 VM 이 다시 시작된 일도 있었다. 그래서 Linux 결과는 **다른 기기나 CI 에서 한 번 더 확인해야 하고**, 여기서 만든 Linux 바이너리는 배포하지 않는다.

## 확인된 결함

알려진 미해결 결함은 없다. 동작상의 제약은 LIMITATIONS.md.
