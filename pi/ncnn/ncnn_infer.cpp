/* ncnn_infer: YOLO26n을 NCNN으로 추론 (ncnn_infer.h 참고). PC 시뮬레이션 전용
 * 모델: Ultralytics NCNN 내보내기 (480x640, 입력 in0, 출력 out0 = 8 x 6300). 전처리: RGB 0~1, letterbox 없음
 * 모델 폴더: 환경 변수 NCNN_INFER_MODEL_DIR (프로젝트를 열면 set_ncnn_model_dir.m이 cache/best_ncnn_model로 설정)
 * NCNN 경로: unit_recognize의 Simulation Target > Include directories / Libraries (ncnn_sim_paths.m) */
#include "ncnn_infer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

#include <ncnn/cpu.h>
#include <ncnn/net.h>

static const int H = 480;
static const int W = 640;
static const int ROWS = 8;
static const int ANCHORS = 6300; /* 80x60 + 40x30 + 20x15 */

static ncnn::Net *g_net = nullptr;
static int g_state = 0; /* 모델 파일: 0 읽기 전, 1 읽음, -1 읽기 실패 */

static int load_files(void)
{
    const char *dir = getenv("NCNN_INFER_MODEL_DIR");
    if (!dir || !dir[0]) {
        (void)fprintf(stderr, "[ncnn_infer] NCNN_INFER_MODEL_DIR is not set (프로젝트를 열면 set_ncnn_model_dir.m이 설정)\n");
        return -1;
    }
    const std::string d = dir;
    g_net = new ncnn::Net();
    g_net->opt.use_vulkan_compute = false;
    g_net->opt.num_threads = ncnn::get_physical_big_cpu_count();
    if (g_net->load_param((d + "/model.ncnn.param").c_str()) != 0 ||
        g_net->load_model((d + "/model.ncnn.bin").c_str()) != 0) {
        (void)fprintf(stderr, "[ncnn_infer] model load failed: %s\n", d.c_str());
        return -1;
    }
    return 1;
}

int ncnn_infer_preload(void)
{
    if (g_state == 0) {
        g_state = load_files();
    }
    return (g_state > 0) ? 0 : -1;
}

int ncnn_infer(const unsigned char *rgb, float *y)
{
    memset(y, 0, sizeof(float) * ROWS * ANCHORS);
    if (ncnn_infer_preload() != 0) {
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

    ncnn::Extractor ex = g_net->create_extractor();
    ex.input("in0", in);
    ncnn::Mat out;
    if (ex.extract("out0", out) != 0) {
        return -2;
    }
    if (out.w != ANCHORS || out.h != ROWS) {
        static int warned = 0;
        if (!warned) {
            (void)fprintf(stderr, "[ncnn_infer] unexpected output %dx%dx%d (want w=%d h=%d)\n", out.w, out.h, out.c, ANCHORS, ROWS);
            warned = 1;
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
