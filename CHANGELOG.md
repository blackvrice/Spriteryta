# 변경 기록

0.x 에서는 MINOR 가 바뀌면 C++ ABI 와 API 가 호환되지 않을 수 있다. 파일 형식 버전은 SDK 버전과 따로 관리한다 (docs/ATLAS_FORMAT.md).

## 0.1.0

첫 버전.

- 코어 (`Spriteryta::Spriteryta`, C++20, 외부 의존성 없음): 스프라이트 자료형, 시트 분할, Shelf · MaxRects 패킹, 아틀라스 생성 · 검사 · 복원,
  애니메이션, 방향 선택, 그리기 데이터, 바이너리 직렬화
- IO (`Spriteryta::IO`): PNG · JPEG · BMP 읽기, PNG 쓰기, 편집용 JSON, 파일 저장
- 명령줄 도구 `spriteryta`
- 헤더 전용 어댑터: Axiontela (`Result` 변환), Thesoryta (`AssetManager` 로더)
- 샘플 6개, 벤치마크, 정적 · 공유 패키지
- 파일 형식: 바이너리 1.0, JSON 1
