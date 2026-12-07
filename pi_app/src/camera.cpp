/* camera (camera.h 참고)
 * 구조: libcamera 요청 4개를 돌려 씀. 요청이 끝나면(libcamera 스레드) 영상을 latest에 복사하고 요청을 다시 넣음.
 * 추론 스레드는 wait_frame으로 latest를 받아 감 (복사 대신 버퍼 교환) */
#include "camera.h"

#include "rt.h"

#include <libcamera/libcamera.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <map>
#include <mutex>
#include <sys/mman.h>
#include <type_traits>

struct CameraCapture::Impl {
    std::unique_ptr<libcamera::CameraManager> cm;
    std::shared_ptr<libcamera::Camera> cam;
    std::unique_ptr<libcamera::CameraConfiguration> config;
    std::unique_ptr<libcamera::FrameBufferAllocator> alloc;
    libcamera::Stream *stream = nullptr;
    std::vector<std::unique_ptr<libcamera::Request>> requests;
    std::map<int, std::pair<void *, size_t>> maps; /* dmabuf fd → mmap 주소, 길이 */
    bool acquired = false;
    bool started = false;
    std::atomic<bool> running{false};
    int width = 0, height = 0, stride = 0;

    std::mutex m;
    std::condition_variable cv;
    Frame latest; /* 가장 최근 프레임 (m으로 보호) */

    void on_complete(libcamera::Request *req);
    void release_all();
};

namespace {

/* Simulink 카메라 블록 설정 (models/sign_detector.slx, Camera/Pi Camera)과 같은 libcamera 값
 * 블록은 0~1 값을 MW_Libcamera.cpp의 mapPropertyValues로 바꿔 넘김:
 *   Brightness 0.5 → -1~1  →  0      Contrast 1 → 0~1 → 1      Saturation 0.5 → 0~2 → 1
 *   Sharpness 0.5 → 0~2 → 1          ExposureCompensation 0.5 → -8~8 EV → 0
 *   ExposureMode Normal → 0, AWBMode Auto → 0, MeteringMode Average → 2 (Matrix)
 *   프레임 주기: 블록 샘플 시간(INFER_PERIOD)으로 FrameDurationLimits 고정 */
void apply_block_controls(libcamera::ControlList &c, double frame_sec)
{
    namespace ctl = libcamera::controls;
    const int64_t us = std::llround(frame_sec * 1e6);
    const int64_t limits[2] = {us, us};
    using Limits = std::remove_cv_t<decltype(ctl::FrameDurationLimits)>::type;   /* libcamera::Span 또는 std::span (0.7) */
    c.set(ctl::FrameDurationLimits, Limits(limits));
    c.set(ctl::Brightness, 0.0f);
    c.set(ctl::Contrast, 1.0f);
    c.set(ctl::Saturation, 1.0f);
    c.set(ctl::Sharpness, 1.0f);
    c.set(ctl::ExposureValue, 0.0f);
    c.set(ctl::AeExposureMode, static_cast<int32_t>(ctl::ExposureNormal));
    c.set(ctl::AwbMode, static_cast<int32_t>(ctl::AwbAuto));
    c.set(ctl::AeMeteringMode, static_cast<int32_t>(ctl::MeteringMatrix));
}

}  // namespace

CameraCapture::CameraCapture() : impl_(new Impl) {}

CameraCapture::~CameraCapture()
{
    stop();
}

bool CameraCapture::running() const
{
    return impl_->running.load();
}

