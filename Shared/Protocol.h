#pragma once
#include <array>
#include <cstdint>
#include <vector>
#include <cmath>
#include <cstring>
#include <limits>
#include "GameState.h"

namespace Protocol
{
    constexpr std::uint8_t LobbyStateType = 1; // 대기방 상태 메시지 번호
    constexpr std::uint8_t StartRequestType = 2; // 방장 시작 요청 번호
    constexpr std::uint8_t GameStartedType = 3; // 서버 시작 승인 번호
    using StartRequestPacket = std::array<std::uint8_t, 1>;
    using GameStartedPacket = std::array<std::uint8_t, 1>;
    constexpr std::uint8_t PlayerPositionType = 4; // 플레이어 좌표 메시지 번호
    constexpr int PositionPacketSize = 10; // 타입 1바이트와 번호 1바이트 및 좌표 8바이트
    using PositionPacket = std::array<std::uint8_t, PositionPacketSize>;







	constexpr std::uint8_t BossPositionType = 10;   // 보스 좌표 메시지 번호
	constexpr std::uint8_t BossHitReportType = 11;  // 보스 명중 보고 메시지 번호

    constexpr std::uint8_t BossHpTestRequestType = 12;
    constexpr int BossHitReportPacketSize = 2;
    // 보스 명중 보고 패킷 크기
    using BossHitReportPacket = std::array<std::uint8_t, BossHitReportPacketSize>;

    // Type, boss coordinates, red-shot hits, boss HP, credited hits, finishing player.
    constexpr int BossPositionHeaderSize = 28;
    constexpr int BossShotEntrySize = 9;
    constexpr int BossPositionPacketSize =
        BossPositionHeaderSize + MAX_REDCIRCLE * BossShotEntrySize;

    using BossPositionPacket = std::array<std::uint8_t, BossPositionPacketSize>;







    struct PlayerPosition
    {
        std::uint8_t playerNumber = 0;
        float x = 0.0f;
        float y = 0.0f;
    };

