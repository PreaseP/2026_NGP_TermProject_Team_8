#pragma once

#include "GameServer.h"
#include "NetworkServer.h"

class ServerApp {
private:
	NetworkServer network;
	GameServer game;
	RecvEventQueue recvQueue;
	SendRequestQueue sendQueue;
	HANDLE stopEvent = nullptr; // 게임 스레드에 종료를 알리는 이벤트
	HANDLE gameThreadHandle = nullptr;

	static BOOL WINAPI ConsoleHandler(DWORD ctrlType);

public:
	bool Init(unsigned short port);
	int Run(); // 게임 스레드를 시작하고 네트워크 루프를 실행한다.
	void Shutdown();
};
