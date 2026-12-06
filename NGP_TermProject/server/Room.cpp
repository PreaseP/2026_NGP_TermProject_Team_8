#include "Room.h"
#include <cmath>
#include <algorithm>
#include <random>
#include "GameServer.h"

void Room::Init(int id, GameServer* owner)
{
    roomId = static_cast<unsigned char>(id);
    server = owner;
    state = ROOM_WAITING;
    resultEndMS = 0;
    nextSnowballID = OBJ_ID_SNOWBALL_START;
    memset(wallHeight, 0, sizeof(wallHeight));
    nextItemMs = 0;

    for (int i = 0; i < MAX_ROOM_PLAYERS; ++i) {
        playerSessionIds[i] = INVALID_ID;
        selectedCharacters[i] = CHAR_NONE;
        players[i] = PlayerState{};
    }
    for (Snowball& snowball : snowballs)
        snowball = Snowball{};
}

int Room::GetPlayerCount() const
{
    int count = 0;
    for (int i = 0; i < MAX_ROOM_PLAYERS; ++i) {
        if (playerSessionIds[i] != INVALID_ID)
            ++count;
    }
    return count;
}

bool Room::StartGame(ULONGLONG now)
{
    if (state != ROOM_WAITING || GetPlayerCount() != MAX_ROOM_PLAYERS)
        return false;

    for (int i = 0; i < MAX_ROOM_PLAYERS; ++i) {
        if (selectedCharacters[i] == CHAR_NONE)
            return false;
    }

    state = ROOM_PLAYING;
    ResetWorld();
    nextItemMs = now + ITEM_INTERVAL_MS;

    S2C_GameStartResult result{};
    result.size = sizeof(result);
    result.type = S2C_GAME_START_RESULT;
    result.success = true;
    for (int i = 0; i < MAX_ROOM_PLAYERS; ++i) {
        players[i] = PlayerState{};
        players[i].character = selectedCharacters[i];
        players[i].pos = SPAWN_POS[i];
        result.character[i] = selectedCharacters[i];
        result.x[i] = SPAWN_POS[i].x;
        result.y[i] = SPAWN_POS[i].y;
        result.z[i] = SPAWN_POS[i].z;
    }

    Broadcast(&result);
    server->SendRoomList(INVALID_ID);
    return true;
}

void Room::EndGame(int winnerSlot, END_REASON reason, ULONGLONG now)
{
    if (state != ROOM_PLAYING)
        return;

    state = ROOM_RESULT;
    resultEndMS = now + RESULT_DURATION_MS;

    S2C_GameOver result{};
    result.size = sizeof(result);
    result.type = S2C_GAME_OVER;
    result.winner_slot = static_cast<unsigned char>(winnerSlot);
    result.reason = reason;
    Broadcast(&result);
    server->SendRoomList(INVALID_ID);
}

void Room::ResetWorld()
{
    for (Snowball& snowball : snowballs)
        snowball = Snowball{};

    nextSnowballID = OBJ_ID_SNOWBALL_START;
    memset(wallHeight, 0, sizeof(wallHeight));
}

void Room::Broadcast(const void* packet) const
{
    for (int i = 0; i < MAX_ROOM_PLAYERS; ++i) {
        if (playerSessionIds[i] != INVALID_ID)
            server->SendPacket(playerSessionIds[i], packet);
    }
}

void Room::SendRoomInfo() const
{
    S2C_RoomInfo info{};
    info.size = sizeof(S2C_RoomInfo);
    info.type = S2C_ROOM_INFO;
    info.room_id = roomId;

    for (int i = 0; i < MAX_ROOM_PLAYERS; ++i) {
        RoomPlayerInfo& playerInfo = info.players[i];
        playerInfo = RoomPlayerInfo{};
        playerInfo.character = CHAR_NONE;

        const GameSession* session = (playerSessionIds[i] == INVALID_ID) ? nullptr : server->FindGameSession(playerSessionIds[i]);
        if (session == nullptr)
            continue;

        playerInfo.connected = true;
        memcpy(playerInfo.name, session->name, MAX_NAME_LEN);
        playerInfo.character = selectedCharacters[i];
    }

    Broadcast(&info);
}

