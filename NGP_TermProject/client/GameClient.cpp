#include "GameClient.h"

#include <cstddef>
#include <timeapi.h>
#include <cmath>
#include <cstring>
#include <Windows.h>

// 서버의 발 높이를 모델과 카메라의 기준 높이로 맞춘다.
constexpr float CHARACTER_RENDER_OFFSET_Y = 1.0f;

static bool IsValidItemType(ITEM_TYPE item)
{
    return item == ITEM_SHIELD || item == ITEM_POWER_UP;
}

bool GameClient::Init(const char* ip)
{
    if (network.IsConnected()) {
        errorMessage = "Cannot initialize while connected.";
        return false;
    }

    if (ip == nullptr || ip[0] == '\0') {
        errorMessage = "Server IP is empty.";
        return false;
    }

    // 문자열 내용을 복사한다. 호출자가 전달한 원래 문자열이 사라져도 주소가 남는다.
    serverIp = ip;
    if (!network.InitNetwork()) {
        errorMessage = "Network initialization failed.";
        return false;
    }

    inputHandler.SetServerAddress(serverIp.c_str());
    lastTickMs = timeGetTime();
    currentState = CLIENT_LOGIN;
    mySessionId = -1;
    myRoomId = -1;
    mySlot = -1;
    ClearWorld();
    for (RoomPlayerInfo& player : roomPlayers) {
        player = {};
        player.character = CHAR_NONE;
    }
    for (RoomSummary& room : rooms) {
        room = {};
    }
    roomCount = 0;
    selectedRoomIndex = 0;
    inputHandler.Reset();
    nameErrorEffect = false;
    errorMessage.clear();
    return true;
}

void GameClient::Shutdown()
{
    network.Shutdown();
}

bool GameClient::SetServerAddress(const char* address)
{
    if (currentState != CLIENT_LOGIN) {
        errorMessage = "Server address can only be changed before login.";
        return false;
    }
    in_addr parsed{};
    if (address == nullptr || inet_pton(AF_INET, address, &parsed) != 1) {
        nameErrorEffect = false;
        errorMessage = "Enter a valid server IPv4 address.";
        return false;
    }
    if (serverIp != address) {
        network.Disconnect();
        serverIp = address;
    }
    inputHandler.SetServerAddress(serverIp.c_str());
    errorMessage.clear();
    return true;
}

bool GameClient::TryConnect()
{
    if (network.IsConnected()) {
        errorMessage.clear();
        return true;
    }
    if (serverIp.empty()) {
        errorMessage = "Call Init before connecting.";
        return false;
    }
    if (!network.ConnectToServer(serverIp.c_str())) {
        errorMessage = "Failed to connect to server: " + serverIp;
        return false;
    }

    currentState = CLIENT_LOGIN;
    errorMessage.clear();
    return true;
}

void GameClient::HandleDisconnect()
{
    network.Disconnect();
    ClearWorld();
    currentState = CLIENT_LOGIN;
    mySessionId = -1;
    myRoomId = -1;
    mySlot = -1;
    for (RoomPlayerInfo& player : roomPlayers) {
        player = {};
        player.character = CHAR_NONE;
    }
    for (RoomSummary& room : rooms) {
        room = {};
    }
    roomCount = 0;
    selectedRoomIndex = 0;
    inputHandler = InputHandler{this};
    inputHandler.SetServerAddress(serverIp.c_str());
    nameErrorEffect = false;
    errorMessage = "Connection lost. Enter your nickname and press GAME START.";
}

void GameClient::Tick()
{
    const ULONGLONG now = timeGetTime();
    const float dt = static_cast<float>(now - lastTickMs) / 1000.0f;
    lastTickMs = now;

    inputHandler.ProcessInput();
    PollNetwork();
    UpdateVisuals(dt);
}

