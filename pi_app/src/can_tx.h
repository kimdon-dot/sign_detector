/* can_tx: SocketCAN 송신 (예전 Simulink "CAN Transmit" 블록 대신)
 * 막히지 않게 보냄(MSG_DONTWAIT): CAN이 고장 나도 송신 주기는 지킴 (SWR-04, 33)
 * 인터페이스가 내려가 있으면 실패만 세고, 다시 올라오면 그다음 주기부터 그대로 보냄 (재시작 없이, SWR-33)
 * 인터페이스가 없어졌으면 다음 주기마다 소켓을 다시 열어 봄 */
#ifndef CAN_TX_H
#define CAN_TX_H

#include <cstdint>
#include <string>

class CanTx {
public:
    explicit CanTx(std::string ifname);
    ~CanTx();
    CanTx(const CanTx &) = delete;
    CanTx &operator=(const CanTx &) = delete;

    /* 소켓을 미리 엶 (첫 send가 소켓 열기 · bind 시간만큼 늦게 나가지 않게). 실패해도 send가 다시 해 봄 */
    bool open();

    /* 표준 ID 프레임 1개. 반환: 0 성공, 실패면 -errno */
    int send(uint32_t id, const uint8_t *data, uint8_t len);

private:
    bool open_socket();
    void close_socket();
    void report(int err);

    std::string ifname_;
    int fd_ = -1;
    int last_err_ = 0;     /* 직전 결과 (0: 성공) */
    long fail_count_ = 0;  /* 연속 실패 수 */
};

#endif
