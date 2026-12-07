/* sign_detector_app: 카메라 → YOLO26n(NCNN) → 5프레임 다수결 → CAN 0x100 (Simulink sign_detector 최상위 모델과 같은 구조)
 *
 *   추론 스레드 (코어 1~3, 프레임마다)      CAN 스레드 (코어 0, SCHED_FIFO, CAN_PERIOD마다)
 *   camera → detector → infer_status         shared 읽기 → can_sender_step(생성 코드)
 *          → decide_step(생성 코드, ok일 때)    → can_tx (send일 때)
 *          → shared에 4개 값 쓰기  ──────────▶
 *
 * shared는 Simulink Rate Transition(결정적 전달 끔)과 같은 역할: 추론이 늦어도 CAN 주기는 밀리지 않음 (SWR-04)
 *
 * 사용법: sign_detector_app [--model DIR] [--can IF] [--duration SEC] [--snapshot FILE.ppm]
 *   --model     NCNN 모델 폴더 (기본: 환경 변수 NCNN_INFER_MODEL_DIR, 없으면 /home/pi/sign_detector_project/best_ncnn_model)
 *   --can       CAN 인터페이스 (기본 can0)
 *   --duration  이 시간 [s] 뒤 끝냄 (기본: Ctrl+C / SIGTERM까지)
 *   --snapshot  카메라 영상 1장을 PPM으로 저장하고 끝냄 (학습 영상과 화질 비교용)
 *   --images    뒤의 PPM 파일(P6, RGB)들을 추론해 "파일 cls conf" 줄로 출력하고 끝냄 (카메라 · CAN 없이)
 *               예전 프레임 저장 기능(save_frames_<이름>/log.csv)의 판정과 비교할 때 */
#include "camera.h"
#include "can_tx.h"
#include "detector.h"
#include "logic.h"
#include "rt.h"
#include "sign_detector_params.h"

#include <atomic>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

const int IMG_W = 640;
const int IMG_H = 480;
const uint32_t CAN_ID = 0x100;        /* SWR-11 */
const int CAN_CPU = 0;                /* CAN 스레드 코어. 나머지 코어는 추론 (NCNN) */
const int CAN_PRIO = 80;              /* CAN 스레드 SCHED_FIFO 우선순위 */
/* 이 시간 동안 새 프레임이 없으면 이번 스텝은 결과 없음 (ok = 0). 1초 이어지면 인식 정지 (SWR-32)
 * 예전: 같은 영상 3번 = 3 x INFER_PERIOD */
const double FRAME_TIMEOUT = 3 * INFER_PERIOD;
const double CAMERA_RETRY_SEC = 2.0;  /* 카메라 시작 실패 시 다시 해 볼 간격 */
const char *DEFAULT_MODEL_DIR = "/home/pi/sign_detector_project/best_ncnn_model";

std::atomic<bool> g_stop{false};

void on_signal(int)
{
    g_stop = true;
}

/* 추론 스레드 → CAN 스레드로 넘기는 최신 값 (Rate Transition) */
struct Shared {
    std::mutex m;
    double limit = 0.0;    /* 제한속도 클래스 0~4 */
    double detected = 0.0; /* 확정 여부 */
    double ready = 0.0;    /* 첫 결과가 나왔는지 */
    double last_t = 0.0;   /* 마지막 결과 시각 */
};

struct Options {
    std::string model_dir;
    std::string can_if = "can0";
    double duration = 0.0;
    std::string snapshot;
    std::vector<std::string> images;
};

void usage(const char *prog)
{
    (void)fprintf(stderr,
                  "usage: %s [--model DIR] [--can IF] [--duration SEC] [--snapshot FILE.ppm] [--images FILE.ppm ...]\n",
                  prog);
}

