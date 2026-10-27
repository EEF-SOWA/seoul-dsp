# SEOUL DSP Plan D — 상용급 웨이브테이블 신스 로드맵

> **For agentic workers:** 각 태스크는 RED -> GREEN 순서로 진행하고, 태스크 단위로 커밋한다. 이 문서의 수치는 전부 **목표값**이다. 측정 결과가 아니다.

**작성일:** 2026-10-27
**상태:** PLAN (구현 0%)
**언어:** 한국어 (코드·경로·식별자는 원문)
**작성 방식:** 리드 리뷰(10점 만점에 4점) 뒤에 전문 에이전트 4명이 저장소를 읽기 전용으로 검토했다. sound-designer, mod-architect, ux-lead, qa-lead다. 리드가 그 결과를 하나로 합쳤다.

## 1. 목표

"Serum/Vital 옆에 놓아도 프로듀서가 먼저 손이 가는 신스"를 만든다. 개발 난이도는 판단 기준에서 뺀다. 판단 기준은 두 가지다.

1. 첫 노트 3초 안에 듣는 사람을 붙잡는 소리
2. 모든 품질 주장을 증거로 방어할 수 있는 상태

## 2. 기준선 (2026-10-27 확인)

### 소리
* 기본 패치 C4의 스펙트럼 무게중심은 364 Hz, `rich-saw-chromatic`은 187 Hz다. Serum과 Vital은 약 1420 Hz다(d1).
* 오실레이터 3개가 **웨이브테이블 하나(16프레임)를 공유한다**(`Source/PluginProcessor.h:63-72`). 그래서 세 오실레이터는 같은 프레임 위에서 포지션만 다르게 고를 수 있다.
* `FactoryPreset` 구조체(`Source/PluginProcessor.cpp:27-38`)에는 유니슨, 디튠, LFO, FX, 글라이드 필드가 없다. 팩토리 사운드가 얇은 직접적인 원인이다.
* 팩토리 프리셋은 11개다. RMS가 −21 dBFS에서 −47 dBFS까지 26 dB나 벌어져 있다(d3).

### 모듈레이션과 입력
* LFO는 2개뿐이고, 목적지는 `Pitch / Cutoff / Wavetable` 중 하나만 고를 수 있다.
* LFO 처리가 `SynthVoice.cpp:10, :419`에 하드코딩돼 있다.
* `controllerMoved()`는 비어 있는 스텁이다. 모드휠, 애프터터치, MPE가 없다.

### FX와 UI
* FX는 width, delay, FDN reverb 세 가지다.
* 오실레이터와 필터 노브 16개가 한 줄에 몰려 있다. 엔벨로프 노브가 화면에서 가장 크다. UI 타입은 90종인데 프리셋은 11개다.

### QA 하네스
* `fixtureFromVar`(`Tests/AudioQuality/AudioQualityRunner.cpp:82-107`)는 `preset`과 파라미터 필드를 **읽지 않는다**. 결과적으로 똑같은 오디오를 렌더하는 클러스터가 4개 생긴다.
  * `a868e9ef`: unison-1/2/4/8, drift-*, pulse-*, state-restore. 11개 픽스처가 같은 오디오다.
  * `bd7adde3`: delay-impulse, reverb-impulse, combined-effects
  * `963934a7`(무음): silence, chord-32, stress-128. chord-32와 stress-128은 `midi: []`다.
  * `54cd5d43`: single-note-60-clean, transient-1s
* `Tests/AudioQuality/golden/manifest.json`은 `"goldens": []`다. 블라인드 청취 결과는 기록된 것이 없다.

### 라이선스
* 라이선스가 정해지지 않았다(`third_party/eon_dsp/PROVENANCE.md`). 오디오 품질과 상관없이 상용 출시를 막는 요인이다.

## 3. 우선순위 원칙

1. **측정이 거짓말을 하지 않게 만든다.** QA 픽스처를 고치는 일이 첫 단계다. 지금은 어떤 개선을 해도 증명할 수 없다.
2. **소리 > 모듈레이션 > 프리셋 > UI 장식.** 스킨 작업은 프리셋 150개를 채우기 전까지 동결한다.
3. **기존 세션 호환.** 상태 스키마를 v4로 올린다. 그래도 v1~v3 세션과 팩토리 프리셋은 null −120 dBFS 이하로 같은 소리가 나야 한다. 기존 파라미터 ID는 숨김 레거시로 남겨 둔다.
4. **RT 안전.** 오디오 스레드에서는 할당, 락, 문자열 조회를 하지 않는다. 상태 교체는 불변 스냅샷과 atomic 포인터 스왑으로 한다.

## 4. 단계

### Phase 0 — 측정 정상화와 빠른 개선 (P0)

