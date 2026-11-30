#pragma once
#include <array>
#include <cstdint>
#include <vector>
#include <cmath>
#include <cstring>
#include <limits>

namespace Protocol
{
    constexpr std::uint8_t LobbyStateType =     1; // 대기방 상태 메시지 번호
    constexpr std::uint8_t StartRequestType =   2; // 방장 시작 요청 번호
    constexpr std::uint8_t GameStartedType =    3; // 서버 시작 승인 번호
    constexpr std::uint8_t PlayerPositionType = 4; // 플레이어 좌표 메시지 번호
    constexpr std::uint8_t PlayerScoreType =    5; // 플레이어 점수 메시지 번호
    constexpr std::uint8_t ItemSpawnType =      6; // 서버의 공통 아이템 생성 메시지 번호
    constexpr std::uint8_t ItemPickupRequestType = 7; // 클라이언트의 아이템 획득 요청 번호
    constexpr std::uint8_t ItemPickedUpType =    8; // 서버의 아이템 획득 확정 번호
    constexpr std::uint8_t PlayerHpType =        9; // 플레이어 현재 체력 메시지 번호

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

    struct PlayerPosition
    {
        std::uint8_t playerNumber = 0;
        float x = 0.0f;
        float y = 0.0f;
    };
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
}
