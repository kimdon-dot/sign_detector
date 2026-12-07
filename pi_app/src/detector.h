/* detector: YOLO26n NCNN 추론 + 후처리 (예전 pi/ncnn/ncnn_infer.cpp, ncnn_infer_pi.cpp의 FPS 로그 · HIL 훅)
 * 모델: Ultralytics NCNN 내보내기 (640x480, 입력 in0, 출력 out0 = 8 x 6300). 전처리: RGB 0~1, letterbox 없음 */
#ifndef DETECTOR_H
#define DETECTOR_H

#include <cstdint>
#include <memory>
#include <string>

class Detector {
public:
    Detector();
    ~Detector();
    Detector(const Detector &) = delete;
    Detector &operator=(const Detector &) = delete;

    /* NCNN이 쓸 코어 first~last (OpenMP 스레드 코어 지정). load보다 먼저, 같은 스레드에서 */
    void bind_cpus(int first, int last);

    /* dir/model.ncnn.param, model.ncnn.bin을 읽음. 반환: 0 성공, -1 실패 (실패해도 프로그램은 계속: infer가 -1) */
    int load(const std::string &dir, int threads);

    /* pix: 한 픽셀 3바이트, 행마다 stride 바이트. bgr: 메모리 순서가 B, G, R이면 true (libcamera RGB888)
     * cls: 0 표지판 없음, 1~4 speed_30/60/90/120 (postprocess.h). conf: 있으면 신뢰도 1등 박스 점수
     * 반환: 0 성공, -1 모델 없음, -2 추론 실패, -3 입출력 크기 다름, -4 인식 정지 시험 중 (HIL 빌드에서만) */
    int infer(const uint8_t *pix, int w, int h, int stride, bool bgr, int *cls, float *conf = nullptr);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

#endif