bool parse(int argc, char **argv, Options &o)
{
    const char *env = getenv("NCNN_INFER_MODEL_DIR");
    o.model_dir = (env && env[0]) ? env : DEFAULT_MODEL_DIR;
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        const bool has_value = i + 1 < argc;
        if (a == "--model" && has_value) {
            o.model_dir = argv[++i];
        } else if (a == "--can" && has_value) {
            o.can_if = argv[++i];
        } else if (a == "--duration" && has_value) {
            o.duration = atof(argv[++i]);
        } else if (a == "--snapshot" && has_value) {
            o.snapshot = argv[++i];
        } else if (a == "--images" && has_value) {
            while (i + 1 < argc) {
                o.images.push_back(argv[++i]);
            }
        } else {
            usage(argv[0]);
            return false;
        }
    }
    return true;
}

/* CAN 태스크: CAN_PERIOD마다 한 번. 늦어진 주기는 몰아서 보내지 않고 건너뜀 */
void can_task(Shared &sh, const std::string &ifname)
{
    pin_current_thread(CAN_CPU, CAN_CPU);
    set_current_thread_fifo(CAN_PRIO);
    CanTx can(ifname);
    (void)can.open();   /* 주기 기준 시각을 잡기 전에: 첫 주기가 소켓 열기 시간만큼 밀리지 않게 */
    double next = mono_now();
    while (!g_stop) {
        double limit, detected, ready, last_t;
        {
            std::lock_guard<std::mutex> lock(sh.m);
            limit = sh.limit;
            detected = sh.detected;
            ready = sh.ready;
            last_t = sh.last_t;
        }
        uint8_t data[4];
        if (can_sender_step(limit, detected, ready, last_t, mono_now(), data)) {
            (void)can.send(CAN_ID, data, 4);
        }
        next += CAN_PERIOD;
        const double now = mono_now();
        while (next <= now) {
            next += CAN_PERIOD;
        }
        sleep_until(next);
    }
}

/* 카메라 영상 1장 저장 (P6 PPM, RGB) */
int snapshot(const std::string &file)
{
    CameraCapture cam;
    if (!cam.start(IMG_W, IMG_H, INFER_PERIOD)) {
        return 1;
    }
    Frame f;
    uint64_t seq = 0;
    /* 노출 · 화이트밸런스가 자리 잡게 1초 정도 버림 */
    const double until = mono_now() + 1.0;
    while (mono_now() < until || seq == 0) {
        if (!cam.wait_frame(seq, f, 1.0)) {
            (void)fprintf(stderr, "[snapshot] no frame\n");
            return 1;
        }
        seq = f.seq;
    }
    FILE *fp = fopen(file.c_str(), "wb");
    if (!fp) {
        perror(file.c_str());
        return 1;
    }
    (void)fprintf(fp, "P6\n%d %d\n255\n", f.width, f.height);
    for (int r = 0; r < f.height; r++) {
        const uint8_t *row = f.data.data() + static_cast<size_t>(r) * f.stride;
        for (int c = 0; c < f.width; c++) {
            const uint8_t rgb[3] = {row[3 * c + 2], row[3 * c + 1], row[3 * c]};   /* B, G, R → R, G, B */
            (void)fwrite(rgb, 1, 3, fp);
        }
    }
    (void)fclose(fp);
    (void)printf("[snapshot] %s (%dx%d)\n", file.c_str(), f.width, f.height);
    return 0;
}

/* PPM(P6, 8비트 RGB) 읽기. 실패하면 false */
bool read_ppm(const std::string &file, std::vector<uint8_t> &pix, int &w, int &h)
{
    FILE *fp = fopen(file.c_str(), "rb");
    if (!fp) {
        return false;
    }
    int maxval = 0;
    const bool ok = fscanf(fp, "P6 %d %d %d", &w, &h, &maxval) == 3 && maxval == 255 && w > 0 && h > 0 &&
                    fgetc(fp) != EOF;   /* 헤더 뒤 공백 1개 */
    if (ok) {
        pix.resize(static_cast<size_t>(w) * h * 3);
    }
    const bool read = ok && fread(pix.data(), 1, pix.size(), fp) == pix.size();
    (void)fclose(fp);
    return read;
}

