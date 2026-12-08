#include "ClientNetwork.h"
#include "../Shared/Protocol.h"
#include "../Shared/GameState.h"
#include "../Shared/PauseControl.h"
#include <ws2tcpip.h>
#include <cstdio>
#include <chrono>
#include <algorithm>

#pragma comment(lib, "Ws2_32.lib")

ClientNetwork::~ClientNetwork()
{
    Disconnect();
}

bool ClientNetwork::Connect(const char* ipv4, unsigned short port, HWND window)
{
    Disconnect();
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
        return false;
    winsockStarted = true;

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    if (!ipv4 || InetPtonA(AF_INET, ipv4, &address.sin_addr) != 1)
    {
        Disconnect();
        return false;
    }
    sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock == INVALID_SOCKET ||
        connect(sock, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == SOCKET_ERROR)
    {
        Disconnect();
        return false;
    }
    const DWORD timeout = 1000; // 시작 요청 송신 제한시간
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
    const BOOL noDelay = TRUE; // 짧은 좌표 패킷의 지연 없는 송신
    setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&noDelay), sizeof(noDelay));
    window_ = window;
    receiveThread = std::jthread([this, connectedSocket = sock](std::stop_token stop)
    {
        ReceiveLoop(stop, connectedSocket);
    });
    sendThread = std::jthread([this, connectedSocket = sock](std::stop_token stop)
    {
        SendLoop(stop, connectedSocket);
    });
    return true;
}

bool ClientNetwork::RequestStart()
{
    if (sock == INVALID_SOCKET)
        return false;
    {
        std::lock_guard lock(stateMutex);
        if (returningToLobby)
            return false;
        startRequested = true;
    }
    sendReady.notify_one();
    return true;
}

bool ClientNetwork::RequestReturnToLobby()
{
    if (sock == INVALID_SOCKET)
        return false;
    {
        std::lock_guard lock(stateMutex);
        if (returningToLobby)
            return false;
        returningToLobby = true;
        returnLobbyRequested = true;
        positionEnabled = false;
        startRequested = false;
        hpChanges = {};
        deathChanges = {};
        pickupRequests = {};
        outgoingShots = {};
        pauseVotes = {};
        startConsentReplies = {};
        pendingBossHits = 0;
        bossHpTestRequested = false;
        bossDefeatTestRequested = false;
    }
    sendReady.notify_one();
    return true;
}

bool ClientNetwork::RequestPauseVote()
{
    if (sock == INVALID_SOCKET)
        return false;
    {
        std::lock_guard lock(stateMutex);
        const bool pending = pauseStatus.state == Protocol::PauseState::PausePending ||
            pauseStatus.state == Protocol::PauseState::ResumePending;
        pauseVotes.push({pending ? pauseStatus.requestId : 0,
            PauseControl::IsPaused(pauseStatus.state) ? Protocol::PauseAction::Resume : Protocol::PauseAction::Pause});
    }
    sendReady.notify_one();
    return true;
}

bool ClientNetwork::PopPauseState(Protocol::PauseStatus& status,
    std::chrono::steady_clock::time_point& receivedAt)
{
    std::lock_guard lock(stateMutex);
    if (pauseUpdates.empty())
        return false;
    status = pauseUpdates.front().status;
    receivedAt = pauseUpdates.front().receivedAt;
    pauseUpdates.pop();
    return true;
}

void ClientNetwork::ReplyStartConsent(std::uint32_t requestId, bool accepted)
{
    {
        std::lock_guard lock(stateMutex);
        startConsentReplies.push(Protocol::MakeStartConsentPacket(
            Protocol::StartConsentReplyType, requestId, accepted));
    }
    sendReady.notify_one();
}

void ClientNetwork::SetLocalPosition(float x, float y)
{
    std::lock_guard lock(stateMutex);
    localX = x;
    localY = y;
    positionEnabled = true;
}

