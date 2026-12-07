/* logic: 생성 코드(unit_decide, unit_can_sender)를 감싼 함수와 infer_status
 * 생성 코드는 전역 변수를 쓰므로 decide_step은 추론 스레드에서만, can_sender_step은 CAN 스레드에서만 부를 것 */
#ifndef LOGIC_H
#define LOGIC_H

#include <cstdint>

/* 두 생성 모델의 상태를 처음으로 되돌림 (시작할 때 한 번) */
void logic_initialize(void);

/* unit_decide: 최근 5프레임 중 3개 이상이면 확정 (SWR-02, 03). 추론에 성공한 프레임에서만 부름
 * cls: 0 표지판 없음, 1~4 speed_30/60/90/120. now: 단조 시계 [s] */
void decide_step(double cls, double now, double *limit, double *detected);

/* unit_can_sender: 메시지 구성, alive counter, 인식 정지 · 시작 대기 (SWR-11, 31, 32, 34)
 * 반환: 이번 주기에 보낼지. data는 보내지 않는 주기에도 채움 */
bool can_sender_step(double limit, double detected, double ready, double last_t, double now, uint8_t data[4]);

/* sign_detector의 infer_status 블록: 첫 추론 성공 뒤로 ready = 1 (SWR-34), 마지막 성공 시각 (SWR-32) */
struct InferStatus {
    double ready = 0.0;
    double last_t = 0.0;
    void update(bool ok, double now)
    {
        if (ok) {
            ready = 1.0;
            last_t = now;
        }
    }
};

#endif
