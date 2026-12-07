/* logic (logic.h 참고). 생성 코드의 입출력 전역 변수(<모델>_U, <모델>_Y)를 여기서만 만짐 */
#include "logic.h"

#include "unit_can_sender.h"
#include "unit_decide.h"

void logic_initialize(void)
{
    unit_decide_initialize();
    unit_can_sender_initialize();
}

void decide_step(double cls, double now, double *limit, double *detected)
{
    unit_decide_U.cls = cls;
    unit_decide_U.now = now;
    unit_decide_step();
    *limit = unit_decide_Y.speed_limit;
    *detected = unit_decide_Y.detected;
}

bool can_sender_step(double limit, double detected, double ready, double last_t, double now, uint8_t data[4])
{
    unit_can_sender_U.limit = limit;
    unit_can_sender_U.detected = detected;
    unit_can_sender_U.ready = ready;
    unit_can_sender_U.last_t = last_t;
    unit_can_sender_U.now = now;
    unit_can_sender_step();
    for (int i = 0; i < 4; i++) {
        data[i] = unit_can_sender_Y.data[i];
    }
    return unit_can_sender_Y.send == 1.0;
}
