# pi_app: MATLAB 없이 Pi에서 빌드 · 실행

Simulink 최상위 모델(`sign_detector`)이 Pi에서 하던 일을 C++ 실행 파일 하나로 옮긴 것입니다. Pi에서 도는 실행 파일은 이것뿐입니다.
Pi에서는 **NCNN 모델 파일(`model.ncnn.param`/`.bin`) + 이 폴더 + g++**만 있으면 빌드하고 실행할 수 있습니다.
MATLAB은 확정 · CAN 로직을 바꿨을 때 `generated/`를 다시 만들 때만 씁니다.

| 하는 일 | 예전 (Simulink 배포) | pi_app |
|---|---|---|
| 카메라 640x480, 20 fps | Pi Camera 블록 | `src/camera.cpp` (libcamera, 블록과 같은 설정값) |
| 추론 · 후처리 (SWR-01) | `coder.ceval` → `ncnn_infer.cpp` + Postprocess 블록 | `src/detector.cpp`, `src/postprocess.cpp` |
| 5프레임 다수결 (SWR-02, 03) | `unit_decide` | `generated/unit_decide/` (**모델에서 생성**) |
| 메시지 · alive · 정지 · 시작 대기 (SWR-11, 31~34) | `unit_can_sender` | `generated/unit_can_sender/` (**모델에서 생성**) |
| 두 태스크, 코어 분리, Rate Transition (SWR-04) | Simulink 스케줄러 | `src/main.cpp` (추론 스레드 코어 1~3, CAN 스레드 코어 0 + SCHED_FIFO) |
| CAN Tx | Pi CAN 블록 | `src/can_tx.cpp` (SocketCAN) |
| 빌드 · 배포 | MATLAB 원격 빌드 | Pi에서 `build.sh` (g++) 또는 `cmake`. Process Advisor `BuildPiApp`가 올리고 빌드 |

예전 Simulink 배포용 파일(`pi_postcodegen.m`, `libcamera_compat.h`, `ncnn_infer_pi.*`, `DeployToPi.m`)은 지웠습니다. `pi/ncnn/ncnn_infer.cpp`는 PC 시뮬레이션(MIL)에만 남아 있습니다.

## 폴더

```
pi_app/
├── build.sh             Pi 빌드 (g++, cmake 없이): test_logic → build-gcc/, build-hil/
├── CMakeLists.txt
├── src/
│   ├── main.cpp           두 스레드 · 공유 값(Rate Transition) · 옵션
│   ├── camera.cpp/.h      libcamera 캡처 (가장 최근 프레임만)
│   ├── detector.cpp/.h    NCNN 추론, FPS 로그, HIL 인식 정지 훅
│   ├── postprocess.cpp/.h Postprocess 블록을 옮긴 것 (신뢰도 0.5, 최고 1개, 화면 끝 박스 버림)
│   ├── logic.cpp/.h       생성 코드 감싸기 + infer_status
│   ├── can_tx.cpp/.h      SocketCAN 송신 (막히지 않음, 고장 뒤 자동 재개)
│   └── rt.cpp/.h          시계 · 코어 지정 · SCHED_FIFO
├── generated/             MATLAB 생성 코드 (직접 고치지 말 것)            ← Git 포함
│   ├── unit_decide/, unit_can_sender/, shared/
│   ├── sign_detector_params.h   데이터 사전 값 (CONF_THRES, EDGE_PAD, 주기 …)
│   └── CODEGEN_INFO.txt         생성한 MATLAB · 모델 버전
├── codegen/
│   ├── gen_logic.m        generated/ 만들기 (MATLAB)
│   └── GeneratePiAppLogic.m   Process Advisor 태스크: gen_logic + export_cases
├── tests/
│   ├── test_logic.cpp     생성 코드 · 후처리를 MIL 기대값으로 확인
│   ├── export_cases.m     MIL 엑셀 케이스 → tests/cases/*.csv (MATLAB)
│   └── cases/             내보낸 케이스                                    ← Git 포함
└── systemd/sign_detector.service
```

## Pi에서 빌드 · 실행

준비 (한 번):

```bash
sudo apt install g++ pkg-config libcamera-dev     # cmake는 아래 NCNN 빌드나 CMakeLists.txt에만 필요
# NCNN: 이미 /usr/local에 있으면 건너뜀
git clone --depth 1 https://github.com/Tencent/ncnn && cd ncnn && mkdir build && cd build
cmake -DCMAKE_BUILD_TYPE=Release -DNCNN_VULKAN=OFF -DNCNN_BUILD_EXAMPLES=OFF -DNCNN_BUILD_TOOLS=OFF ..
make -j4 && sudo make install
```

올리기 · 빌드: Process Advisor의 `BuildPiApp` 태스크가 이 폴더를 Pi의 `~/sign_detector_app/`에 올리고 `build.sh`를 실행합니다.
손으로 하려면 (`ssh pi`가 되는 경우):

```bash
# PC
scp -r pi_app pi:sign_detector_app
scp -r cache/best_ncnn_model pi:sign_detector_project/   # 모델이 아직 없으면
```

```bash
# Pi
cd ~/sign_detector_app
bash build.sh                                         # test_logic 빌드 · 실행 → 일반(build-gcc/) · HIL(build-hil/) 빌드
./build-gcc/sign_detector_app --snapshot /tmp/cam.ppm # 카메라 영상 1장 저장 → 학습 영상과 화질 비교
sudo ./build-gcc/sign_detector_app                    # 실행 (sudo: CAN 스레드 SCHED_FIFO)
```

`cmake`가 있으면 `cmake -S . -B build && cmake --build build -j4 && ctest --test-dir build`로도 됩니다 (HIL 빌드: `-DSIGN_DETECTOR_HIL=ON`).

