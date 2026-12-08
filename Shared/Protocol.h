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
    constexpr std::uint8_t LobbyStateType =     1; // 대기방 상태 메시지 번호
    constexpr std::uint8_t StartRequestType =   2; // 방장 시작 요청 번호
    constexpr std::uint8_t GameStartedType =    3; // 서버 시작 승인 번호
    constexpr std::uint8_t PlayerPositionType = 4; // 플레이어 좌표 메시지 번호
    constexpr std::uint8_t PlayerScoreType =    5; // 플레이어 점수 메시지 번호
    constexpr std::uint8_t ItemSpawnType =      6; // 서버의 공통 아이템 생성 메시지 번호
    constexpr std::uint8_t ItemPickupRequestType = 7; // 클라이언트의 아이템 획득 요청 번호
    constexpr std::uint8_t ItemPickedUpType =   8; // 서버의 아이템 획득 확정 번호
    constexpr std::uint8_t PlayerHpType =       9; // 플레이어 현재 체력 메시지 번호
	constexpr std::uint8_t BossPositionType =   10;   // 보스 좌표 메시지 번호
	constexpr std::uint8_t BossHitReportType =  11;  // 보스 명중 보고 메시지 번호
    constexpr std::uint8_t BossHpTestRequestType = 12;
    constexpr std::uint8_t PlayerShotType =     13;
    constexpr std::uint8_t PlayerDeathType =    14; // 플레이어 사망 여부 메시지 번호
    constexpr std::uint8_t PlayerRespawnType =  15; // 부활 대기 시간과 복귀 상태 메시지 번호    
    constexpr std::uint8_t PauseVoteRequestType = 16;
    constexpr std::uint8_t PauseStateType = 17;
    constexpr std::uint8_t BossDefeatTestRequestType = 18; // 디버그 보스 즉시 처치 요청
    constexpr std::uint8_t ReturnLobbyRequestType = 19; // 결과 화면의 메인화면 복귀 요청
    constexpr std::uint8_t LobbyReturnStateType = 20; // 복귀 인원과 새 게임 준비 상태
    constexpr std::uint8_t RoomFullType = 21; // 정원 초과 알림

    enum LobbyReturnField : int
    {
        ReturnStateType = 0, ReturnedMask, LobbyReady, OpponentLeft, LobbyReturnStatePacketSize
    };
    using LobbyReturnStatePacket = std::array<std::uint8_t, LobbyReturnStatePacketSize>;
    struct LobbyReturnState
    {
        std::uint8_t returnedMask = 0;
        bool ready = true;
        bool opponentLeft = false;
    };
    inline LobbyReturnStatePacket MakeLobbyReturnStatePacket(const LobbyReturnState& state)
    {
        return {LobbyReturnStateType, state.returnedMask,
            static_cast<std::uint8_t>(state.ready),
            static_cast<std::uint8_t>(state.opponentLeft)};
    }
    inline bool ReadLobbyReturnState(const LobbyReturnStatePacket& packet, LobbyReturnState& state)
    {
        if (packet[ReturnStateType] != LobbyReturnStateType ||
            packet[ReturnedMask] > 3 || packet[LobbyReady] > 1 || packet[OpponentLeft] > 1)
            return false;
        state = {packet[ReturnedMask], packet[LobbyReady] != 0, packet[OpponentLeft] != 0};
        return true;
    }


    constexpr std::uint8_t StartConsentPromptType = 22;
    constexpr std::uint8_t StartConsentReplyType = 23;
    constexpr int StartConsentPacketSize = 6;

    using StartConsentPacket = std::array<std::uint8_t, StartConsentPacketSize>;

    inline StartConsentPacket MakeStartConsentPacket(
        std::uint8_t type, std::uint32_t requestId, bool accepted = false)
    {
        StartConsentPacket packet{};
        packet[0] = type;

        for (int i = 0; i < 4; ++i)
            packet[1 + i] = static_cast<std::uint8_t>(requestId >> (24 - i * 8));

        packet[5] = accepted ? 1 : 0;
        return packet;
    }

    inline std::uint32_t ReadStartConsentId(const std::uint8_t* packet)
    {
        std::uint32_t requestId = 0;

        for (int i = 0; i < 4; ++i)
            requestId = (requestId << 8) | packet[1 + i];

        return requestId;
    }



    enum LobbyField : int
    {
        LobbyType = 0,        // 메시지 종류
        MyPlayerNumber,  // 수신자의 플레이어 번호
        HostNumber,      // 현재 방장 번호
        Player1Occupied, // 1번 슬롯 접속 여부
        Player2Occupied, // 2번 슬롯 접속 여부
        LobbyPacketSize  // 전체 패킷 크기
    };
    using LobbyPacket = std::array<std::uint8_t, LobbyPacketSize>;

    using StartRequestPacket = std::array<std::uint8_t, 1>;

    using GameStartedPacket = std::array<std::uint8_t, 1>;

    enum PositionField : int
    {
        PositionType = 0,                     // 메시지 종류
        PositionPlayerNumber,                 // 플레이어 번호
        PositionX,                            // X 좌표
        PositionY = PositionX + 4,      // Y 좌표
        PositionPacketSize = PositionY + 4   // 전체 패킷 크기
    };
    using PositionPacket = std::array<std::uint8_t, PositionPacketSize>;

    constexpr int PlayerShotPacketSize = 9;
    using PlayerShotPacket = std::array<std::uint8_t, PlayerShotPacketSize>;
    constexpr int BossHitReportPacketSize = 2;
    // 보스 명중 보고 패킷 크기
    using BossHitReportPacket = std::array<std::uint8_t, BossHitReportPacketSize>;

    // Type, boss coordinates, red-shot hits, boss HP, credited hits, finishing player.
    constexpr int BossPositionHeaderSize = 28;
    constexpr int BossShotEntrySize = 9;
    constexpr int BossPositionPacketSize =
        BossPositionHeaderSize + MAX_REDCIRCLE * BossShotEntrySize;

    using BossPositionPacket = std::array<std::uint8_t, BossPositionPacketSize>;

    enum ScoreField : int
    {
        ScoreType = 0,                        // 메시지 종류
        ScorePlayerNumber,                    // 플레이어 번호
        ScoreValue,                          // 점수
        ScorePacketSize = ScoreValue + 4     // 전체 패킷 크기
    };
    using ScorePacket = std::array<std::uint8_t, ScorePacketSize>;

    enum ItemSpawnField : int
    {
        ItemSpawnMessageType = 0,                     // 메시지 종류
        ItemSpawnId,                                  // 아이템 고유 번호
        ItemSpawnKind = ItemSpawnId + 4,               // 아이템 종류
        ItemSpawnX,                                   // 생성 X 좌표
        ItemSpawnY = ItemSpawnX + 4,                   // 생성 Y 좌표 
        ItemSpawnTick = ItemSpawnY + 4,                // 서버 생성 틱
        ItemSpawnPacketSize = ItemSpawnTick + 4        // 전체 패킷 크기
    };
    using ItemSpawnPacket = std::array<std::uint8_t, ItemSpawnPacketSize>;

    enum ItemPickupRequestField : int
    {
        ItemPickupRequestMessageType = 0,                       // 메시지 종류
        ItemPickupRequestId,                                    // 아이템 고유 번호
        ItemPickupRequestPacketSize = ItemPickupRequestId + 4   // 전체 패킷 크기
    };
    using ItemPickupRequestPacket = std::array<std::uint8_t, ItemPickupRequestPacketSize>;

    enum ItemPickedUpField : int
    {
        ItemPickedUpMessageType = 0,                       // 메시지 종류
        ItemPickedUpId,                                    // 아이템 고유 번호
        ItemPickedUpPlayerNumber = ItemPickedUpId + 4,      // 획득 플레이어 번호
        ItemPickedUpKind,                                  // 아이템 종류
        ItemPickedUpPacketSize                             // 전체 패킷 크기
    };
    using ItemPickedUpPacket = std::array<std::uint8_t, ItemPickedUpPacketSize>;

    enum HpField : int
    {
        HpType = 0,                   // 메시지 종류
        HpPlayerNumber,               // 플레이어 번호
        HpValue,                      // 현재 체력 시작 위치
        HpPacketSize = HpValue + 4    // 전체 패킷 크기 6바이트
    };
    using HpPacket = std::array<std::uint8_t, HpPacketSize>;

    enum DeathField : int
    {
        DeathType = 0,       // 메시지 종류
        DeathPlayerNumber,   // 플레이어 번호
        DeathValue,          // 생존 0 또는 사망 1
        DeathPacketSize      // 전체 패킷 크기 3바이트
    };
    using DeathPacket = std::array<std::uint8_t, DeathPacketSize>;

    enum RespawnField : int
    {
        RespawnType = 0,
        RespawnPlayerNumber,
        RespawnRemainingSeconds,
        RespawnHp = RespawnRemainingSeconds + 4,
        RespawnX = RespawnHp + 4,
        RespawnY = RespawnX + 4,
        RespawnPacketSize = RespawnY + 4 // 전체 패킷 크기 18바이트
    };
    using RespawnPacket = std::array<std::uint8_t, RespawnPacketSize>;

    enum class PauseAction : std::uint8_t { Pause = 1, Resume = 2 };
    enum class PauseState : std::uint8_t { Running, PausePending, Paused, ResumePending };
    enum PauseVoteField : int
    {
        PauseVoteType = 0, PauseVoteId, PauseVoteAction = PauseVoteId + 4,
        PauseVotePacketSize
    };
    enum PauseStatusField : int
    {
        PauseStatusType = 0, PauseStatusId, PauseStatusState = PauseStatusId + 4,
        PauseStatusRequester, PauseStatusMask, PauseStatePacketSize
    };
    using PauseVotePacket = std::array<std::uint8_t, PauseVotePacketSize>;
    using PauseStatePacket = std::array<std::uint8_t, PauseStatePacketSize>;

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


    struct PlayerShot
    {
        float x = 0.0f;
        float y = 0.0f;
    };

    inline PlayerShotPacket MakePlayerShotPacket(const PlayerShot& shot)
    {
        PlayerShotPacket packet{};
        packet[0] = PlayerShotType;
        WriteFloat(packet.data() + 1, shot.x);
        WriteFloat(packet.data() + 5, shot.y);
        return packet;
    }

    inline bool ReadPlayerShot(const std::uint8_t* packet, PlayerShot& shot)
    {
        shot = {ReadFloat(packet + 1), ReadFloat(packet + 5)};
        return std::isfinite(shot.x) && std::isfinite(shot.y);
    }

    struct PlayerPosition
    {
        std::uint8_t playerNumber = 0;
        float x = 0.0f;
        float y = 0.0f;
    };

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

        packet[PositionType] = PlayerPositionType;
        packet[PositionPlayerNumber] = playerNumber;

        WriteFloat(packet.data() + PositionX, x);
        WriteFloat(packet.data() + PositionY, y);
        return packet;
    }
    inline bool ReadPosition(const std::uint8_t* packet, PlayerPosition& position)
    {
        position = {packet[1], ReadFloat(packet + 2), ReadFloat(packet + 6)};
        return std::isfinite(position.x) && std::isfinite(position.y);
    }

    using Packet = std::vector<std::uint8_t>; // 직렬화된 송신 바이트
    template <std::size_t Size>
    Packet SerializePacket(const std::array<std::uint8_t, Size>& packet)
    {
        return Packet(packet.begin(), packet.end()); // 필드 순서와 길이를 보존한 바이트 복사
    }

    struct PlayerScore
    {
        std::uint8_t playerNumber = 0;
        int score = 0;
    };
    inline ScorePacket MakeScorePacket(std::uint8_t playerNumber, int score)
    {
        ScorePacket packet{};
        packet[ScoreType] = PlayerScoreType;
        packet[ScorePlayerNumber] = playerNumber;

        // 점수를 정확히 32비트인 부호 없는 정수로 바꿔서, 비트연산.
        // 점수는 음수를 보내지 않음
        const auto value = static_cast<std::uint32_t>(score);
        for (int i = 0; i < 4; ++i) {
            packet[ScoreValue + i] = static_cast<std::uint8_t>(value >> (24 - i * 8));
        }

        return packet;
    }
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

    enum class ItemKind : std::uint8_t
    {
        Heal = 0,    // 체력 회복
        Speed = 1,   // 이동 속도 증가
        Meteor = 2,  // 운석
        Fog = 3,     // 공통 안개
        Rebirth = 4  // 부활
    };

    struct ItemPickupRequest
    {
        std::uint32_t itemId = 0; // 획득 요청 대상 아이템 고유 번호
    };
    inline ItemPickupRequestPacket MakeItemPickupRequestPacket(std::uint32_t itemId)
    {
        ItemPickupRequestPacket packet{};
        packet[ItemPickupRequestMessageType] = ItemPickupRequestType;
        for (int i = 0; i < 4; ++i)
            packet[ItemPickupRequestId + i] =
                static_cast<std::uint8_t>(itemId >> (24 - i * 8));
        return packet;
    }
    inline bool ReadItemPickupRequest(const ItemPickupRequestPacket& packet, ItemPickupRequest& request)
    {
        if (packet[ItemPickupRequestMessageType] != ItemPickupRequestType)
            return false;

        std::uint32_t itemId = 0;
        for (int i = 0; i < 4; ++i)
            itemId = (itemId << 8) | packet[ItemPickupRequestId + i];
        request.itemId = itemId;
        return true;
    }

    struct ItemPickedUp
    {
        std::uint32_t itemId = 0; // 획득 확정 아이템 고유 번호
        std::uint8_t playerNumber = 0; // 획득 플레이어 번호 1 또는 2
        ItemKind kind = ItemKind::Heal; // 획득 아이템 종류
    };
    inline ItemPickedUpPacket MakeItemPickedUpPacket(const ItemPickedUp& item)
    {
        ItemPickedUpPacket packet{};
        packet[ItemPickedUpMessageType] = ItemPickedUpType;
        for (int i = 0; i < 4; ++i)
            packet[ItemPickedUpId + i] =
                static_cast<std::uint8_t>(item.itemId >> (24 - i * 8));
        packet[ItemPickedUpPlayerNumber] = item.playerNumber;
        packet[ItemPickedUpKind] = static_cast<std::uint8_t>(item.kind);
        return packet;
    }
    inline bool ReadItemPickedUp(const ItemPickedUpPacket& packet, ItemPickedUp& item)
    {
        if (packet[ItemPickedUpMessageType] != ItemPickedUpType ||
            packet[ItemPickedUpPlayerNumber] < 1 || packet[ItemPickedUpPlayerNumber] > 2 ||
            packet[ItemPickedUpKind] > static_cast<std::uint8_t>(ItemKind::Rebirth))
            return false;

        ItemPickedUp decoded{};
        for (int i = 0; i < 4; ++i)
            decoded.itemId = (decoded.itemId << 8) | packet[ItemPickedUpId + i];
        decoded.playerNumber = packet[ItemPickedUpPlayerNumber];
        decoded.kind = static_cast<ItemKind>(packet[ItemPickedUpKind]);
        item = decoded;
        return true;
    }

    struct ItemSpawn
    {
        std::uint32_t itemId = 0; // 고유 번호
        ItemKind kind = ItemKind::Heal; // 아이템 종류
        float x = 0.0f; // 생성 X 좌표
        float y = 0.0f; // 생성 Y 좌표
        std::uint32_t spawnTick = 0; // 일시정지 중 증가하지 않는 서버 게임 틱
    };
    inline ItemSpawnPacket MakeItemSpawnPacket(const ItemSpawn& item)
    {
        ItemSpawnPacket packet{};
        packet[ItemSpawnMessageType] = ItemSpawnType;
        packet[ItemSpawnKind] = static_cast<std::uint8_t>(item.kind);

        // 고유 번호와 생성 틱의 상위 바이트 우선 저장
        for (int i = 0; i < 4; ++i)
        {
            packet[ItemSpawnId + i] =
                static_cast<std::uint8_t>(item.itemId >> (24 - i * 8));
            packet[ItemSpawnTick + i] =
                static_cast<std::uint8_t>(item.spawnTick >> (24 - i * 8));
        }
        WriteFloat(packet.data() + ItemSpawnX, item.x);
        WriteFloat(packet.data() + ItemSpawnY, item.y);
        return packet;
    }
    inline bool ReadItemSpawn(const ItemSpawnPacket& packet, ItemSpawn& item)
    {
        if (packet[ItemSpawnMessageType] != ItemSpawnType ||
            packet[ItemSpawnKind] > static_cast<std::uint8_t>(ItemKind::Rebirth))
            return false;

        ItemSpawn decoded{};
        for (int i = 0; i < 4; ++i)
        {
            decoded.itemId = (decoded.itemId << 8) | packet[ItemSpawnId + i];
            decoded.spawnTick = (decoded.spawnTick << 8) | packet[ItemSpawnTick + i];
        }
        decoded.kind = static_cast<ItemKind>(packet[ItemSpawnKind]);
        decoded.x = ReadFloat(packet.data() + ItemSpawnX);
        decoded.y = ReadFloat(packet.data() + ItemSpawnY);
        if (!std::isfinite(decoded.x) || !std::isfinite(decoded.y))
            return false;

        item = decoded;
        return true;
    }

    struct PlayerHp
    {
        std::uint8_t playerNumber = 0; // 클라이언트 송신 시 0, 서버 중계 시 실제 번호 1 또는 2
        int hp = 0; // 변경 후 현재 체력
    };
    inline HpPacket MakeHpPacket(std::uint8_t playerNumber, int hp)
    {
        HpPacket packet{};
        packet[HpType] = PlayerHpType;
        packet[HpPlayerNumber] = playerNumber;

        // 사망 시 음수 체력의 0 정규화 및 상위 바이트 우선 저장
        const auto value = static_cast<std::uint32_t>(hp < 0 ? 0 : hp);
        for (int i = 0; i < 4; ++i)
            packet[HpValue + i] = static_cast<std::uint8_t>(value >> (24 - i * 8));
        return packet;
    }
    inline bool ReadHp(const HpPacket& packet, PlayerHp& health)
    {
        if (packet[HpType] != PlayerHpType || packet[HpPlayerNumber] > 2)
            return false;

        std::uint32_t value = 0;
        for (int i = 0; i < 4; ++i)
            value = (value << 8) | packet[HpValue + i];
        if (value > static_cast<std::uint32_t>((std::numeric_limits<int>::max)()))
            return false;

        health = { packet[HpPlayerNumber], static_cast<int>(value) };
        return true;
    }

    struct PlayerDeath
    {
        std::uint8_t playerNumber = 0; // 클라이언트 송신 시 0, 서버 중계 시 실제 번호 1 또는 2
        bool isDead = false; // 플레이어 사망 여부
    };
    inline DeathPacket MakeDeathPacket(std::uint8_t playerNumber, bool isDead)
    {
        DeathPacket packet{};
        packet[DeathType] = PlayerDeathType;
        packet[DeathPlayerNumber] = playerNumber;
        packet[DeathValue] = isDead ? 1 : 0;
        return packet;
    }
    inline bool ReadDeath(const DeathPacket& packet, PlayerDeath& death)
    {
        if (packet[DeathType] != PlayerDeathType ||
            packet[DeathPlayerNumber] > MAX_PLAYERS || packet[DeathValue] > 1)
            return false;

        death = {packet[DeathPlayerNumber], packet[DeathValue] != 0};
        return true;
    }

    struct PlayerRespawn
    {
        std::uint8_t playerNumber = 0;
        int remainingSeconds = 0;
        int hp = MAX_PLAYER_HP;
        float x = 0.0f;
        float y = 0.0f;
    };
    inline RespawnPacket MakeRespawnPacket(const PlayerRespawn& state)
    {
        RespawnPacket packet{};
        packet[RespawnType] = PlayerRespawnType;
        packet[RespawnPlayerNumber] = state.playerNumber;
        for (int i = 0; i < 4; ++i)
        {
            packet[RespawnRemainingSeconds + i] = static_cast<std::uint8_t>(
                static_cast<std::uint32_t>(state.remainingSeconds) >> (24 - i * 8));
            packet[RespawnHp + i] = static_cast<std::uint8_t>(
                static_cast<std::uint32_t>(state.hp) >> (24 - i * 8));
        }
        WriteFloat(packet.data() + RespawnX, state.x);
        WriteFloat(packet.data() + RespawnY, state.y);
        return packet;
    }
    inline bool ReadRespawn(const RespawnPacket& packet, PlayerRespawn& state)
    {
        if (packet[RespawnType] != PlayerRespawnType ||
            packet[RespawnPlayerNumber] < 1 || packet[RespawnPlayerNumber] > MAX_PLAYERS)
            return false;
        std::uint32_t seconds = 0, hp = 0;
        for (int i = 0; i < 4; ++i)
        {
            seconds = (seconds << 8) | packet[RespawnRemainingSeconds + i];
            hp = (hp << 8) | packet[RespawnHp + i];
        }
        const float x = ReadFloat(packet.data() + RespawnX);
        const float y = ReadFloat(packet.data() + RespawnY);
        if (seconds > RespawnSeconds || hp > MAX_PLAYER_HP ||
            (seconds > 0 && hp != 0) || (seconds == 0 && hp == 0) ||
            !std::isfinite(x) || !std::isfinite(y) || x < 0 || x > GAME_WIDTH || y < 0 || y > GAME_HEIGHT)
            return false;
        state = {packet[RespawnPlayerNumber], static_cast<int>(seconds), static_cast<int>(hp), x, y};
        return true;
    }

    struct PauseVoteRequest
    {
        std::uint32_t requestId = 0;
        PauseAction action = PauseAction::Pause;
    };
    struct PauseStatus
    {
        std::uint32_t requestId = 0;
        PauseState state = PauseState::Running;
        std::uint8_t requester = 0;
        std::uint8_t agreedMask = 0;
    };
    inline PauseVotePacket MakePauseVotePacket(const PauseVoteRequest& vote)
    {
        PauseVotePacket packet{};
        packet[PauseVoteType] = PauseVoteRequestType;
        for (int i = 0; i < 4; ++i)
            packet[PauseVoteId + i] = static_cast<std::uint8_t>(vote.requestId >> (24 - i * 8));
        packet[PauseVoteAction] = static_cast<std::uint8_t>(vote.action);
        return packet;
    }
    inline bool ReadPauseVote(const PauseVotePacket& packet, PauseVoteRequest& vote)
    {
        if (packet[PauseVoteType] != PauseVoteRequestType || packet[PauseVoteAction] < 1 || packet[PauseVoteAction] > 2)
            return false;
        std::uint32_t id = 0;
        for (int i = 0; i < 4; ++i) id = (id << 8) | packet[PauseVoteId + i];
        vote = { id, static_cast<PauseAction>(packet[PauseVoteAction]) };
        return true;
    }
    inline PauseStatePacket MakePauseStatePacket(const PauseStatus& status)
    {
        PauseStatePacket packet{};
        packet[PauseStatusType] = PauseStateType;
        for (int i = 0; i < 4; ++i)
            packet[PauseStatusId + i] = static_cast<std::uint8_t>(status.requestId >> (24 - i * 8));
        packet[PauseStatusState] = static_cast<std::uint8_t>(status.state);
        packet[PauseStatusRequester] = status.requester;
        packet[PauseStatusMask] = status.agreedMask;
        return packet;
    }
    inline bool ReadPauseState(const PauseStatePacket& packet, PauseStatus& status)
    {
        if (packet[PauseStatusType] != PauseStateType || packet[PauseStatusState] > 3 ||
            packet[PauseStatusRequester] > MAX_PLAYERS || packet[PauseStatusMask] > 3)
            return false;
        std::uint32_t id = 0;
        for (int i = 0; i < 4; ++i) id = (id << 8) | packet[PauseStatusId + i];
        const auto state = static_cast<PauseState>(packet[PauseStatusState]);
        if (state != PauseState::Running && (id == 0 || packet[PauseStatusRequester] == 0))
            return false;
        status = { id, state, packet[PauseStatusRequester], packet[PauseStatusMask] };
        return true;
    }
}