void Room::SendStatusChange(int objectId, STATUS_TYPE type, float value) const
{
    S2C_StatusChange packet{};
    packet.size = sizeof(packet);
    packet.type = S2C_STATUS_CHANGE;
    packet.object_id = objectId;
    packet.status = type;
    packet.value = value;
    Broadcast(&packet);
}

void Room::SendMoveObject(int objectId, const glm::vec3& pos) const
{
    S2C_MoveObject packet{};
    packet.size = sizeof(packet);
    packet.type = S2C_MOVE_OBJECT;
    packet.object_id = objectId;
    packet.x = pos.x;
    packet.y = pos.y;
    packet.z = pos.z;
    Broadcast(&packet);
}

bool Room::WorldToGrid(float x, float z, int* gx, int* gz)
{
    const int cellX = static_cast<int>(std::floor(x / BLOCK_SIZE + 0.5f));
    const int cellZ = static_cast<int>(std::floor(z / BLOCK_SIZE + 0.5f));
    if (cellX < 0 || cellZ < 0 || cellX >= MAP_WIDTH || cellZ >= MAP_DEPTH)
        return false;

    *gx = cellX;
    *gz = cellZ;
    return true;
}

bool Room::IsBlockedByWall(const glm::vec3& pos, const glm::vec3& bbox) const
{
    const float halfX = bbox.x * 0.5f;
    const float halfZ = bbox.z * 0.5f;
    const float lastX = (MAP_WIDTH - 1) * BLOCK_SIZE;
    const float lastZ = (MAP_DEPTH - 1) * BLOCK_SIZE;

    int minX, minZ, maxX, maxZ;
    WorldToGrid(std::clamp(pos.x - halfX, 0.0f, lastX), std::clamp(pos.z - halfZ, 0.0f, lastZ), &minX, &minZ);
    WorldToGrid(std::clamp(pos.x + halfX, 0.0f, lastX), std::clamp(pos.z + halfZ, 0.0f, lastZ), &maxX, &maxZ);

    for (int gx = minX; gx <= maxX; ++gx) {
        for (int gz = minZ; gz <= maxZ; ++gz) {
            if (wallHeight[gx][gz] >= WALL_BLOCK_HEIGHT)
                return true;
        }
    }
    return false;
}

