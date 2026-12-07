/* gen_logic.m가 models/sign_detector.sldd에서 만든 파일. 직접 고치지 말 것 */
#ifndef SIGN_DETECTOR_PARAMS_H
#define SIGN_DETECTOR_PARAMS_H

static const double INFER_PERIOD = 0.050000000000000003; /* 카메라 프레임 주기 [s] */
static const double CAN_PERIOD   = 0.10000000000000001; /* CAN 송신 주기 [s] (SWR-04) */
static const double CONF_THRES   = 0.5; /* 신뢰도 기준 (SWR-01) */
static const double EDGE_PAD     = 8; /* 화면 끝 여백 [px] (SWR-01) */
static const double VOTE_N       = 5; /* 확정 창 프레임 수 (SWR-02, 생성 코드에 포함) */
static const double VOTE_K       = 3; /* 확정에 필요한 수 (SWR-02, 생성 코드에 포함) */
static const double STALL_SEC    = 1; /* 인식 정지 판단 [s] (SWR-32, 생성 코드에 포함) */
static const double BOOT_SEC     = 10; /* 시작 대기 [s] (SWR-34, 생성 코드에 포함) */

#endif
