/* can_tx (can_tx.h 참고) */
#include "can_tx.h"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <linux/can.h>
#include <linux/can/raw.h>
#include <net/if.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>
#include <utility>

CanTx::CanTx(std::string ifname) : ifname_(std::move(ifname)) {}

CanTx::~CanTx()
{
    close_socket();
}

bool CanTx::open_socket()
{
    const int fd = socket(PF_CAN, SOCK_RAW | SOCK_CLOEXEC, CAN_RAW);
    if (fd < 0) {
        report(errno);
        return false;
    }
    /* 받지 않음: 수신 필터를 비워 수신 버퍼가 차지 않게 */
    (void)setsockopt(fd, SOL_CAN_RAW, CAN_RAW_FILTER, nullptr, 0);
    ifreq ifr{};
    (void)snprintf(ifr.ifr_name, sizeof(ifr.ifr_name), "%s", ifname_.c_str());
    if (ioctl(fd, SIOCGIFINDEX, &ifr) < 0) {
        report(errno);
        (void)close(fd);
        return false;
    }
    sockaddr_can addr{};
    addr.can_family = AF_CAN;
    addr.can_ifindex = ifr.ifr_ifindex;
    if (bind(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) < 0) {
        report(errno);
        (void)close(fd);
        return false;
    }
    fd_ = fd;
    return true;
}

void CanTx::close_socket()
{
    if (fd_ >= 0) {
        (void)close(fd_);
        fd_ = -1;
    }
}

bool CanTx::open()
{
    return fd_ >= 0 || open_socket();
}

int CanTx::send(uint32_t id, const uint8_t *data, uint8_t len)
{
    if (fd_ < 0 && !open_socket()) {
        return -last_err_;
    }
    can_frame frame{};
    frame.can_id = id & CAN_SFF_MASK;
    frame.len = len > CAN_MAX_DLEN ? CAN_MAX_DLEN : len;
    std::memcpy(frame.data, data, frame.len);
    const ssize_t n = ::send(fd_, &frame, sizeof(frame), MSG_DONTWAIT);
    if (n == static_cast<ssize_t>(sizeof(frame))) {
        report(0);
        return 0;
    }
    const int err = (n < 0) ? errno : EIO;
    switch (err) {
    case ENETDOWN:   /* 인터페이스가 내려감: 소켓은 그대로 두면 올라온 뒤 다시 보내짐 */
    case ENOBUFS:    /* 송신 큐가 참 (ACK하는 노드 없음, 버스 오프): 이번 프레임만 버림 */
    case EAGAIN:
        break;
    default:         /* 인터페이스가 없어짐 등: 다음 주기에 다시 엶 */
        close_socket();
        break;
    }
    report(err);
    return -err;
}

/* 상태가 바뀔 때만 한 줄 (10 Hz로 같은 오류를 계속 찍지 않게) */
void CanTx::report(int err)
{
    if (err == 0) {
        if (last_err_ != 0) {
            (void)printf("[can_tx] %s resumed after %ld failures\n", ifname_.c_str(), fail_count_);
        }
        fail_count_ = 0;
    } else {
        fail_count_++;
        if (err != last_err_) {
            (void)fprintf(stderr, "[can_tx] %s: %s\n", ifname_.c_str(), strerror(err));
        }
    }
    last_err_ = err;
}