// 로그인 성공 여부는 이후 서버 응답으로 확인한다.
bool GameClient::RequestLogin(const char* name)
{
    nameErrorEffect = false;
    if (currentState != CLIENT_LOGIN) {
        errorMessage = "Login is only available on the login screen.";
        return false;
    }
    if (name == nullptr || name[0] == '\0') {
        errorMessage = "Enter a nickname.";
        nameErrorEffect = true;
        return false;
    }

    // 마지막 한 칸은 문자열 끝을 나타내는 널 문자 자리다.
    std::size_t nameLength = 0;
    while (nameLength < MAX_NAME_LEN && name[nameLength] != '\0') {
        const char ch = name[nameLength];
        if (!((ch >= 'A' && ch <= 'Z') ||
              (ch >= 'a' && ch <= 'z') ||
              (ch >= '0' && ch <= '9'))) {
            errorMessage = "Use only English letters and numbers.";
            nameErrorEffect = true;
            return false;
        }
        ++nameLength;
    }
    if (nameLength >= MAX_NAME_LEN) {
        errorMessage = "Nickname is too long.";
        nameErrorEffect = true;
        return false;
    }

    if (!network.IsConnected() && !TryConnect()) return false;

    C2S_Login packet{}; // 모두 0으로 시작하므로 닉네임 뒤에 널 문자가 남는다.
    packet.size = static_cast<unsigned char>(sizeof(packet));
    packet.type = C2S_LOGIN;
    std::memcpy(packet.name, name, nameLength);

    if (!network.QueuePacket(&packet)) {
        errorMessage = "Failed to queue login request.";
        return false;
    }
    errorMessage.clear();
    return true;
}

void GameClient::MoveRoomSelection(int direction)
{
    if (currentState != CLIENT_LOBBY) return;
    if (direction != -1 && direction != 1) return;

    const int nextIndex = selectedRoomIndex + direction;
    if (nextIndex >= 0 && nextIndex < roomCount) {
        selectedRoomIndex = nextIndex;
    }
}

// 호출자는 요청 종류(type)와 내용을 채운다. 실제 송신은 PollNetwork에서 한다.
bool GameClient::QueueRequest(const void* packet, int packetSize)
{
    if (currentState == CLIENT_LOGIN) {
        errorMessage = "Log in before sending requests.";
        return false;
    }
    if (packet == nullptr || packetSize < 2 || packetSize > 255) {
        errorMessage = "Invalid request size.";
        return false;
    }

    unsigned char request[BUF_SIZE]{};
    std::memcpy(request, packet, packetSize);
    if (request[1] < C2S_JOIN_ROOM || request[1] > C2S_USE_ITEM) {
        errorMessage = "Invalid request type.";
        return false;
    }

    switch (request[1]) {
    case C2S_LEAVE_ROOM:
        if (currentState != CLIENT_ROOM || packetSize != sizeof(C2S_LeaveRoom)) {
            errorMessage = "Invalid leave room request.";
            return false;
        }
        break;

    case C2S_SELECT_CHARACTER:
        if (currentState != CLIENT_ROOM || packetSize != sizeof(C2S_SelectCharacter)) {
            errorMessage = "Invalid character selection request.";
            return false;
        }
        if (request[2] != CHAR_STEVE && request[2] != CHAR_ALEX) {
            errorMessage = "Invalid character selection.";
            return false;
        }
        if (IsCharacterConfirmed()) {
            errorMessage = "Character selection is already confirmed.";
            return false;
        }
        break;

    case C2S_GAME_START:
        if (currentState != CLIENT_ROOM || packetSize != sizeof(C2S_GameStart)) {
            errorMessage = "Invalid game start request.";
            return false;
        }
        break;

    case C2S_MOVE: {
        const unsigned char allowedKeys = KEY_FORWARD | KEY_BACK | KEY_LEFT | KEY_RIGHT;
        if (currentState != CLIENT_PLAYING || packetSize != sizeof(C2S_Move) ||
            (request[2] & ~allowedKeys) != 0) {
            errorMessage = "Invalid movement request.";
            return false;
        }
        break;
    }

    case C2S_CHARGE_START:
        if (currentState != CLIENT_PLAYING || packetSize != sizeof(C2S_ChargeStart)) {
            errorMessage = "Invalid charge start request.";
            return false;
        }
        break;

    case C2S_THROW:
        if (currentState != CLIENT_PLAYING || packetSize != sizeof(C2S_Throw)) {
            errorMessage = "Invalid throw request.";
            return false;
        }
        break;

    case C2S_USE_ITEM: {
        if (currentState != CLIENT_PLAYING || packetSize != sizeof(C2S_UseItem)) {
            errorMessage = "Invalid use item request.";
            return false;
        }

        const ITEM_TYPE item = static_cast<ITEM_TYPE>(request[offsetof(C2S_UseItem, item)]);
        if (!IsValidItemType(item)) {
            errorMessage = "Invalid item type.";
            return false;
        }
        if (!inventory.Has(item)) {
            errorMessage = "Item is not in inventory.";
            return false;
        }
        break;
    }

    default:
        break;
    }

    request[0] = static_cast<unsigned char>(packetSize);
    if (!network.QueuePacket(request)) {
        HandleDisconnect();
        return false;
    }
    // 퇴장 응답 패킷이 없으므로 등록 성공 후 로비로 돌아간다.
    if (request[1] == C2S_LEAVE_ROOM) {
        ClearWorld();
        myRoomId = -1;
        mySlot = -1;
        for (RoomPlayerInfo& player : roomPlayers) {
            player = {};
            player.character = CHAR_NONE;
        }
        inputHandler.Reset();
        currentState = CLIENT_LOBBY;
    }
    errorMessage.clear();
    return true;
}