void Room::UpdateCharacters(ULONGLONG now, float dt)
{
    for (int slot = 0; slot < MAX_ROOM_PLAYERS; ++slot) {
        if (playerSessionIds[slot] == INVALID_ID)
            continue;

        PlayerState& player = players[slot];

        float forward = 0.0f;
        float right = 0.0f;
        if (player.moveKeys & KEY_FORWARD) forward += 1.0f;
        if (player.moveKeys & KEY_BACK)    forward -= 1.0f;
        if (player.moveKeys & KEY_RIGHT)   right += 1.0f;
        if (player.moveKeys & KEY_LEFT)    right -= 1.0f;

        float dx = -FORWARD_Z[slot] * right;
        float dz = FORWARD_Z[slot] * forward;
        const float length = std::sqrt(dx * dx + dz * dz);

        if (player.character != CHAR_NONE && length != 0.0f) {
            const CharacterStats& stats = CHARACTER_STATS[player.character];
            const float halfX = stats.bbox.x * 0.5f;
            const float halfZ = stats.bbox.z * 0.5f;
            const glm::vec3 before = player.pos;

            auto cellRange = [&](const glm::vec3& pos, glm::ivec2& low, glm::ivec2& high) {
                low.x = std::clamp(static_cast<int>(std::floor((pos.x - halfX) / BLOCK_SIZE + 0.5f)), 0, MAP_WIDTH - 1);
                low.y = std::clamp(static_cast<int>(std::floor((pos.z - halfZ) / BLOCK_SIZE + 0.5f)), 0, MAP_DEPTH - 1);
                high.x = std::clamp(static_cast<int>(std::floor((pos.x + halfX) / BLOCK_SIZE + 0.5f)), 0, MAP_WIDTH - 1);
                high.y = std::clamp(static_cast<int>(std::floor((pos.z + halfZ) / BLOCK_SIZE + 0.5f)), 0, MAP_DEPTH - 1);
            };

            glm::ivec2 low, high;
            cellRange(player.pos, low, high);
            float speed = stats.moveSpeed;
            bool onThinSnow = false;
            for (int gx = low.x; gx <= high.x; ++gx) {
                for (int gz = low.y; gz <= high.y; ++gz) {
                    if (wallHeight[gx][gz] > 0.0f && wallHeight[gx][gz] < WALL_BLOCK_HEIGHT)
                        onThinSnow = true;
                }
            }
            if (onThinSnow)
                speed *= THIN_SNOW_SPEED_RATE;

            const float step = speed * dt / length;
            dx *= step;
            dz *= step;

            auto canMove = [&](const glm::vec3& to) {
                if (!IsBlockedByWall(to, stats.bbox))
                    return true;
                if (!IsBlockedByWall(player.pos, stats.bbox))
                    return false;

                glm::ivec2 fromLow, fromHigh, toLow, toHigh;
                cellRange(player.pos, fromLow, fromHigh);
                cellRange(to, toLow, toHigh);
                for (int gx = toLow.x; gx <= toHigh.x; ++gx) {
                    for (int gz = toLow.y; gz <= toHigh.y; ++gz) {
                        const bool alreadyInside = gx >= fromLow.x && gx <= fromHigh.x && gz >= fromLow.y && gz <= fromHigh.y;
                        if (!alreadyInside && wallHeight[gx][gz] >= WALL_BLOCK_HEIGHT)
                            return false;
                    }
                }
                return true;
            };

            glm::vec3 next = player.pos;
            next.x = std::clamp(player.pos.x + dx, PLAY_MIN_X + halfX, PLAY_MAX_X - halfX);
            if (canMove(next))
                player.pos.x = next.x;

            next = player.pos;
            next.z = std::clamp(player.pos.z + dz, PLAY_MIN_Z[slot] + halfZ, PLAY_MAX_Z[slot] - halfZ);
            if (canMove(next))
                player.pos.z = next.z;

            if (player.pos != before)
                SendMoveObject(slot, player.pos);
        }

        ARM_STATE nextArm = ARM_IDLE;
        if (now < player.throwEndMs)
            nextArm = ARM_THROW;
        else if (player.charging)
            nextArm = ARM_CHARGE;
        else if (player.moveKeys != 0)
            nextArm = ARM_RUN;

        if (nextArm != player.armState) {
            player.armState = nextArm;
            SendStatusChange(slot, STATUS_ARM_STATE, static_cast<float>(nextArm));
        }
    }
}

void Room::StartCharge(int slot, ULONGLONG now)
{
    if (state != ROOM_PLAYING || slot < 0 || slot >= MAX_ROOM_PLAYERS)
        return;

    PlayerState& player = players[slot];
    if (player.charging || now < player.throwEndMs)
        return;

    player.charging = true;
    player.chargeStartMs = now;
}

int Room::AllocSnowballId()
{
    const int id = nextSnowballID;
    ++nextSnowballID;
    if (nextSnowballID >= OBJ_ID_SNOW_WALL_START)
        nextSnowballID = OBJ_ID_SNOWBALL_START;
    return id;
}

void Room::ThrowSnowball(int slot, ULONGLONG now)
{
    if (state != ROOM_PLAYING || slot < 0 || slot >= MAX_ROOM_PLAYERS)
        return;

    PlayerState& player = players[slot];
    if (!player.charging || player.character == CHAR_NONE)
        return;

    player.charging = false;

    Snowball* snowball = nullptr;
    for (Snowball& candidate : snowballs) {
        if (!candidate.active) {
            snowball = &candidate;
            break;
        }
    }
    if (snowball == nullptr)
        return;

    const ULONGLONG chargeMs = std::min<ULONGLONG>(now - player.chargeStartMs, MAX_CHARGE_MS);
    const float charge = static_cast<float>(chargeMs) / MAX_CHARGE_MS;
    const float speed = (MIN_THROW_SPEED + (MAX_THROW_SPEED - MIN_THROW_SPEED) * charge)
        * CHARACTER_STATS[player.character].throwPower;

    const glm::vec3 direction = glm::normalize(glm::vec3(0.0f, THROW_DIR_UP, FORWARD_Z[slot]));

    snowball->active = true;
    snowball->objectId = AllocSnowballId();
    snowball->ownerSlot = static_cast<unsigned char>(slot);
    snowball->powered = player.powerUp;
    snowball->pos = player.pos + glm::vec3(0.0f, THROW_START_UP, FORWARD_Z[slot] * THROW_START_FORWARD);
    snowball->vel = direction * speed;
    snowball->lifeTime = 0.0f;

    player.throwEndMs = now + THROW_ANIM_MS;
    if (player.powerUp) {
        player.powerUp = false;
        SendStatusChange(slot, STATUS_POWER_UP, 0.0f);
    }

    S2C_AddObject packet{};
    packet.size = sizeof(packet);
    packet.type = S2C_ADD_OBJECT;
    packet.object_id = snowball->objectId;
    packet.obj_type = OBJ_SNOWBALL;
    packet.owner_slot = snowball->ownerSlot;
    packet.x = snowball->pos.x;
    packet.y = snowball->pos.y;
    packet.z = snowball->pos.z;
    packet.height = 0.0f;
    packet.powered = snowball->powered;
    Broadcast(&packet);
}

