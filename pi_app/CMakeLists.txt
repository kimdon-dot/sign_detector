# sign_detector_app: MATLAB 없이 Pi에서 빌드 · 실행
#   cmake -S . -B build && cmake --build build -j4 && ctest --test-dir build
# 필요 (Pi): NCNN (make install → /usr/local), libcamera-dev, cmake, g++
# generated/는 MATLAB에서 codegen/gen_logic.m으로 만든 파일 (Git 포함, Pi에서는 만들지 않음)
cmake_minimum_required(VERSION 3.18)
project(sign_detector_app LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

option(SIGN_DETECTOR_APP "Pi 실행 파일 (NCNN, libcamera 필요)" ON)
option(SIGN_DETECTOR_TESTS "로직 테스트 (NCNN, libcamera 없이 PC에서도 빌드)" ON)
option(SIGN_DETECTOR_HIL "HIL 빌드: /tmp/stall_infer가 있는 동안 인식 정지 (HilTest 전용, 일반 빌드에 넣지 말 것)" OFF)

# ── 로직: 생성 코드(unit_decide, unit_can_sender) + 후처리 ──
file(GLOB GENERATED_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/generated/unit_decide/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/generated/unit_can_sender/*.cpp)
add_library(sign_logic STATIC src/logic.cpp src/postprocess.cpp ${GENERATED_SOURCES})
target_include_directories(sign_logic
    PUBLIC src generated
    PRIVATE generated/shared generated/unit_decide generated/unit_can_sender)

# ── Pi 실행 파일 ──
if(SIGN_DETECTOR_APP)
    find_package(Threads REQUIRED)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(LIBCAMERA REQUIRED IMPORTED_TARGET libcamera)

    # NCNN: make install이 둔 ncnnConfig.cmake (OpenMP까지 연결). 없으면 /usr/local/lib/libncnn.a를 직접
    find_package(ncnn QUIET)
    if(NOT TARGET ncnn)
        find_library(NCNN_LIBRARY ncnn REQUIRED)
        find_path(NCNN_INCLUDE_DIR ncnn/net.h REQUIRED)
        find_package(OpenMP REQUIRED)
        add_library(ncnn STATIC IMPORTED)
        set_target_properties(ncnn PROPERTIES
            IMPORTED_LOCATION ${NCNN_LIBRARY}
            INTERFACE_INCLUDE_DIRECTORIES ${NCNN_INCLUDE_DIR}
            INTERFACE_LINK_LIBRARIES OpenMP::OpenMP_CXX)
    endif()

    add_executable(sign_detector_app
        src/main.cpp src/detector.cpp src/camera.cpp src/can_tx.cpp src/rt.cpp)
    target_link_libraries(sign_detector_app PRIVATE sign_logic ncnn PkgConfig::LIBCAMERA Threads::Threads)
    target_compile_options(sign_detector_app PRIVATE -Wall -Wextra)
    if(SIGN_DETECTOR_HIL)
        target_compile_definitions(sign_detector_app PRIVATE SIGN_DETECTOR_HIL)
    endif()
    install(TARGETS sign_detector_app RUNTIME DESTINATION bin)
endif()

# ── 테스트 ──
if(SIGN_DETECTOR_TESTS)
    enable_testing()
    add_executable(test_logic tests/test_logic.cpp)
    target_link_libraries(test_logic PRIVATE sign_logic)
    target_compile_definitions(test_logic PRIVATE TEST_CASES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/cases")
    add_test(NAME logic COMMAND test_logic)
endif()
