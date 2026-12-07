#pragma once
#include "Protocol.h"
#include <algorithm>

namespace PauseControl
{
    inline void ShiftItemClocks(GameState& state, std::chrono::steady_clock::time_point pausedAt,
        std::chrono::steady_clock::time_point resumedAt)
    {
        for (auto& item : state.items)
        {
            if (item.id == 0)
                continue;
            const auto from = (std::max)(pausedAt, item.spawnedAt);
            if (resumedAt > from)
                item.spawnedAt += resumedAt - from;
        }
    }

    inline bool IsPaused(Protocol::PauseState state)
    {
        return state == Protocol::PauseState::Paused || state == Protocol::PauseState::ResumePending;
    }

    inline bool Vote(Protocol::PauseStatus& status, int player, const Protocol::PauseVoteRequest& vote)
    {
        using State = Protocol::PauseState;
        using Action = Protocol::PauseAction;
        if (player < 1 || player > MAX_PLAYERS)
            return false;
        const bool pending = status.state == State::PausePending || status.state == State::ResumePending;
        const auto expected = IsPaused(status.state) ? Action::Resume : Action::Pause;
        if (vote.action != expected)
            return false;
        const auto bit = static_cast<std::uint8_t>(1 << (player - 1));
        if (!pending)
        {
            if (vote.requestId != 0 || status.requestId == (std::numeric_limits<std::uint32_t>::max)())
                return false;
            ++status.requestId;
            status.requester = static_cast<std::uint8_t>(player);
            status.agreedMask = bit;
            status.state = expected == Action::Pause ? State::PausePending : State::ResumePending;
        }
        else
        {
            // 상대방의 동시 최초 요청도 동의로 처리
            if ((vote.requestId != 0 && vote.requestId != status.requestId) || (status.agreedMask & bit) != 0)
                return false;
            status.agreedMask |= bit;
            if (status.agreedMask == 3)
                status.state = expected == Action::Pause ? State::Paused : State::Running;
        }
        return true;
    }

    inline const wchar_t* PendingText(const Protocol::PauseStatus& status, int player)
    {
        const bool requester = status.requester == player;
        if (status.state == Protocol::PauseState::PausePending)
            return requester ? L"일시 정지 요청중..." : L"f1을 눌러 일시 정지";
        if (status.state == Protocol::PauseState::ResumePending)
            return requester ? L"게임 재개 요청중..." : L"f1을 눌러 게임 재개";
        return nullptr;
    }
}
