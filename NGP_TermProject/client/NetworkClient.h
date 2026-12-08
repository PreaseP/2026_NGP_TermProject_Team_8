#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <cstddef>
#include <vector>
#include "../common/protocol.h"

enum NET_RESULT { NET_OK, NET_WOULD_BLOCK, NET_CLOSED, NET_ERROR };

class NetworkClient {
public:
    NetworkClient() = default;
    NetworkClient(const NetworkClient&) = delete;
    NetworkClient& operator=(const NetworkClient&) = delete;

    bool InitNetwork(); // Windows 소켓 사용을 준비한다.
    bool ConnectToServer(const char* ip, unsigned short port = SERVER_PORT); // 비동기로 접속을 시도한다. 결과는 PollConnect()로 확인한다.
    bool IsConnected() const; // 연결을 시도 중인 소켓도 포함해 소켓 보유 여부를 확인한다.
    bool IsConnecting() const { return connecting; }
    NET_RESULT PollConnect();
    bool QueuePacket(const void* packet); // 패킷 헤더의 size만큼 송신 버퍼에 복사한다.
    NET_RESULT FlushSendBuffer(); // 송신 버퍼를 전송하고, 전송이 막히면 남은 데이터를 보관한다.
    NET_RESULT ReceiveData(); // 받은 바이트를 수신 버퍼 뒤에 모은다.
    NET_RESULT ExtractPacket(unsigned char* out); // 완성 패킷 1개 추출. 미완성이면 NET_WOULD_BLOCK, 출력 버퍼나 길이 오류면 NET_ERROR.
    void Disconnect(); // 연결을 끊고 송수신 버퍼를 비운다. Winsock은 유지한다.
    void Shutdown(); // 서버 연결과 Winsock을 정리한다.

private:
    SOCKET sock = INVALID_SOCKET;
    bool connecting = false;
    ULONGLONG connectDeadline = 0;
    bool initialized = false;
    std::vector<unsigned char> sendBuffer;
    std::vector<unsigned char> recvBuffer;
    std::size_t recvReadOffset = 0;
};