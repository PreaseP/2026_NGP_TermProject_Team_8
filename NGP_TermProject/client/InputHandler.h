#pragma once

#include "../common/protocol.h"
#include <chrono>

class GameClient;

class InputHandler {
public:
    const char* GetName() const { return nameBuffer; }
    const char* GetServerAddress() const { return serverAddress; }
    bool IsServerAddressFocused() const { return serverAddressFocused; }
    bool IsServerAddressSelected() const { return serverAddressSelected; }
    void FocusServerAddress(bool focus) {
        serverAddressFocused = focus;
        serverAddressSelected = focus;
    }
    void SetServerAddress(const char* address);
    explicit InputHandler(GameClient* target) : game(target) {}
    void OnKeyDown(unsigned char key); // 현재 화면에 맞춰 이동·퇴장·입장·로그인 입력을 처리한다.
    void OnKeyUp(unsigned char key);
    void OnMouse(int button, int state); // 좌클릭으로 차징·투척, 우클릭으로 아이템 사용을 요청한다.
    bool TryGetChargeSeconds(float& seconds) const; // 차징 중일 때 경과 시간(초)을 돌려준다.
    void ProcessInput(); // 경기 중 이동 입력이 바뀌면 이동 요청을 등록한다.
    void Reset(); // 경기 입력과 투척 기록을 초기화한다.

private:
    GameClient* game = nullptr;
    unsigned char moveKeys = 0;
    unsigned char previousKeys = 0;
    bool attackPressed = false;
    std::chrono::steady_clock::time_point chargeStartTime{};
    std::chrono::steady_clock::time_point lastThrowTime{};
    char nameBuffer[MAX_NAME_LEN]{};
    int nameLength = 0;
    char serverAddress[16] = "127.0.0.1";
    int serverAddressLength = 9;
    bool serverAddressFocused = false;
    bool serverAddressSelected = false;
};