옵션: `--model DIR` (기본: `NCNN_INFER_MODEL_DIR`, 없으면 `/home/pi/sign_detector_project/best_ncnn_model`),
`--can IF` (기본 `can0`), `--duration SEC`, `--snapshot FILE.ppm`,
`--images FILE.ppm ...` (저장한 프레임을 카메라 · CAN 없이 추론해 `파일 cls conf` 출력)

부팅 시 자동 시작:

```bash
sudo install build-gcc/sign_detector_app /usr/local/bin/   # cmake면 sudo cmake --install build
sudo cp systemd/sign_detector.service /etc/systemd/system/
sudo systemctl daemon-reload && sudo systemctl enable --now sign_detector
```

## HIL

`build.sh`가 HIL 빌드(`/tmp/stall_infer` 인식 정지 훅 포함)를 `build-hil/`에 같이 만들고, `tests/hil/hil.sh`는 기본으로 그 파일을 씁니다.

```matlab
% PC (Process Advisor에서는 BuildPiApp → RunHilTests)
results = runtests('HilTest');
```

다른 실행 파일로 시험하려면 PC에서 `setenv('SIGN_DETECTOR_ELF', '<Pi 경로>')`.

로그 줄(`[ncnn_infer] fps …`, `[ncnn_infer] HIL stall hook on …`)은 예전 실행 파일과 같아서 `hil.sh` · `HilTest`를 그대로 씁니다.

## 로직을 바꿨을 때 (MATLAB)

`unit_decide`, `unit_can_sender`, 데이터 사전, MIL 엑셀 케이스, Postprocess 블록을 고쳤으면:

```matlab
gen_logic       % generated/ 다시 만들기 (모델 파일은 바꾸지 않음). pi_app/codegen, pi_app/tests는 프로젝트 경로에 있음
export_cases    % tests/cases/ 다시 만들기
```

Process Advisor에서는 `GeneratePiAppLogic` 태스크가 입력(모델 · 데이터 사전 · 엑셀 · 두 스크립트)이 바뀌었을 때 이 둘을 실행합니다.
그다음 Pi에서 다시 빌드합니다 (`BuildPiApp`). `gen_logic`은 모델에 Pi 보드 대신 일반 ARM64 설정 복사본을 붙이고,
`unit_can_sender`의 `CAN Tx`(Pi CAN 블록)는 주석 처리해서 순수 로직만 생성합니다. 저장하지 않고 닫습니다.

`src/postprocess.cpp`만 손으로 옮긴 코드입니다. Postprocess 블록을 바꾸면 이 파일도 같이 고치고
`export_cases` → `test_logic`(`build.sh`)으로 블록 결과(무작위 400개)와 같은지 확인합니다.

## 검증 상태 (2026-12-07)

- `test_logic` (PC MSVC, Pi g++ 14.2): MIL 케이스 32개(unit_decide 25 + unit_can_sender 7)를 생성 코드에 그대로 넣어 기대값과 오차 0으로 일치, 후처리 400개가 Postprocess 블록 결과와 일치
- Process Advisor로 `GeneratePiAppLogic` → `BuildPiApp` → `RunHilTests`를 처음부터 다시 돌려 모두 통과 (재생성한 코드 · 케이스는 Git의 것과 같음, test_logic 33개, HIL 7개)
- HIL 7개 통과 (Pi, Debian 13, libcamera 0.7.2, `build-hil`):

  | 항목 | 실측 |
  |---|---|
  | CAN 송신 주기 (60 s) | 평균 100.00 ms, 99.59 ~ 100.44 ms (표준편차 0.13 ms) |
  | 처리 속도 | 19.3 ~ 19.7 FPS, 추론 1회 51 ms, 결과 간격 최대 67 ms |
  | CPU 4코어 부하 · 인식 정지 · 시작 상태 · 모델 없음 · CAN 고장 복구 | 통과 |

  처음 돌렸을 때 첫 송신 간격 하나가 81.7 ms로 `normalOperation`이 실패해서, 주기 기준 시각을 잡기 전에 CAN 소켓을 미리 열도록 고친 뒤 통과했습니다.
- 추론 경로: 예전 Simulink 경로가 같은 모델(v6)로 판정해 저장한 프레임 1,582장(`save_frames_v6all*`)을 `--images`로 다시 추론.
  신뢰도 차이 최대 0.0005 (로그가 소수 셋째 자리까지라 반올림 범위). 판정이 다른 399장은 모두 박스가 화면 끝 8 px 안에 닿은 경우로,
  그 로그에는 화면 끝 박스 규칙(EDGE_PAD)이 적용되지 않았던 차이. 그 밖의 차이 0장
- 카메라: `--snapshot` 영상의 색 순서 · 노출이 예전 Simulink 블록 프레임과 같은 범위 (장면이 달라 눈으로 · 통계로만 비교)
- **아직 안 한 것**: Pi에 `cmake`가 없어서 `CMakeLists.txt`는 Pi에서 돌려 보지 않았습니다 (위 결과는 g++로 빌드, 지금의 `build.sh`와 같은 명령).
  표지판을 카메라에 비춰 실시간으로 인식시켜 보지는 않았습니다 (추론 경로는 위 저장 프레임으로 확인).
- 바뀐 동작: 예전에는 카메라 블록이 새 프레임이 없을 때 직전 영상을 다시 줘서, 같은 영상이 3번 이어지면 결과 없음으로 처리했습니다.
  pi_app은 프레임 번호로 새 프레임을 기다리고, `3 x INFER_PERIOD`(0.15 s) 안에 안 오면 결과 없음으로 처리합니다.
  그래서 화면이 포화되거나 완전히 검어서 연속 영상이 똑같아도 카메라 정지로 보지 않습니다.
