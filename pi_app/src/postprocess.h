/* postprocess: 추론 결과에서 표지판 1개를 고름 (SWR-01)
 * unit_recognize의 MATLAB Function 블록 "Postprocess"를 그대로 옮긴 것. 바꾸면 모델 쪽도 같이 바꿀 것
 *   y:          8행 x anchors열 (행 0~3: 박스 중심 x, 중심 y, 너비, 높이 [px], 행 4~7: speed_30/60/90/120 점수)
 *   row_stride: 한 행의 원소 수 (행 k는 y + k * row_stride)
 *   반환:       신뢰도 1등 박스의 클래스 1~4. 그 신뢰도가 conf_thres 이하이거나,
 *               박스가 화면 가장자리에서 edge_pad 픽셀 안에 닿으면 0 (표지판 없음)
 *   conf_out:   있으면 신뢰도 1등 박스의 점수 (0을 돌려줄 때도) */
#ifndef POSTPROCESS_H
#define POSTPROCESS_H

#include <cstddef>

int postprocess(const float *y, int anchors, std::size_t row_stride, double conf_thres, double edge_pad, int img_w,
                int img_h, float *conf_out = nullptr);

#endif