    inline void WriteFloat(std::uint8_t* destination, float value)
    {
        static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);
        std::uint32_t bits;
        std::memcpy(&bits, &value, sizeof(bits));
        for (int i = 0; i < 4; ++i)
            destination[i] = static_cast<std::uint8_t>(bits >> (24 - i * 8));
    }

    inline float ReadFloat(const std::uint8_t* source)
    {
        std::uint32_t bits = 0;
        for (int i = 0; i < 4; ++i)
            bits = (bits << 8) | source[i];
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    struct BossShotFrame
    {
        // 0 = empty, 1 = moving, 2-4 = explosion frames
        std::uint8_t status = 0;
        float x = 0.0f;
        float y = 0.0f;
    };

    struct BossPosition
    {
        float x = 0.0f;
        float y = 0.0f;
        int hits = 0;   // 빨간탄에 맞은 횟수
        int hp = BossMaxHp;
		int creditedHits = 0; // 서버에서 계산된 명중 횟수
		int finishingPlayer = 0; // 보스를 마지막으로 맞춘 플레이어 번호
        std::array<BossShotFrame, MAX_REDCIRCLE> shots{};

		// 보스 페이즈 2 이후에 운석이 떨어지도록 하기 위한 변수
        int phaseTicks = 0;
        Meteor meteor{};

    };

    inline BossPositionPacket MakeBossPositionPacket(
        const GameState& state, int hits, int creditedHits, int finishingPlayer)
    {
        BossPositionPacket packet{};
        packet[0] = BossPositionType;
        WriteFloat(packet.data() + 1, state.enemy.x);
        WriteFloat(packet.data() + 5, state.enemy.y);
        packet[9] = static_cast<std::uint8_t>(hits);
        packet[10] = static_cast<std::uint8_t>(state.enemy.hp >> 8);
        packet[11] = static_cast<std::uint8_t>(state.enemy.hp);
        packet[12] = static_cast<std::uint8_t>(creditedHits >> 8);
        packet[13] = static_cast<std::uint8_t>(creditedHits);
        packet[14] = static_cast<std::uint8_t>(finishingPlayer);


        const Meteor& meteor = state.meteor;

        packet[15] = static_cast<std::uint8_t>(state.bossPhaseTicks);
        // 0 = 없음, 1 = 경고, 2 = 낙하, 3 = 폭발
        packet[16] = meteor.explosion ? 3 :
            meteor.meteorActive ? 2 : meteor.lineActive ? 1 : 0;
        packet[17] = static_cast<std::uint8_t>(meteor.lineY >> 8);
        packet[18] = static_cast<std::uint8_t>(meteor.lineY);
        packet[19] = static_cast<std::uint8_t>(
            meteor.explosion ? meteor.explosionCnt / 6 : meteor.animationCnt);
        WriteFloat(packet.data() + 20, meteor.x);
        WriteFloat(packet.data() + 24, meteor.y);


        for (int i = 0; i < MAX_REDCIRCLE; ++i)
        {
            const Obstacle& shot = state.redCircles[i];
            auto* entry = packet.data() + BossPositionHeaderSize + i * BossShotEntrySize;
            if (shot.active)
                entry[0] = 1;
            else if (shot.explosion)
                entry[0] = static_cast<std::uint8_t>(2 + shot.explosionCnt / 6);
            else
                continue;

            WriteFloat(entry + 1, shot.x);
            WriteFloat(entry + 5, shot.y);
        }
        return packet;
    }

    inline bool ReadBossPosition(const std::uint8_t* packet, BossPosition& state)
    {
        state.x = ReadFloat(packet + 1);
        state.y = ReadFloat(packet + 5);
        state.hits = packet[9];
        state.hp = (packet[10] << 8) | packet[11];
        state.creditedHits = (packet[12] << 8) | packet[13];
        state.finishingPlayer = packet[14];

        if (!std::isfinite(state.x) || !std::isfinite(state.y) ||
            state.hits > MAX_REDCIRCLE + 1 || state.hp > BossMaxHp ||
            state.creditedHits > BossMaxHp || state.finishingPlayer > MAX_PLAYERS)
        {
            return false;
        }

        state.phaseTicks = packet[15];
        const auto meteorStatus = packet[16];
        const auto frame = packet[19];

        Meteor& meteor = state.meteor;
        meteor = {};
        meteor.x = ReadFloat(packet + 20);
        meteor.y = ReadFloat(packet + 24);
        meteor.lineY = (packet[17] << 8) | packet[18];

        if (state.phaseTicks > BossFadeTotalTicks || meteorStatus > 3 ||
            frame > 2 || !std::isfinite(meteor.x) || !std::isfinite(meteor.y))
        {
            return false;
        }

        meteor.lineActive = meteorStatus == 1 || meteorStatus == 2;
        meteor.meteorActive = meteorStatus == 2;
        meteor.explosion = meteorStatus == 3;

        if (meteor.explosion)
        {
            meteor.explosionCnt = frame;
            meteor.exploX = meteor.x + 75.0f; // 기존 운석 크기 150의 절반
            meteor.exploY = meteor.y;
        }
        else
        {
            meteor.animationCnt = frame;
        }


        for (int i = 0; i < MAX_REDCIRCLE; ++i)
        {
            const auto* entry = packet + BossPositionHeaderSize + i * BossShotEntrySize;
            auto& shot = state.shots[i];
            shot = {entry[0], ReadFloat(entry + 1), ReadFloat(entry + 5)};
            if (shot.status > 4 || !std::isfinite(shot.x) || !std::isfinite(shot.y))
                return false;
        }

        return true;
    }

    inline PositionPacket MakePositionPacket(std::uint8_t playerNumber, float x, float y)
    {
        PositionPacket packet{};
        packet[0] = PlayerPositionType;
        packet[1] = playerNumber;
        WriteFloat(packet.data() + 2, x);
        WriteFloat(packet.data() + 6, y);
        return packet;
    }

    inline bool ReadPosition(const std::uint8_t* packet, PlayerPosition& position)
    {
        position = {packet[1], ReadFloat(packet + 2), ReadFloat(packet + 6)};
        return std::isfinite(position.x) && std::isfinite(position.y);
    }

    enum LobbyField : int
    {
        Type = 0,        // 메시지 종류
        MyPlayerNumber,  // 수신자의 플레이어 번호
        HostNumber,      // 현재 방장 번호
        Player1Occupied, // 1번 슬롯 접속 여부
        Player2Occupied, // 2번 슬롯 접속 여부
        LobbyPacketSize  // 전체 패킷 바이트 수
    };

    using LobbyPacket = std::array<std::uint8_t, LobbyPacketSize>;

    using Packet = std::vector<std::uint8_t>; // 직렬화된 송신 바이트

    template <std::size_t Size>
    Packet SerializePacket(const std::array<std::uint8_t, Size>& packet)
    {
        return Packet(packet.begin(), packet.end()); // 필드 순서와 길이를 보존한 바이트 복사
    }



    constexpr std::uint8_t PlayerScoreType = 5;

    // 타입 1바이트 + 플레이어 번호 1바이트 + 점수 4바이트
    constexpr int ScorePacketSize = 6;
    using ScorePacket = std::array<std::uint8_t, ScorePacketSize>;

    struct PlayerScore
    {
        std::uint8_t playerNumber = 0;
        int score = 0;
    };

    // 나눠 담기
    inline ScorePacket MakeScorePacket(std::uint8_t playerNumber, int score)
    {
        ScorePacket packet{};
        packet[0] = PlayerScoreType;
        packet[1] = playerNumber;

        // 점수를 정확히 32비트인 부호 없는 정수로 바꿔서, 비트연산.
        // 점수는 음수를 보내지 않음
        const auto value = static_cast<std::uint32_t>(score);
        for (int i = 0; i < 4; ++i) {
            packet[2 + i] = static_cast<std::uint8_t>(value >> (24 - i * 8));
        }


        return packet;
    }

    // 다시 합치기
    inline bool ReadScore(const std::uint8_t* packet, PlayerScore& score)
    {
        std::uint32_t value = 0;

        for (int i = 0; i < 4; ++i) {
            value = (value << 8) | packet[2 + i];
        }

        // 복원한 점수가 int에 저장 가능한 범위인지 확인
        if (value > static_cast<std::uint32_t>(
            (std::numeric_limits<int>::max)()))
        {
            return false;
        }

        score.playerNumber = packet[1];
        score.score = static_cast<int>(value);
        return true;
    }



}
