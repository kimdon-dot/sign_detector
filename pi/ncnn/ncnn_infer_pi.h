/* ncnn_infer_pi: Pi 생성 코드용 추론. unit_recognize의 Infer/Pi NCNN 블록(코드 생성 variant)이 coder.ceval로 부름
 * ncnn_infer(공통 NCNN 추론)에 Pi 전용 기능을 더함: 코어 지정, 카메라 정지 감지, 처리 속도 로그, 인식 정지 시험 훅
 * Pi 빌드에만 들어감 (pi_postcodegen이 ncnn_infer.cpp와 함께 넣음). PC 시뮬레이션은 Infer/Sim → ncnn_infer */
#ifndef NCNN_INFER_PI_H
#define NCNN_INFER_PI_H

#ifdef __cplusplus
extern "C" {
#endif

/* ncnn_infer와 같은 입출력
 * 반환: 0 성공, -1 ~ -3 ncnn_infer와 같음, -4 인식 정지 시험 중 (NCNN_INFER_TARGET_TEST 빌드에서만), -5 카메라에서 새 영상이 안 옴 */
int ncnn_infer_pi(const unsigned char *rgb, float *y);

/* 모델 파일을 NCNN 코어 수에 맞춰 미리 읽음. 반환: 0 성공, -1 로드 실패
 * sign_detector의 Custom Code > Initialize function에서 부름 (첫 추론이 송신 주기를 밀지 않게) */
int ncnn_infer_pi_preload(void);

#ifdef __cplusplus
}
#endif

#endif