void GameClient::PollNetwork()
{
    if (!network.IsConnected()) return;
    if (network.IsConnecting()) {
        const NET_RESULT connectResult = network.PollConnect();
        if (connectResult == NET_WOULD_BLOCK) return;
        if (connectResult != NET_OK) {
            errorMessage = "Failed to connect to server: " + serverIp;
            return;
        }
    }

    const NET_RESULT sendResult = network.FlushSendBuffer();
    if (sendResult == NET_CLOSED || sendResult == NET_ERROR) {
        HandleDisconnect();
        return;
    }
    // 송신이 잠시 막혀도 수신은 시도한다. 못 보낸 데이터는 다음 호출에서 다시 보낸다.
    const NET_RESULT recvResult = network.ReceiveData();

    // 서버가 연결을 끊었어도 그 전에 받은 완성된 패킷은 먼저 처리한다.
    unsigned char packet[BUF_SIZE];
    while (true) {
        const NET_RESULT packetResult = network.ExtractPacket(packet);
        if (packetResult == NET_WOULD_BLOCK) break;
        if (packetResult != NET_OK) {
            HandleDisconnect();
            return;
        }

        ProcessPacket(packet);
        // 패킷 검사에서 연결을 끊었다면 그 오류 메시지를 유지하고 끝낸다.
        if (!network.IsConnected()) return;
    }

    if (recvResult == NET_CLOSED || recvResult == NET_ERROR) {
        HandleDisconnect();
        return;
    }
}

void GameClient::ClearWorld()
{
    objects.clear();
    inventory = {};
    itemGrantCycleStartMs = 0;
    for (int slot = 0; slot < MAX_ROOM_PLAYERS; ++slot) {
        hp[slot] = 0;
        lastHitMs[slot] = 0;
        lastShieldBlockMs[slot] = 0;
    }
    gameStartResult = {};
    gameOverResult = {};
    for (CHARACTER_TYPE& character : gameStartResult.character) {
        character = CHAR_NONE;
    }
}

int GameClient::GetItemGrantRemainingMs() const
{
    if (currentState != CLIENT_PLAYING) return 0;
    const ULONGLONG elapsed = GetTickCount64() - itemGrantCycleStartMs;
    return ITEM_INTERVAL_MS - static_cast<int>(elapsed % ITEM_INTERVAL_MS);
}