void ClientNetwork::StopPositionUpdates()
{
    std::lock_guard lock(stateMutex);
    positionEnabled = false;
    pickupRequests = {};
    outgoingShots = {};
}


void ClientNetwork::SetLocalDeath(bool isDead)
{
    if (sock == INVALID_SOCKET)
        return;
    {
        std::lock_guard lock(stateMutex);
        if (localDeath == static_cast<int>(isDead))
            return;
        localDeath = static_cast<int>(isDead);
        deathChanges.push(isDead);
        if (isDead)
        {
            positionEnabled = false;
            pickupRequests = {};
            outgoingShots = {};
        }
    }
    sendReady.notify_one();
}

bool ClientNetwork::PopRespawn(Protocol::PlayerRespawn& state)
{
    std::lock_guard lock(stateMutex);
    if (respawnUpdates.empty())
        return false;
    state = respawnUpdates.front();
    respawnUpdates.pop();
    return true;
}

void ClientNetwork::RequestBossDefeatTest()
{
    {
        std::lock_guard lock(stateMutex);
        bossDefeatTestRequested = true;
    }
    sendReady.notify_one();
}

void ClientNetwork::RequestBossHpTest()
{
    {
        std::lock_guard lock(stateMutex);
        bossHpTestRequested = true;
    }
    sendReady.notify_one();
}

void ClientNetwork::ReportBossHits(int hits)
{
    if (hits <= 0)
        return;

    {
        std::lock_guard lock(stateMutex);
        pendingBossHits += hits;
    }

    sendReady.notify_one();
}


bool ClientNetwork::RequestItemPickup(std::uint32_t itemId)
{
    if (sock == INVALID_SOCKET || itemId == 0)
        return false;
    {
        std::lock_guard lock(stateMutex);
        if (!positionEnabled)
            return false;
        pickupRequests.push(itemId);
    }
    sendReady.notify_one();
    return true;
}

void ClientNetwork::SetLocalScore(int score, int itemScore)
{
    if (score < 0 || itemScore < 0 || itemScore > score) {
        return;
    }

    const int combatScore = score - itemScore;

    {
        std::lock_guard lock(stateMutex);

        if (localScore == combatScore) {
            return;
        }

        localScore = combatScore;
        scorePending = true;
    }

    sendReady.notify_one();

}

void ClientNetwork::SetLocalHp(int hp)
{
    hp = (std::max)(0, hp);
    if (hp > MAX_PLAYER_HP || sock == INVALID_SOCKET)
        return;
    {
        std::lock_guard lock(stateMutex);
        if (localHp == hp)
            return;
        localHp = hp;
        hpChanges.push(hp);
    }
    sendReady.notify_one();
}

bool ClientNetwork::GetRemotePosition(Protocol::PlayerPosition& position)
{
    std::lock_guard lock(stateMutex);
    position = remotePosition;
    return hasRemotePosition;
}


bool ClientNetwork::PopItemSpawn(Protocol::ItemSpawn& item)
{
    std::lock_guard lock(stateMutex);
    if (itemSpawns.empty())
        return false;
    item = itemSpawns.front();
    itemSpawns.pop();
    return true;
}

bool ClientNetwork::PopItemPickedUp(Protocol::ItemPickedUp& item)
{
    std::lock_guard lock(stateMutex);
    if (pickedUpItems.empty())
        return false;
    item = pickedUpItems.front();
    pickedUpItems.pop();
    return true;
}

Protocol::BossPosition ClientNetwork::GetBossPosition()
{
    std::lock_guard lock(stateMutex);
    const auto position = bossPosition;
    bossPosition.hits = 0;
    return position;

}

void ClientNetwork::SendPlayerShot(float x, float y)
{
    {
        std::lock_guard lock(stateMutex);
        outgoingShots.push({x, y});
    }
    sendReady.notify_one();
}

bool ClientNetwork::PopRemoteShot(Protocol::PlayerShot& shot)
{
    std::lock_guard lock(stateMutex);
    if (incomingShots.empty())
        return false;

    shot = incomingShots.front();
    incomingShots.pop();
    return true;
}

