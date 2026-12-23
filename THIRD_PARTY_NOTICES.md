# Third-party notices

Spriteryta 자체는 MIT 라이선스다 ([LICENSE](LICENSE)). 코어 라이브러리에는 서드파티 코드가 없다.

## Spriteryta::IO · 명령줄 도구가 쓰는 것

- Axiontela 0.3.0 · Serivexa 0.2.0 · Imagoryta 0.1.0 (MIT, 같은 저장소 계열). 정적 패키지에는 들어 있지 않고 링크할 때 필요하다.
  공유 라이브러리와 `spriteryta` 실행 파일에는 정적으로 포함되어 있다.
- 그 가운데 Imagoryta 는 stb_image · stb_image_write (Public Domain / MIT) 를 포함한다. 고지 파일은 패키지의 `licenses/Imagoryta/` 에 있다.

## 시험 전용 (배포물에 포함하지 않음)

- doctest 2.5.0 (MIT) — `tests/third_party/doctest/LICENSE.txt`

샘플의 그림은 모두 코드로 그린다. 외부 에셋은 없다.