| ID | 작업 | 파일 | 합격 기준 |
|---|---|---|---|
| D0-1 | 매니페스트 스키마 v2: `preset`, `parameters`, `automation`을 APVTS에 적용한다. 알 수 없는 ID나 범위 밖 값이 들어오면 exit 2 | `Tests/AudioQuality/AudioQualityRunner.cpp`, `AudioQualityTypes.h`, `Fixtures.h`, `fixture-manifest.json` | 모든 픽스처가 이름에 맞는 설정을 실제로 적용한다. chord-32는 노트 32개, stress-128은 노트 128개 |
| D0-2 | `fixtureStateHash`에 적용 후 APVTS 상태를 포함한다 | 같음 | 파라미터가 바뀌면 해시도 바뀐다 |
| D0-3 | `FixtureDistinctnessTests`: 이름이 다른 픽스처의 PCM이 같거나 null이 −120 dBFS 이하면 실패. `silence`가 아닌데 peak가 −90 dBFS 미만이면 실패 | `Tests/AudioQuality/FixtureDistinctnessTests.cpp` | 현재 매니페스트는 **FAIL**, v2는 PASS |
| D0-4 | 블록 크기 불변성 확인 | 러너 | bs64/128/512 잔차 −100 dBFS 이하 |
| D0-5 | golden 정책: 태그된 macOS arm64 Release 빌드로 생성한다. 승격은 별도 PR로 하고 청취 노트를 붙인다. Linux CI는 지표 허용오차로 비교한다 | `docs/quality/README.md`, `golden/manifest.json` | golden 1세트 커밋, CI 통과 |
| D0-6 | 새 Init 패치: 오실레이터 하나, 톱니에 가까운 프레임, 필터 개방, Q 0.707, 앰프 5 ms/0/1.0/50 ms. 기존 기본값은 "Legacy Init" 프리셋으로 보존한다 | `Source/PluginProcessor.cpp` (v4 게이트) | C4 무게중심 1000~1600 Hz, H2~H16이 1/h 기울기 ±3 dB 안, −18 ±1 LUFS, 노트 온·오프 클릭 없음 |
| D0-7 | 라이선스 결정 | `third_party/eon_dsp/PROVENANCE.md` | 사람의 결정이 필요하다. 에이전트는 라이선스 파일을 임의로 추가하지 않는다 |

### Phase 1 — 엔진 골격 (P0)

| ID | 작업 | 합격 기준 |
|---|---|---|
| D1-1 | 오실레이터마다 독립 테이블, 프레임 수 1~256, mip 레벨 길이 `max(64, 4*cap)`. 교체할 때만 예비 슬롯을 하나 둔다 | 256프레임 ×3 오실레이터 피크 약 26 MB(목표 40 MB 이하). 오디오 스레드 할당 0. C8 톱니 스윕 alias −90 dBFS 이하. 16프레임 대비 CPU +5% 이내. v3 세션 bit-identical |
| D1-2 | 로드 시점 spectral morph 옵션(오프라인 FFT로 중간 프레임 4배 생성) | 포지션 0→1을 1초에 스윕해도 −60 dB를 넘는 계단·클릭 없음 |
| D1-3 | 모드 엔진 골격 `Source/Mod/`: `ModMatrix`, `ModSources`, `ModDestinations`. 64슬롯 {source, dest, amount, bipolar, curve, aux, stereo, bypass} | `Tests/Mod/ModMatrixTests.cpp`, 순환 거부 테스트 |
| D1-4 | 상태 v4: 슬롯 구성은 `MODMATRIX` ValueTree에 둔다. 슬롯 amount만 APVTS `modAmt01..64`로 호스트 자동화를 허용한다. `macro1..8`. v3 이하의 LFO는 LFO1/LFO2와 슬롯으로 변환한다 | d3 팩토리 전 프리셋 null −120 dBFS 이하. v1~v4 왕복. pluginval strictness 10 |
| D1-5 | RT 규칙: 파라미터 조회를 prepare()에서 인덱스로 해석해 둔다. 모듈레이션은 16샘플 제어율로 돌리고 사이를 선형 보간한다. 피치·앰프는 샘플마다 보간한다 | `Tests/Realtime/NoAllocTests.cpp`: 60초 렌더 동안 할당 0. ASan/TSan 깨끗 |
| D1-6 | CPU 게이트 | 모듈레이션 없는 dense16 ≥2.5x RT(회귀 3% 이내). 슬롯 8개 + LFO 4개 + 엔벨로프 3개 상태 ≥2.3x RT. CpuBench에 `mod8`/`mod64`/`mpe16` 케이스 추가 |

### Phase 2 — 소리의 무기 (P0/P1)