void ClientNetwork::SendLoop(std::stop_token stop, SOCKET connectedSocket)
{
    using Clock = std::chrono::steady_clock;
    const auto interval = std::chrono::duration_cast<Clock::duration>(
        std::chrono::duration<double>(1.0 / 60.0)); // 초당 60회 송신 간격
    auto nextSend = Clock::now();
    while (!stop.stop_requested())
    {
        Protocol::Packet packet;
        {
            std::unique_lock lock(stateMutex);
            sendReady.wait_until(lock, stop, nextSend, [this] {
                return returnLobbyRequested || (!returningToLobby &&
                    (startRequested || !pauseVotes.empty() || !deathChanges.empty() || !hpChanges.empty() || !pickupRequests.empty() ||
                    scorePending || pendingBossHits > 0 || bossHpTestRequested || bossDefeatTestRequested || !outgoingShots.empty() || !startConsentReplies.empty()));
            });
            if (stop.stop_requested())
                break;
            if (returnLobbyRequested)
            {
                // 결과 화면의 마지막 점수를 복귀 요청보다 먼저 전송
                if (scorePending)
                {
                    packet = Protocol::SerializePacket(Protocol::MakeScorePacket(0, localScore));
                    scorePending = false;
                }
                packet.push_back(Protocol::ReturnLobbyRequestType);
                returnLobbyRequested = false;
            }
            else if (returningToLobby)
                nextSend = Clock::now() + interval;
            else if (startRequested)
            {
                packet = Protocol::SerializePacket(Protocol::StartRequestPacket{Protocol::StartRequestType});
                startRequested = false;
            }
            else if (!pauseVotes.empty())
            {
                packet = Protocol::SerializePacket(Protocol::MakePauseVotePacket(pauseVotes.front()));
                pauseVotes.pop();
            }
            else if (!deathChanges.empty())
            {
                packet = Protocol::SerializePacket(Protocol::MakeDeathPacket(0, deathChanges.front()));
                deathChanges.pop();
            }
            else if (!startConsentReplies.empty())
            {
                packet = Protocol::SerializePacket(startConsentReplies.front());
                startConsentReplies.pop();
            }
            else if (!hpChanges.empty())
            {
                packet = Protocol::SerializePacket(Protocol::MakeHpPacket(0, hpChanges.front()));
                hpChanges.pop();
            }
            else if (!pickupRequests.empty())
            {
                // 획득 판정에 사용할 최신 위치의 선행 전송
                packet = Protocol::SerializePacket(Protocol::MakePositionPacket(0, localX, localY));
                const auto request = Protocol::MakeItemPickupRequestPacket(pickupRequests.front());
                packet.insert(packet.end(), request.begin(), request.end());
                pickupRequests.pop();
            }
            else if (bossDefeatTestRequested)
            {
                packet = {Protocol::BossDefeatTestRequestType};
                bossDefeatTestRequested = false;
            }
            else if (bossHpTestRequested)
            {
                packet = {Protocol::BossHpTestRequestType};
                bossHpTestRequested = false;
            }
            else if (!outgoingShots.empty())
            {
                packet = Protocol::SerializePacket(
                    Protocol::MakePlayerShotPacket(outgoingShots.front()));
                outgoingShots.pop();
            }
            else if (pendingBossHits > 0)
            {
                const int hits = (std::min)(pendingBossHits, MAX_BULLET);
                packet = Protocol::SerializePacket(Protocol::BossHitReportPacket{
                    Protocol::BossHitReportType, static_cast<std::uint8_t>(hits)
                    });
                pendingBossHits -= hits;
            }
            else if (scorePending)
            {
                packet = Protocol::SerializePacket(
                    Protocol::MakeScorePacket(0, localScore));

                scorePending = false;
            }
            else
            {
                if (positionEnabled)
                    packet = Protocol::SerializePacket(Protocol::MakePositionPacket(0, localX, localY));
                nextSend += interval;
                if (nextSend <= Clock::now())
                    nextSend = Clock::now() + interval; // 지연 후 몰아서 전송하는 동작 방지
            }
        }
        std::size_t sent = 0;
        while (sent < packet.size() && !stop.stop_requested())
        {
            const int count = send(connectedSocket,
                reinterpret_cast<const char*>(packet.data() + sent),
                static_cast<int>(packet.size() - sent), 0);
            if (count <= 0)
            {
                shutdown(connectedSocket, SD_BOTH);
                return;
            }
            sent += static_cast<std::size_t>(count);
        }
    }
}

