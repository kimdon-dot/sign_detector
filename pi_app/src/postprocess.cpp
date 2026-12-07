/* postprocess (postprocess.h 참고). MATLAB의 max와 같게: NaN은 건너뛰고, 같은 값이면 앞의 것 */
#include "postprocess.h"

#include <cmath>

namespace {

/* MATLAB max의 비교: 지금 값이 NaN이 아니고, 최댓값이 아직 NaN이거나 지금 값이 더 크면 바꿈 */
inline bool greater(float v, float best)
{
    return !std::isnan(v) && (std::isnan(best) || v > best);
}

}  // namespace

int postprocess(const float *y, int anchors, std::size_t row_stride, double conf_thres, double edge_pad, int img_w,
                int img_h, float *conf_out)
{
    if (conf_out) {
        *conf_out = NAN;
    }
    if (anchors <= 0) {
        return 0;
    }
    float conf = NAN;   /* 신뢰도 1등 박스의 점수 */
    int best = 0;       /* 그 박스 번호 */
    int best_cls = 1;   /* 그 박스의 클래스 1~4 */
    for (int a = 0; a < anchors; a++) {
        float s = NAN;
        int c = 1;
        for (int k = 0; k < 4; k++) {
            const float v = y[(4 + k) * row_stride + a];
            if (greater(v, s)) {
                s = v;
                c = k + 1;
            }
        }
        if (a == 0 || greater(s, conf)) {
            conf = s;
            best = a;
            best_cls = c;
        }
    }
    if (conf_out) {
        *conf_out = conf;
    }
    if (!(static_cast<double>(conf) > conf_thres)) {
        return 0;
    }
    const double cx = y[0 * row_stride + best];
    const double cy = y[1 * row_stride + best];
    const double w = y[2 * row_stride + best];
    const double h = y[3 * row_stride + best];
    const double x0 = cx - w / 2;
    const double x1 = cx + w / 2;
    const double y0 = cy - h / 2;
    const double y1 = cy + h / 2;
    if (x0 > edge_pad && y0 > edge_pad && x1 < img_w - edge_pad && y1 < img_h - edge_pad) {
        return best_cls;
    }
    return 0;
}
