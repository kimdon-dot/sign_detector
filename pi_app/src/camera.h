/* camera: libcamera로 Pi 카메라 영상을 받음 (예전 Simulink "Raspberry Pi Camera Video Capture" 블록 대신)
 * 카메라 설정은 그 블록이 libcamera에 넘기던 값과 같게 둠 (camera.cpp의 apply_block_controls) →
 * 학습에 쓴 Pi 영상과 같은 화질 */
#ifndef CAMERA_H
#define CAMERA_H

#include <cstdint>
#include <memory>
#include <vector>

struct Frame {
    std::vector<uint8_t> data; /* 한 픽셀 3바이트, 메모리 순서 B, G, R (libcamera RGB888) */
    int width = 0;
    int height = 0;
    int stride = 0;            /* 한 행의 바이트 수 (width * 3보다 클 수 있음) */
    uint64_t seq = 0;          /* 1부터 늘어나는 프레임 번호 */
    double t = 0.0;            /* 받은 시각 (단조 시계 [s]) */
};

class CameraCapture {
public:
    CameraCapture();
    ~CameraCapture();
    CameraCapture(const CameraCapture &) = delete;
    CameraCapture &operator=(const CameraCapture &) = delete;

    /* 카메라 0번을 width x height, 고정 프레임 주기 frame_sec로 시작. 실패하면 false (원인은 stderr) */
    bool start(int width, int height, double frame_sec);
    void stop();
    bool running() const;

    /* last_seq보다 새 프레임이 올 때까지 최대 timeout_sec 기다려 out으로 받음. 안 오면 false
     * 늘 가장 최근 프레임만 줌 (추론이 느리면 중간 프레임은 버림) */
    bool wait_frame(uint64_t last_seq, Frame &out, double timeout_sec);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

#endif
