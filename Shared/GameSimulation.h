#pragma once
#include "GameState.h"
#include "InputCommand.h"
#include <vector>

struct GameBounds
{
    int left;
    int top;
    int right;
    int bottom;
};

enum class GameEvent
{
    BossHit, PlayerHit, Revived, Healed, SpeedStarted,
    Poisoned, FogStarted, MeteorStarted, SpeedEnded, FogEnded
};

enum class RoundOutcome { Running, Won, Lost };

struct WorldStep
{
    RoundOutcome outcome = RoundOutcome::Running;
    std::vector<GameEvent> events;
    std::vector<std::uint32_t> itemPickupRequests; // 서버 판정 대상 아이템 고유 번호
};

void ResetGame(GameState& state, const GameBounds& bounds);
bool UpdatePlayer(GameState& state, const GameBounds& bounds,
    const InputCommand& command);
WorldStep UpdateWorld(GameState& state, const GameBounds& bounds);
WorldStep ApplySharedItemPickup(GameState& state, std::uint32_t itemId,
    ItemType type, bool isCollector);
std::vector<GameEvent> UpdateGameClock(GameState& state, const GameBounds& bounds);
