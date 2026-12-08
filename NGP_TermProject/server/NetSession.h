#pragma once

#include "ThreadQueue.h"

constexpr int RECV_BUFFER_SIZE = 1024;
constexpr int SEND_BUFFER_SIZE = 8192;

class NetSession {
public:
	bool			inUse = false; // 종료 이벤트 등록을 기다리는 슬롯도 사용 중이다.
	int				sessionId = INVALID_ID;
	SOCKET			socket = INVALID_SOCKET;
	unsigned char	recvBuffer[RECV_BUFFER_SIZE];
	int				recvSize = 0;
	unsigned char	sendBuffer[SEND_BUFFER_SIZE];
	int				sendSize = 0;
	int				sendOffset = 0; // 송신 버퍼에서 다음에 보낼 바이트의 위치
	bool			closeAfterSend = false;
	bool			recvStalled = false; // 수신 큐에 공간이 날 때까지 패킷 등록을 보류한 상태

	// 완성 패킷을 큐에 넣는다. readSocket이 false면 수신 버퍼만 처리한다.
	NET_RESULT ReceivePackets(RecvEventQueue* recvQueue, bool readSocket);
	// 종료가 예약된 연결은 남은 데이터를 다 보내면 NET_CLOSED를 반환한다.
	NET_RESULT FlushSendBuffer();
	short GetPollEvents() const;
};