void ClientNetwork::ResetRoundState()
{
    {
        std::lock_guard lock(stateMutex);
        startRequested = false;
        startConsentReplies = {};
        returningToLobby = false;
        returnLobbyRequested = false;
        bossHpTestRequested = false;
        bossDefeatTestRequested = false;
        positionEnabled = false;
        hasRemotePosition = false;
        itemSpawns = {};
        pickupRequests = {};
        pickedUpItems = {};
        localScore = -1;
        scorePending = false;
        localHp = -1;
        hpChanges = {};
        localDeath = -1;
        deathChanges = {};
        respawnUpdates = {};
        pauseStatus = {};
        pauseVotes = {};
        pauseUpdates = {};
        bossPosition = {};
        pendingBossHits = 0;
        outgoingShots = {};
        incomingShots = {};
    }
}

void ClientNetwork::Disconnect()
{
    receiveThread.request_stop();
    sendThread.request_stop();
    if (sock != INVALID_SOCKET)
        shutdown(sock, SD_BOTH); // 대기 중인 송수신의 반환 유도
    if (sendThread.joinable())
        sendThread.join();
    if (receiveThread.joinable())
        receiveThread.join();
    ResetRoundState();
    if (sock != INVALID_SOCKET)
    {
        closesocket(sock);
        sock = INVALID_SOCKET;
    }
    if (winsockStarted)
    {
        WSACleanup();
        winsockStarted = false;
    }
    window_ = nullptr;
}