bool Room::CheckSnowballHit(const Snowball& snowball, const PlayerState& player)
{
    if (player.character == CHAR_NONE)
        return false;

    const glm::vec3& bbox = CHARACTER_STATS[player.character].bbox;
    const glm::vec3 boxMin(player.pos.x - bbox.x * 0.5f, player.pos.y, player.pos.z - bbox.z * 0.5f);
    const glm::vec3 boxMax(player.pos.x + bbox.x * 0.5f, player.pos.y + bbox.y, player.pos.z + bbox.z * 0.5f);

    const glm::vec3 closest = glm::clamp(snowball.pos, boxMin, boxMax);
    const glm::vec3 diff = snowball.pos - closest;
    return glm::dot(diff, diff) <= SNOWBALL_RADIUS * SNOWBALL_RADIUS;
}

void Room::ApplyHit(int target, bool powered, ULONGLONG now)
{
    PlayerState& player = players[target];

    S2C_Hit packet{};
    packet.size = sizeof(packet);
    packet.type = S2C_HIT;
    packet.target_slot = static_cast<unsigned char>(target);

    if (player.shield) {
        player.shield = false;
        SendStatusChange(target, STATUS_SHIELD, 0.0f);
        packet.blocked = true;
    }
    else {
        const int damage = powered ? SNOWBALL_DAMAGE * 2 : SNOWBALL_DAMAGE;
        player.hp = std::max(0, player.hp - damage);
        packet.blocked = false;
    }

    packet.hp = player.hp;
    Broadcast(&packet);

    if (player.hp <= 0)
        EndGame(1 - target, END_HP_ZERO, now);
}

