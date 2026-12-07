#include "GameSimulation.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>


namespace
{
constexpr float ObjectMoveRatio = 17.0f / 31.0f;

// 플레이어 이동계산
void MovePlayer(float& x, float& y, float size, float speed,
    const InputCommand& command,
    int left, int right, int top, int bottom)
{
    if (command.up && y > top)
        y -= speed;

    if (command.down && y + size < bottom)
        y += speed;

    if (command.right && x + size < right)
        x += speed;

    if (command.left && x > left)
        x -= speed;
}


// 출발 위치와 발사 상태 정함
void SpawnBullet(Bullet (&bullets)[MAX_BULLET], int& nextBullet, float x, float y)
{
    Bullet& bullet = bullets[nextBullet];
    bullet = {};
    bullet.x = x;
    bullet.y = y;
    bullet.size = 30;
    bullet.speed = 1.0f;
    bullet.active = true;
    nextBullet = (nextBullet + 1) % MAX_BULLET;
}

// 발사된 뒤의 위치 계산
void MoveBullets(Bullet(&bullets)[MAX_BULLET], float moveRatio)
{
    const float move = 15.0f;

    for (Bullet& bullet : bullets)
    {
        if (bullet.active)
            bullet.y -= bullet.speed * move * moveRatio;

        if (bullet.y < 0.0f)
            bullet.active = false;
    }
}


// 총알과 보스 충돌 처리
int CheckEnemyBulletCollision(
    Bullet(&bullets)[MAX_BULLET],
    float enemyX, float enemyY, float enemySize)
{
    int hits = 0;

    const int enemyLeft = static_cast<int>(enemyX);
    const int enemyTop = static_cast<int>(enemyY);
    const int enemyRight = static_cast<int>(enemyX + enemySize);
    const int enemyBottom = static_cast<int>(enemyY + enemySize - 40);

    for (Bullet& bullet : bullets)
    {
        if (!bullet.active)
            continue;

        const int left = static_cast<int>(bullet.x);
        const int top = static_cast<int>(bullet.y);
        const int right = static_cast<int>(bullet.x + bullet.size);
        const int bottom = static_cast<int>(bullet.y + bullet.size);

        const bool overlaps =
            std::max(left, enemyLeft) < std::min(right, enemyRight) &&
            std::max(top, enemyTop) < std::min(bottom, enemyBottom);

        if (!overlaps)
            continue;

        ++hits;

        bullet.active = false;
        bullet.explosion = true;
        bullet.exploX = bullet.x;
        bullet.exploY = bullet.y;
    }

    for (Bullet& bullet : bullets)
    {
        if (!bullet.explosion)
            continue;

        if (++bullet.explosionCnt == 3)
        {
            bullet.explosionCnt = 0;
            bullet.explosion = false;
            bullet.exploX = 0;
            bullet.exploY = 0;
        }
    }

    return hits;
}

// 보스가 다음에 움직일 방향 무작위 지정
void ChooseEnemyDirection(Enemy& enemy)
{
    constexpr double pi = 3.14159265;
    const float angle = static_cast<float>((std::rand() % 360) * pi / 180.0);
    enemy.dx = std::cos(angle);
    enemy.dy = std::sin(angle);
    enemy.directionChangeCounter = 0;
}

// 실제 보스 움직임
void MoveEnemy(Enemy& enemy, int right, int bottom, float moveRatio)
{
    enemy.x += enemy.speed * enemy.dx * moveRatio;
    enemy.y += enemy.speed * enemy.dy * moveRatio;

    ++enemy.directionChangeCounter;
    if (enemy.directionChangeCounter > 50)
        ChooseEnemyDirection(enemy);

    if (enemy.x < 0 || enemy.x + enemy.size > right)
        enemy.dx *= -1;

    if (enemy.y < 0 || enemy.y + enemy.size > bottom)
        enemy.dy *= -1;
}

struct HitBox
{
    int left, top, right, bottom;
};

HitBox MakeHitBox(float x, float y, float size, int margin = 0)
{
    return {static_cast<int>(x + margin), static_cast<int>(y + margin),
        static_cast<int>(x + size - margin), static_cast<int>(y + size - margin)};
}

// 히트박스 겹치는지 확인하는 함수
bool Overlaps(const HitBox& a, const HitBox& b)
{
    return std::max(a.left, b.left) < std::min(a.right, b.right) &&
        std::max(a.top, b.top) < std::min(a.bottom, b.bottom);
}

// 빨간공 움직임
void MoveRedCircles(GameState& state, const GameBounds& bounds)
{
    for (Obstacle& circle : state.redCircles)
    {
        if (circle.active)
        {
            circle.x += circle.speed * circle.dx * ObjectMoveRatio;
            circle.y += circle.speed * circle.dy * ObjectMoveRatio;
        }
        if (circle.x > bounds.right || circle.x < bounds.left || circle.y > bounds.bottom)
            circle.active = false;
    }
}

// 메테오 움직임
void MoveMeteor(Meteor& meteor, int bottom)
{
    if (meteor.meteorActive)
    {
        meteor.y += 10.0f * ObjectMoveRatio;
        meteor.animationCnt = (meteor.animationCnt + 1) % 3;
    }
    if (meteor.y >= bottom)
    {
        meteor.meteorActive = false;
        meteor.lineActive = false;
        meteor.y = 0;
        meteor.lineY = 0;
    }
}

// 빨간 원이나 운석에 맞았다고 판정된 뒤, 플레이어가 받은 피해를 처리
bool ApplyObstacleHit(PlayerState& player, std::vector<GameEvent>& events)
{
    --player.hp;
    events.push_back(GameEvent::PlayerHit);
    return player.hp <= 0;
}

bool ApplyBossShotHits(GameState& state, std::vector<GameEvent>& events)
{
    const int hits = state.pendingBossShotHits;
    state.pendingBossShotHits = 0;
    if (!state.players[0].alive || state.players[0].hp <= 0)
        return false;

    for (int i = 0; i < hits; ++i)
    {
        if (ApplyObstacleHit(state.players[0], events))
            return true;
    }

    return false;
}


bool ApplyItem(GameState& state, ItemType type, std::vector<GameEvent>& events)
{
    PlayerState& player = state.players[0];
    switch (type)
    {
    case ITEM_HEAL:
        if (player.hp < 10)
            player.hp = std::min(10, player.hp + 2);
        events.push_back(GameEvent::Healed);
        break;
    case ITEM_SPEED:
        player.speed = 12.5f;
        player.speedTicks = 50;
        events.push_back(GameEvent::SpeedStarted);
        break;
    case ITEM_POSION:
        player.hp -= 2;
        if (player.hp <= 0)
            return true;
        events.push_back(GameEvent::Poisoned);
        break;
    case ITEM_FOG:
        state.fogFadeIn = true;
        state.fogFadeOut = false;
        state.fogAlpha = 0;
        state.fogTicks = 50;
        state.fogActive = true;
        events.push_back(GameEvent::FogStarted);
        break;
    case ITEM_REBIRTH:
        player.hasRebirth = true;
        events.push_back(GameEvent::Healed);
        break;
    }
    return false;
}

bool CheckItemPickups(GameState& state, WorldStep& step)
{
    PlayerState& player = state.players[0];
    if (!player.alive || player.hp <= 0)
        return false;
    const HitBox playerBox = MakeHitBox(player.x, player.y, player.size, 10);
    for (Item& item : state.items)
    {
        if (!item.active || !Overlaps(MakeHitBox(item.x, item.y, item.size), playerBox))
            continue;

        if (state.sharedItemSpawns)
        {
            if (player.alive && player.hp > 0 && item.id != 0 && !item.collected &&
                item.pickupRequestTicks == 0)
            {
                step.itemPickupRequests.push_back(item.id);
                item.pickupRequestTicks = 5; // 동일 아이템 요청의 500ms 간격 제한
            }
            continue;
        }

        const bool died = ApplyItem(state, item.type, step.events);
        item.active = false;
        player.blinking = true;
        player.score += 30;
        if (died)
            return true;
    }
    return false;
}


void SpawnItem(GameState& state, const GameBounds& bounds)
{
    for (int i = 0; i < MAX_ITEM; ++i)
    {
        Item& item = state.items[i];
        ItemEffect& effect = state.itemEffects[i];
        if (item.active || effect.active)
            continue;

        item.x = static_cast<float>(std::rand() % std::max(1, bounds.right - 50));
        item.y = static_cast<float>(std::rand() % std::max(1, bounds.bottom - 100));
        item.size = 100.0f;
        const int probability = std::rand() % 100;
        if (probability < 20) item.type = ITEM_HEAL;
        else if (probability < 45) item.type = ITEM_SPEED;
        else if (probability < 50) item.type = ITEM_REBIRTH;
        else if (probability < 85) item.type = ITEM_POSION;
        else item.type = ITEM_FOG;
        effect = {item.x, item.y, true, 0, 30};
        break;
    }
}

template <typename Object>
void AdvanceExplosion(Object& object)
{
    if (object.explosion && ++object.explosionCnt == 3)
    {
        object.explosionCnt = 0;
        object.explosion = false;
        object.exploX = 0;
        object.exploY = 0;
    }
}
}

