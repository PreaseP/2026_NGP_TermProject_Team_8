#pragma once

#include "NetSession.h"

#include <atomic>

class NetworkServer {
private:
	SOCKET listenSocket = INVALID_SOCKET;
	NetSession sessions[MAX_CONNECTIONS];
	int nextSessionId = 1;
	RecvEventQueue* recvQueue = nullptr;
	SendRequestQueue* sendQueue = nullptr;
	std::atomic<bool> running{false};

	void AcceptClients();
	void DisconnectClient(NetSession* session);
	void ProcessSendQueue();

public:
	bool Init(unsigned short port, RecvEventQueue* recvQueue, SendRequestQueue* sendQueue);
	void RunLoop();
	void Stop(); // 네트워크 루프 종료를 요청한다.
	void Close(); // 남은 전송을 시도한 뒤 소켓을 닫는다.
};