void Room::UpdateSnowballs(ULONGLONG now, float dt)
{
    struct PendingHit {
        Snowball* snowball;
        int targetSlot;
        float tickFraction;
    };
    PendingHit pendingHits[MAX_SNOWBALLS];
    int hitCount = 0;

    for (Snowball& snowball : snowballs) {
        if (!snowball.active)
            continue;

        snowball.lifeTime += dt;
        snowball.vel.y += GRAVITY * dt;

        if (snowball.lifeTime >= SNOWBALL_LIFETIME) {
            RemoveSnowball(snowball);
            continue;
        }

        const glm::vec3 startPos = snowball.pos;
        const glm::vec3 movement = snowball.vel * dt;
        // [12.07] 이동 경로를 눈덩이 지름 이하로 나눠 충돌을 검사한다.
        const int segments = (std::max)(1, static_cast<int>(std::ceil(
            glm::length(movement) / (2.0f * SNOWBALL_RADIUS))));
        bool hasPendingHit = false;
        for (int segment = 1; segment <= segments; ++segment) {
            const glm::vec3 prevPos = snowball.pos;
            snowball.pos = startPos + movement * (static_cast<float>(segment) / segments);

            int hitSlot = INVALID_ID;
            for (int slot = 0; slot < MAX_ROOM_PLAYERS; ++slot) {
                if (slot == snowball.ownerSlot || playerSessionIds[slot] == INVALID_ID)
                    continue;
                if (CheckSnowballHit(snowball, players[slot])) {
                    hitSlot = slot;
                    break;
                }
            }

            float hitFraction = 1.0f;
            glm::vec3 playerContact{};
            if (hitSlot != INVALID_ID) {
                // [12.07] 이 구간에서 플레이어에게 처음 닿는 위치를 찾는다.
                Snowball probe = snowball;
                const glm::vec3 step = snowball.pos - prevPos;
                float beforeHit = 0.0f;
                for (int i = 0; i < 16; ++i) {
                    const float middle = (beforeHit + hitFraction) * 0.5f;
                    probe.pos = prevPos + step * middle;
                    if (CheckSnowballHit(probe, players[hitSlot]))
                        hitFraction = middle;
                    else
                        beforeHit = middle;
                }
                playerContact = prevPos + step * hitFraction;
            }

            const bool outside = snowball.pos.x < PLAY_MIN_X || snowball.pos.x > PLAY_MAX_X
                || snowball.pos.z < PLAY_MIN_Z[0] || snowball.pos.z > PLAY_MAX_Z[1];
            int gx, gz;
            const bool inGrid = !outside && WorldToGrid(snowball.pos.x, snowball.pos.z, &gx, &gz);
            int wallX = INVALID_ID;
            int wallZ = INVALID_ID;
            if (inGrid) {
                // [12.07] 눈덩이 반지름이 닿는 칸까지 검사한다.
                const float halfBlock = BLOCK_SIZE * 0.5f;
                const float offsetX = snowball.pos.x - gx * BLOCK_SIZE;
                const float offsetZ = snowball.pos.z - gz * BLOCK_SIZE;
                const int firstX = gx > 0 && offsetX - SNOWBALL_RADIUS <= -halfBlock ? gx - 1 : gx;
                const int lastX = gx + 1 < MAP_WIDTH && offsetX + SNOWBALL_RADIUS >= halfBlock ? gx + 1 : gx;
                const int firstZ = gz > 0 && offsetZ - SNOWBALL_RADIUS <= -halfBlock ? gz - 1 : gz;
                const int lastZ = gz + 1 < MAP_DEPTH && offsetZ + SNOWBALL_RADIUS >= halfBlock ? gz + 1 : gz;

                const float radiusSq = SNOWBALL_RADIUS * SNOWBALL_RADIUS;
                float closestDistanceSq = radiusSq;
                for (int x = firstX; x <= lastX; ++x) {
                    for (int z = firstZ; z <= lastZ; ++z) {
                        const float height = wallHeight[x][z];
                        if (height <= 0.0f)
                            continue;

                        const glm::vec3 wallMin(x * BLOCK_SIZE - halfBlock, GROUND_TOP, z * BLOCK_SIZE - halfBlock);
                        const glm::vec3 wallMax(x * BLOCK_SIZE + halfBlock, GROUND_TOP + height, z * BLOCK_SIZE + halfBlock);
                        const glm::vec3 diff = snowball.pos - glm::clamp(snowball.pos, wallMin, wallMax);
                        float distanceSq = glm::dot(diff, diff);
                        if (distanceSq > radiusSq)
                            continue;

                        if (hitSlot != INVALID_ID) {
                            const glm::vec3 contactDiff = playerContact - glm::clamp(playerContact, wallMin, wallMax);
                            distanceSq = glm::dot(contactDiff, contactDiff);
                        }

                        if (distanceSq <= closestDistanceSq) {
                            closestDistanceSq = distanceSq;
                            wallX = x;
                            wallZ = z;
                        }
                    }
                }
            }

            if (hitSlot != INVALID_ID && wallX == INVALID_ID) {
                const float tickFraction = (segment - 1 + hitFraction) / segments;
                pendingHits[hitCount++] = { &snowball, hitSlot, tickFraction };
                hasPendingHit = true;
                break;
            }

            if (outside) {
                const bool behindFront = snowball.pos.z < PLAY_MIN_Z[0];
                const bool behindBack = snowball.pos.z > PLAY_MAX_Z[1];
                const float backZ = behindFront ? 0.0f : (MAP_DEPTH - 1) * BLOCK_SIZE;
                const bool hitBackWall = (behindFront || behindBack)
                    && snowball.pos.y >= GROUND_TOP && snowball.pos.y <= BACK_WALL_TOP;

                int backX, backGridZ;
                const bool addSnow = hitBackWall && WorldToGrid(snowball.pos.x, backZ, &backX, &backGridZ);
                RemoveSnowball(snowball);
                if (addSnow)
                    AddSnowWall(backX, backGridZ);
                break;
            }

            if (!inGrid) {
                RemoveSnowball(snowball);
                break;
            }

            const bool hitWall = wallX != INVALID_ID;
            const bool onGround = (snowball.pos.z >= PLAY_MIN_Z[0] && snowball.pos.z <= PLAY_MAX_Z[0])
                || (snowball.pos.z >= PLAY_MIN_Z[1] && snowball.pos.z <= PLAY_MAX_Z[1]);
            if (!onGround && snowball.pos.y < 0.0f) {
                RemoveSnowball(snowball);
                break;
            }

            const bool hitGround = onGround && snowball.pos.y <= GROUND_TOP;
            if (hitWall || hitGround) {
                int targetX = hitWall ? wallX : gx;
                int targetZ = hitWall ? wallZ : gz;

                int prevX, prevZ;
                if (hitWall && wallHeight[wallX][wallZ] >= WALL_BLOCK_HEIGHT) {
                    const float wallTop = GROUND_TOP + wallHeight[wallX][wallZ];
                    if (wallX != gx || wallZ != gz) {
                        if (snowball.pos.y <= wallTop) {
                            const float sideX = std::abs(snowball.pos.x - wallX * BLOCK_SIZE);
                            const float sideZ = std::abs(snowball.pos.z - wallZ * BLOCK_SIZE);
                            if (sideX > sideZ)
                                targetX = gx;
                            else
                                targetZ = gz;
                        }
                    } else if (WorldToGrid(prevPos.x, prevPos.z, &prevX, &prevZ) && (prevX != gx || prevZ != gz)) {
                        const int dirX = gx > prevX ? 1 : -1;
                        const int dirZ = gz > prevZ ? 1 : -1;
                        const float enterX = prevX == gx ? 0.0f
                            : ((gx - dirX * 0.5f) * BLOCK_SIZE - prevPos.x) / (snowball.pos.x - prevPos.x);
                        const float enterZ = prevZ == gz ? 0.0f
                            : ((gz - dirZ * 0.5f) * BLOCK_SIZE - prevPos.z) / (snowball.pos.z - prevPos.z);
                        const float enterY = prevPos.y + (snowball.pos.y - prevPos.y) * (std::max)(enterX, enterZ);

                        if (enterY <= wallTop) {
                            if (enterX > enterZ)
                                targetX = gx - dirX;
                            else
                                targetZ = gz - dirZ;
                        }
                    }
                }

                RemoveSnowball(snowball);
                AddSnowWall(targetX, targetZ);
                break;
            }
        }

        if (snowball.active && !hasPendingHit)
            SendMoveObject(snowball.objectId, snowball.pos);
    }

    // [12.07] 같은 갱신의 피격은 먼저 닿은 순서대로 처리한다.
    if (hitCount > 1) {
        std::sort(pendingHits, pendingHits + hitCount, [](const PendingHit& a, const PendingHit& b) {
            if (a.tickFraction == b.tickFraction)
                return a.snowball < b.snowball;
            return a.tickFraction < b.tickFraction;
        });
    }

    for (int i = 0; i < hitCount; ++i) {
        const PendingHit& hit = pendingHits[i];
        const bool powered = hit.snowball->powered;
        RemoveSnowball(*hit.snowball);
        ApplyHit(hit.targetSlot, powered, now);
        if (state != ROOM_PLAYING)
            return;
    }
}