WorldStep ApplySharedItemPickup(GameState& state, std::uint32_t itemId,
    ItemType type, bool isCollector)
{
    WorldStep step;
    for (int i = 0; i < MAX_ITEM; ++i)
    {
        Item& item = state.items[i];
        if (item.id != itemId || item.id == 0 || item.collected)
            continue;

        item.collected = true;
        item.active = false;
        item.pickupRequestTicks = 0;
        state.itemEffects[i].active = false;

        PlayerState& player = state.players[0];
        if (isCollector)
        {
            constexpr int itemPoints = 30;
            constexpr int maxScore = (std::numeric_limits<int>::max)();
            const int awarded = std::min({itemPoints,
                maxScore - player.score, maxScore - player.itemScore});
            player.score += awarded;
            player.itemScore += awarded;
            player.blinking = true;
            player.blinkTicks = 0;
        }

        if (((isCollector && player.alive && player.hp > 0) || type == ITEM_FOG) &&
            ApplyItem(state, type, step.events))
        {
            player.alive = false;
            step.outcome = RoundOutcome::Lost;
        }
        break;
    }
    return step;
}

void ResetEnemy(Enemy& enemy, const GameBounds& bounds)
{
    enemy = {};
    enemy.size = 100;
    enemy.x = static_cast<float>(bounds.right / 2) - enemy.size;
    enemy.y = static_cast<float>(bounds.top + 30);
    enemy.speed = 3.0f;
    enemy.hp = BossMaxHp;
    ChooseEnemyDirection(enemy);
}

