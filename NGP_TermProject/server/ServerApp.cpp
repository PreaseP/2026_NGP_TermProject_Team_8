#include "ServerApp.h"

#include <cstdio>
#include <cstdlib>

namespace {
	SRWLOCK consoleHandlerLock = SRWLOCK_INIT;
	ServerApp* activeApp = nullptr;
	HANDLE shutdownDone = nullptr;
}

bool ServerApp::Init(unsigned short port)
{
	if (stopEvent != nullptr) {
		return false;
	}

	WSADATA winsock{};
	if (WSAStartup(MAKEWORD(2, 2), &winsock) != 0) {
		return false;
	}

	stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	if (stopEvent == nullptr) {
		WSACleanup();
		return false;
	}

	recvQueue.Init();
	sendQueue.Init();

	if (!network.Init(port, &recvQueue, &sendQueue)
		|| !game.Init(&recvQueue, &sendQueue, stopEvent)) {
		network.Close();
		sendQueue.Destroy();
		recvQueue.Destroy();
		CloseHandle(stopEvent);
		stopEvent = nullptr;
		WSACleanup();
		return false;
	}

	return true;
}

int ServerApp::Run()
{
	if (stopEvent == nullptr || gameThreadHandle != nullptr) {
		return EXIT_FAILURE;
	}

	if (shutdownDone == nullptr) {
		shutdownDone = CreateEventW(nullptr, TRUE, FALSE, nullptr);
		if (shutdownDone == nullptr) {
			return EXIT_FAILURE;
		}
	}
	ResetEvent(shutdownDone);

	gameThreadHandle = CreateThread(nullptr, 0, GameServer::ThreadEntry, &game, 0, nullptr);
	if (gameThreadHandle == nullptr) {
		return EXIT_FAILURE;
	}

	AcquireSRWLockExclusive(&consoleHandlerLock);
	const bool registered = activeApp == nullptr
		&& SetConsoleCtrlHandler(ConsoleHandler, TRUE);
	if (registered) {
		activeApp = this;
	}
	ReleaseSRWLockExclusive(&consoleHandlerLock);
	if (!registered) {
		return EXIT_FAILURE;
	}

	std::puts("Server started. Press Ctrl+C to stop.");
	network.RunLoop();
	// RunLoop가 이 스레드에 남긴 Winsock 오류 코드로 종료 결과를 판단한다.
	return WSAGetLastError() == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

BOOL WINAPI ServerApp::ConsoleHandler(DWORD ctrlType)
{
	const bool closing = ctrlType == CTRL_CLOSE_EVENT
		|| ctrlType == CTRL_LOGOFF_EVENT || ctrlType == CTRL_SHUTDOWN_EVENT;
	if (ctrlType != CTRL_C_EVENT && ctrlType != CTRL_BREAK_EVENT && !closing) {
		return FALSE;
	}

	AcquireSRWLockShared(&consoleHandlerLock);
	const bool handled = activeApp != nullptr;
	if (handled) {
		activeApp->network.Stop();
	}
	ReleaseSRWLockShared(&consoleHandlerLock);
	if (handled && closing) {
		WaitForSingleObject(shutdownDone, 4000);
	}
	return handled ? TRUE : FALSE;
}

void ServerApp::Shutdown()
{
	if (stopEvent == nullptr) {
		return;
	}

	// 게임 스레드가 큐 사용을 끝낸 뒤 서버 자원을 닫는다.
	network.Stop();
	SetEvent(stopEvent);
	if (gameThreadHandle != nullptr) {
		WaitForSingleObject(gameThreadHandle, INFINITE);
		CloseHandle(gameThreadHandle);
		gameThreadHandle = nullptr;
	}

	network.Close();
	sendQueue.Destroy();
	recvQueue.Destroy();
	CloseHandle(stopEvent);
	stopEvent = nullptr;
	WSACleanup();
	if (shutdownDone != nullptr) {
		SetEvent(shutdownDone);
	}

	AcquireSRWLockExclusive(&consoleHandlerLock);
	const bool registered = activeApp == this;
	if (registered) {
		activeApp = nullptr;
	}
	ReleaseSRWLockExclusive(&consoleHandlerLock);
	if (registered) {
		SetConsoleCtrlHandler(ConsoleHandler, FALSE);
	}
}
