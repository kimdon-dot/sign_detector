/* ncnn_infer: YOLO26n을 NCNN으로 추론 (ncnn_infer.h 참고)
 * 모델: Ultralytics NCNN 내보내기 (480x640, 입력 in0, 출력 out0 = 8 x 6300). 전처리: RGB 0~1, letterbox 없음
 * Pi 전용 기능 (코어 지정, 카메라 정지 감지, 처리 속도 로그, 인식 정지 시험 훅)은 여기 없음: ncnn_infer_pi.cpp */
#include "ncnn_infer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

/* Pi: /usr/local/include (gcc 기본 경로. -I로 넣으면 MATLAB이 원격 폴더 경로로 바꿔 버림)
 * PC: unit_recognize의 Simulation Target > Include directories (ncnn_sim_paths.m) */
#include <ncnn/cpu.h>
#include <ncnn/net.h>

/* 모델 폴더: 환경 변수 NCNN_INFER_MODEL_DIR (PC: set_ncnn_model_dir.m이 설정), 없으면 아래 값 (Pi) */
#ifndef NCNN_INFER_MODEL_DIR
#define NCNN_INFER_MODEL_DIR "/home/pi/sign_detector_project/best_ncnn_model"
#endif

static const int H = 480;
static const int W = 640;
static const int ROWS = 8;
static const int ANCHORS = 6300; /* 80x60 + 40x30 + 20x15 */

/* 처음 호출할 때 생성 (C++11부터 스레드 안전). 전역 초기화 순서 문제 없음, 종료 시 자동 해제 */
static ncnn::Net &net()
{
    static ncnn::Net n;
    return n;
}
static int g_rc = 1; /* 모델 파일: 1 읽기 전, 0 읽음, -1 읽기 실패 (ncnn_infer_load 반환값과 같음) */

/* 모델 파일 읽기. 반환: 0 성공, -1 실패. 어느 스레드에서 불러도 됨 (코어 지정 · OpenMP 스레드 생성 없음) */
static int load_files(int threads)
{
    const char *env = getenv("NCNN_INFER_MODEL_DIR");
    const std::string dir = (env && env[0]) ? env : NCNN_INFER_MODEL_DIR;
    net().opt.use_vulkan_compute = false;
    net().opt.num_threads = (threads > 0) ? threads : ncnn::get_physical_big_cpu_count();
    if (net().load_param((dir + "/model.ncnn.param").c_str()) != 0 ||
        net().load_model((dir + "/model.ncnn.bin").c_str()) != 0) {
        (void)fprintf(stderr, "[ncnn_infer] model load failed: %s\n", dir.c_str());
        return -1;
    }
    (void)printf("[ncnn_infer] model %s, %d threads\n", dir.c_str(), net().opt.num_threads);
    (void)fflush(stdout);
    return 0;
}

int ncnn_infer_load(int threads)
{
    if (g_rc > 0) {
        g_rc = load_files(threads);
    }
    return g_rc;
}

int ncnn_infer(const unsigned char *rgb, float *y)
{
    memset(y, 0, sizeof(float) * ROWS * ANCHORS);
    if (ncnn_infer_load(0) != 0) {
        return -1;
    }

    /* MATLAB 열 우선 rgb[r + H*c + H*W*ch] -> NCNN 채널 평면 in.channel(ch).row(r)[c], /255 */
    ncnn::Mat in(W, H, 3);
    const float s = 1.0f / 255.0f;
    for (int ch = 0; ch < 3; ch++) {
        float *plane = in.channel(ch);
        const unsigned char *src = rgb + (size_t)H * W * ch;
        for (int c = 0; c < W; c++) {
            for (int r = 0; r < H; r++) {
                plane[(size_t)r * W + c] = src[(size_t)H * c + r] * s;
            }
        }
    }

    ncnn::Extractor ex = net().create_extractor();
    ex.input("in0", in);
    ncnn::Mat out;
    if (ex.extract("out0", out) != 0) {
        return -2;
    }
    if (out.w != ANCHORS || out.h != ROWS) {
        static int warned = 0;
        if (!warned) {
            (void)fprintf(stderr, "[ncnn_infer] unexpected output %dx%dx%d (want w=%d h=%d)\n", out.w, out.h, out.c, ANCHORS, ROWS);
            warned = 1; //warn once
        }
        return -3;
    }
    /* NCNN out.row(k)[a] -> MATLAB y(1, k+1, a+1) = y[k + ROWS*a] */
    for (int k = 0; k < ROWS; k++) {
        const float *row = out.row(k);
        for (int a = 0; a < ANCHORS; a++) {
            y[k + ROWS * a] = row[a];
        }
    }
    return 0;
}