bool GameClient::ShouldFlashHearts() const
{
    if (mySlot < 0 || mySlot >= MAX_ROOM_PLAYERS || lastHitMs[mySlot] == 0) return false;

    constexpr ULONGLONG phaseMs = 140;
    constexpr ULONGLONG phaseCount = 6;
    const ULONGLONG phase = (GetTickCount64() - lastHitMs[mySlot]) / phaseMs;
    return phase < phaseCount && phase % 2 == 1;
}

float GameClient::GetHitEffectStrength(int slot) const
{
    if (slot < 0 || slot >= MAX_ROOM_PLAYERS || lastHitMs[slot] == 0) return 0.0f;

    constexpr ULONGLONG durationMs = 150;
    const ULONGLONG elapsedMs = GetTickCount64() - lastHitMs[slot];
    if (elapsedMs >= durationMs) return 0.0f;

    const float remaining = 1.0f - static_cast<float>(elapsedMs) / durationMs;
    return remaining * remaining * (3.0f - 2.0f * remaining);
}

void GameClient::HandleGameStartResult(const S2C_GameStartResult& result)
{
    if (!result.success) {
        errorMessage = "Game could not start. Check players and character selections.";
        return;
    }
    for (int slot = 0; slot < MAX_ROOM_PLAYERS; ++slot) {
        if ((result.character[slot] != CHAR_STEVE && result.character[slot] != CHAR_ALEX) ||
            !std::isfinite(result.x[slot]) || !std::isfinite(result.y[slot]) ||
            !std::isfinite(result.z[slot])) {
            HandleDisconnect();
            return;
        }
    }
    ClearWorld();
    gameStartResult = result;
    itemGrantCycleStartMs = GetTickCount64(); // 서버 시각을 받기 전까지 쓸 표시 기준
    for (int slot = 0; slot < MAX_ROOM_PLAYERS; ++slot) {
        ClientObject player{};
        player.objectId = slot;
        player.type = OBJ_CHARACTER;
        player.character = result.character[slot];
        player.renderPos = glm::vec3(result.x[slot], result.y[slot] + CHARACTER_RENDER_OFFSET_Y, result.z[slot]);
        player.prevPos = player.renderPos;
        player.targetPos = player.renderPos;
        player.lerpT = 1.0f;
        player.armState = ARM_IDLE;
        objects[slot] = player;
        hp[slot] = MAX_HP;
    }
    inputHandler.Reset();
    errorMessage.clear();
    currentState = CLIENT_PLAYING;
}