void UpdateEnemyMovement(Enemy& enemy, const GameBounds& bounds)
{
    MoveEnemy(enemy, bounds.right, 200, ObjectMoveRatio);
}
// 기존 SpawnRedCircle() 삭제 후
bool SpawnBossShot(GameState& state, const PlayerState& target)
{
    if (!target.alive || target.hp <= 0)
        return false;
    const Enemy& enemy = state.enemy;

    for (Obstacle& shot : state.redCircles)
    {
        if (shot.active || shot.explosion)
            continue;

        shot.active = true;
        shot.x = enemy.x + enemy.size / 2 - 10;
        shot.y = enemy.y + enemy.size - 10;

        const float vx = target.x + target.size / 2 - shot.x;
        const float vy = target.y + target.size / 2 - shot.y;
        const float length = std::sqrt(vx * vx + vy * vy);

        shot.dx = length > 0 ? vx / length : 0.0f;
        shot.dy = length > 0 ? vy / length : 1.0f;
        return true;
    }

    return false;
}

// 보스 쏘는 방식 변경
// 원래       -> 각 클라이언트 화면의 플레이어를 향해 발사함.
// 수정 후    -> 서버가 1, 1, 1 -> 2, 2, 2 이런 순으로 1초마다 한발씩 발사
std::array<int, MAX_PLAYERS> UpdateBossShots(GameState& state, const GameBounds& bounds)
{
    std::array<int, MAX_PLAYERS> hits{};
    MoveRedCircles(state, bounds);

    for (Obstacle& shot : state.redCircles)
    {
        if (shot.explosion && ++shot.explosionCnt >= 18) {
            shot.explosion = false;

        }

        if (!shot.active) {
            continue;

        }

        const HitBox shotBox = MakeHitBox(shot.x, shot.y, shot.size);

        for (int slot = 0; slot < MAX_PLAYERS; ++slot)
        {
            const PlayerState& player = state.players[slot];
            if (!player.alive || player.hp <= 0)
                continue;
            if (!Overlaps(shotBox, MakeHitBox(player.x, player.y, player.size, 20))) {
                continue;
            }

            ++hits[slot];
            shot.active = false;
            shot.explosion = true;
            shot.explosionCnt = 0;
            break;
        }
    }

    return hits;
}



