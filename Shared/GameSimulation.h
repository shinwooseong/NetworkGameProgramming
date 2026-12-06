#pragma once
#include "GameState.h"
#include "InputCommand.h"
#include <vector>
#include <array>

struct GameBounds
{
    int left;
    int top;
    int right;
    int bottom;
};

inline constexpr GameBounds NetworkGameBounds{ 0, 0, GAME_WIDTH, GAME_HEIGHT };

void ResetEnemy(Enemy& enemy, const GameBounds& bounds);
void UpdateEnemyMovement(Enemy& enemy, const GameBounds& bounds);

bool SpawnBossShot(GameState& state, const PlayerState& target);

std::array<int, MAX_PLAYERS> UpdateBossShots(GameState& state, const GameBounds& bounds);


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
	int bossHits = 0;       // 게임 계산에서 보스 HP 대신 명중 횟수만 동기화하도록 변경
};

void ResetGame(GameState& state, const GameBounds& bounds);
bool UpdatePlayer(GameState& state, const GameBounds& bounds,
    const InputCommand& command);
void SpawnRemoteBullet(GameState& state, float x, float y);
WorldStep UpdateWorld(GameState& state, const GameBounds& bounds);
WorldStep ApplySharedItemPickup(GameState& state, std::uint32_t itemId,
    ItemType type, bool isCollector);
std::vector<GameEvent> UpdateGameClock(GameState& state, const GameBounds& bounds);

void UpdateBossPhaseAndMeteor( GameState& state, const GameBounds& bounds,
    std::array<int, MAX_PLAYERS>& hits);
