#!/bin/bash
# pi_app 빌드 (Pi에서, cmake 없이 g++로). Process Advisor의 BuildPiApp 태스크도 이 스크립트를 부름
#   bash build.sh
# 결과:
#   build-gcc/test_logic         로직 테스트 (빌드 뒤 바로 실행, 실패하면 여기서 멈춤)
#   build-gcc/sign_detector_app  일반 실행 파일
#   build-hil/sign_detector_app  HIL 빌드 (/tmp/stall_infer 인식 정지 훅, tests/hil/hil.sh가 씀)
# 필요: g++, pkg-config, libcamera-dev, NCNN (/usr/local/lib/libncnn.a, /usr/local/include/ncnn)
set -euo pipefail
cd "$(dirname "$0")"

INC="-Isrc -Igenerated -Igenerated/shared -Igenerated/unit_decide -Igenerated/unit_can_sender"
LOGIC="src/logic.cpp src/postprocess.cpp $(ls generated/unit_decide/*.cpp generated/unit_can_sender/*.cpp)"
APP="src/main.cpp src/detector.cpp src/camera.cpp src/can_tx.cpp src/rt.cpp"
CXXFLAGS="-std=c++20 -O2 -Wall -Wextra"
APPFLAGS="$CXXFLAGS $INC $(pkg-config --cflags libcamera) -fopenmp"
LIBS="/usr/local/lib/libncnn.a $(pkg-config --libs libcamera) -lpthread"
mkdir -p build-gcc build-hil

echo "== test_logic"
g++ $CXXFLAGS $INC -DTEST_CASES_DIR="\"$PWD/tests/cases\"" tests/test_logic.cpp $LOGIC -o build-gcc/test_logic
./build-gcc/test_logic

echo "== sign_detector_app (일반, HIL) 동시 빌드"
g++ $APPFLAGS $APP $LOGIC $LIBS -o build-gcc/sign_detector_app &
normal=$!
g++ $APPFLAGS -DSIGN_DETECTOR_HIL $APP $LOGIC $LIBS -o build-hil/sign_detector_app &
hil=$!
wait $normal
wait $hil
ls -la build-gcc/sign_detector_app build-hil/sign_detector_app
echo "== build ok"
