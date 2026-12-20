/* ncnn_infer_pi: Pi 생성 코드용 추론 (ncnn_infer_pi.h 참고). Pi 빌드에만 들어감 */
#include "ncnn_infer_pi.h"
#include "ncnn_infer.h"

#include <sched.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <vector>

/* /usr/local/include (gcc 기본 경로. -I로 넣으면 MATLAB이 원격 폴더 경로로 바꿔 버림) */
#include <ncnn/cpu.h>

static const int H = 480;
static const int W = 640;

/* NCNN이 쓰는 첫 코어. 코어 0 ~ 이 값-1은 기본 주기 · CAN 송신 스레드용
 * (추론 주기가 CAN보다 우선순위가 높아 같은 코어면 CAN 송신이 밀림, SWR-04)
 * 추론과 CAN이 다른 코어에서 동시에 돌므로 모델은 동시 실행(ConcurrentTasks)으로 빌드함:
 * Rate Transition이 동시 실행에 안전한 3중 버퍼 코드로 생성됨 */
#ifndef NCNN_INFER_FIRST_CPU
#define NCNN_INFER_FIRST_CPU 1
#endif

/* 처리 속도 로그 (SWR-21): 5초마다 "[ncnn_infer] fps 19.6 infer 47.3 ms max 101 ms n 98"
 * (infer: 추론 1회 평균, max: 연속한 두 결과 사이 최대 간격, n: 추론 수). tests/target/target_test.sh가 이 줄을 읽음 */
#define FPS_LOG_SEC 5.0

/* 인식 정지 시험 (SWR-32): STALL_FILE이 있는 동안 -4 (결과 없음). TargetTest의 stallStopsSending이 씀
 * NCNN_INFER_TARGET_TEST를 정의한 빌드에만 들어감 (DeployToPi → pi_postcodegen이 -DNCNN_INFER_TARGET_TEST를 붙임).
 * /tmp는 누구나 쓸 수 있어서, 일반 빌드에 넣으면 파일 하나로 인식을 멈출 수 있음 */
#ifdef NCNN_INFER_TARGET_TEST
#define STALL_FILE "/tmp/stall_infer"
#endif

/* 카메라 정지 감지 (PC 테스트는 같은 사진을 계속 넣으므로 Pi에서만)
 * Pi 카메라 블록은 새 프레임이 없으면 직전 프레임을 그대로 돌려주고 상태 출력도 없어서, 카메라가 멈추면
 * 멈춘 영상으로 추론이 계속 성공함. 직전과 완전히 같은 영상이 STALE_FRAMES번 이어지면 결과 없음(-5)으로 처리
 * → ok = 0 → 1초 이어지면 인식 정지 (SWR-32). 추론이 카메라보다 빨라 어쩌다 같은 프레임을 한 번 더 읽는 것은 그대로 추론 */
#define STALE_FRAMES 3

static int g_pinned = 0;                      /* 추론 스레드 코어 지정을 했는지 */
static std::vector<unsigned char> g_prev_rgb; /* 직전 호출의 영상 */
static int g_same_n = 0;                      /* 직전과 같은 영상이 이어진 횟수 */
static double g_fps_t0 = 0.0;                 /* 로그 구간 시작 시각 */
static double g_fps_busy = 0.0;               /* 구간 동안 추론에 쓴 시간 합 */
static int g_fps_n = 0;                       /* 구간 동안 끝난 추론 수 */
static double g_prev_end = 0.0;               /* 직전 추론이 끝난 시각 (0: 아직 없음) */
static double g_gap_max = 0.0;                /* 구간 동안 연속한 두 결과 사이 최대 간격 */

static double mono_now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

/* NCNN이 쓸 코어 first ~ ncpu-1 */
static void cpu_range(long *first, long *ncpu)
{
    *ncpu = sysconf(_SC_NPROCESSORS_ONLN);
    *first = (*ncpu > NCNN_INFER_FIRST_CPU) ? NCNN_INFER_FIRST_CPU : 0;
}

/* 주 스레드를 NCNN이 안 쓰는 코어(0 ~ first-1)에 고정. 그 뒤 myRTOSInit이 만드는 기본 주기 · 추론 · CAN 스레드가
 * 이를 물려받음 (추론 스레드는 첫 추론 때 pin_infer_thread가 다시 옮김)
 * 모델이 동시 실행(ConcurrentTasks)이라 Simulink 시작 코드가 코어 0 고정을 안 하므로 여기서 대신 함.
 * 카메라 초기화 뒤에 불리므로 이미 생긴 libcamera 스레드는 그대로 */