void Room::ReturnToWaiting()
{
    state = ROOM_WAITING;
    resultEndMS = 0;
    nextItemMs = 0;
    ResetWorld();

    for (int i = 0; i < MAX_ROOM_PLAYERS; ++i) {
        players[i] = PlayerState{};
        selectedCharacters[i] = CHAR_NONE;
    }

    SendRoomInfo();
    server->SendRoomList(INVALID_ID);
}

void Room::Update(ULONGLONG now, float dt)
{
    switch (state) {
    case ROOM_PLAYING:
        UpdateCharacters(now, dt);
        UpdateSnowballs(now, dt);

        // [11.27] 경기 중 지급 시각이 되면 참가자에게 아이템을 지급한다.
        if (state == ROOM_PLAYING && now >= nextItemMs) {
            for (int slot = 0; slot < MAX_ROOM_PLAYERS; ++slot)
                GiveRandomItem(slot);
            nextItemMs = now + ITEM_INTERVAL_MS;
        }
        break;
    case ROOM_RESULT:
        if (now >= resultEndMS)
            ReturnToWaiting();
        break;
    default:
        break;
    }
}

void Room::GiveRandomItem(int slot)
{
    if (state != ROOM_PLAYING || slot < 0 || slot >= MAX_ROOM_PLAYERS)
        return;
    if (playerSessionIds[slot] == INVALID_ID)
        return;

    PlayerState& player = players[slot];
    if (player.itemCount >= MAX_ITEMS)
        return;

    static std::mt19937 randomEngine(std::random_device{}());
    std::uniform_int_distribution<int> itemDistribution(0, 1);
    const ITEM_TYPE item = (itemDistribution(randomEngine) == 0) ? ITEM_SHIELD : ITEM_POWER_UP;
    player.items[player.itemCount++] = item;

    S2C_ItemGet packet{};
    packet.size = sizeof(packet);
    packet.type = S2C_ITEM_GET;
    packet.item = item;
    server->SendPacket(playerSessionIds[slot], &packet);
}