void GameClient::ApplyWorldPacket(const unsigned char* packet)
{
    if (packet[1] == S2C_ADD_OBJECT) {
        S2C_AddObject added{};
        std::memcpy(&added, packet, sizeof(added));
        if (added.obj_type == OBJ_SNOW_WALL) {
            if (added.object_id < OBJ_ID_SNOW_WALL_START ||
                !std::isfinite(added.x) || !std::isfinite(added.y) || !std::isfinite(added.z) ||
                !std::isfinite(added.height) || added.height <= 0.0f) {
                HandleDisconnect();
                return;
            }

            ClientObject wall{};
            wall.objectId = added.object_id;
            wall.type = OBJ_SNOW_WALL;
            wall.height = 0.0f;
            wall.targetHeight = added.height;
            wall.startHeight = 0.0f;
            wall.lerpT = 0.0f;
            wall.wallBaseY = added.y - added.height * 0.5f; // 중심에서 높이의 절반을 빼면 밑면이다.
            wall.renderPos = glm::vec3(added.x, wall.wallBaseY, added.z);
            wall.prevPos = wall.renderPos;
            wall.targetPos = wall.renderPos;
            objects[wall.objectId] = wall;
            return;
        }

        const unsigned char poweredValue = packet[offsetof(S2C_AddObject, powered)];
        if (added.obj_type != OBJ_SNOWBALL ||
            added.object_id < OBJ_ID_SNOWBALL_START ||
            added.object_id >= OBJ_ID_SNOW_WALL_START ||
            added.owner_slot >= MAX_ROOM_PLAYERS ||
            !std::isfinite(added.x) || !std::isfinite(added.y) || !std::isfinite(added.z) ||
            poweredValue > 1) {
            HandleDisconnect();
            return;
        }
        ClientObject snowball{};
        snowball.objectId = added.object_id;
        snowball.type = OBJ_SNOWBALL;
        snowball.ownerSlot = added.owner_slot;
        snowball.powered = added.powered;
        // 처음에는 세 위치를 생성 위치로 맞춰 바로 놓는다.
        snowball.renderPos = glm::vec3(added.x, added.y, added.z);
        snowball.prevPos = snowball.renderPos;
        snowball.targetPos = snowball.renderPos;
        snowball.lerpT = 1.0f;
        objects[snowball.objectId] = snowball;
        return;
    }

    if (packet[1] == S2C_REMOVE_OBJECT) {
        S2C_RemoveObject removed{};
        std::memcpy(&removed, packet, sizeof(removed));
        const auto found = objects.find(removed.object_id);
        if (found != objects.end() && found->second.type == OBJ_SNOWBALL) {
            objects.erase(found);
        }
        return;
    }

    if (packet[1] == S2C_HIT) {
        S2C_Hit hit{};
        std::memcpy(&hit, packet, sizeof(hit));
        const unsigned char blockedValue = packet[offsetof(S2C_Hit, blocked)];
        if (hit.target_slot >= MAX_ROOM_PLAYERS || hit.hp < 0 || hit.hp > MAX_HP || blockedValue > 1) {
            HandleDisconnect();
            return;
        }
        if (hit.blocked) {
            lastShieldBlockMs[hit.target_slot] = GetTickCount64();
        }
        int& targetHp = hp[hit.target_slot];
        if (hit.hp < targetHp) {
            lastHitMs[hit.target_slot] = GetTickCount64();
        }
        targetHp = hit.hp;
        return;
    }

    if (packet[1] == S2C_ITEM_GET) {
        S2C_ItemGet received{};
        std::memcpy(&received, packet, sizeof(received));
        if (!IsValidItemType(received.item)) {
            HandleDisconnect();
            return;
        }
        // 실제 지급 알림을 받으면 다음 20초 주기를 여기서 다시 맞춘다.
        itemGrantCycleStartMs = GetTickCount64();
        if (!inventory.hasItem) {
            inventory = { received.item, true };
        }
        return;
    }

    if (packet[1] == S2C_ITEM_USED) {
        S2C_ItemUsed used{};
        std::memcpy(&used, packet, sizeof(used));
        if (used.user_slot >= MAX_ROOM_PLAYERS || !IsValidItemType(used.item)) {
            HandleDisconnect();
            return;
        }
        if (used.user_slot == mySlot && inventory.Has(used.item)) {
            inventory = {};
        }
        return;
    }

    if (packet[1] == S2C_STATUS_CHANGE) {
        S2C_StatusChange state{};
        std::memcpy(&state, packet, sizeof(state));

        if (state.status == STATUS_WALL_HEIGHT) {
            if (!std::isfinite(state.value) || state.value <= 0.0f) {
                HandleDisconnect();
                return;
            }
            const auto found = objects.find(state.object_id);
            if (found == objects.end() || found->second.type != OBJ_SNOW_WALL) return;

            ClientObject& wall = found->second;
            if (wall.targetHeight == state.value) return;

            // 지금 보이는 높이에서 새 목표 높이까지 이어서 바꾼다.
            wall.startHeight = wall.height;
            wall.targetHeight = state.value;
            wall.lerpT = 0.0f;
            return;
        }

        if (state.status == STATUS_SHIELD || state.status == STATUS_POWER_UP) {
            if (state.object_id < 0 || state.object_id >= MAX_ROOM_PLAYERS ||
                (state.value != 0.0f && state.value != 1.0f)) {
                HandleDisconnect();
                return;
            }

            const auto found = objects.find(state.object_id);
            if (found == objects.end() || found->second.type != OBJ_CHARACTER) return;

            ClientObject& player = found->second;
            const bool active = (state.value == 1.0f);
            if (state.status == STATUS_SHIELD) {
                player.shieldActive = active;
            } else {
                player.powerUpActive = active;
            }
            return;
        }

        if (state.status != STATUS_ARM_STATE) return;
        if (state.object_id < 0 ||
            (state.value != ARM_IDLE && state.value != ARM_RUN &&
             state.value != ARM_CHARGE && state.value != ARM_THROW)) {
            HandleDisconnect();
            return;
        }
        const auto found = objects.find(state.object_id);
        if (found == objects.end() || found->second.type != OBJ_CHARACTER) return;
        found->second.armState = static_cast<ARM_STATE>(state.value);
        return;
    }
    if (packet[1] != S2C_MOVE_OBJECT) return;
    S2C_MoveObject movement{};
    std::memcpy(&movement, packet, sizeof(movement));
    if (movement.object_id < 0 || !std::isfinite(movement.x) ||
        !std::isfinite(movement.y) || !std::isfinite(movement.z)) {
        HandleDisconnect();
        return;
    }
    const auto found = objects.find(movement.object_id);
    if (found == objects.end()) return;

    ClientObject& object = found->second;
    if (object.type != OBJ_CHARACTER && object.type != OBJ_SNOWBALL) return;

    float targetY = movement.y;
    if (object.type == OBJ_CHARACTER) {
        targetY += CHARACTER_RENDER_OFFSET_Y;
    }

    object.prevPos = object.renderPos;
    object.targetPos = glm::vec3(movement.x, targetY, movement.z);
    object.lerpT = 0.0f;
}

