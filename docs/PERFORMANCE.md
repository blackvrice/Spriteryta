# 성능

모든 숫자는 `spriteryta_bench` 의 실측이다.

## 환경

| 항목 | 값 |
|---|---|
| 측정일 | 2026-12-22 |
| CPU · 메모리 | Intel Core i7-14700K · 64 GB (단일 스레드로 측정) |
| OS | Windows 11 Pro 빌드 26300 |
| 빌드 | `windows-msvc` 프리셋 Release (`/O2`, `/MD`, 정적), MSVC 19.44.35228 |
| 조건 | 일상 사용 중인 PC. 다른 프로그램이 함께 실행되고 있었다 — 정밀 비교용이 아니다 |

입력: 고정 시드로 만든 16 ~ 64 픽셀 크기의 그림, 투명 여백 0 ~ 6 픽셀. 아틀라스 5회 · 직렬화 9회 · 런타임 25회의 중앙값.
"peak extra memory" 는 작업 전보다 늘어난 힙의 최댓값 (입력 이미지 제외), "area used" 는 내용 픽셀 / 페이지 픽셀이다.

## 결과
### Atlas build (2048x2048 pages, padding 2, trim, duplicate detection)

| sprites | algorithm | time (ms) | pages | area used | peak extra memory (MiB) |
|---:|---|---:|---:|---:|---:|
| 100 | Shelf | 0.51 | 1 | 79.3% | 0.6 |
| 100 | MaxRects short side | 0.56 | 1 | 81.6% | 0.5 |
| 100 | MaxRects area | 0.44 | 1 | 82.6% | 0.5 |
| 100 | MaxRects long side | 0.64 | 1 | 81.8% | 0.5 |
| 1000 | Shelf | 6.34 | 1 | 85.1% | 5.6 |
| 1000 | MaxRects short side | 13.01 | 1 | 81.0% | 5.9 |
| 1000 | MaxRects area | 13.45 | 1 | 77.3% | 6.1 |
| 1000 | MaxRects long side | 13.87 | 1 | 65.8% | 7.2 |
| 10000 | Shelf | 77.86 | 4 | 89.0% | 54.3 |
| 10000 | MaxRects short side | 258.74 | 4 | 87.0% | 55.5 |
| 10000 | MaxRects area | 257.69 | 4 | 86.6% | 55.7 |
| 10000 | MaxRects long side | 249.29 | 4 | 86.1% | 56.0 |

### Serialization (binary, in memory)

| sprites | bytes | encode (ms) | decode (ms) |
|---:|---:|---:|---:|
| 100 | 10778 | 0.057 | 0.036 |
| 1000 | 107078 | 0.730 | 0.448 |
| 10000 | 1079102 | 7.318 | 4.202 |
| 100000 | 10889366 | 76.651 | 60.881 |

### Runtime (one thread)

| operation | count per run | time (ms) | ns per item | heap allocations |
|---|---:|---:|---:|---:|
| Sprite lookup by id, 100,000 sprites, random order | 100000 | 1.390 | 13.9 | 0 |
| Animation update, 16 ticks, no sink | 100000 | 0.774 | 7.7 | 0 |
| Animation update, 16 ticks, event sink | 100000 | 0.981 | 9.8 | 0 |
| Direction from vector, 8 directions | 100000 | 4.171 | 41.7 | 0 |
| Direction from vector, 32 directions | 100000 | 4.217 | 42.2 | 0 |
| Draw data (includes lookup) | 100000 | 7.342 | 73.4 | 0 |
| Draw data build + sort by layer/key/page | 100000 | 19.699 | 197.0 | 0 |
| Vertices, no rotation | 100000 | 2.490 | 24.9 | 0 |
| Vertices, rotated | 100000 | 2.893 | 28.9 | 0 |

process peak working set: 182 MiB

## 읽는 법

- **MaxRects 가 언제나 더 촘촘하지는 않다.** 이 입력에서는 100개일 때 MaxRects, 1,000개 이상일 때 Shelf 가 나았다. 크기가 비슷한 그림이 많으면 높이로 정렬하는 Shelf 가 유리하다.
  실제 그림으로 `spriteryta benchmark <폴더>` 를 돌려 고르는 것이 좋다.
- 1,000개 · long side 의 65.8% 는 크기 탐색이 더 작은 페이지에 넣지 못한 결과다.
- 아틀라스 시간에는 Trim · 중복 검사 · 크기 탐색 · 픽셀 합성이 들어 있고 이미지 읽기 · 쓰기는 빠져 있다.
- 런타임 표의 heap allocations 는 100,000번 처리하는 동안의 할당 횟수다.

## 재현

```powershell
.\build.cmd --build --preset windows-msvc-release
.\build\windows-msvc\benchmarks\Release\spriteryta_bench.exe
```