/* --images: 파일마다 "파일 cls conf" (cls -1: 읽기 · 추론 실패) */
int infer_images(Detector &det, const std::vector<std::string> &files)
{
    std::vector<uint8_t> pix;
    int failed = 0;
    for (const std::string &f : files) {
        int w = 0, h = 0, cls = -1;
        float conf = NAN;
        if (!read_ppm(f, pix, w, h) || det.infer(pix.data(), w, h, w * 3, false, &cls, &conf) != 0) {
            cls = -1;
            failed++;
        }
        (void)printf("%s %d %.4f\n", f.c_str(), cls, conf);
    }
    return failed == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IOLBF, 0);   /* nohup으로 파일에 남길 때도 줄마다 (hil.sh가 로그를 읽음) */
    Options opt;
    if (!parse(argc, argv, opt)) {
        return 2;
    }
    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);

    /* 주 스레드(= 추론 스레드)를 코어 1~끝으로. 이후 생기는 NCNN(OpenMP) · libcamera 스레드가 물려받음
     * CAN 스레드만 자기를 코어 0으로 옮김 (SWR-04) */
    const int ncpu = cpu_count();
    const int first = ncpu > 1 ? CAN_CPU + 1 : 0;
    pin_current_thread(first, ncpu - 1);

    if (!opt.snapshot.empty()) {
        return snapshot(opt.snapshot);
    }

    /* 초기화: 모델을 미리 읽어 첫 추론이 송신 주기를 밀지 않게. 실패해도 계속 → 10 s 뒤 송신 중지 (SWR-34) */
    Detector det;
    det.bind_cpus(first, ncpu - 1);
    (void)det.load(opt.model_dir, ncpu - first);
    if (!opt.images.empty()) {
        return infer_images(det, opt.images);
    }
    (void)printf("[app] inference on cpu %d-%d, CAN %s on cpu %d\n", first, ncpu - 1, opt.can_if.c_str(), CAN_CPU);
    CameraCapture cam;
    double next_camera_try = 0.0;
    if (!cam.start(IMG_W, IMG_H, INFER_PERIOD)) {
        next_camera_try = mono_now() + CAMERA_RETRY_SEC;
    }

    logic_initialize();
    Shared sh;
    std::thread can_thread(can_task, std::ref(sh), opt.can_if);

    const double t_end = opt.duration > 0.0 ? mono_now() + opt.duration : 0.0;
    InferStatus status;
    double limit = 0.0, detected = 0.0;
    Frame frame;
    uint64_t seq = 0;
    while (!g_stop && (t_end == 0.0 || mono_now() < t_end)) {
        bool ok = false;
        int cls = 0;
        if (cam.running()) {
            if (cam.wait_frame(seq, frame, FRAME_TIMEOUT)) {
                seq = frame.seq;
                ok = det.infer(frame.data.data(), frame.width, frame.height, frame.stride, true, &cls) == 0;
            }
        } else {
            if (mono_now() >= next_camera_try && !cam.start(IMG_W, IMG_H, INFER_PERIOD)) {
                next_camera_try = mono_now() + CAMERA_RETRY_SEC;
            }
            sleep_until(mono_now() + INFER_PERIOD);
        }
        const double now = mono_now();
        status.update(ok, now);
        if (ok) {
            decide_step(cls, now, &limit, &detected);   /* 결과가 있는 프레임만 확정에 사용 (Decide_if_ok) */
        }
        std::lock_guard<std::mutex> lock(sh.m);
        sh.limit = limit;
        sh.detected = detected;
        sh.ready = status.ready;
        sh.last_t = status.last_t;
    }

    g_stop = true;
    can_thread.join();
    cam.stop();
    (void)printf("[app] stopped\n");
    return 0;
}