* **D2-1 모드 소스(P0)**
  * LFO 1~8: 그릴 수 있는 모양, 템포 싱크, 딜레이·페이드, 슬루
  * 엔벨로프 1~3: DAHDSR
  * 그 밖의 소스: 벨로시티, 릴리스 벨로시티, 키트랙, 모드휠, 애프터터치(채널·폴리), MPE, 매크로 8개, S&H 랜덤
  * 합격: 싱크 LFO가 10분 동안 PPQ와 1샘플 이내로 맞는다. 컷오프 스윕의 샘플 단위 최대 변화가 1e-3 미만이다.
* **D2-2 Warp, 서브, 노이즈(P0)** — `Source/DSP/OscWarp.h`
  * P0 모드: Sync, FM/PM/RM(다른 오실레이터에서), PWM, Bend. P1 모드: Mirror, Remap, PD, Quantize.
  * 서브 −1/−2 옥타브. 노이즈 white/pink/brown과 샘플 노이즈.
  * 합격: C7에서 Sync/FM 최대치일 때 alias −70 dBFS 이하. WarpAmt=0이면 바이패스와 bit-identical. pink 기울기 −3 dB/oct ±0.5.
* **D2-3 팩토리 웨이브테이블 라이브러리(P0 콘텐츠)**
  * 150~200개를 12개 카테고리로 나누고 카테고리마다 8개 이상 둔다.
  * `Tools/TableForge.cpp`로 시드 기반 재현 생성한다. 출력은 바이트 단위로 안정적이어야 한다.
  * 합격: 라이브러리 C4 무게중심 중앙값 900~1800 Hz, 테이블 로드 30 ms 미만.
* **D2-4 리신스 임포트(P1)**
  * YIN 피치 검출, 주기 동기 슬라이싱, N프레임 변환.
  * 녹음 원본은 출처를 문서화한 것만 쓴다.

### Phase 3 — FX와 UI 셸 (P0/P1)

* **D3-1 FX 체인(P1)** — `Source/FX/`
  * 모듈: 코러스, 디스토션(tanh/hard/tube/foldback/bitcrush, 기존 ADAA와 오버샘플링 재사용), 플랜저·페이저, 3밴드 EQ와 LP/HP, 컴프레서(OTT형 멀티밴드는 P2), 필터 FX. 딜레이에 템포 싱크와 핑퐁을 더한다.
  * 슬롯 10개, 순서 재배치 시 10 ms 크로스페이드.
  * 합격: 무작위 스왑 1000회에서 불연속 −60 dBFS 미만. EQ가 해석해 대비 ±0.1 dB. 레거시 프리셋 null.
* **D3-2 UI 셸(P0)** — `Source/UI/`
  * 섹션 컴포넌트: OscSection, FilterSection, ModSection, FxRack, TopBar
  * 레이아웃: 1200×800 기준, 75~200% 스케일
  * 노브 3단계: hero 64 / primary 44 / secondary 30 px. hero는 WT 포지션과 컷오프다.
  * 엔벨로프는 ADSR 곡선과 작은 노브로 바꾸고, 스카이라인은 컨트롤 뒤에서 뺀다.
  * 합격: 100%에서 한 줄에 노브 8개 이하, hero 면적이 secondary의 2배 이상. 스냅샷 테스트로 단계 크기를 확인한다.
* **D3-3 웨이브테이블 뷰(P0 표시, P1 편집)**
  * 3D/2D 뷰, 모듈레이션된 포지션의 라이브 플레이헤드(atomic), warp 곡선 표시, 하모닉 막대 dB 스케일
  * 합격: 33 ms 안에 반영, 캐시 재그리기 2 ms 미만
* **D3-4 드래그 모듈레이션(P0)과 매트릭스 탭(P1)**
  * 소스 타일을 노브에 드롭하면 슬롯이 생긴다. 깊이 링과 라이브 값 점을 표시한다.
  * 합격: 2제스처 안에 생성, 링 64개를 60 fps로 그림, undo 지원
* **D3-5 스킨 정리(P0 결정)**
  * 90종을 6종으로 줄인다: Neon Han 기본, 색각 이상 안전 스킨 포함. 레거시 값은 가장 가까운 스킨으로 매핑한다.
  * 합격: 텍스트 대비 4.5:1 이상, 모드 색 ΔE 20 이상
* **D3-6 성능과 접근성(P0)**
  * VBlank 단일 UI 클럭, 라벨 최소 10 px, VoiceOver, 키보드 조작
  * 합격: 200%에서 페인트 8 ms 이하, 유휴 시 CPU 3% 미만, 다시 그리기 0

### Phase 4 — 콘텐츠와 출시 증거 (P0/P1/P2)

