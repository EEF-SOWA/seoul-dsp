# SEOUL DSP

**한국어** | [English](README.en.md)

SEOUL DSP(`seoul-dsp`)는 JUCE로 만든 macOS용 3오실레이터 하이브리드 웨이브테이블
신시사이저입니다. CMake 타깃은 내부 이름 `HybridWavetable`을 씁니다.

![SEOUL DSP editor](docs/seoul-dsp-ui.png)

## 다운로드

**[최신 릴리스 다운로드](https://github.com/EEF-SOWA/seoul-dsp/releases/latest)**

| 플랫폼 | 파일 | 포맷 |
| --- | --- | --- |
| macOS (Universal 2, macOS 15 이상) | `SEOUL-DSP-macOS.zip` | VST3, AU |
| Windows x64 | `SEOUL-DSP-Windows-x64.zip` | VST3, Standalone |

설치 방법은 ZIP에 들어 있는 `INSTALL.txt`를 참고하세요. macOS 빌드는 ad-hoc 서명만 되어 있고 공증되지 않아 처음 실행할 때 차단될 수 있습니다. Windows 빌드는 GitHub Actions에서 자동으로 빌드하며, DAW에서 테스트하지 않았습니다.

## 형식과 요구 사항

- VST3, AU, Standalone
- macOS 12 이상(소스 빌드 기준), Universal 2 (`arm64`, `x86_64`)
- 스테레오 출력, MIDI 입력
- 빌드: Xcode 커맨드라인 도구, CMake 3.22 이상, Ninja

CI는 테스트를 돌리려고 Linux에서 VST3와 Standalone을 빌드합니다. Linux는 지원하는
릴리스 플랫폼이 아닙니다.

## 기능

- 2048샘플 프레임 16개를 모핑하는 웨이브테이블 오실레이터 3개, 앨리어싱을 줄이는
  대역 제한 밉 레벨
- 오실레이터마다 최대 8개 유니슨 보이스, 128보이스 신스 풀
- 6, 12, 18, 24 dB/oct 슬로프와 비선형 드라이브가 있는 로우패스, 하이패스, 밴드패스
  필터
- 앰프/필터 ADSR, 모양이 다섯 가지인 LFO 2개, 드리프트, 랜덤 페이즈, 레가토
  글라이드, 보이스별 아날로그 변화량
- 연주 표현용 MIDI 제어: 피치 벤드(±2반음), 모듈레이션 휠(CC1: 부드러운 필터 컷오프
  표현과 LFO1 비브라토), 애프터터치(Channel Pressure 및 Polyphonic Aftertouch:
  부드러운 필터 컷오프와 웨이브테이블 표현)
- 딜레이, FDN 리버브, 저역 모노 크로스오버 스테레오 폭, 아르페지에이터
- 웨이브테이블 그리기, 하모닉 편집, 오디오 파일 임포트
- MIDI CC Learn, 큐레이션된 팩토리 프리셋 12개(`01 // INIT`는 -18 ±1 LUFS 보정),
  프리셋 파일, A/B 비교
- 소리는 그대로 두고 모양만 바꾸는 에디터 룩 90개

## 조작

| 구역 | 컨트롤 |
| --- | --- |
| 오실레이터 | 오실레이터별 웨이브테이블 포지션과 디튠, 유니슨 키 트랙. 파형을 드래그하면 그리고, Shift-드래그하면 하모닉을 편집. `Undo`와 `Redo`는 이 편집에 적용 |
| 필터 | 타입, 슬로프, 컷오프(20 Hz ~ 20 kHz), 레조넌스, 드라이브(-12 ~ +24 dB), 엔벨로프 양 |
| 출력 | 새추레이션과 품질, 출력 레벨(-60 ~ +6 dB) |
| 연주 | 벨로시티 감도, 글라이드 시간(0 ~ 2 s), 아날로그 변화량 |
| Env 탭 | 앰프 ADSR, 필터 ADSR |
| Osc 탭 | 오실레이터별 레벨, 튠(±24반음), 유니슨(1 ~ 8), 스프레드 |
| Mod 탭 | LFO 1, 2의 레이트, 뎁스, 모양, 목적지(피치, 컷오프, 웨이브테이블), 드리프트와 랜덤 페이즈 |
| FX 탭 | 딜레이 시간, 피드백, 믹스. 리버브 크기, 댐핑, 믹스. 스테레오 폭 |
| Arp 탭 | 켜기/끄기, 패턴(업, 다운, 업/다운, 랜덤), 레이트, 게이트 |
| 프리셋과 도구 | 팩토리 프리셋 메뉴, 프리셋 저장/불러오기, 오디오 불러오기, A/B, MIDI CC Learn, UI 타입, 에디터 크기 |

튠과 유니슨은 정수로 스냅됩니다. 드래그하면서 Shift를 누르면 미세 조정됩니다. 값은
에디터와 호스트 오토메이션에 같은 문자열로 표시됩니다. 피치 벤드는 ±2반음으로
고정이며, 모듈레이션 휠(CC1)과 애프터터치(Channel Pressure 및 Polyphonic
Aftertouch)는 스무딩을 거쳐 동작하고 0일 때는 소리에 전혀 영향을 주지 않습니다.

## 빌드와 테스트

```sh
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

첫 configure가 JUCE 8.0.14를 내려받습니다. **빌드하면 VST3와 AU 번들이
`~/Library/Audio/Plug-Ins/`에 복사되고**, 그곳에 있던 이전 빌드를 덮어씁니다.

빌드가 번들을 설치한 뒤의 형식 검사:

```sh
pluginval --strictness-level 10 --validate "$HOME/Library/Audio/Plug-Ins/VST3/SEOUL DSP.vst3"
pluginval --strictness-level 10 --validate "$HOME/Library/Audio/Plug-Ins/Components/SEOUL DSP.component"
auval -v aumu Hwbl EONA
```

실제 에디터에서 스크린샷 다시 만들기:

```sh
./build/SeoulDSP_UISnapshot docs/seoul-dsp-ui.png 1120 760
```

오디오 품질 러너와 golden 파일 규칙은
[docs/quality/README.md](docs/quality/README.md)에 있습니다.

## 검증

2026-12-27 소스 상태를 macOS 15.8.3에서 확인한 결과입니다.

| 검사 | 결과 |
| --- | --- |
| 클린 Release 빌드 (Ninja, Universal 2 `arm64` + `x86_64`) | 통과 |
| `ctest` | **통과**, 19개 중 19개 통과 (`InitPatch`: -17.9 LUFS, 피크 -7.1 dBFS; `FactoryPreset`: 12개 프리셋 전부 통과; `ProcessorQuality`: CC1 모듈레이션 휠·Channel Pressure·Polyphonic Aftertouch 검증 포함) |
| pluginval 1.0.4, strictness 10, VST3 | 통과 (exit 0) |
| pluginval 1.0.4, strictness 10, AU | 통과 (exit 0) |
| `auval -v aumu Hwbl EONA` | 통과 (`AU VALIDATION SUCCEEDED`, exit 0) |
| `CpuBench` (Release, Normal, 24 dB/oct) | `solo-unison8`: 53.07 ms (실시간 37.7배); `dense16-unison8`: 700.76 ms (실시간 2.85배) |
| DAW 세션 및 청취 | 이 리비전에서 테스트하지 않음 |

이전 호스트 기록은 `docs/quality/`에 있으며, 이전 바이너리에 대한 기록입니다.

## 알려진 한계

- 오디오 임포트는 JUCE와 macOS가 디코드할 수 있는 형식을 읽습니다. 파일 선택기는 모든
  파일을 받고, 읽을 수 있는지는 디코더가 결정합니다.
- 프리셋 파일은 파라미터, 편집된 웨이브테이블, MIDI CC 할당을 저장합니다. A/B
  스냅샷은 저장하지 않습니다.
- 새추레이션 품질 `High (deprecated)`는 이전 세션을 위해 남겨 뒀으며 `Normal`과 같은
  소리입니다.
- 필터는 아날로그 회로에 맞춰 보정한 모델이 아닙니다.
- 이 리비전은 청취 테스트나 DAW 세션 테스트를 하지 않았습니다.
- 빌드는 Apple Developer ID로 서명하거나 공증하지 않았습니다.

## 저장소 지도

- `Source/`: 플러그인, 에디터, DSP
- `Tests/`: CTest 스위트
- `Tools/`: UI 스냅샷, CPU 벤치마크, 디자인 가이드 생성기
- `third_party/eon_dsp/`: 벤더된 DSP 헤더 (MIT 라이선스).
  [PROVENANCE.md](third_party/eon_dsp/PROVENANCE.md)와
  [LICENSE](third_party/eon_dsp/LICENSE) 참고

## 라이선스

SEOUL DSP는 **GNU Affero General Public License v3.0 (AGPL-3.0)**으로 배포됩니다.
[LICENSE](LICENSE)를 참고하세요.

벤더된 `third_party/eon_dsp` 헤더는 **MIT 라이선스**(`Copyright (c) 2026 EON Audio`)로
배포됩니다. [third_party/eon_dsp/LICENSE](third_party/eon_dsp/LICENSE)를 참고하세요.

JUCE 8은 AGPLv3와 상용 JUCE 라이선스의 이중 라이선스이므로, AGPL-3.0 배포는
JUCE 8의 오픈소스 조건을 충족합니다. `melatonin_inspector`는 configure 때 내려받으며
Debug 빌드에만 링크됩니다.
