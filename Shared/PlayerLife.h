#pragma once
#include "GameState.h"
#include <chrono>

namespace PlayerLife
{
    using Clock = std::chrono::steady_clock;

    struct RespawnTimer
    {
        bool dead = false;
        bool hasRebirth = false;
        Clock::time_point readyAt{};
        int lastSentSeconds = -1;
    };

    inline bool BeginDeath(RespawnTimer& timer, Clock::time_point now)
    {
        if (timer.dead)
            return false;
        timer.dead = true;
        timer.readyAt = now + std::chrono::seconds(
            timer.hasRebirth ? FastRespawnSeconds : RespawnSeconds);
        timer.hasRebirth = false;
        timer.lastSentSeconds = -1;
        return true;
    }

    inline int RemainingSeconds(const RespawnTimer& timer, Clock::time_point now)
    {
        if (!timer.dead || now >= timer.readyAt)
            return 0;
        return static_cast<int>(std::chrono::ceil<std::chrono::seconds>(timer.readyAt - now).count());
    }

    inline void Spectate(PlayerState& player, int seconds)
    {
        player.hp = 0;
        player.alive = false;
        player.respawnSeconds = seconds;
        player.hasRebirth = false;
        player.revive = false;
        player.blinking = false;
    }

    inline void Respawn(PlayerState& player, float x, float y, int hp)
    {
        const int score = player.score;
        const int itemScore = player.itemScore;
        player = {};
        player.score = score;
        player.itemScore = itemScore;
        player.x = x;
        player.y = y;
        player.hp = hp;
        player.alive = hp > 0;
        player.revive = player.alive;
    }
}
