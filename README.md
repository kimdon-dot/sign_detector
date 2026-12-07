# sign_detector

**카메라로 속도제한 표지판을 인식해, 확정된 제한속도를 CAN으로 보내는 Raspberry Pi 임베디드 소프트웨어**

![MATLAB](https://img.shields.io/badge/MATLAB%20%2F%20Simulink-R2026b-orange)
![Target](https://img.shields.io/badge/Target-Raspberry%20Pi-c51a4a)
![Model](https://img.shields.io/badge/Detector-YOLO26n%20(NCNN)-blue)
![Tests](https://img.shields.io/badge/Tests-MIL%2039%20%2B%20HIL%207-brightgreen)

- 30 / 60 / 90 / 120 km/h 표지판을 YOLO26n(NCNN)으로 인식하고, 최근 5프레임 다수결로 확정합니다.
- 확정된 제한속도를 **0.1초마다** CAN(ID `0x100`)으로 보냅니다. 인식이 느려지거나 CAN이 고장 나도 주기는 지켜집니다.
- 요구사항 → 모델 설계 → MIL 테스트 → CI(Process Advisor) → 코드 생성 → Pi 빌드 → HIL 테스트를 Process Advisor 파이프라인 하나로 진행합니다.
- Pi에서 도는 실행 파일은 `pi_app/`입니다. 확정 · CAN 로직은 모델에서 생성한 C++를 그대로 쓰고, 카메라 · 추론 · 스레드 · CAN 송신은 C++로 직접 작성했습니다. Pi에서는 MATLAB 없이 NCNN 모델 파일과 이 폴더만으로 빌드합니다.

## HIL 결과 요약

Raspberry Pi에서 실제로 실행하고 can1에서 CAN 송신을 기록해 측정한 값입니다. HIL 7개 모두 통과.

| 항목 | 요구사항 | pi_app (2026-12-07) | 예전 Simulink 배포 (2026-11-10) |
|---|---|---|---|
| CAN 송신 주기 | 100 ms ± 10 ms | 평균 **100.0 ms** (99.6 ~ 103.4 ms), CPU 4코어 부하 중 96.1 ~ 104.0 ms | 평균 100.0 ms (98.2 ~ 101.7 ms), 부하 중 최대 105.1 ms |
| 처리 속도 | 평균 15 FPS 이상 | **19.3 ~ 19.7 FPS** (추론 1회 51 ms) | 19 FPS (추론 1회 52 ms) |
| 60초 연속 송신 | 누락 없음 | 누락 **0** (600개) | 누락 0 |
| CAN 고장 후 복구 | 0.5 s 안에 재개 | 통과 (재시작 없이 자동 재개) | 0.15 s |
| 인식 정지 감지 | 1 s 이상 결과 없으면 송신 중지 | 통과 | 0.86 s 뒤 중지, 재개 0.23 s |
| 시작 상태 | 첫 결과 전 상태 0, 10 s 안에 결과 없으면 중지 | 통과 (상태 0 → 1, 모델이 없으면 중지) | 첫 프레임 1.2 s, 모델이 없으면 10 s 뒤 중지 |

pi_app의 "통과" 칸은 판정만 남기고 시각 값은 따로 뽑지 않았습니다 (`PA_Results/hil/hil_log.txt`, 원본 `cache/hil_results/`).

---

## 동작 방식

```mermaid
flowchart LR
    CAM["📷 Camera<br/>640x480"] -->|rgb| REC["unit_recognize<br/>YOLO26n (NCNN)<br/>신뢰도 0.5, 최고 1개<br/>화면 끝 박스 버림"]
    REC -->|"cls (ok일 때만)"| DEC["unit_decide<br/>5프레임 중 3개 이상이면 확정"]
    DEC -->|"limit, detected"| RT["Rate Transition<br/>0.05 s → 0.1 s"]
    REC -->|"ok → ready, last_t"| RT
    RT --> CANS["unit_can_sender<br/>alive counter · 고장 처리"]
    CANS --> TX["🔌 CAN Tx (can0)<br/>10 Hz, ID 0x100, 4 byte"]

    subgraph T1["추론 태스크 0.05 s · 코어 1~3"]
        CAM
        REC
        DEC
    end
    subgraph T2["CAN 태스크 0.1 s · 코어 0"]
        CANS
        TX
    end
```

| 모델 | 하는 일 | Pi에서 (pi_app) | 요구사항 |
|---|---|---|---|
| `unit_recognize` | 영상 1프레임 → 표지판 클래스. NCNN C++ 추론(`pi/ncnn/ncnn_infer.cpp`, `coder.ceval`, PC 시뮬레이션 전용) + 후처리(신뢰도 0.5, 최고 1개, 화면 끝에 닿은 박스는 버림) | `src/detector.cpp`, `src/postprocess.cpp` (손으로 옮김, 후처리는 블록 코드와 400개 케이스로 대조) | SWR-01, 21 |
| `unit_decide` | 최근 5프레임 중 같은 표지판이 3개 이상이면 확정하고, 다음 확정까지 유지 | `generated/unit_decide/` (**모델에서 생성**) | SWR-02, 03, 22 |
| `unit_can_sender` | CAN 메시지 구성, alive counter, 인식 정지 · 시작 대기 · CAN 고장 처리 | `generated/unit_can_sender/` (**모델에서 생성**) | SWR-04, 11, 31~34 |
| `sign_detector` | 최상위 모델. 위 세 모델을 참조하고 카메라 · 시계 · 태스크 주기를 연결 | `src/main.cpp` (두 스레드), `src/camera.cpp` (libcamera), `src/can_tx.cpp` (SocketCAN) | 전체 |

### 설계 포인트

- **두 개의 주기 태스크**: 모델은 기본 스텝 0.025 s, 추론 0.05 s, CAN 0.1 s. pi_app은 추론 스레드(새 카메라 프레임마다)와 CAN 스레드(0.1 s 절대 시각 타이머, 늦은 주기는 몰아서 보내지 않음)로 나눴습니다. 추론이 늦어져도 CAN 주기는 밀리지 않습니다 (SWR-04).
- **코어 분리**: 추론은 코어 1~3, CAN 송신은 코어 0 + SCHED_FIFO.
- **태스크 간 전달**: 추론 스텝이 끝날 때마다 최신 값 4개(제한속도 · 확정 여부 · 준비 · 마지막 결과 시각)를 한 묶음으로 넘기고, CAN 태스크는 그 묶음만 읽습니다. 모델은 Rate Transition(결정적 전달 끔), pi_app은 mutex로 보호한 공유 구조체입니다.
- **결과가 있는 프레임만 확정에 사용**: `unit_decide`는 추론이 성공한 프레임(`ok = 1`)에서만 실행됩니다 (`Decide_if_ok`). 결과가 1초 이상 끊기면 기록을 비우고 다시 셉니다 (SWR-02).
- **카메라 정지 감지**: pi_app은 libcamera가 새 프레임을 줄 때만 추론합니다. 0.15 s(추론 3주기) 동안 새 프레임이 없으면 결과 없음으로 처리하고, 카메라가 멈추면 2초마다 다시 엽니다. 1초 이어지면 인식 정지가 됩니다 (SWR-32).
- **시뮬레이션 입출력**: Camera와 CAN Tx는 Variant Subsystem이라 시뮬레이션에서는 포트 · 신호를 씁니다. 코드 생성 쪽 Pi 블록은 pi_app에서 쓰지 않습니다 (`gen_logic`이 CAN Tx를 빼고 생성).
- **모델 미리 읽기**: pi_app은 스레드를 시작하기 전에 NCNN 모델을 읽어 둬서 첫 추론이 송신 주기를 밀지 않습니다.

### CAN 메시지 (can0, 500 kbit/s, ID `0x100`, 4 byte)

| Byte | 내용 |
|---|---|
| 0 | 제한속도 km/h (0 = 모름, 30 / 60 / 90 / 120) |
| 1 | 확정 여부 (0 / 1) |
| 2 | alive counter (0 ~ 255, 송신할 때마다 1 증가) |
| 3 | 상태 (0 = 첫 인식 결과 전, 1 = 인식 동작 중) |

### 파라미터 (`models/sign_detector.sldd`)

| 이름 | 값 | 의미 |
|---|---|---|
| `INFER_PERIOD` | 0.05 s | 추론(카메라) 주기 |
| `CAN_PERIOD` | 0.1 s | CAN 송신 주기 (SWR-04) |
| `CONF_THRES` | 0.5 | 신뢰도 기준 (SWR-01) |
| `EDGE_PAD` | 8 px | 화면 끝 여백: 신뢰도 1등 박스가 화면 가장자리에서 이 거리 안에 닿으면 표지판 없음으로 봄 (SWR-01) |
| `VOTE_N`, `VOTE_K` | 5, 3 | 최근 N프레임 중 K개 이상이면 확정 (SWR-02) |
| `STALL_SEC` | 1 s | 이 시간 동안 새 결과가 없으면 인식 정지 (SWR-32) |
| `BOOT_SEC` | 10 s | 시작 후 이 시간 안에 첫 결과가 없으면 송신 중지 (SWR-34) |

---

## 빠른 시작

Pi 없이 PC에서 MIL 테스트까지 돌려 보는 순서입니다.

1. 저장소를 받습니다.
   ```bash
   git clone https://github.com/kimdon-dot/sign_detector.git
   ```
2. [Tencent/ncnn 릴리스 20261020](https://github.com/Tencent/ncnn/releases/tag/20261020)에서 PC용 NCNN을 받아 풉니다 (PC 시뮬레이션 · 코드 생성용, [폴더 구조](#폴더-구조) 참고). 경로는 `pi/ncnn/ncnn_sim_paths.m`이 OS에 맞게 고릅니다.
   - Windows: `ncnn-20261020-windows-vs2026.zip` → `cache/ncnn_win/`
   - Ubuntu 24.04: `ncnn-20261020-ubuntu-2404.zip` → `cache/ncnn_linux/` (OpenMP 런타임 `libgomp1` 필요, gcc와 같이 설치됨)
3. MATLAB R2026b에서 프로젝트를 엽니다. 시작 스크립트가 NCNN 모델 폴더(`cache/best_ncnn_model`)를 자동으로 설정합니다.
   ```matlab
   openProject('sign_detector.prj');
   ```
4. 테스트를 실행합니다.
   ```matlab
   sltest.testmanager.load('tests/unit_decide.mldatx');   % 또는 Test Manager에서 열기
   sltest.testmanager.run;
   ```
   엑셀에서 테스트 케이스를 바꿨으면 `make_unit_cases('tests/unit_decide.xlsx', 'tests/unit_decide.mldatx')`로 테스트 파일을 다시 만듭니다.

> `unit_decide`, `unit_can_sender`는 NCNN 없이도 돌아갑니다. `unit_recognize`와 최상위 `sign_detector` 테스트에는 2번이 필요합니다.
> `ncnn_infer.cpp`를 고쳤는데 시뮬레이션 결과가 그대로면 `cache/sign_detector/slprj/_slcc`를 지우고 다시 돌립니다 (예전에 빌드한 사용자 지정 코드를 계속 씀).

---

## 폴더 구조

```
sign_detector/
├── sign_detector.prj            MATLAB 프로젝트 (열면 pi/ncnn/set_ncnn_model_dir.m 자동 실행)
├── processmodel.m               Process Advisor 파이프라인 (CI 전체 단계 정의)
├── requirements/                요구사항 (requirements.slreqx)
├── models/                      Simulink 모델 4개 + 데이터 사전(.sldd), 구현 링크(~mdl.slmx)
├── checks/model_standards.json  Model Advisor 검사 목록
├── pi/ncnn/                     PC 시뮬레이션용 NCNN 추론 (unit_recognize가 coder.ceval로 부름)
│   ├── ncnn_infer.cpp/.h          추론 (모델 폴더: 환경 변수 NCNN_INFER_MODEL_DIR)
│   ├── ncnn_sim_paths.m           PC용 NCNN 경로 (Windows / Linux)
│   └── set_ncnn_model_dir.m       프로젝트를 열 때 모델 폴더 설정
├── pi_app/                      Pi에서 도는 C++ 실행 파일, MATLAB 없이 빌드 (pi_app/README.md)
│   ├── src/                       카메라(libcamera) · NCNN 추론 · 후처리 · 두 스레드 · SocketCAN
│   ├── generated/                 unit_decide, unit_can_sender 생성 코드   ← Git 포함
│   ├── codegen/                   gen_logic.m (generated/ 만들기), GeneratePiAppLogic.m (Process Advisor 태스크)
│   ├── tests/                     test_logic.cpp: 생성 코드 · 후처리를 MIL 기대값으로 확인 (cases/: export_cases.m)
│   └── build.sh                   Pi 빌드 (g++): test_logic → 일반 · HIL 실행 파일
├── tests/
│   ├── <모델>.xlsx                테스트 케이스 정의 (시트 1개 = 테스트 1개, 시각별 입력 · 기대값)
│   ├── <모델>.mldatx              Simulink Test 파일 (엑셀에서 생성)
│   ├── make_unit_cases.m          엑셀 → 테스트 파일 생성
│   ├── make_recognize_inputs.m    인식 테스트용 이미지 입력(.mat) 생성
│   ├── <모델>_inputs/             이미지 입력 (.mat, 시트별)
│   └── hil/
│       ├── HilTest.m              HIL 테스트 7개 (요구사항별 판정)
│       ├── hil.sh                 Pi에서 돌리는 HIL 시나리오 (HilTest가 올려서 실행)
│       ├── BuildPiApp.m           Process Advisor 태스크: pi_app을 Pi에 올려 빌드
│       └── RunHilTests.m          Process Advisor 태스크: HIL 테스트 실행
├── cache/
│   ├── best_ncnn_model/           학습된 YOLO26n NCNN 모델 (model.ncnn.param/.bin)   ← Git 포함
│   ├── dataset/raw/               인식 테스트용 샘플 이미지                           ← Git 포함
│   ├── hil_results/               HIL 측정 원본 (.mat, 테스트마다 생성)              ← Git 제외
│   ├── ncnn_linux/                Linux용 NCNN 라이브러리 (직접 받기)                 ← Git 제외
│   ├── ncnn_win/                  Windows용 NCNN 라이브러리 (직접 받기)               ← Git 제외
│   ├── pi_app_codegen/            gen_logic 작업 폴더 (자동 생성)                     ← Git 제외
│   └── sign_detector/             Simulink 캐시 · 코드 생성 · 빌드 결과 (자동 생성)    ← Git 제외
├── PA_Results/                  Process Advisor 결과 (자동 생성)                      ← Git 제외
└── resources/project/           MATLAB 프로젝트 메타데이터 (직접 수정하지 않음)
```

---

## 요구사항

| ID | 이름 | 요약 |
|---|---|---|
| SWR-01 | 인식 | 30/60/90/120 표지판을 실시간 인식. 신뢰도 0.5 이하는 버리고, 프레임당 최고 1개만 사용. 그 박스가 화면 끝 8픽셀 안에 닿으면(잘린 표지판) 표지판 없음 |
| SWR-02 | 확정 | 최근 5프레임 중 같은 표지판 3개 이상이면 확정. 인식 정지 때 기록 초기화 |
| SWR-03 | 제한속도 유지 | 다음 확정까지 유지. 시작 시 0(모름) |
| SWR-04 | CAN 송신 | 0.1 s ±10 ms 주기. 추론 주기와 독립 |
| SWR-11 | CAN 메시지 | can0 500 kbit/s, ID 0x100, 4 byte: 제한속도 · 확정 여부 · alive · 상태 |
| SWR-21 | 처리 속도 | 결과 간격 0.2 s 이하, 연속 10 s 구간 평균 15 FPS 이상 |
| SWR-22 | 응답 시간 | 처음 인식부터 0.5 s 안에 확정(시작 직후 · 정지 해제 직후 0.8 s), 다음 송신에 반영 |
| SWR-31 | 생존 확인 | alive counter. 송신 실패 주기에도 증가, 송신하지 않는 주기에는 증가하지 않음 |
| SWR-32 | 인식 정지 | 1 s 이상 새 결과가 없으면 송신 중지, 새 결과가 나오면 재개 |
| SWR-33 | 고장 시 동작 | CAN 고장에도 인식 계속. can0 복구 시 재시작 없이 0.5 s 안에 재개 |
| SWR-34 | 시작 상태 | 첫 결과 전에는 상태 0으로 송신. 10 s 안에 결과가 없으면 송신 중지 |
| SWR-35 | 운영 조건 | (정보) can0을 500 kbit/s로 올려 두고, 버스에 ACK하는 수신 노드가 있어야 함 |

---

## 검증

### 단계

| 단계 | 내용 | 도구 |
|---|---|---|
| 정적 검사 | Model Advisor(HISM 기반, `checks/model_standards.json`), 유지보수성 메트릭, 클론 탐지 | Simulink Check |
| MIL 단위 | 모델별 베이스라인 테스트. 엑셀 시트 하나가 테스트 하나: unit_decide 25, unit_can_sender 7, unit_recognize 5 | Simulink Test |
| MIL 통합 | 최상위 모델로 사진 입력 → CAN 출력까지 2개 | Simulink Test |
| 커버리지 · 테스트 메트릭 | 테스트 결과 병합, 요구사항 기반 테스트 메트릭 | Simulink Coverage, Simulink Check |
| 코드 생성 · 코드 검사 | `unit_decide`, `unit_can_sender` 코드 생성(ERT, C++) + Bug Finder · Code Prover | Embedded Coder, Polyspace |
| pi_app 로직 생성 | 같은 두 모델을 Pi 보드 설정 없이 C++로 생성(`gen_logic`), MIL 케이스를 CSV로 내보냄(`export_cases`) | Embedded Coder |
| Pi 빌드 | pi_app 소스를 Pi에 올려 g++로 빌드. 먼저 `test_logic`으로 생성 코드(MIL 기대값 32개) · 후처리(400개)를 오차 0으로 확인 | g++ (Pi) |
| HIL | Pi에서 실제로 실행하고 can1에서 송신을 기록해 판정, 7개 | MATLAB Unit Test |

모든 단계는 `processmodel.m`의 Process Advisor 파이프라인 하나로 묶여 있고, 입력이 바뀐 태스크만 다시 실행됩니다. 요구사항마다 구현 위치(Implement)와 검증 테스트(Verify)를 Requirements Toolbox 링크로 연결했습니다.

### HIL 구성

```
 Raspberry Pi
   sign_detector_app ──▶ can0 ═══ 선 ═══ can1 ──▶ candump -t a (수신 기록)
   시나리오(tests/hil/hil.sh): CPU 부하, can0 down/up, 모델 파일 숨김, 인식 정지 파일
```

- Pi에서 할 일은 `hil.sh`에, 판정은 `HilTest.m`에 나눠 두었습니다. HilTest가 시작할 때 `hil.sh`를 Pi의 `~/sign_detector_project/`에 올리고, 테스트마다 시나리오 하나를 통째로 실행합니다. 스크립트는 판정에 쓸 시각 · 값을 `@이름 값` 줄로(예: `@canDown 1794208619.19`), can1 기록은 candump 줄 그대로 출력합니다.
- Pi에서 직접 돌려 볼 수도 있습니다: `bash ~/sign_detector_project/hil.sh stall`
- 실행 파일은 `~/sign_detector_app/build-hil/sign_detector_app` (`BuildPiApp`가 빌드한 HIL 빌드)입니다. 다른 파일로 시험하려면 PC에서 `setenv('SIGN_DETECTOR_ELF', …)`.

- 시각은 모두 Pi 시계로 잽니다(`candump -t a`, `date +%s.%N`). 네트워크 지연이 섞이지 않습니다.
- 처리 속도와 인식 정지는 `pi_app/src/detector.cpp`의 기능을 씁니다: 5초마다 FPS 로그, `/tmp/stall_infer`가 있는 동안 결과 안 냄.
- 인식 정지 기능은 HIL 빌드(`build-hil/`, `-DSIGN_DETECTOR_HIL`)에만 들어갑니다. 일반 빌드(`build-gcc/`)에는 없어서 그 실행 파일로는 `stallStopsSending`이 실패합니다.

### 요구사항별 검증

| ID | 구현 위치 | MIL 테스트 | HIL 테스트 |
|---|---|---|---|
| SWR-01 | `unit_recognize/Subsystem` | 7 | – |
| SWR-02 | `unit_decide/Fcn`, `sign_detector/Decide_if_ok` | 18 | – |
| SWR-03 | `unit_decide/Fcn` | 2 | – |
| SWR-04 | `sign_detector/Rate Transition`, `unit_can_sender/Fcn` · pi_app `src/main.cpp`, `src/can_tx.cpp` | 5 | `normalOperation`, `periodUnderCpuLoad` |
| SWR-11 | `unit_can_sender/Fcn` · pi_app `src/can_tx.cpp` | 4 | `normalOperation` |
| SWR-21 | `unit_recognize/Subsystem/Infer` · pi_app `src/detector.cpp` ※ | – | `processingRate` |
| SWR-22 | `sign_detector/Rate Transition`, `unit_decide/Fcn` | 7 | – (미측정) |
| SWR-31 | `unit_can_sender/Fcn` | 4 | `normalOperation`, `canFailureKeepsRunning`, `stallStopsSending` |
| SWR-32 | `sign_detector/Infer_status`, `unit_can_sender/Fcn` | 1 | `stallStopsSending` |
| SWR-33 | `unit_can_sender/Fcn` · pi_app `src/can_tx.cpp` | 1 | `canFailureKeepsRunning` |
| SWR-34 | `sign_detector/Infer_status`, `unit_can_sender/Fcn` | 3 | `bootStatus`, `noModelStopsAfterBootTimeout` |

실측값은 맨 위 [HIL 결과 요약](#hil-결과-요약)에 있습니다. MIL 테스트 수는 Verify 링크 수라 합계가 39보다 큽니다.<br/>
※ SWR-21은 Implement 링크가 아직 없습니다. Requirements Toolbox의 Implement 링크는 모델 블록만 가리킵니다 (SWR-04 · 11 · 33은 아직 쓰지 않는 `CAN Tx/Pi CAN` 블록에 걸려 있음). pi_app 파일은 표에만 적었습니다.

### HIL에서 찾아 고친 문제

| 증상 | 원인 | 조치 | 결과 |
|---|---|---|---|
| 시작 직후 CAN 간격 150~366 ms | 첫 추론 안에서 NCNN 모델 파일을 읽느라 태스크가 밀림 | 모델 초기화에서 미리 읽기(`ncnn_infer_preload`) | 시작 직후도 100 ms |
| CAN 평균 간격 105 ms | 기본 스텝이 추론 주기(0.05 s)라 추론이 넘치면 CAN도 밀림 | 기본 스텝 0.025 s, CAN을 독립 하위 주기 태스크로 | 평균 100.0 ms |
| CAN 고장 후 재개 동작이 요구사항과 다름 | 요구사항은 "재시작까지 정지", 실제 Pi CAN 블록은 can0 복구 시 자동 재개 | 실측에 맞춰 SWR-33 수정 (근거를 Rationale에 기록) | 0.15 s 뒤 재개 |
| C++만 고친 뒤 배포해도 Pi에 예전 코드 | Simulink 증분 빌드가 외부 C++ 변경을 알아채지 못함 | 당시 배포 태스크가 참조 모델까지 강제 재빌드 → 지금은 pi_app으로 대체 | – |
| (pi_app) 시작 직후 첫 CAN 간격 81.7 ms | 첫 송신 때 소켓을 여느라 그 사이 타이머가 이미 흘러감 | 타이머 시작 전에 `CanTx::open()` | 99.59 ~ 100.44 ms |

위 네 줄 중 처음 세 줄은 Simulink에서 Pi로 배포하던 때 찾은 문제입니다.

---

## 실행 방법

### 준비

**PC**: MATLAB R2026b (Simulink, Embedded Coder, Simulink Test, Simulink Coverage, Simulink Check, Requirements Toolbox, Polyspace) + [빠른 시작](#빠른-시작)의 NCNN. Raspberry Pi Blockset은 Pi 배포에는 쓰지 않지만, 모델에 Pi 블록(코드 생성 variant) · 보드 설정이 남아 있어 모델을 열 때 필요합니다.

**Raspberry Pi** (Raspberry Pi OS, Debian 13) — Pi 빌드 · HIL에만 필요
- g++, pkg-config, `libcamera-dev`, NCNN `/usr/local/lib/libncnn.a` · `/usr/local/include/ncnn/`
- `cache/best_ncnn_model/`을 `/home/pi/sign_detector_project/best_ncnn_model/`로 복사
- can0(송신) ↔ can1(수신)을 선으로 연결
- PC에서 `ssh pi` · `scp`가 비밀번호 없이 접속 (pi_app 업로드 · 빌드, HIL 스크립트 실행용). Windows에서는 Windows OpenSSH 설정(`%USERPROFILE%\.ssh\config`의 `Host pi`)을 씀

### 전체 파이프라인 (Process Advisor)

```matlab
processAdvisorWindow                              % 앱에서 Run All
runprocess('GenerateJUnitForProcess', true);      % 또는 CI에서
```

결과는 `PA_Results/`에 남습니다(pi_app 로직 생성: `PA_Results/pi_app/`, Pi 빌드 · HIL: `PA_Results/hil/`, 측정 원본: `cache/hil_results/`). Pi 없이 돌리려면 `processmodel.m`에서 `includeHilTasks = false` (로직 생성은 그대로 돎).

Pi 쪽 순서: `GeneratePiAppLogic`(모델 · 데이터 사전 · 엑셀 케이스가 바뀌면 `gen_logic` + `export_cases`) → `BuildPiApp`(pi_app 소스가 바뀌면 Pi에 올려 `build.sh`) → `RunHilTests`.

### HIL만 따로

```matlab
results = runtests('HilTest', 'Tag', 'basic');   % Pi 설정을 바꾸지 않는 5개 (약 4분)
results = runtests('HilTest');                    % 고장 시나리오 포함 7개 (약 5분)
results = runtests('HilTest/bootStatus');         % 테스트 하나만
```

`fault` 태그 테스트는 Pi 설정(can0, 모델 폴더 이름)을 잠깐 바꿨다가 되돌립니다.

### MATLAB 없이 Pi에서 (pi_app)

NCNN 모델 파일과 `pi_app/`만으로 Pi에서 빌드하고 실행합니다 (`BuildPiApp`가 하는 일과 같음).

```bash
# Pi (pi_app 폴더를 ~/sign_detector_app으로 복사한 뒤)
cd ~/sign_detector_app && bash build.sh          # test_logic 실행 → build-gcc/, build-hil/
sudo ./build-gcc/sign_detector_app
```

`cmake`가 있으면 `CMakeLists.txt`로도 빌드할 수 있습니다. MATLAB은 로직을 바꿨을 때 `gen_logic` · `export_cases`로 `pi_app/generated/` · `pi_app/tests/cases/`를 다시 만들 때만 씁니다. 자세한 내용은 [pi_app/README.md](pi_app/README.md)에 있습니다.

---

## 알려진 제약

- **SWR-22 미측정**: 정해진 표지판 영상을 Pi 카메라에 넣을 방법이 없어 응답 시간은 시뮬레이션으로만 검증했습니다.
- **발열**: 냉각 없이 4코어 부하 60 s면 86.7 °C, 클럭 1500 MHz, 처리 속도 18.8 → 16.8 FPS. 오래 운용하려면 쿨러가 필요합니다.
- **손으로 옮긴 부분**: 추론 · 후처리 · 카메라 · 스레드 · CAN 송신은 모델에서 생성하지 않고 C++로 옮겼습니다. 후처리는 블록 코드와 400개 케이스로, 추론은 예전 경로가 판정한 저장 프레임 1,582장으로 대조했습니다(신뢰도 차이 ≤ 0.0005, 클래스 차이는 모두 화면 끝 여백 처리 때문). `unit_recognize`나 최상위 모델을 고치면 pi_app도 같이 고쳐야 합니다.
- **남은 확인**: 표지판을 비춰 실시간 인식은 해 보지 않았습니다. Pi에 `cmake`가 없어 `CMakeLists.txt`는 Pi에서 돌려 보지 않았습니다(`build.sh`로 빌드).
- **Raspberry Pi Blockset 의존 남음**: 모델의 코드 생성 variant(Pi Camera · Pi CAN 블록), 보드 설정, 코드 생성 전용 사용자 지정 코드가 남아 있습니다. pi_app에는 쓰지 않으며, 빼는 것은 따로 정할 일입니다.

---

## 라이선스 · 출처

- 표지판 검출 모델(`cache/best_ncnn_model`)은 [Ultralytics](https://docs.ultralytics.com) YOLO26n을 직접 학습시킨 결과로, Ultralytics의 **AGPL-3.0** 라이선스를 따릅니다.
- 추론 엔진: [Tencent/ncnn](https://github.com/Tencent/ncnn) (BSD 3-Clause)