void ResetGame(GameState& state, const GameBounds& bounds)
{
    state = {};
    PlayerState& player = state.players[0];
    player.x = static_cast<float>(bounds.right / 2 - player.size / 2);
    player.y = static_cast<float>(bounds.bottom - 150);

    Enemy& enemy = state.enemy;
    ResetEnemy(enemy, bounds);

    for (Bullet& bullet : state.bullets)
    {
        bullet.size = 30;
        bullet.speed = 1.0f;
        bullet.x = player.x + player.size / 2 - 10;
        bullet.y = player.y;
    }
    for (Obstacle& circle : state.redCircles)
    {
        circle.size = 30.0f;
        circle.speed = 3.0f;
        circle.x = enemy.x + enemy.size / 2;
        circle.y = enemy.y + enemy.size;
    }
    state.meteor.size = 150.0f;
}

bool UpdatePlayer(GameState& state, const GameBounds& bounds, const InputCommand& command)
{
    PlayerState& player = state.players[0];
    if (!player.alive || player.hp <= 0)
        return false;
    MovePlayer(player.x, player.y, player.size, player.speed,
        command, bounds.left, bounds.right, 150, bounds.bottom);
    if (!command.firePressed)
        return false;

    SpawnBullet(state.bullets, state.nextBullet,
        player.x + player.size / 2 - 15, player.y);
    return true;
}

void SpawnRemoteBullet(GameState& state, float x, float y)
{
    SpawnBullet(state.remoteBullets, state.nextRemoteBullet, x, y);
}

WorldStep UpdateWorld(GameState& state, const GameBounds& bounds)
{
    WorldStep step;
    PlayerState& player = state.players[0];
    Enemy& enemy = state.enemy;
    MoveBullets(state.bullets, ObjectMoveRatio);
    MoveBullets(state.remoteBullets, ObjectMoveRatio);

    if (enemy.hp == 0)
    {
        step.outcome = RoundOutcome::Won;
        return step;
    }

    step.bossHits = CheckEnemyBulletCollision(
        state.bullets, enemy.x, enemy.y, enemy.size);
    // Remote shots only update their visual impact.
    CheckEnemyBulletCollision(state.remoteBullets, enemy.x, enemy.y, enemy.size);

    if (step.bossHits > 0)
        step.events.push_back(GameEvent::BossHit);

    if (state.sharedItemSpawns)
    {
        const auto now = std::chrono::steady_clock::now();
        for (Item& item : state.items)
        {
            if (!item.active)
                continue;
            const double seconds = std::chrono::duration<double>(now - item.spawnedAt).count();
            item.y = item.spawnY + static_cast<float>(std::max(0.0, seconds - 3.0) * (2000.0 / 31.0));
            if (item.y > bounds.bottom)
                item.active = false;
        }
    }

    const bool wasAlive = player.alive;
    const bool circleKilled = ApplyBossShotHits(state, step.events);
    const bool itemKilled = CheckItemPickups(state, step);
    player.alive = wasAlive && player.hp > 0 && !(circleKilled || itemKilled);
    if (wasAlive && !player.alive)
        step.outcome = RoundOutcome::Lost;

    for (Item& item : state.items)
    {
        if (item.active && !state.sharedItemSpawns)
        {
            item.y += 2.0f * ObjectMoveRatio;
            if (item.y > bounds.bottom)
                item.active = false;
        }
    }
    // Moving items can enter the hit box in the same tick.
    if (CheckItemPickups(state, step))
    {
        player.alive = false;
        step.outcome = RoundOutcome::Lost;
    }
    return step;
}

