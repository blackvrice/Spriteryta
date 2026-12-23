# AGENTS.md — Spriteryta 개발 가이드

- **언어**: 코어와 모든 공개 헤더는 C++20. IO 구현 · 도구 · Axiontela/Thesoryta 어댑터만 C++23 (다른 SDK 의 `std::expected` 때문).
- **의존**: 코어는 표준 라이브러리만 쓴다. 다른 SDK 를 코어에 연결하지 않는다. 다른 저장소의 소스를 복사 · 수정하지 않는다.
- **구현되지 않은 기능을 지원한다고 쓰지 않는다.** 미래 기능은 ROADMAP.md 에만. 성능 수치는 `spriteryta_bench` 실측만.
- **예외를 공개 경계 밖으로 내보내지 않는다.** 실패는 `Result<T>`, 내부 예외는 `detail::guarded`.
- **입력을 믿지 않는다.** 크기 · 개수 · 오프셋을 확인한 뒤에만 할당한다. 형식을 바꾸면 `test_binary.cpp` 의 변조 시험도 넓힌다.
- **결정론**: 해시맵을 순회하지 않는다, 정렬은 동점까지 정한다, 삼각함수 결과로 방향을 가르지 않는다. `test_golden.cpp` 의 값이 바뀌면 이유를 CHANGELOG 에 적는다.
- **런타임 함수는 할당하지 않는다** (`test_allocation.cpp`).
- 경고 0 (`/W4 /WX`). 주석 · 문서는 한국어, 식별자는 영어.

```powershell
.\build.cmd --preset windows-msvc
.\build.cmd --build --preset windows-msvc-debug
.\build.cmd ctest --preset windows-msvc-debug
```

공개 API · 패키징을 바꾸면 정적 · 공유 모두 `tools/package.cmake` → `tools/test_consumer.cmake`. 경계 검사를 바꾸면 `windows-msvc-asan` 도 돌린다.