bool CameraCapture::start(int width, int height, double frame_sec)
{
    Impl &d = *impl_;
    stop();
    d.cm = std::make_unique<libcamera::CameraManager>();
    if (d.cm->start() != 0) {
        (void)fprintf(stderr, "[camera] CameraManager start failed\n");
        d.release_all();
        return false;
    }
    if (d.cm->cameras().empty()) {
        (void)fprintf(stderr, "[camera] no camera found\n");
        d.release_all();
        return false;
    }
    d.cam = d.cm->cameras()[0];
    if (d.cam->acquire() != 0) {
        (void)fprintf(stderr, "[camera] acquire failed (다른 프로그램이 카메라를 쓰는 중?)\n");
        d.release_all();
        return false;
    }
    d.acquired = true;

    /* 블록과 같게 Viewfinder 역할, RGB888, 버퍼 4개 */
    d.config = d.cam->generateConfiguration({libcamera::StreamRole::Viewfinder});
    if (!d.config) {
        (void)fprintf(stderr, "[camera] generateConfiguration failed\n");
        d.release_all();
        return false;
    }
    libcamera::StreamConfiguration &sc = d.config->at(0);
    sc.size = libcamera::Size(width, height);
    sc.pixelFormat = libcamera::formats::RGB888;
    sc.bufferCount = 4;
    if (d.config->validate() == libcamera::CameraConfiguration::Invalid || sc.size.width != unsigned(width) ||
        sc.size.height != unsigned(height) || sc.pixelFormat != libcamera::formats::RGB888) {
        (void)fprintf(stderr, "[camera] %dx%d RGB888 not supported (got %s)\n", width, height, sc.toString().c_str());
        d.release_all();
        return false;
    }
    if (d.cam->configure(d.config.get()) != 0) {
        (void)fprintf(stderr, "[camera] configure failed\n");
        d.release_all();
        return false;
    }
    d.stream = sc.stream();
    d.width = width;
    d.height = height;
    d.stride = static_cast<int>(sc.stride);

    d.alloc = std::make_unique<libcamera::FrameBufferAllocator>(d.cam);
    if (d.alloc->allocate(d.stream) < 0) {
        (void)fprintf(stderr, "[camera] buffer allocation failed\n");
        d.release_all();
        return false;
    }
    for (const std::unique_ptr<libcamera::FrameBuffer> &buf : d.alloc->buffers(d.stream)) {
        std::unique_ptr<libcamera::Request> req = d.cam->createRequest();
        if (!req || req->addBuffer(d.stream, buf.get()) != 0) {
            (void)fprintf(stderr, "[camera] request setup failed\n");
            d.release_all();
            return false;
        }
        /* 평면들이 한 dmabuf를 나눠 쓸 수 있어서 fd마다 한 번, 끝까지 매핑 */
        for (const libcamera::FrameBuffer::Plane &plane : buf->planes()) {
            const size_t end = static_cast<size_t>(plane.offset) + plane.length;
            size_t &len = d.maps[plane.fd.get()].second;
            len = std::max(len, end);
        }
        d.requests.push_back(std::move(req));
    }
    for (auto &it : d.maps) {
        void *p = mmap(nullptr, it.second.second, PROT_READ, MAP_SHARED, it.first, 0);
        if (p == MAP_FAILED) {
            perror("[camera] mmap");
            it.second.first = nullptr;
            d.release_all();
            return false;
        }
        it.second.first = p;
    }

    d.cam->requestCompleted.connect(&d, &Impl::on_complete);
    libcamera::ControlList controls(libcamera::controls::controls);
    apply_block_controls(controls, frame_sec);
    if (d.cam->start(&controls) != 0) {
        (void)fprintf(stderr, "[camera] start failed\n");
        d.release_all();
        return false;
    }
    d.started = true;
    d.running = true;
    for (std::unique_ptr<libcamera::Request> &req : d.requests) {
        if (d.cam->queueRequest(req.get()) != 0) {
            (void)fprintf(stderr, "[camera] queueRequest failed\n");
            d.release_all();
            return false;
        }
    }
    (void)printf("[camera] %s %s stride %d, frame %.0f ms\n", d.cam->id().c_str(), sc.toString().c_str(), d.stride,
                 frame_sec * 1000.0);
    return true;
}

void CameraCapture::stop()
{
    impl_->release_all();
    impl_->cv.notify_all();
}

bool CameraCapture::wait_frame(uint64_t last_seq, Frame &out, double timeout_sec)
{
    Impl &d = *impl_;
    std::unique_lock<std::mutex> lock(d.m);
    const auto timeout = std::chrono::duration<double>(timeout_sec);
    if (!d.cv.wait_for(lock, timeout, [&] { return d.latest.seq > last_seq || !d.running; })) {
        return false;
    }
    if (d.latest.seq <= last_seq) {
        return false;
    }
    /* 복사하지 않고 교환: latest에는 예전 버퍼가 남지만 seq가 그대로라 다시 읽히지 않고, 다음 프레임이 덮어씀 */
    std::swap(out.data, d.latest.data);
    out.width = d.latest.width;
    out.height = d.latest.height;
    out.stride = d.latest.stride;
    out.seq = d.latest.seq;
    out.t = d.latest.t;
    return true;
}

/* libcamera 스레드에서 불림: 오래 막지 말 것 (복사 1번 + 요청 다시 넣기) */
void CameraCapture::Impl::on_complete(libcamera::Request *req)
{
    if (req->status() == libcamera::Request::RequestCancelled) {
        return;
    }
    const auto &bufs = req->buffers();
    if (!bufs.empty()) {
        libcamera::FrameBuffer *buf = bufs.begin()->second;
        const libcamera::FrameBuffer::Plane &plane = buf->planes()[0];
        const libcamera::FrameMetadata &meta = buf->metadata();
        const size_t need = static_cast<size_t>(stride) * height;
        const size_t used = std::min<size_t>(meta.planes()[0].bytesused, plane.length);
        const auto it = maps.find(plane.fd.get());
        if (meta.status == libcamera::FrameMetadata::FrameSuccess && used >= need && it != maps.end() &&
            it->second.first) {
            const uint8_t *src = static_cast<const uint8_t *>(it->second.first) + plane.offset;
            {
                std::lock_guard<std::mutex> lock(m);
                latest.data.assign(src, src + need);
                latest.width = width;
                latest.height = height;
                latest.stride = stride;
                latest.seq++;
                latest.t = mono_now();
            }
            cv.notify_all();
        }
    }
    if (running) {
        req->reuse(libcamera::Request::ReuseBuffers);
        (void)cam->queueRequest(req);
    }
}

void CameraCapture::Impl::release_all()
{
    running = false;
    if (cam && started) {
        (void)cam->stop();   /* 끝나지 않은 요청은 RequestCancelled로 돌아옴 */
    }
    started = false;
    if (cam) {
        cam->requestCompleted.disconnect(this);
    }
    requests.clear();
    for (auto &it : maps) {
        if (it.second.first) {
            munmap(it.second.first, it.second.second);
        }
    }
    maps.clear();
    if (alloc && stream) {
        (void)alloc->free(stream);
    }
    alloc.reset();
    stream = nullptr;
    config.reset();
    if (cam && acquired) {
        (void)cam->release();
    }
    acquired = false;
    cam.reset();
    if (cm) {
        cm->stop();
    }
    cm.reset();
}