std::vector<GameEvent> UpdateGameClock(GameState& state, const GameBounds& bounds)
{
    std::vector<GameEvent> events;
    PlayerState& player = state.players[0];
    state.playTime += 0.1;



    for (int i = 0; i < MAX_ITEM; ++i)
    {
        if (state.items[i].pickupRequestTicks > 0)
            --state.items[i].pickupRequestTicks;
        ItemEffect& effect = state.itemEffects[i];
        if (effect.active)
        {
            if (state.sharedItemSpawns)
            {
                const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - state.items[i].spawnedAt).count();
                effect.animation_count = static_cast<int>(
                    std::min<long long>(effect.duration, std::max<long long>(0, elapsed / 100)));
            }
            else
                ++effect.animation_count;

            if (effect.animation_count >= effect.duration)
            {
                effect.active = false;
                state.items[i].active = !state.items[i].collected;
            }
        }
    }
    if (++state.itemTicks == 60)
    {
        if (!state.sharedItemSpawns)
            SpawnItem(state, bounds);
        state.itemTicks = 0;
    }
    if (player.speedTicks > 0 && --player.speedTicks == 0)
    {
        player.speed = 5.0f;
        events.push_back(GameEvent::SpeedEnded);
    }

    if (state.fogFadeIn)
    {
        state.fogAlpha = std::min(255, state.fogAlpha + 10);
        state.fogFadeIn = state.fogAlpha < 255;
    }
    else if (state.fogTicks > 0)
    {
        if (--state.fogTicks == 0)
        {
            state.fogFadeOut = true;
            events.push_back(GameEvent::FogEnded);
        }
    }
    else if (state.fogFadeOut)
    {
        state.fogAlpha = std::max(0, state.fogAlpha - 10);
        if (state.fogAlpha == 0)
        {
            state.fogFadeOut = false;
            state.fogActive = false;
        }
    }


    if (player.blinking && ++player.blinkTicks == 30)
    {
        player.blinking = false;
        player.blinkTicks = 0;
    }
    if (player.revive)
    {
        if (++player.reviveTicks == 2)
        {
            ++player.reviveAnimation;
            player.reviveTicks = 0;
        }
        if (player.reviveAnimation == 3)
        {
            player.revive = false;
            player.reviveAnimation = 0;
            player.reviveTicks = 0;
        }
    }
    return events;
}

void UpdateBossPhaseAndMeteor(GameState& state, const GameBounds& bounds, std::array<int, MAX_PLAYERS>& hits)
{
    if (state.enemy.hp > BossPhaseTwoHp)
        return;

    if (state.bossPhaseTicks < BossFadeTotalTicks)
        ++state.bossPhaseTicks;

    constexpr int meteorWaitTicks = 59; // 59 × 17ms ≈ 1초
    constexpr int warningStepTicks = 6; // 6 × 17ms ≈ 100ms
    constexpr int explosionFrameTicks = 6;
    constexpr int explosionFrames = 3;

    Meteor& meteor = state.meteor;

    if (meteor.explosion &&
        ++meteor.explosionCnt >= explosionFrameTicks * explosionFrames)
    {
        meteor.explosion = false;
        meteor.explosionCnt = 0;
    }

    if (!meteor.lineActive)
    {
        if (++state.meteorTicks < meteorWaitTicks)
            return;

        state.meteorTicks = 0;
        meteor.lineActive = true;
        meteor.lineY = 30;
        meteor.delayCnt = 0;
        meteor.y = 0.0f;
        meteor.animationCnt = 0;
        meteor.x = static_cast<float>(
            10 + std::rand() % std::max(1, bounds.right - 100));
        return;
    }

    if (!meteor.meteorActive)
    {
        if (++meteor.delayCnt >= warningStepTicks)
        {
            meteor.delayCnt = 0;
            meteor.lineY = std::min(meteor.lineY + 30, bounds.bottom);
            if (meteor.lineY >= bounds.bottom)
                meteor.meteorActive = true;
        }
        return;
    }

    MoveMeteor(meteor, bounds.bottom);
    if (!meteor.meteorActive)
        return;

    const HitBox meteorBox = MakeHitBox(meteor.x, meteor.y, meteor.size, 20);
    bool collided = false;
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
    {
        const PlayerState& player = state.players[slot];
        if (!player.alive || player.hp <= 0)
            continue;
        if (Overlaps(meteorBox, MakeHitBox(player.x, player.y, player.size)))
        {
            ++hits[slot];
            collided = true;
        }
    }

    if (collided)
    {
        meteor.meteorActive = false;
        meteor.lineActive = false;
        meteor.lineY = 0;
        meteor.explosion = true;
        meteor.explosionCnt = 0;
    }


}