void Room::UseItem(int slot, ITEM_TYPE item)
{
    if (state != ROOM_PLAYING || slot < 0 || slot >= MAX_ROOM_PLAYERS)
        return;
    if (playerSessionIds[slot] == INVALID_ID)
        return;

    PlayerState& player = players[slot];
    bool* effect;
    STATUS_TYPE status;
    switch (item) {
    case ITEM_SHIELD:
        effect = &player.shield;
        status = STATUS_SHIELD;
        break;
    case ITEM_POWER_UP:
        effect = &player.powerUp;
        status = STATUS_POWER_UP;
        break;
    default:
        return;
    }
    if (*effect)
        return;

    ITEM_TYPE* const end = player.items + player.itemCount;
    ITEM_TYPE* const found = std::find(player.items, end, item);
    if (found == end)
        return;

    // [11.23] 뒤의 아이템을 당겨서 빈칸 없이 보관한다.
    std::copy(found + 1, end, found);
    --player.itemCount;
    *effect = true;

    S2C_ItemUsed packet{};
    packet.size = sizeof(packet);
    packet.type = S2C_ITEM_USED;
    packet.user_slot = static_cast<unsigned char>(slot);
    packet.item = item;
    Broadcast(&packet);
    SendStatusChange(slot, status, 1.0f);
}

void Room::RemoveSnowball(Snowball& snowball)
{
    if (!snowball.active)
        return;

    snowball.active = false;

    S2C_RemoveObject packet{};
    packet.size = sizeof(packet);
    packet.type = S2C_REMOVE_OBJECT;
    packet.object_id = snowball.objectId;
    Broadcast(&packet);
}

void Room::AddSnowWall(int gx, int gz)
{
    if (gx < 0 || gx >= MAP_WIDTH || gz < 0 || gz >= MAP_DEPTH)
        return;

    const float cellZ = gz * BLOCK_SIZE;
    if (cellZ > PLAY_MAX_Z[0] && cellZ < PLAY_MIN_Z[1])
        return;

    const bool frontSide = gz < MAP_DEPTH / 2;
    const int backRow = frontSide ? 0 : MAP_DEPTH - 1;
    const int behindZ = frontSide ? gz - 1 : gz + 1;
    if (gz != backRow && wallHeight[gx][behindZ] < WALL_BLOCK_HEIGHT)
        return;

    float& height = wallHeight[gx][gz];
    if (height >= WALL_MAX_HEIGHT)
        return;

    const bool isNewWall = height == 0.0f;
    height = (std::min)(height + WALL_STEP, WALL_MAX_HEIGHT);
    const int objectId = OBJ_ID_SNOW_WALL_START + gx * 100 + gz;

    if (!isNewWall) {
        SendStatusChange(objectId, STATUS_WALL_HEIGHT, height);
        return;
    }

    S2C_AddObject packet{};
    packet.size = sizeof(packet);
    packet.type = S2C_ADD_OBJECT;
    packet.object_id = objectId;
    packet.obj_type = OBJ_SNOW_WALL;
    packet.owner_slot = 0xFF;
    // [11.22] 클라이언트가 눈 벽을 그리는 좌표에 맞춘다.
    packet.x = gx * BLOCK_SIZE;
    packet.y = GROUND_TOP + height / 2.0f;
    packet.z = gz * BLOCK_SIZE;
    packet.height = height;
    Broadcast(&packet);
}