void GameClient::UpdateVisuals(float dt)
{
    if (currentState != CLIENT_PLAYING) return;
    constexpr float moveDuration = 0.033f;
    constexpr float localMoveDuration = 0.050f;
    constexpr float wallHeightDuration = 1.5f;
    for (auto& entry : objects) {
        ClientObject& object = entry.second;
        if (object.lerpT >= 1.0f) continue;

        if (object.type == OBJ_SNOW_WALL) {
            object.lerpT = glm::min(object.lerpT + dt / wallHeightDuration, 1.0f);
            // 처음에 빠르게 자라고 목표 높이에 가까워지면 천천히 자란다.
            const float progress = 1.0f - std::pow(1.0f - object.lerpT, 4.0f);
            object.height = glm::mix(object.startHeight, object.targetHeight, progress);
            object.renderPos.y = object.wallBaseY + object.height * 0.5f;
            continue;
        }

        // 카메라가 따라가는 내 위치에는 보간 시간을 한 프레임 정도 늘린다.
        const float duration = object.type == OBJ_CHARACTER && object.objectId == mySlot
            ? localMoveDuration : moveDuration;
        object.lerpT = glm::min(object.lerpT + dt / duration, 1.0f);
        object.renderPos = glm::mix(object.prevPos, object.targetPos, object.lerpT);
    }
}