* **D4-1 프리셋 포맷과 브라우저(P0/P1)**
  * 프리셋을 C++ 밖 `Resources/Presets/*.seoulpreset`으로 옮긴다. 전체 상태, 테이블 참조, 메타데이터를 담는다.
  * `PresetManager`, 검색·태그·즐겨찾기, 화살표 키 오디션, A/B 복사
  * 합격: 프리셋 2000개에서 검색 50 ms 미만
* **D4-2 프리셋 뱅크(P0 30개 품질 기준, 그 뒤 150개)**
  * 카테고리: Bass 50, Lead 45, Pad 45, Keys 25, Pluck 30, Arp 20, Chord 15, Atmos 25, FX 25, Perc 20
  * 작업자: 내부 제작(외부 섭외 보류). AI나 PRNG는 초안 시드에만 쓴다.
  * 프리셋마다 매크로나 모드 타깃을 2개 이상 연결한다.
* **D4-3 라우드니스 게이트(P1)**
  * `FactoryPresetTests` 확장. C3를 2초 홀드(패드는 C3+G3+C4).
  * integrated −14 LUFS ±1 LU, true-peak −1 dBTP 이하. FX 카테고리는 integrated 목표에서 제외하고 true-peak만 지킨다.
  * 오디션 재생 시 저장된 LUFS로 게인을 보정한다(끌 수 있음).
  * 지금의 26 dB 편차는 이 게이트에서 FAIL이다.
* **D4-4 추가 게이트(P1)**
  * alias/비조화 에너지: 44.1/48/96 kHz에서 −80 dB 이하
  * CPU per-voice 예산
  * 디노멀: 30초 테일 동안 subnormal 0
  * 모드 매트릭스를 포함한 상태 왕복
  * 퍼징한 상태 블롭에서 크래시가 나지 않음
* **D4-5 호스트 매트릭스(P1)**
  * pluginval strictness 10(VST3/AU, 시드 3개), `auval`
  * Ableton 12, Logic 11, Reaper 7, Bitwig 5 스모크
  * 각 결과 행에 바이너리 SHA-256을 기록한다. 해시가 오래된 행은 무효다.
* **D4-6 블라인드 청취(P2)**
  * 패치 쌍 6개 이상, ±0.2 LU 정합, 청취자 12명 이상(프로듀서 6명 이상), ABX 16회와 MUSHRA
  * "동급" 주장은 비열등성(마진 5점, 95% CI)으로만 한다.
  * 가설은 `docs/quality/b9-blind-results.md`에 사전 등록한다.

## 5. 출시 판정 (전부 충족해야 한다)

1. D0 게이트 전부 PASS. golden이 커밋되어 있다.
2. (판매 보류 결정으로 제외) 배포 직전 라이선스 확정.
3. 프리셋 150개 이상이 라우드니스 게이트 100% 통과
4. Warp/서브/노이즈, 모드 매트릭스, 매크로 동작
5. 호스트 매트릭스 4개 DAW에서 현재 바이너리 해시로 PASS
6. 블라인드 청취에서 6개 카테고리 중 4개 이상 비열등

## 6. 결정 사항 (2026-10-27 확정)

* **판매·라이선스: 보류.** 당장 팔지 않는다. D0-7과 출시 판정 2번은 이번 범위에서 제외한다. 다만 배포하는 순간 `third_party/eon_dsp/PROVENANCE.md`의 미정 상태가 다시 막으므로, 배포 전에 반드시 결정한다. 에이전트는 라이선스 파일을 임의로 추가하지 않는다.
* **외부 사운드 디자이너: 건너뛴다.** D4-2의 프리셋 뱅크는 내부에서 만든다. 우선 150개가 아니라 **30개**를 품질 기준으로 먼저 채우고, 카테고리 커버리지(Bass/Lead/Pad/Keys/Pluck/Arp/Atmos/FX)를 확인한 뒤 확장한다.
* **스킨 90종 → 6종 축소: 승인.** 기존 세션 값은 가장 가까운 스킨으로 매핑한다.
* **프리셋 라우드니스 목표: −14 LUFS.** integrated −14 LUFS ±1 LU, true-peak −1 dBTP 이하.

## 7. 주요 위험

* sync/FM의 앨리어싱, 템포 싱크 고속 LFO가 제어율에서 계단처럼 들리는 문제. 슬롯별 audio-rate 플래그로 막는다.
* 음성 간 SIMD가 `juce::Synthesiser`의 음성별 렌더 구조와 충돌할 수 있다. 막히면 스칼라 제어율로 되돌린다.
* v4 마이그레이션 중 null 드리프트. 계산 순서를 그대로 유지한다.
* 공유 CI의 CPU 게이트가 불안정할 수 있다. 전용 Mac에서만 `perf` 라벨로 돌린다.
* 콘텐츠 제작 비용과 기간이 가장 큰 일정 위험이다.
