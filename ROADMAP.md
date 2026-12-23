# 로드맵

여기 있는 것은 **아직 구현되지 않았다.** 구현된 기능은 README.md 와 CHANGELOG.md 에 있다.

## 0.2.0 (권장 순서)

1. CI 를 실제로 실행해 Linux 결과를 다른 기기에서 다시 확인하고 macOS · Clang 을 처음 검증하며 플랫폼별 패키지를 만든다
2. MaxRects 시도 묶음: 휴리스틱 · 정렬 기준을 여러 개 돌려 가장 좋은 결과를 고르는 옵션 (지금은 입력에 따라 Shelf 가 더 촘촘할 때가 있다)
3. Graphoryta 어댑터: 페이지 이미지 → 텍스처 업로드
4. C ABI 초안과 Nova FFI 시험
5. CLI 의 클립 만들기 (이름 규칙 → `.spclip`)

## 그 뒤

- Skyline · Guillotine 패킹, Incremental Packing, Dynamic Atlas
- 다각형 (오목한 모양) Trim 과 메시
- 페이지 단위 병렬 합성
- Kinetoryta 어댑터 (Kinetoryta 가 Axiontela 0.3 으로 옮긴 뒤)
- 파일 감시와 자동 다시 만들기
