/* ncnn_infer: YOLO26n을 NCNN으로 추론 (모델 읽기 · 전처리 · 추론만, PC · Pi 공통)
 * PC 시뮬레이션: unit_recognize의 Infer/Sim 블록이 coder.ceval로 ncnn_infer를 부름 (Simulation Target 사용자 지정 코드)
 * Pi 생성 코드: Infer/Pi NCNN 블록이 ncnn_infer_pi를 부르고, ncnn_infer_pi가 이 함수들을 씀 (ncnn_infer_pi.h) */
#ifndef NCNN_INFER_H
#define NCNN_INFER_H

#ifdef __cplusplus
extern "C" {
#endif

/* rgb: 480x640x3 uint8 (MATLAB 열 우선, RGB)
 * y:   1x8x6300 single. 행 1~4: 박스 중심 x, y, 너비, 높이 [픽셀], 행 5~8: speed_30/60/90/120 점수
 * 반환: 0 성공, -1 모델 로드 실패, -2 추론 실패, -3 출력 크기 다름. 실패하면 y는 0
 * 모델을 아직 안 읽었으면 첫 호출에서 기본 스레드 수로 읽음 */
int ncnn_infer(const unsigned char *rgb, float *y);

/* 모델 파일만 읽음. threads: NCNN 스레드 수 (0이면 NCNN 기본값). 이미 읽었으면 아무것도 안 함
 * 반환: 0 성공, -1 로드 실패 */
int ncnn_infer_load(int threads);

#ifdef __cplusplus
}
#endif

#endif
