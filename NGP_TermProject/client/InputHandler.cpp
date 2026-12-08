#include "InputHandler.h"

#include "GameClient.h"
#include <gl/freeglut.h>
#include <cstring>

namespace {
    unsigned char MovementBit(unsigned char key) {
        switch (key) {
        case 'w': case 'W': return KEY_FORWARD;
        case 's': case 'S': return KEY_BACK;
        case 'a': case 'A': return KEY_LEFT;
        case 'd': case 'D': return KEY_RIGHT;
        default: return 0;
        }
    }
}
void InputHandler::OnKeyDown(unsigned char key)
{
    if (game == nullptr) return;
    if (game->GetState() == CLIENT_PLAYING) {
        moveKeys |= MovementBit(key);
        return;
    }

    if (game->GetState() == CLIENT_ROOM) {
        if (key != 27) return; // Esc 키
        C2S_LeaveRoom request{};
        request.type = C2S_LEAVE_ROOM;
        game->QueueRequest(&request, sizeof(request));
        return;
    }

    if (game->GetState() == CLIENT_LOBBY) {
        if (key != '\r') return;
        const int roomIndex = game->GetSelectedRoomIndex();
        const RoomSummary* room = game->GetRoom(roomIndex);
        if (room == nullptr) return;

        C2S_JoinRoom request{};
        request.type = C2S_JOIN_ROOM;
        request.room_id = room->room_id;
        game->QueueRequest(&request, sizeof(request));
        return;
    }
    if (game->GetState() != CLIENT_LOGIN) return;

    if (key == '\t') {
        FocusServerAddress(!serverAddressFocused);
        return;
    }
    if (key == 1 && serverAddressFocused) {
        serverAddressSelected = true;
        return;
    }
    if (key == '\r') { // Enter 키
        if (!game->SetServerAddress(serverAddress)) return;
        if (!game->RequestLogin(nameBuffer)) return;
        // 요청 등록 성공은 로그인 성공이 아니다. 상태 변경은 서버 응답에서 한다.
        return;
    }

    if (serverAddressFocused) {
        if (key == '\b') {
            if (serverAddressSelected) serverAddressLength = 0;
            else if (serverAddressLength > 0) --serverAddressLength;
            serverAddress[serverAddressLength] = '\0';
            serverAddressSelected = false;
        }
        else if ((key >= '0' && key <= '9') || key == '.') {
            if (serverAddressSelected) {
                serverAddressLength = 0;
                serverAddressSelected = false;
            }
            if (serverAddressLength < static_cast<int>(sizeof(serverAddress)) - 1) {
                serverAddress[serverAddressLength++] = static_cast<char>(key);
                serverAddress[serverAddressLength] = '\0';
            }
        }
        return;
    }

    if (key == '\b') { // Backspace 키
        if (nameLength > 0) {
            --nameLength;
            nameBuffer[nameLength] = '\0';
        }
        return;
    }

    if ((key >= 'A' && key <= 'Z') ||
        (key >= 'a' && key <= 'z') ||
        (key >= '0' && key <= '9')) {
        if (nameLength < MAX_NAME_LEN - 1) {
            nameBuffer[nameLength] = static_cast<char>(key);
            ++nameLength;
            nameBuffer[nameLength] = '\0';
        }
    }
}

void InputHandler::OnKeyUp(unsigned char key)
{
    if (game == nullptr || game->GetState() != CLIENT_PLAYING) return;
    moveKeys = static_cast<unsigned char>(moveKeys & ~MovementBit(key));
}

void InputHandler::OnMouse(int button, int state)
{
    if (game == nullptr || game->GetState() != CLIENT_PLAYING) return;

    if (button == GLUT_RIGHT_BUTTON && state == GLUT_DOWN) {
        C2S_UseItem request{};
        if (!game->TryGetHeldItem(request.item)) return;
        request.type = C2S_USE_ITEM;
        game->QueueRequest(&request, sizeof(request));
        return;
    }

    if (button != GLUT_LEFT_BUTTON) return;

    if (state == GLUT_DOWN) {
        if (attackPressed) return;
        if (std::chrono::steady_clock::now() - lastThrowTime < std::chrono::milliseconds(300)) return;

        C2S_ChargeStart request{};
        request.type = C2S_CHARGE_START;
        if (game->QueueRequest(&request, sizeof(request))) {
            attackPressed = true;
            chargeStartTime = std::chrono::steady_clock::now();
        }
        return;
    }

    if (state != GLUT_UP || !attackPressed) return;

    attackPressed = false;
    C2S_Throw request{};
    request.type = C2S_THROW;
    if (game->QueueRequest(&request, sizeof(request))) lastThrowTime = std::chrono::steady_clock::now();
}

bool InputHandler::TryGetChargeSeconds(float& seconds) const
{
    if (!attackPressed) return false;
    seconds = std::chrono::duration<float>(std::chrono::steady_clock::now() - chargeStartTime).count();
    return true;
}

void InputHandler::ProcessInput()
{
    if (game == nullptr || game->GetState() != CLIENT_PLAYING || moveKeys == previousKeys) return;
    C2S_Move request{};
    request.type = C2S_MOVE;
    request.move_keys = moveKeys;
    if (game->QueueRequest(&request, sizeof(request))) previousKeys = moveKeys;
}
void InputHandler::SetServerAddress(const char* address)
{
    std::size_t length = 0;
    while (length < sizeof(serverAddress) - 1 && address[length] != '\0') ++length;
    std::memmove(serverAddress, address, length);
    serverAddress[length] = '\0';
    serverAddressLength = static_cast<int>(length);
    serverAddressSelected = false;
}

// 이전 입력이 다음까지 남지 않게 한다. 닉네임과 요청 대상은 유지한다.
void InputHandler::Reset()
{
    moveKeys = 0;
    previousKeys = 0;
    attackPressed = false;
    lastThrowTime = {};
}
