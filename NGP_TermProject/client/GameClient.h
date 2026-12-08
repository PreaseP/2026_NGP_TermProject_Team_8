#pragma once

#include "NetworkClient.h"
#include "InputHandler.h"
#include <string>
#include <unordered_map>
#include <gl/glm/glm.hpp>

enum CLIENT_STATE { CLIENT_LOGIN, CLIENT_LOBBY, CLIENT_ROOM, CLIENT_PLAYING, CLIENT_RESULT };

struct ClientObject {
    int objectId = -1;
    OBJECT_TYPE type = OBJ_CHARACTER;
    CHARACTER_TYPE character = CHAR_NONE;
    unsigned char ownerSlot = 0xFF; // 눈덩이를 던진 자리. 소유자가 없으면 0xFF.
    bool powered = false; // 강화된 눈덩이인지 저장한다.
    bool powerUpActive = false;
    bool shieldActive = false;
    float height = 0.0f;
    float targetHeight = 0.0f;
    float startHeight = 0.0f; // 높이가 바뀌기 시작할 때 보이던 높이
    float wallBaseY = 0.0f; // 고정할 눈 벽의 밑면 위치
    glm::vec3 renderPos{0.0f};
    glm::vec3 prevPos{0.0f}; // 위치 보간을 시작할 때의 렌더링 좌표
    glm::vec3 targetPos{0.0f};
    float lerpT = 1.0f; // 위치 또는 눈 벽 높이의 보간 진행률(0~1)
    ARM_STATE armState = ARM_IDLE;
};

struct ClientInventory {
    ITEM_TYPE item = ITEM_SHIELD;
    bool hasItem = false;

    bool Has(ITEM_TYPE requestedItem) const {
        return hasItem && item == requestedItem;
    }
};

class GameClient {
public:
    const char* GetName() const { return inputHandler.GetName(); }
    const char* GetServerAddress() const { return inputHandler.GetServerAddress(); }
    bool IsServerAddressFocused() const { return inputHandler.IsServerAddressFocused(); }
    bool IsServerAddressSelected() const { return inputHandler.IsServerAddressSelected(); }
    void FocusServerAddress(bool focus) { inputHandler.FocusServerAddress(focus); }
    bool SetServerAddress(const char* address);
    const std::string& GetErrorMessage() const { return errorMessage; }
    int GetMyRoomId() const { return myRoomId; }
    int GetMySlot() const { return mySlot; }
    const S2C_GameStartResult* GetGameStartResult() const {
        return gameStartResult.success ? &gameStartResult : nullptr;
    }
    const S2C_GameOver* GetGameOverResult() const {
        return currentState == CLIENT_RESULT ? &gameOverResult : nullptr;
    }
    const ClientObject* GetObject(int objectId) const {
        const auto found = objects.find(objectId);
        return found != objects.end() ? &found->second : nullptr;
    }
    const std::unordered_map<int, ClientObject>& GetObjects() const { return objects; }
    int GetHP(int slot) const {
        if (slot < 0 || slot >= MAX_ROOM_PLAYERS) return 0;
        return hp[slot];
    }
    bool TryGetHeldItem(ITEM_TYPE& item) const {
        if (!inventory.hasItem) return false;
        item = inventory.item;
        return true;
    }
    int GetItemGrantRemainingMs() const;
    bool ShouldFlashHearts() const;
    float GetHitEffectStrength(int slot) const;
    ULONGLONG GetLastShieldBlockMs(int slot) const {
        if (slot < 0 || slot >= MAX_ROOM_PLAYERS) return 0;
        return lastShieldBlockMs[slot];
    }
    const RoomPlayerInfo* GetRoomPlayer(int slot) const {
        if (slot < 0 || slot >= MAX_ROOM_PLAYERS) return nullptr;
        return &roomPlayers[slot];
    }
    bool IsCharacterConfirmed() const {
        const RoomPlayerInfo* me = GetRoomPlayer(mySlot);
        return me != nullptr && me->connected &&
            (me->character == CHAR_STEVE || me->character == CHAR_ALEX);
    }
    int GetRoomCount() const { return roomCount; }
    int GetSelectedRoomIndex() const { return selectedRoomIndex; }
    void MoveRoomSelection(int direction);
    const RoomSummary* GetRoom(int index) const {
        if (index < 0 || index >= roomCount) return nullptr;
        return &rooms[index];
    }
    bool ConsumeNameError() {
        const bool occurred = nameErrorEffect;
        nameErrorEffect = false;
        return occurred;
    }
    bool Init(const char* ip); // 서버 주소를 저장하고 클라이언트 상태와 네트워크를 초기화한다.
    void Shutdown();
    bool TryConnect(); // 저장된 서버에 접속을 시도한다. true여도 연결이 진행 중일 수 있다.
    void Tick(); // 입력 처리, 통신, 화면 보간을 갱신한다.
    bool RequestLogin(const char* name); // 닉네임을 검사하고 로그인 요청을 버퍼에 넣는다.
    bool QueueRequest(const void* packet, int packetSize); // 요청을 검증해 송신 버퍼에 등록한다.
    void PollNetwork();
    CLIENT_STATE GetState() const { return currentState; }
    void OnKeyUp(unsigned char key) { inputHandler.OnKeyUp(key); }
    void OnKeyDown(unsigned char key) { inputHandler.OnKeyDown(key); }
    void OnMouse(int button, int state) { inputHandler.OnMouse(button, state); }
    bool TryGetChargeSeconds(float& seconds) const { return inputHandler.TryGetChargeSeconds(seconds); }

private:
    void HandleDisconnect(); // 연결을 정리하고 로그인 화면으로 돌아간다.
    void HandleGameStartResult(const S2C_GameStartResult& result); // 경기 시작 결과를 반영해 경기 상태를 준비한다.
    void ClearWorld(); // 현재 경기의 데이터와 표시 상태를 초기화한다.

    void ProcessPacket(const unsigned char* packet); // 서버 패킷의 종류와 길이를 검증하고 처리한다.
    void ApplyWorldPacket(const unsigned char* packet); // 오브젝트, 피격, 아이템 등 경기 상태에 패킷을 반영한다.
    void UpdateVisuals(float dt); // 오브젝트 위치와 눈 벽 높이를 보간한다.

    CLIENT_STATE currentState = CLIENT_LOGIN;
    ULONGLONG lastTickMs = 0;
    ULONGLONG itemGrantCycleStartMs = 0;
    int mySessionId = -1;
    int myRoomId = -1;
    int mySlot = -1;
    RoomPlayerInfo roomPlayers[MAX_ROOM_PLAYERS]{};
    S2C_GameStartResult gameStartResult{};
    S2C_GameOver gameOverResult{};
    std::unordered_map<int, ClientObject> objects;
    int hp[MAX_ROOM_PLAYERS]{};
    ULONGLONG lastHitMs[MAX_ROOM_PLAYERS]{};
    ULONGLONG lastShieldBlockMs[MAX_ROOM_PLAYERS]{};
    ClientInventory inventory{};
    RoomSummary rooms[MAX_ROOMS]{};
    int roomCount = 0;
    int selectedRoomIndex = 0;
    std::string serverIp;
    std::string errorMessage;
    bool nameErrorEffect = false;
    NetworkClient network;
    InputHandler inputHandler{this};
};