static void pin_main_thread(long first)
{
    if (first == 0) {
        return;   /* 코어가 하나뿐: 나눌 것 없음 */
    }
    cpu_set_t cpus;
    CPU_ZERO(&cpus);
    for (long i = 0; i < first; i++) {
        CPU_SET(i, &cpus);
    }
    if (sched_setaffinity(0, sizeof(cpus), &cpus) != 0) {
        perror("[ncnn_infer] sched_setaffinity");
    }
}

int ncnn_infer_pi_preload(void)
{
    long first, ncpu;
    cpu_range(&first, &ncpu);
    pin_main_thread(first);
    const int rc = ncnn_infer_load((int)(ncpu - first));
    (void)printf("[ncnn_infer] NCNN on cpu %ld-%ld (of %ld)\n", first, ncpu - 1, ncpu);
#ifdef NCNN_INFER_TARGET_TEST
    (void)printf("[ncnn_infer] stall test hook on (%s)\n", STALL_FILE);   /* TargetTest가 이 줄로 훅이 있는 빌드인지 확인 */
#endif
    (void)fflush(stdout);
    return rc;
}

/* 추론 스레드에서 첫 호출 때 한 번: 이 스레드와 NCNN의 OpenMP 스레드를 코어 1~끝으로 옮김
 * Simulink 스레드는 pin_main_thread 덕에 코어 0에서 시작함. set_cpu_thread_affinity는 OpenMP 병렬 영역에서
 * 스레드마다 자기 코어를 지정하므로 이 스레드(OpenMP 주 스레드)도 함께 옮겨짐. 다른 Simulink 스레드는 코어 0에 남음.
 * ncnn_infer_pi_preload(주 스레드)에서 부르면 안 됨: 주 스레드가 옮겨져 그 뒤 생기는 모든 스레드가 물려받음 */
static void pin_infer_thread(void)
{
    long first, ncpu;
    cpu_range(&first, &ncpu);
    ncnn::CpuSet mask;
    for (long i = first; i < ncpu; i++) {
        mask.enable((int)i);
    }
    /* set_cpu_powersave(0)은 모든 코어로 되돌리므로 쓰지 않고, 코어를 직접 지정 */
    if (ncnn::set_cpu_thread_affinity(mask) != 0) {
        (void)fprintf(stderr, "[ncnn_infer] set_cpu_thread_affinity failed\n");
    }
}

/* 직전과 같은 영상이 이어진 횟수 (STALE_FRAMES에서 멈춤) */
static int same_frame_count(const unsigned char *rgb, size_t n)
{
    if (g_prev_rgb.size() == n && memcmp(g_prev_rgb.data(), rgb, n) == 0) {
        if (g_same_n < STALE_FRAMES) {
            g_same_n++;
        }
    } else {
        g_prev_rgb.assign(rgb, rgb + n);
        g_same_n = 0;
    }
    return g_same_n;
}

/* 처리 속도 로그 (FPS_LOG_SEC마다 한 줄) */
static void fps_log(double t_start, double t_end)
{
    if (g_fps_t0 == 0.0) {
        g_fps_t0 = t_start;
    }
    if (g_prev_end > 0.0 && t_end - g_prev_end > g_gap_max) {
        g_gap_max = t_end - g_prev_end;
    }
    g_prev_end = t_end;
    g_fps_busy += t_end - t_start;
    g_fps_n++;
    const double span = t_end - g_fps_t0;
    if (span >= FPS_LOG_SEC) {
        (void)printf("[ncnn_infer] fps %.2f infer %.1f ms max %.0f ms n %d\n", g_fps_n / span, 1000.0 * g_fps_busy / g_fps_n,
                     1000.0 * g_gap_max, g_fps_n);
        (void)fflush(stdout);
        g_fps_t0 = t_end;
        g_fps_busy = 0.0;
        g_fps_n = 0;
        g_gap_max = 0.0;
    }
}

int ncnn_infer_pi(const unsigned char *rgb, float *y)
{
    if (!g_pinned) {
        pin_infer_thread();
        g_pinned = 1;
    }
    const size_t n = (size_t)H * W * 3;
#ifdef NCNN_INFER_TARGET_TEST
    if (access(STALL_FILE, F_OK) == 0) {
        memset(y, 0, sizeof(float) * 8 * 6300);
        return -4;   /* 인식 정지 시험 */
    }
#endif
    if (same_frame_count(rgb, n) >= STALE_FRAMES) {
        memset(y, 0, sizeof(float) * 8 * 6300);
        return -5;   /* 카메라에서 새 영상이 안 옴 */
    }
    const double t_start = mono_now();
    const int rc = ncnn_infer(rgb, y);
    if (rc == 0) {
        fps_log(t_start, mono_now());
    }
    return rc;
}
