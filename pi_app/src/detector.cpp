/* detector (detector.h 참고)
 * 로그 줄 "[ncnn_infer] ..."은 예전 실행 파일과 같게 둠 (tests/hil/hil.sh, HilTest가 읽음) */
#include "detector.h"

#include "postprocess.h"
#include "rt.h"
#include "sign_detector_params.h"

#include <cstdio>
#include <ncnn/cpu.h>
#include <ncnn/net.h>
#include <unistd.h>

namespace {

const int IMG_W = 640;
const int IMG_H = 480;
const int ROWS = 8;
const int ANCHORS = 6300; /* 80x60 + 40x30 + 20x15 */

/* 처리 속도 로그 (SWR-21): 5초마다 "[ncnn_infer] fps 19.6 infer 47.3 ms max 101 ms n 98"
 * infer: 추론 1회 평균, max: 연속한 두 결과 사이 최대 간격, n: 추론 수 */
const double FPS_LOG_SEC = 5.0;

#ifdef SIGN_DETECTOR_HIL
/* 인식 정지 시험 (SWR-32): 이 파일이 있는 동안 -4 (결과 없음). HilTest의 stallStopsSending이 씀
 * /tmp는 누구나 쓸 수 있어서 일반 빌드에는 넣지 않음 (cmake -DSIGN_DETECTOR_HIL=ON일 때만) */
const char *STALL_FILE = "/tmp/stall_infer";
#endif

struct FpsLog {
    double t0 = 0.0;       /* 로그 구간 시작 */
    double busy = 0.0;     /* 구간 동안 추론 시간 합 */
    int n = 0;             /* 구간 동안 끝난 추론 수 */
    double prev_end = 0.0; /* 직전 추론이 끝난 시각 */
    double gap_max = 0.0;  /* 구간 동안 연속한 두 결과 사이 최대 간격 */

    void record(double t_start, double t_end)
    {
        if (t0 == 0.0) {
            t0 = t_start;
        }
        if (prev_end > 0.0 && t_end - prev_end > gap_max) {
            gap_max = t_end - prev_end;
        }
        prev_end = t_end;
        busy += t_end - t_start;
        n++;
        const double span = t_end - t0;
        if (span >= FPS_LOG_SEC) {
            (void)printf("[ncnn_infer] fps %.2f infer %.1f ms max %.0f ms n %d\n", n / span, 1000.0 * busy / n,
                         1000.0 * gap_max, n);
            t0 = t_end;
            busy = 0.0;
            n = 0;
            gap_max = 0.0;
        }
    }
};

}  // namespace

struct Detector::Impl {
    ncnn::Net net;
    bool loaded = false;
    bool warned_shape = false;
    FpsLog fps;
};

Detector::Detector() : impl_(new Impl) {}
Detector::~Detector() = default;

void Detector::bind_cpus(int first, int last)
{
    ncnn::CpuSet mask;
    for (int i = first; i <= last; i++) {
        mask.enable(i);
    }
    /* set_cpu_powersave(0)은 모든 코어로 되돌리므로 쓰지 않고, 코어를 직접 지정 */
    if (ncnn::set_cpu_thread_affinity(mask) != 0) {
        (void)fprintf(stderr, "[ncnn_infer] set_cpu_thread_affinity failed\n");
    }
}

int Detector::load(const std::string &dir, int threads)
{
    impl_->net.opt.use_vulkan_compute = false;
    impl_->net.opt.num_threads = threads;
    if (impl_->net.load_param((dir + "/model.ncnn.param").c_str()) != 0 ||
        impl_->net.load_model((dir + "/model.ncnn.bin").c_str()) != 0) {
        (void)fprintf(stderr, "[ncnn_infer] model load failed: %s\n", dir.c_str());
        impl_->net.clear();
        return -1;
    }
    impl_->loaded = true;
    (void)printf("[ncnn_infer] model %s, %d threads\n", dir.c_str(), threads);
#ifdef SIGN_DETECTOR_HIL
    (void)printf("[ncnn_infer] HIL stall hook on (%s)\n", STALL_FILE); /* HilTest가 이 줄로 훅이 있는 빌드인지 확인 */
#endif
    return 0;
}

int Detector::infer(const uint8_t *pix, int w, int h, int stride, bool bgr, int *cls, float *conf)
{
    *cls = 0;
    if (!impl_->loaded) {
        return -1;
    }
#ifdef SIGN_DETECTOR_HIL
    if (access(STALL_FILE, F_OK) == 0) {
        return -4;
    }
#endif
    if (w != IMG_W || h != IMG_H) {
        return -3;
    }
    const double t_start = mono_now();

    /* 픽셀 → NCNN 채널 평면 R, G, B, /255 (예전 ncnn_infer.cpp의 변환과 같은 값) */
    ncnn::Mat in = ncnn::Mat::from_pixels(pix, bgr ? ncnn::Mat::PIXEL_BGR2RGB : ncnn::Mat::PIXEL_RGB, w, h, stride);
    const float norm[3] = {1.0f / 255.0f, 1.0f / 255.0f, 1.0f / 255.0f};
    in.substract_mean_normalize(nullptr, norm);

    ncnn::Extractor ex = impl_->net.create_extractor();
    ex.input("in0", in);
    ncnn::Mat out;
    if (ex.extract("out0", out) != 0) {
        return -2;
    }
    if (out.dims != 2 || out.w != ANCHORS || out.h != ROWS) {
        if (!impl_->warned_shape) {
            (void)fprintf(stderr, "[ncnn_infer] unexpected output %dx%dx%d (want w=%d h=%d)\n", out.w, out.h, out.c,
                          ANCHORS, ROWS);
            impl_->warned_shape = true;
        }
        return -3;
    }
    /* 2차원 Mat은 행이 이어져 있음: out.row(k) = data + k * w */
    *cls = postprocess(static_cast<const float *>(out.data), ANCHORS, static_cast<std::size_t>(out.w), CONF_THRES,
                       EDGE_PAD, IMG_W, IMG_H, conf);
    impl_->fps.record(t_start, mono_now());
    return 0;
}