void GameClient::ProcessPacket(const unsigned char* packet)
{
    if (packet == nullptr || packet[0] < sizeof(PacketHeader)) {
        HandleDisconnect();
        return;
    }

    std::size_t expectedSize = 0;
    switch (packet[1]) {
    case S2C_LOGIN_RESULT:
        expectedSize = sizeof(S2C_LoginResult);
        break;
    case S2C_ROOM_LIST:
        expectedSize = sizeof(S2C_RoomList);
        break;
    case S2C_JOIN_ROOM_RESULT:
        expectedSize = sizeof(S2C_JoinRoomResult);
        break;
    case S2C_ROOM_INFO:
        expectedSize = sizeof(S2C_RoomInfo);
        break;
    case S2C_GAME_START_RESULT:
        expectedSize = sizeof(S2C_GameStartResult);
        break;
    case S2C_ADD_OBJECT:
        expectedSize = sizeof(S2C_AddObject);
        break;
    case S2C_MOVE_OBJECT:
        expectedSize = sizeof(S2C_MoveObject);
        break;
    case S2C_REMOVE_OBJECT:
        expectedSize = sizeof(S2C_RemoveObject);
        break;
    case S2C_STATUS_CHANGE:
        expectedSize = sizeof(S2C_StatusChange);
        break;
    case S2C_HIT:
        expectedSize = sizeof(S2C_Hit);
        break;
    case S2C_ITEM_GET:
        expectedSize = sizeof(S2C_ItemGet);
        break;
    case S2C_ITEM_USED:
        expectedSize = sizeof(S2C_ItemUsed);
        break;
    case S2C_GAME_OVER:
        expectedSize = sizeof(S2C_GameOver);
        break;
    default:
        HandleDisconnect();
        return;
    }

    if (packet[0] != expectedSize) {
        HandleDisconnect();
        return;
    }

    if (packet[1] == S2C_GAME_START_RESULT && currentState == CLIENT_ROOM) {
        const unsigned char success = packet[offsetof(S2C_GameStartResult, success)];
        if (success > 1) {
            HandleDisconnect();
            return;
        }
        S2C_GameStartResult result{};
        std::memcpy(&result, packet, sizeof(result));
        HandleGameStartResult(result);
        return;
    }
    if (packet[1] == S2C_GAME_OVER && currentState == CLIENT_PLAYING) {
        S2C_GameOver result{};
        std::memcpy(&result, packet, sizeof(result));
        if (result.winner_slot >= MAX_ROOM_PLAYERS ||
            (result.reason != END_HP_ZERO && result.reason != END_OPPONENT_LEFT)) {
            HandleDisconnect();
            return;
        }

        gameOverResult = result;
        inputHandler.Reset();
        currentState = CLIENT_RESULT;
        return;
    }
    if (currentState == CLIENT_PLAYING &&
        (packet[1] == S2C_ADD_OBJECT || packet[1] == S2C_MOVE_OBJECT ||
         packet[1] == S2C_REMOVE_OBJECT || packet[1] == S2C_STATUS_CHANGE ||
         packet[1] == S2C_HIT || packet[1] == S2C_ITEM_GET ||
         packet[1] == S2C_ITEM_USED)) {
        ApplyWorldPacket(packet);
        return;
    }
    if (packet[1] == S2C_LOGIN_RESULT && currentState == CLIENT_LOGIN) {
        S2C_LoginResult result{};
        std::memcpy(&result, packet, sizeof(result));
        if (result.result == LOGIN_OK && result.session_id >= 0) {
            mySessionId = result.session_id;
            currentState = CLIENT_LOBBY;
            selectedRoomIndex = 0;
            inputHandler.Reset();
            errorMessage.clear();
        }
        else if (result.result == LOGIN_INVALID_NAME) {
            errorMessage = "Nickname rejected. Use 1-15 letters or numbers.";
            nameErrorEffect = true;
        }
        else if (result.result == LOGIN_SERVER_FULL) {
            HandleDisconnect();
            errorMessage = "Server is full. Please try again later.";
        }
        else {
            HandleDisconnect();
        }
    }

    if (packet[1] == S2C_JOIN_ROOM_RESULT && currentState == CLIENT_LOBBY) {
        S2C_JoinRoomResult result{};
        std::memcpy(&result, packet, sizeof(result));
        switch (result.result) {
        case JOIN_OK:
            if (result.room_id >= MAX_ROOMS || result.my_slot >= MAX_ROOM_PLAYERS) {
                HandleDisconnect();
                return;
            }
            myRoomId = result.room_id;
            mySlot = result.my_slot;
            ClearWorld();
            for (RoomPlayerInfo& player : roomPlayers) {
                player = {};
                player.character = CHAR_NONE;
            }
            currentState = CLIENT_ROOM;
            inputHandler.Reset();
            errorMessage.clear();
            break;
        case JOIN_ROOM_FULL:
            errorMessage = "Room is full. Choose another room.";
            break;
        case JOIN_ROOM_PLAYING:
            errorMessage = "Room is already playing. Choose another room.";
            break;
        case JOIN_INVALID_ROOM:
            errorMessage = "Room does not exist. Choose another room.";
            break;
        default:
            HandleDisconnect();
            return;
        }
    }

    // 정상 종료와 상대 이탈 모두 결과 화면에서 방 복귀를 기다린다.
    const bool returningAfterMatch = currentState == CLIENT_RESULT;
    if (packet[1] == S2C_ROOM_INFO && (currentState == CLIENT_ROOM || returningAfterMatch)) {
        S2C_RoomInfo roomInfo{};
        std::memcpy(&roomInfo, packet, sizeof(roomInfo));
        if (roomInfo.room_id >= MAX_ROOMS || roomInfo.room_id != myRoomId) {
            HandleDisconnect();
            return;
        }

        for (RoomPlayerInfo& player : roomInfo.players) {
            unsigned char connected = 0;
            std::memcpy(&connected, &player.connected, sizeof(connected));
            if (connected > 1) {
                HandleDisconnect();
                return;
            }
            if (connected == 0) {
                player = {};
                player.character = CHAR_NONE;
                continue;
            }
            if (player.character != CHAR_STEVE && player.character != CHAR_ALEX &&
                player.character != CHAR_NONE) {
                HandleDisconnect();
                return;
            }

            // 이름 규칙은 다시 검사하지 않고 문자열 끝만 보장한다.
            player.name[MAX_NAME_LEN - 1] = '\0';
        }

        if (returningAfterMatch) {
            if (mySlot < 0 || mySlot >= MAX_ROOM_PLAYERS ||
                !roomInfo.players[mySlot].connected ||
                roomInfo.players[mySlot].character != CHAR_NONE) {
                return;
            }

            ClearWorld();
            inputHandler.Reset();
            errorMessage.clear();
            currentState = CLIENT_ROOM;
        }

        // 두 자리 모두 검사가 끝나면 저장된 정보를 한 번에 바꾼다.
        std::memcpy(roomPlayers, roomInfo.players, sizeof(roomPlayers));
    }

    if (packet[1] == S2C_ROOM_LIST && currentState == CLIENT_LOBBY) {
        S2C_RoomList roomList{};
        std::memcpy(&roomList, packet, sizeof(roomList));
        if (roomList.room_count > MAX_ROOMS) {
            HandleDisconnect();
            return;
        }

        RoomSummary newRooms[MAX_ROOMS]{};
        const RoomSummary* selectedRoom = GetRoom(selectedRoomIndex);
        int newSelectedIndex = 0; // 선택한 방이 사라지면 첫 번째 방으로 돌아간다.
        bool seenRooms[MAX_ROOMS]{};
        for (int i = 0; i < roomList.room_count; ++i) {
            const RoomSummary& room = roomList.rooms[i];
            if (room.room_id >= MAX_ROOMS || seenRooms[room.room_id] ||
                room.player_count > MAX_ROOM_PLAYERS ||
                (room.state != ROOM_WAITING && room.state != ROOM_PLAYING && room.state != ROOM_RESULT)) {
                HandleDisconnect();
                return;
            }
            seenRooms[room.room_id] = true;
            newRooms[i] = room;
            if (selectedRoom != nullptr && selectedRoom->room_id == room.room_id) {
                newSelectedIndex = i; // 목록 순서가 바뀌어도 같은 방을 선택한다.
            }
        }

        // 모든 검사가 끝나면 이전 목록을 한 번에 바꾼다.
        std::memcpy(rooms, newRooms, sizeof(rooms));
        roomCount = roomList.room_count;
        selectedRoomIndex = newSelectedIndex;
    }
}