void ClientNetwork::ReceiveLoop(std::stop_token stop, SOCKET connectedSocket)
{
    std::array<std::uint8_t, (std::max<int>)({
        Protocol::LobbyPacketSize, Protocol::PositionPacketSize,
        Protocol::ScorePacketSize, Protocol::ItemSpawnPacketSize,
        Protocol::ItemPickedUpPacketSize, Protocol::HpPacketSize, Protocol::BossPositionPacketSize,
        Protocol::PlayerShotPacketSize, Protocol::DeathPacketSize,
        Protocol::RespawnPacketSize, Protocol::PauseStatePacketSize,
        Protocol::LobbyReturnStatePacketSize, Protocol::StartConsentPacketSize})> packet{}; // 최대 수신 패킷 버퍼
    int filled = 0;
    int expected = 1; // 첫 바이트의 타입 선행 수신
    while (!stop.stop_requested())
    {
        const int received = recv(connectedSocket,
            reinterpret_cast<char*>(packet.data() + filled), expected - filled, 0);
        if (stop.stop_requested())
            return;
        if (received <= 0)
            break;
        filled += received;
        if (filled < expected)
            continue;

        if (filled == 1)
        {
            switch (packet[0])
            {
            case Protocol::LobbyStateType: expected = Protocol::LobbyPacketSize; break;
            case Protocol::GameStartedType: expected = 1; break;
            case Protocol::RoomFullType: expected = 1; break;
            case Protocol::StartConsentPromptType: expected = Protocol::StartConsentPacketSize; break;
            case Protocol::PlayerPositionType: expected = Protocol::PositionPacketSize; break;
            case Protocol::PlayerScoreType: expected = Protocol::ScorePacketSize; break;
            case Protocol::ItemSpawnType: expected = Protocol::ItemSpawnPacketSize; break;
            case Protocol::ItemPickedUpType: expected = Protocol::ItemPickedUpPacketSize; break;
            case Protocol::PlayerHpType: expected = Protocol::HpPacketSize; break;
            case Protocol::BossPositionType: expected = Protocol::BossPositionPacketSize; break;
            case Protocol::PlayerShotType: expected = Protocol::PlayerShotPacketSize; break;
            case Protocol::PlayerDeathType: expected = Protocol::DeathPacketSize; break;
            case Protocol::PlayerRespawnType: expected = Protocol::RespawnPacketSize; break;
            case Protocol::PauseStateType: expected = Protocol::PauseStatePacketSize; break;
            case Protocol::LobbyReturnStateType: expected = Protocol::LobbyReturnStatePacketSize; break;
            default:
                shutdown(connectedSocket, SD_BOTH);
                PostMessageW(window_, ConnectionLostMessage, 0, 0);
                return;
            }
            if (filled < expected)
                continue;
        }
        if (packet[0] == Protocol::RoomFullType)
        {
            shutdown(connectedSocket, SD_BOTH);
            PostMessageW(window_, RoomFullMessage, 0, 0);
            return;
        }
        if (packet[Protocol::LobbyType] == Protocol::LobbyStateType)
        {
            expected = Protocol::LobbyPacketSize;
            if (filled < expected)
                continue;
            char message[128]{};
            std::snprintf(message, sizeof(message), "[Lobby] My=%d Host=%d P1=%d P2=%d\n",
                packet[Protocol::MyPlayerNumber], packet[Protocol::HostNumber],
                packet[Protocol::Player1Occupied], packet[Protocol::Player2Occupied]);
            OutputDebugStringA(message);
            const LPARAM state = packet[Protocol::HostNumber] |
                (packet[Protocol::Player1Occupied] << 8) | (packet[Protocol::Player2Occupied] << 16);
            PostMessageW(window_, LobbyChangedMessage, packet[Protocol::MyPlayerNumber], state);
        }
        else if (packet[0] == Protocol::StartConsentPromptType)
        {
            const auto requestId = Protocol::ReadStartConsentId(packet.data());
            if (requestId != 0)
                PostMessageW(window_, StartConsentMessage, requestId, 0);
        }
        else if (packet[Protocol::LobbyType] == Protocol::GameStartedType)
        {
            OutputDebugStringA("[Game] Server approved start\n");
            PostMessageW(window_, GameStartedMessage, 0, 0);
        }
        else if (packet[0] == Protocol::PlayerPositionType)
        {
            Protocol::PlayerPosition position;
            if (!Protocol::ReadPosition(packet.data(), position) ||
                position.playerNumber < 1 || position.playerNumber > 2)
                break;
            {
                std::lock_guard lock(stateMutex);
                remotePosition = position;
                hasRemotePosition = true;
            }
            PostMessageW(window_, PositionChangedMessage, 0, 0);
        }
        else if (packet[0] == Protocol::PlayerScoreType)
        {
            Protocol::PlayerScore score;
            if (!Protocol::ReadScore(packet.data(), score) ||
                score.playerNumber < 1 || score.playerNumber > 2)
                break;

            PostMessageW(window_, ScoreChangedMessage,
                static_cast<WPARAM>(score.playerNumber),
                static_cast<LPARAM>(score.score));
        }
        else if (packet[0] == Protocol::ItemSpawnType)
        {
            Protocol::ItemSpawnPacket spawnPacket{};
            std::copy_n(packet.begin(), spawnPacket.size(), spawnPacket.begin());
            Protocol::ItemSpawn item;
            if (!Protocol::ReadItemSpawn(spawnPacket, item))
                break;
            {
                std::lock_guard lock(stateMutex);
                itemSpawns.push(item);
            }
            PostMessageW(window_, ItemSpawnedMessage, 0, 0);
        }
        else if (packet[0] == Protocol::ItemPickedUpType)
        {
            Protocol::ItemPickedUpPacket pickedUpPacket{};
            std::copy_n(packet.begin(), pickedUpPacket.size(), pickedUpPacket.begin());
            Protocol::ItemPickedUp item;
            if (!Protocol::ReadItemPickedUp(pickedUpPacket, item))
                break;
            {
                std::lock_guard lock(stateMutex);
                pickedUpItems.push(item);
            }
            PostMessageW(window_, ItemPickedUpMessage, 0, 0);
        }
        else if (packet[0] == Protocol::PlayerHpType)
        {
            Protocol::HpPacket hpPacket{};
            std::copy_n(packet.begin(), hpPacket.size(), hpPacket.begin());
            Protocol::PlayerHp health;
            if (!Protocol::ReadHp(hpPacket, health) || health.playerNumber < 1 || health.hp > MAX_PLAYER_HP)
                break;
            PostMessageW(window_, HpChangedMessage,
                static_cast<WPARAM>(health.playerNumber), static_cast<LPARAM>(health.hp));
        }
        else if (packet[0] == Protocol::BossPositionType)
        {
            Protocol::BossPosition position;
            if (!Protocol::ReadBossPosition(packet.data(), position))
                break;

            {
                std::lock_guard lock(stateMutex);
                position.hits += bossPosition.hits;
                bossPosition = position;
            }
            PostMessageW(window_, BossPositionChangedMessage, 0, 0);
        }
        else if (packet[0] == Protocol::PlayerShotType)
        {
            Protocol::PlayerShot shot;
            if (!Protocol::ReadPlayerShot(packet.data(), shot))
                break;

            {
                std::lock_guard lock(stateMutex);
                incomingShots.push(shot);
            }
            PostMessageW(window_, PlayerShotMessage, 0, 0);
        }
        else if (packet[0] == Protocol::PlayerDeathType)
        {
            Protocol::DeathPacket deathPacket{};
            std::copy_n(packet.begin(), deathPacket.size(), deathPacket.begin());
            Protocol::PlayerDeath death;
            if (!Protocol::ReadDeath(deathPacket, death) || death.playerNumber < 1)
                break;
            PostMessageW(window_, DeathChangedMessage, death.playerNumber, death.isDead ? 1 : 0);
        }
        else if (packet[0] == Protocol::PlayerRespawnType)
        {
            Protocol::RespawnPacket respawnPacket{};
            std::copy_n(packet.begin(), respawnPacket.size(), respawnPacket.begin());
            Protocol::PlayerRespawn state;
            if (!Protocol::ReadRespawn(respawnPacket, state))
                break;
            {
                std::lock_guard lock(stateMutex);
                respawnUpdates.push(state);
            }
            PostMessageW(window_, RespawnChangedMessage, 0, 0);
        }
        else if (packet[0] == Protocol::PauseStateType)
        {
            Protocol::PauseStatePacket statePacket{};
            std::copy_n(packet.begin(), statePacket.size(), statePacket.begin());
            Protocol::PauseStatus status;
            if (!Protocol::ReadPauseState(statePacket, status))
                break;
            {
                std::lock_guard lock(stateMutex);
                pauseStatus = status;
                pauseUpdates.push({status, std::chrono::steady_clock::now()});
            }
            PostMessageW(window_, PauseChangedMessage, 0, 0);
        }
        else if (packet[0] == Protocol::LobbyReturnStateType)
        {
            Protocol::LobbyReturnStatePacket statePacket{};
            std::copy_n(packet.begin(), statePacket.size(), statePacket.begin());
            Protocol::LobbyReturnState state;
            if (!Protocol::ReadLobbyReturnState(statePacket, state))
                break;
            const LPARAM flags = (state.ready ? 1 : 0) | (state.opponentLeft ? 2 : 0);
            PostMessageW(window_, LobbyReturnMessage, state.returnedMask, flags);
        }
        filled = 0;
        expected = 1;
    }
    shutdown(connectedSocket, SD_BOTH);
    PostMessageW(window_, ConnectionLostMessage, 0, 0);
}
