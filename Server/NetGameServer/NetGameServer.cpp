#include <iostream>
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32")

#include <stop_token>
#include <thread>
#include <algorithm>
#include <chrono>
#include <limits>
#include <random>
#include <cmath>
#include "../../Shared/GameState.h"
#include <functional> // std::ref() 참조로 전달


#include "GameCommandQueue.h"
#include "SendCommandQueue.h"
#include "../../Shared/GameSimulation.h"
#include "../../Shared/PlayerLife.h"
#include "../../Shared/PauseControl.h"

#define SERVERPORT 9000
#define BUFSIZE    1024

// 스레드
void ReceiveLoop(std::stop_token stop, SOCKET listenSocket, GameCommandQueue& queue);
void GameLoop(std::stop_token stop, GameCommandQueue& gameQueue, SendCommandQueue& sendQueue);
void SendLoop(std::stop_token stop, SendCommandQueue& sendQueue);

int main()
{
	int retval;

	// 윈속 초기화
	WSADATA wsa;
	if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
		return 1;
	// 소켓 생성
	SOCKET listen_sock = socket(AF_INET, SOCK_STREAM, 0);
	if (listen_sock == INVALID_SOCKET) exit(1);
	
	// bind()
	struct sockaddr_in serveraddr;
	memset(&serveraddr, 0, sizeof(serveraddr));
	serveraddr.sin_family = AF_INET;
	serveraddr.sin_addr.s_addr = htonl(INADDR_ANY);
	serveraddr.sin_port = htons(SERVERPORT);
	retval = bind(listen_sock, (struct sockaddr*)&serveraddr, sizeof(serveraddr));
	if (retval == SOCKET_ERROR) exit(1);

	// listen()
	retval = listen(listen_sock, 5);
	if (retval == SOCKET_ERROR) exit(1);

    u_long nonBlocking = 1; // 비차단 소켓 설정값
    if (ioctlsocket(listen_sock, FIONBIO, &nonBlocking) == SOCKET_ERROR)
    {
        std::printf("ioctlsocket failed: %d\n", WSAGetLastError());
        closesocket(listen_sock);
        WSACleanup();
        return 1;
    }

    {
        GameCommandQueue gameQueue; // 수신 명령 큐
        SendCommandQueue sendQueue; // 직렬화된 패킷 송신 큐
        std::jthread sendThread(SendLoop, std::ref(sendQueue));
        std::jthread gameThread(GameLoop, std::ref(gameQueue), std::ref(sendQueue));
        std::jthread receiveThread(ReceiveLoop, listen_sock, std::ref(gameQueue));

        std::cout << "Press Enter to stop the server." << std::endl;
        char hostname[256]{};
        addrinfo hints{};
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        addrinfo* addresses = nullptr;
        bool foundAddress = false;
        if (gethostname(hostname, sizeof(hostname)) == 0 &&
            getaddrinfo(hostname, nullptr, &hints, &addresses) == 0)
        {
            for (const addrinfo* entry = addresses; entry; entry = entry->ai_next)
            {
                const auto* address = reinterpret_cast<const sockaddr_in*>(entry->ai_addr);
                if ((ntohl(address->sin_addr.s_addr) >> 24) == 127)
                    continue;
                char ip[INET_ADDRSTRLEN]{};
                if (InetNtopA(AF_INET, &address->sin_addr, ip, sizeof(ip)))
                {
                    std::cout << "Server IP: " << ip << ":" << SERVERPORT << std::endl;
                    foundAddress = true;
                }
            }
            freeaddrinfo(addresses);
        }
        if (!foundAddress)
            std::cout << "Server IP: unavailable" << std::endl;
        std::cout << "Local connection: 127.0.0.1:" << SERVERPORT << std::endl;
        std::cin.get();
        receiveThread.request_stop();
        receiveThread.join();
        gameThread.request_stop();
        gameThread.join();
        sendThread.request_stop();
        sendThread.join();
    } // 큐와 남은 세션의 Winsock 종료 전 정리

    closesocket(listen_sock);
    WSACleanup();
    return 0;
}

void QueueLobbyState(const std::array<std::shared_ptr<ClientSession>, 2>& sessions, int hostPlayerNumber, SendCommandQueue& sendQueue)
{
    for (int i = 0; i < 2; ++i) // 두 슬롯 순회
    {
        if (!sessions[i])
            continue; // 빈 슬롯 제외

        Protocol::LobbyPacket packet{};
        packet[Protocol::LobbyType] = Protocol::LobbyStateType;
        packet[Protocol::MyPlayerNumber] = static_cast<std::uint8_t>(i + 1);
        packet[Protocol::HostNumber] = static_cast<std::uint8_t>(hostPlayerNumber);
        packet[Protocol::Player1Occupied] = static_cast<std::uint8_t>(sessions[0] != nullptr);
        packet[Protocol::Player2Occupied] = static_cast<std::uint8_t>(sessions[1] != nullptr);

        sendQueue.Push({sessions[i], Protocol::SerializePacket(packet)}); // 공통 바이트 형식의 송신 예약
    }
}

void ReceiveLoop(std::stop_token stop, SOCKET listenSocket, GameCommandQueue& queue)
{
    // 플레이어 둘
    //SOCKET clients[2] = { INVALID_SOCKET, INVALID_SOCKET }; // 클라이언트 통신 소켓
    std::array<std::shared_ptr<ClientSession>, 2> clients{}; // 수신 스레드의 연결 목록
    char buffer[BUFSIZE];
    std::array<Protocol::Packet, 2> pending; // 연결별 미완성 요청 버퍼

    while (!stop.stop_requested()) // 종료 요청이 오기 전까지 계속 반복
    {
        // select()가 목록을 바꾸므로 매번 다시 구성
        fd_set readable;                // select()에 넘길 소켓 목록
        FD_ZERO(&readable);             // 목록 비우기
        FD_SET(listenSocket, &readable);// 접속 대기 소켓을 목록에 추가

        for (const auto& session : clients)
        {
            if (session)
                FD_SET(session->socket, &readable); // 접속 세션의 소켓 등록
        }

        timeval timeout{ 0, 100000 }; // 최대 100ms 대기
        int result = select(0, &readable, nullptr, nullptr, &timeout); // 처리할 소켓이 생길 때까지 대기

        if (result == SOCKET_ERROR) // select 실패
        {
            std::printf("select 실패: %d\n", WSAGetLastError());
            break;
        }
        if (result == 0 || stop.stop_requested()) // 준비된 소켓 없음 or 종료 요청 받음
            continue;

        // 1. 기존 클라이언트가 보낸 데이터나 연결 종료를 처리
        for (int slot = 0; slot < 2; ++slot)
        {
            auto& session = clients[slot]; // 배열에 저장된 세션 참조

            if (!session || !FD_ISSET(session->socket, &readable)) // 빈자리 또는 읽기 대기 소켓 제외
                continue;
            const int received = recv(session->socket, buffer, sizeof(buffer), 0); // 수신

            if (received > 0)
            {
                auto& input = pending[slot];
                input.insert(input.end(), buffer, buffer + received);
                std::size_t consumed = 0;
                bool invalidPacket = false;
                while (consumed < input.size())
                {
                    const std::uint8_t type = input[consumed];
                    const std::size_t length = type == Protocol::StartRequestType ? 1 :
                        type == Protocol::ReturnLobbyRequestType ? 1 :
                        type == Protocol::PlayerPositionType ? Protocol::PositionPacketSize :
                        type == Protocol::PlayerScoreType ? Protocol::ScorePacketSize :
                        type == Protocol::PlayerHpType ? Protocol::HpPacketSize :
                        type == Protocol::PlayerDeathType ? Protocol::DeathPacketSize :
                        type == Protocol::PauseVoteRequestType ? Protocol::PauseVotePacketSize :
                        type == Protocol::ItemPickupRequestType ? Protocol::ItemPickupRequestPacketSize :
                        type == Protocol::BossHitReportType ? Protocol::BossHitReportPacketSize :
                        type == Protocol::PlayerShotType ? Protocol::PlayerShotPacketSize :
                        type == Protocol::StartConsentReplyType ? Protocol::StartConsentPacketSize :
                        type == Protocol::BossHpTestRequestType ? 1 :
                        type == Protocol::BossDefeatTestRequestType ? 1 : 0;
                    if (length == 0)
                    {
                        invalidPacket = true;
                        consumed = input.size();
                        break;
                    }
                    if (input.size() - consumed < length)
                        break;
                    if (type == Protocol::StartRequestType)
                        queue.Push({CommandType::StartRequested, slot, session});
                    else if (type == Protocol::StartConsentReplyType)
                    {
                        const auto* packet = input.data() + consumed;
                        GameCommand answer{CommandType::StartConsentAnswered, slot, session};
                        answer.startRequestId = Protocol::ReadStartConsentId(packet);
                        answer.startAccepted = packet[5] == 1;
                        if (answer.startRequestId != 0 && packet[5] <= 1)
                            queue.Push(answer);
                    }
                    else if (type == Protocol::ItemPickupRequestType)
                    {
                        Protocol::ItemPickupRequestPacket packet{};
                        std::copy_n(input.begin() + consumed, packet.size(), packet.begin());
                        Protocol::ItemPickupRequest request;
                        if (!Protocol::ReadItemPickupRequest(packet, request))
                        {
                            invalidPacket = true;
                            consumed = input.size();
                            break;
                        }
                        GameCommand command{CommandType::ItemPickupRequested, slot, session};
                        command.itemId = request.itemId;
                        queue.Push(command);
                    }
                    else if (type == Protocol::ReturnLobbyRequestType)
                        queue.Push({CommandType::ReturnLobbyRequested, slot, session});
                    else if (type == Protocol::PauseVoteRequestType)
                    {
                        Protocol::PauseVotePacket packet{};
                        std::copy_n(input.begin() + consumed, packet.size(), packet.begin());
                        Protocol::PauseVoteRequest vote;
                        if (!Protocol::ReadPauseVote(packet, vote))
                        {
                            invalidPacket = true;
                            consumed = input.size();
                            break;
                        }
                        GameCommand command{CommandType::PauseVoted, slot, session};
                        command.pauseVote = vote;
                        queue.Push(command);
                    }
                    else if (type == Protocol::PlayerDeathType)
                    {
                        Protocol::DeathPacket packet{};
                        std::copy_n(input.begin() + consumed, packet.size(), packet.begin());
                        Protocol::PlayerDeath death;
                        if (!Protocol::ReadDeath(packet, death))
                        {
                            invalidPacket = true;
                            consumed = input.size();
                            break;
                        }
                        GameCommand command{CommandType::DeathReported, slot, session};
                        command.isDead = death.isDead;
                        queue.Push(command);
                    }
                    else if (type == Protocol::PlayerHpType)
                    {
                        Protocol::HpPacket packet{};
                        std::copy_n(input.begin() + consumed, packet.size(), packet.begin());
                        Protocol::PlayerHp health;
                        if (!Protocol::ReadHp(packet, health))
                        {
                            invalidPacket = true;
                            consumed = input.size();
                            break;
                        }
                        GameCommand command{CommandType::HpUpdated, slot, session};
                        command.hp = health.hp;
                        queue.Push(command);
                    }
                    else if (type == Protocol::BossDefeatTestRequestType)
                    {
#ifdef _DEBUG
                        queue.Push({CommandType::BossDefeatTestRequested, slot, session});
#endif
                    }
                    else if (type == Protocol::BossHpTestRequestType)
                    {
#ifdef _DEBUG
                        queue.Push({CommandType::BossHpTestRequested, slot, session});
#endif
                    }
                    else if (type == Protocol::PlayerShotType)
                    {
                        Protocol::PlayerShot shot;
                        if (Protocol::ReadPlayerShot(input.data() + consumed, shot))
                            queue.Push({CommandType::PlayerShotFired, slot, session, shot.x, shot.y});
                    }
                    else if (type == Protocol::BossHitReportType)
                    {
                        const int hits = input[consumed + 1];
                        if (hits > 0 && hits <= MAX_BULLET)
                        {
                            GameCommand hit{CommandType::BossHitReported, slot, session};
                            hit.bossHits = hits;
                            queue.Push(hit);
                        }
                    }
                    else if (type == Protocol::PlayerScoreType)
                    {
                        Protocol::PlayerScore score;
                        if (!Protocol::ReadScore(input.data() + consumed, score))
                        {
                            invalidPacket = true;
                            consumed = input.size();
                            break;
                        }
                        GameCommand command{CommandType::ScoreUpdated, slot, session};
                        command.score = score.score;
                        queue.Push(command);
                    }
                    else
                    {
                        Protocol::PlayerPosition position;
                        if (!Protocol::ReadPosition(input.data() + consumed, position))
                        {
                            invalidPacket = true;
                            consumed = input.size();
                            break;
                        }
                        queue.Push({CommandType::PositionUpdated, slot, session, position.x, position.y});
                    }
                    consumed += length;
                }
                input.erase(input.begin(), input.begin() + consumed);
                if (invalidPacket)
                {
                    shutdown(session->socket, SD_BOTH);
                    queue.Push({CommandType::Disconnected, slot, session});
                    session.reset(); // 잘못된 패킷 연결의 즉시 정리
                    input.clear();
                }
                continue;
            }

            if (received == SOCKET_ERROR) // 수신 실패
            {
                const int error = WSAGetLastError();
                if (error == WSAEWOULDBLOCK) // 읽을 데이터 없음
                    continue;

                std::printf("recv 실패: %d\n", error);
            }

            shutdown(session->socket, SD_BOTH);              // 끊긴 소켓 닫기
            queue.Push({ CommandType::Disconnected, slot, session });  // 어느 자리가 비었는지 알림
            session.reset();                                  // 수신 목록의 슬롯 해제
        }

        // 2. 대기 중인 새 연결을 받아 빈 자리에 보관해.
        if (FD_ISSET(listenSocket, &readable)) // 접속 대기 소켓이 있는지 확인
        {
            SOCKET client = accept(listenSocket, nullptr, nullptr);
            if (client == INVALID_SOCKET) // accept() 실패했는지
            {
                const int error = WSAGetLastError();
                if (error != WSAEWOULDBLOCK) // 수락할 연결이 없음
                    std::printf("accept 실패: %d\n", error);
                continue;
            }

            const int slot = !clients[0] ? 0 : 1; // 소켓이 비어있으면 0, 차 있으면 1
            if (clients[slot])
            {
                const char message = static_cast<char>(Protocol::RoomFullType);
                send(client, &message, 1, 0);
                closesocket(client); // 두 자리가 모두 차 있음
                continue;
            }

            const BOOL noDelay = TRUE; // 짧은 좌표 패킷의 즉시 중계
            setsockopt(client, IPPROTO_TCP, TCP_NODELAY,
                reinterpret_cast<const char*>(&noDelay), sizeof(noDelay));
            pending[slot].clear(); // 재사용 슬롯의 이전 수신 데이터 제거
            clients[slot] = std::make_shared<ClientSession>(client); // 새 소켓 저장
            queue.Push({ CommandType::Connected, slot, clients[slot]});    // 어느 자리에 연결됐는지 알림
            std::printf("Client 연결, 플레이어 %d\n", slot + 1);
        }
    }

    // 소켓 닫기
    for (auto& session : clients)
    {
        if (!session)
            continue; // 빈 슬롯 제외

        shutdown(session->socket, SD_BOTH); // 연결의 송수신 중단
        session.reset();                    // 수신 목록의 세션 참조 해제
    }
}

struct ServerItem
{
    Protocol::ItemSpawn spawn{};
    std::uint32_t occupiedUntil = 0; // 슬롯 점유 종료 틱
    bool claimed = false; // 서버의 획득 확정 여부
};

// 기존 생성 주기와 확률에 따른 공통 아이템 생성
void QueueCommonItemSpawn(
    const std::array<std::shared_ptr<ClientSession>, 2>& sessions,
    SendCommandQueue& sendQueue, std::uint32_t tick, std::uint32_t& nextId,
    std::array<ServerItem, MAX_ITEM>& items, std::mt19937& random)
{
    const auto slot = std::find_if(items.begin(), items.end(),
        [tick](const ServerItem& item) { return item.occupiedUntil <= tick; });
    if (slot == items.end())
        return;

    Protocol::ItemSpawn item;
    item.itemId = nextId++;
    item.x = static_cast<float>(std::uniform_int_distribution<int>(0, GAME_WIDTH - 51)(random));
    item.y = static_cast<float>(std::uniform_int_distribution<int>(0, GAME_HEIGHT - 101)(random));
    item.spawnTick = tick;
    const int probability = std::uniform_int_distribution<int>(0, 99)(random);
    if (probability < 20) item.kind = Protocol::ItemKind::Heal;
    else if (probability < 45) item.kind = Protocol::ItemKind::Speed;
    else if (probability < 50) item.kind = Protocol::ItemKind::Rebirth;
    else if (probability < 85) item.kind = Protocol::ItemKind::Meteor;
    else item.kind = Protocol::ItemKind::Fog;

    slot->spawn = item;
    slot->claimed = false;
    // 3초 등장 효과와 기존 낙하 속도에 따른 화면 이탈 시점
    slot->occupiedUntil = tick + 30 + static_cast<std::uint32_t>(
        std::ceil((GAME_HEIGHT - item.y) * 31.0 / 200.0)) + 1;
    const auto packet = Protocol::MakeItemSpawnPacket(item);
    for (const auto& session : sessions)
        if (session)
            sendQueue.Push({session, Protocol::SerializePacket(packet)});
    std::printf("[ItemSpawn] Id=%u Kind=%u X=%.0f Y=%.0f Tick=%u\n",
        item.itemId, static_cast<unsigned int>(item.kind), item.x, item.y, item.spawnTick);
}

bool CanPickUpItem(const ServerItem& item, std::uint32_t tick,
    const Protocol::PlayerPosition& player)
{
    if (item.claimed || item.occupiedUntil <= tick || tick < item.spawn.spawnTick + 30)
        return false;

    const float itemY = item.spawn.y + (tick - item.spawn.spawnTick - 30) * (200.0f / 31.0f);
    if (itemY > GAME_HEIGHT)
        return false;
    // 게임 타이머와 좌표 송수신 시차의 수직 허용 범위
    constexpr float toleranceY = 32.0f;
    return player.x + 10.0f < item.spawn.x + 100.0f &&
        player.x + 90.0f > item.spawn.x &&
        player.y + 10.0f < itemY + 100.0f + toleranceY &&
        player.y + 90.0f > itemY - toleranceY;
}

int CombinedScore(int baseScore, int itemScore)
{
    return baseScore + (std::min)(itemScore, (std::numeric_limits<int>::max)() - baseScore);
}

void QueuePlayerScore(const std::array<std::shared_ptr<ClientSession>, 2>& sessions,
    SendCommandQueue& sendQueue, int slot, int baseScore, int itemScore)
{
    const auto packet = Protocol::MakeScorePacket(
        static_cast<std::uint8_t>(slot + 1), CombinedScore(baseScore, itemScore));
    for (const auto& session : sessions)
        if (session)
            sendQueue.Push({session, Protocol::SerializePacket(packet)});
}

void QueueLobbyReturnState(const std::array<std::shared_ptr<ClientSession>, MAX_PLAYERS>& sessions,
    SendCommandQueue& sendQueue, std::uint8_t mask, bool ready, bool opponentLeft = false)
{
    const auto packet = Protocol::MakeLobbyReturnStatePacket({mask, ready, opponentLeft});
    for (const auto& session : sessions)
        if (session)
            sendQueue.Push({session, Protocol::SerializePacket(packet)});
}

void QueuePauseState(const std::array<std::shared_ptr<ClientSession>, MAX_PLAYERS>& sessions,
    SendCommandQueue& sendQueue, const Protocol::PauseStatus& status)
{
    const auto packet = Protocol::MakePauseStatePacket(status);
    for (const auto& session : sessions)
        if (session)
            sendQueue.Push({session, Protocol::SerializePacket(packet)});
}

void QueueDeathState(const std::array<std::shared_ptr<ClientSession>, MAX_PLAYERS>& sessions,
    SendCommandQueue& sendQueue, int slot, bool dead)
{
    const auto packet = Protocol::MakeDeathPacket(static_cast<std::uint8_t>(slot + 1), dead);
    for (const auto& session : sessions)
        if (session)
            sendQueue.Push({session, Protocol::SerializePacket(packet)});
}

void QueueRespawnState(const std::array<std::shared_ptr<ClientSession>, MAX_PLAYERS>& sessions,
    SendCommandQueue& sendQueue, int slot, int remaining)
{
    const float x = GAME_WIDTH / 2.0f - 50.0f + (slot == 0 ? -70.0f : 70.0f);
    const float y = GAME_HEIGHT - 150.0f;
    const Protocol::PlayerRespawn state{static_cast<std::uint8_t>(slot + 1), remaining,
        remaining > 0 ? 0 : MAX_PLAYER_HP, x, y};
    const auto packet = Protocol::MakeRespawnPacket(state);
    for (const auto& session : sessions)
        if (session)
            sendQueue.Push({session, Protocol::SerializePacket(packet)});
}

void GameLoop(std::stop_token stop, GameCommandQueue& gameQueue, SendCommandQueue& sendQueue)
{
    std::array<std::shared_ptr<ClientSession>, 2> sessions{};   // 대기방 슬롯 두 자리
    bool gameStarted = false;
    std::uint8_t returnedMask = 0; // 중복 시작 요청 차단
    std::uint32_t nextStartRequestId = 0;
    std::uint32_t pendingStartRequestId = 0;
    int pendingGuestSlot = -1;
    int hostPlayerNumber = 0;                                   // 방장 미지정
    using Clock = std::chrono::steady_clock;
    constexpr auto bossInterval = std::chrono::milliseconds(17);
    auto nextBossUpdate = (Clock::time_point::max)();
    GameState bossWorld{};
    std::array<int, MAX_PLAYERS> creditedBossHits{};
    int finishingPlayer = 0;
    auto nextBossShot = (Clock::time_point::max)();
    int targetSlot = 0;
    int shotsAtTarget = 0;
    GameCommand command{};
    Protocol::PauseStatus pauseStatus{};
    Clock::time_point pausedAt{};
    std::queue<GameCommand> deferredCommands;

    auto nextItemTick = Clock::now();
    std::uint32_t itemTick = 0;
    std::uint32_t nextItemId = 1;
    std::array<ServerItem, MAX_ITEM> items{};
    std::array<Protocol::PlayerPosition, 2> positions{};
    std::array<bool, 2> hasPosition{};
    std::array<Clock::time_point, 2> positionUpdatedAt{};
    std::array<int, 2> baseScores{};
    std::array<int, 2> itemScores{};
    std::array<PlayerLife::RespawnTimer, MAX_PLAYERS> lives{};
    std::array<int, 2> latestHp{-1, -1}; // 최초 수신 전의 미확인 체력
    std::mt19937 itemRandom(std::random_device{}());

    const auto sendBossPosition = [&](const std::array<int, MAX_PLAYERS>& hits)
    {
        for (int slot = 0; slot < MAX_PLAYERS; ++slot)
        {
            sendQueue.Push({sessions[slot], Protocol::SerializePacket(
                Protocol::MakeBossPositionPacket(
                    bossWorld, hits[slot], creditedBossHits[slot], finishingPlayer))});
        }
    };

    const auto allReturned = [&]
    {
        for (int i = 0; i < MAX_PLAYERS; ++i)
            if (sessions[i] && (returnedMask & (1 << i)) == 0)
                return false;
        return true;
    };
    const auto resetRound = [&]
    {
        pendingStartRequestId = 0;
        pendingGuestSlot = -1;
        pauseStatus = {};
        deferredCommands = {};
        itemTick = 0;
        nextItemId = 1;
        items = {};
        positions = {};
        hasPosition.fill(false);
        positionUpdatedAt = {};
        baseScores.fill(0);
        itemScores.fill(0);
        latestHp.fill(-1);
        lives = {};
        nextItemTick = Clock::now() + std::chrono::milliseconds(100);
        ResetGame(bossWorld, NetworkGameBounds);
        creditedBossHits = {};
        finishingPlayer = 0;
        bossWorld.players[1] = bossWorld.players[0];
        bossWorld.players[0].x -= 70.0f;
        bossWorld.players[1].x += 70.0f;
        targetSlot = 0;
        shotsAtTarget = 0;
        nextBossUpdate = (Clock::time_point::max)();
        nextBossShot = (Clock::time_point::max)();
    };


    const auto resumeClocks = [&](Clock::time_point now)
    {
        const auto elapsed = now - pausedAt;
        nextBossUpdate += elapsed;
        nextBossShot += elapsed;
        nextItemTick += elapsed;
        for (auto& life : lives)
            if (life.dead)
                life.readyAt += elapsed;
    };

    const auto beginDeath = [&](int slot)
    {
        const auto now = PauseControl::IsPaused(pauseStatus.state) ? pausedAt : Clock::now();
        if (!PlayerLife::BeginDeath(lives[slot], now))
            return;
        const int seconds = PlayerLife::RemainingSeconds(lives[slot], now);
        PlayerLife::Spectate(bossWorld.players[slot], seconds);
        latestHp[slot] = 0;
        hasPosition[slot] = false;
        lives[slot].lastSentSeconds = seconds;
        QueueDeathState(sessions, sendQueue, slot, true);
        QueueRespawnState(sessions, sendQueue, slot, seconds);
    };

    while (!stop.stop_requested())
    {
        const bool roundActive =
            gameStarted && sessions[0] && sessions[1] && bossWorld.enemy.hp > 0 &&
            !PauseControl::IsPaused(pauseStatus.state);
        if (roundActive)
        {
            const auto now = Clock::now();
            for (int slot = 0; slot < MAX_PLAYERS; ++slot)
            {
                if (!lives[slot].dead)
                    continue;
                const int seconds = PlayerLife::RemainingSeconds(lives[slot], now);
                if (seconds == lives[slot].lastSentSeconds)
                    continue;
                lives[slot].lastSentSeconds = seconds;
                if (seconds == 0)
                {
                    const float x = GAME_WIDTH / 2.0f - 50.0f + (slot == 0 ? -70.0f : 70.0f);
                    const float y = GAME_HEIGHT - 150.0f;
                    PlayerLife::Respawn(bossWorld.players[slot], x, y, MAX_PLAYER_HP);
                    lives[slot].dead = false;
                    latestHp[slot] = MAX_PLAYER_HP;
                    positions[slot] = {static_cast<std::uint8_t>(slot + 1), x, y};
                    hasPosition[slot] = true;
                    positionUpdatedAt[slot] = now;
                    QueueDeathState(sessions, sendQueue, slot, false);
                }
                QueueRespawnState(sessions, sendQueue, slot, seconds);
            }
        }
        if (roundActive && Clock::now() >= nextBossUpdate)
        {
            UpdateEnemyMovement(bossWorld.enemy, NetworkGameBounds);
            auto hits = UpdateBossShots(bossWorld, NetworkGameBounds);
            UpdateBossPhaseAndMeteor(bossWorld, NetworkGameBounds, hits);

            const auto now = Clock::now();
            if (now >= nextBossShot)
            {
                nextBossShot = now + std::chrono::seconds(1);
                if (!bossWorld.players[targetSlot].alive)
                    targetSlot = 1 - targetSlot;
                if (SpawnBossShot(bossWorld, bossWorld.players[targetSlot]) &&
                    ++shotsAtTarget == 3)
                {
                    targetSlot = 1 - targetSlot;
                    shotsAtTarget = 0;
                }
            }

            sendBossPosition(hits);

            nextBossUpdate += bossInterval;
            if (nextBossUpdate <= Clock::now())
                nextBossUpdate = Clock::now() + bossInterval;
        }

        if (roundActive)
        {
            const auto now = Clock::now();
            while (nextItemTick <= now && !stop.stop_requested())
            {
                ++itemTick;
                if (itemTick % 60 == 0)
                    QueueCommonItemSpawn(sessions, sendQueue, itemTick,
                        nextItemId, items, itemRandom);
                nextItemTick += std::chrono::milliseconds(100);
            }
        }
        const auto deadline = roundActive
            ? (std::min)(nextBossUpdate, nextItemTick)
            : (Clock::time_point::max)();
        if (!PauseControl::IsPaused(pauseStatus.state) && !deferredCommands.empty())
        {
            command = deferredCommands.front();
            deferredCommands.pop();
        }
        else if (!gameQueue.WaitPop(stop, command, deadline))
            continue;

        const int slot = command.slot;        // 배열 인덱스 0 또는 1
        const int playerNumber = slot + 1;   // 화면 표시 번호 1 또는 2

        if (slot < 0 || slot >= static_cast<int>(sessions.size()) || !command.session)
        {
            continue; // 유효하지 않은 슬롯 또는 빈 세션 제외
        }

        if ((returnedMask & (1 << slot)) != 0 && command.type != CommandType::ReturnLobbyRequested &&
            command.type != CommandType::Disconnected && command.type != CommandType::Connected &&
            command.type != CommandType::StartRequested && command.type != CommandType::StartConsentAnswered)
            continue;

        if (PauseControl::IsPaused(pauseStatus.state) &&
            (command.type == CommandType::PlayerShotFired || command.type == CommandType::BossHitReported ||
             command.type == CommandType::ItemPickupRequested || command.type == CommandType::BossHpTestRequested ||
             command.type == CommandType::BossDefeatTestRequested))
        {
            deferredCommands.push(command);
            continue;
        }

        switch (command.type)           // 접속과 이탈을 구분
        {
        case CommandType::ReturnLobbyRequested:
        {
            if (sessions[slot] != command.session || (gameStarted && bossWorld.enemy.hp != 0))
                continue;
            returnedMask |= static_cast<std::uint8_t>(1 << slot);
            if (gameStarted && allReturned())
            {
                gameStarted = false;
                resetRound();
            }
            QueueLobbyReturnState(sessions, sendQueue, returnedMask, !gameStarted);
            QueueLobbyState(sessions, hostPlayerNumber, sendQueue);
            continue;
        }

        case CommandType::PauseVoted:
        {
            if (!gameStarted || !sessions[0] || !sessions[1] || sessions[slot] != command.session || bossWorld.enemy.hp <= 0)
                continue;
            const bool wasPaused = PauseControl::IsPaused(pauseStatus.state);
            if (!PauseControl::Vote(pauseStatus, playerNumber, command.pauseVote))
                continue;
            const bool paused = PauseControl::IsPaused(pauseStatus.state);
            if (!wasPaused && paused)
                pausedAt = Clock::now();
            else if (wasPaused && !paused)
                resumeClocks(Clock::now());
            QueuePauseState(sessions, sendQueue, pauseStatus);
            continue;
        }

        case CommandType::Connected:
            if (gameStarted)
            {
                shutdown(command.session->socket, SD_BOTH); // 진행 중 신규 참가 차단
                continue;
            }
            if (sessions[slot])
                continue; // 이미 사용 중인 슬롯 제외

            positions[slot] = {};
            hasPosition[slot] = false;
            positionUpdatedAt[slot] = {};
            baseScores[slot] = 0;
            itemScores[slot] = 0;
            latestHp[slot] = -1;
            lives[slot] = {};
            sessions[slot] = command.session; // 대기방 슬롯에 새 세션 등록

            if (hostPlayerNumber == 0)
                hostPlayerNumber = playerNumber; // 방장이 없는 경우 새 방장 지정

            std::printf("[GameLoop] Slot %d 연결\n", command.slot + 1);
            break;                     // switch를 빠져나온 뒤 다음 명령을 기다려.

        case CommandType::PlayerShotFired:
        {
            if (!gameStarted || sessions[slot] != command.session ||
                bossWorld.enemy.hp <= 0 || lives[slot].dead || latestHp[slot] == 0 ||
                command.x < 0.0f || command.x > GAME_WIDTH ||
                command.y < 0.0f || command.y > GAME_HEIGHT)
                continue;

            if (const auto& other = sessions[1 - slot])
            {
                const auto packet = Protocol::MakePlayerShotPacket({command.x, command.y});
                sendQueue.Push({other, Protocol::SerializePacket(packet)});
            }
            continue;
        }

        case CommandType::PositionUpdated:
            if (!gameStarted || sessions[slot] != command.session || lives[slot].dead)
                continue;
            if (!std::isfinite(command.x) || !std::isfinite(command.y) ||
                command.x < -100.0f || command.x > GAME_WIDTH ||
                command.y < -100.0f || command.y > GAME_HEIGHT)
                continue;
            positions[slot] = {static_cast<std::uint8_t>(playerNumber), command.x, command.y};
            hasPosition[slot] = true;
            positionUpdatedAt[slot] = Clock::now();
            bossWorld.players[slot].x = std::clamp(command.x, 0.0f,
                static_cast<float>(NetworkGameBounds.right));
            bossWorld.players[slot].y = std::clamp(command.y, 0.0f,
                static_cast<float>(NetworkGameBounds.bottom));
            if (const auto& other = sessions[1 - slot])
                sendQueue.Push({other, Protocol::SerializePacket(Protocol::MakePositionPacket(
                    static_cast<std::uint8_t>(playerNumber), command.x, command.y))});
            continue;

        case CommandType::ScoreUpdated:
        {
            if (!gameStarted || sessions[slot] != command.session || command.score < 0)
                continue;
            // 전투 점수와 서버 확정 아이템 점수의 분리
            baseScores[slot] = (std::max)(baseScores[slot], command.score);
            QueuePlayerScore(sessions, sendQueue, slot, baseScores[slot], itemScores[slot]);
            continue;
        }

        case CommandType::HpUpdated:
        {
            if (!gameStarted || sessions[slot] != command.session ||
                command.hp < 0 || command.hp > MAX_PLAYER_HP || latestHp[slot] == command.hp)
                continue;
            if (lives[slot].dead)
                continue;
            latestHp[slot] = command.hp;
            bossWorld.players[slot].hp = command.hp;
            bossWorld.players[slot].alive = command.hp > 0;
            if (command.hp == 0)
            {
                beginDeath(slot);
                continue;
            }
            // 송신 연결 기준 플레이어 번호와 변경 체력의 즉시 중계
            if (const auto& other = sessions[1 - slot])
                sendQueue.Push({other, Protocol::SerializePacket(Protocol::MakeHpPacket(
                    static_cast<std::uint8_t>(playerNumber), command.hp))});
            continue;
        }

        case CommandType::DeathReported:
            if (gameStarted && sessions[slot] == command.session && bossWorld.enemy.hp > 0 && command.isDead)
                beginDeath(slot);
            continue;

        case CommandType::ItemPickupRequested:
        {
            if (!gameStarted || sessions[slot] != command.session || !hasPosition[slot] ||
                latestHp[slot] == 0 || Clock::now() - positionUpdatedAt[slot] > std::chrono::seconds(1))
                continue;
            const auto item = std::find_if(items.begin(), items.end(),
                [&command](const ServerItem& value) { return value.spawn.itemId == command.itemId; });
            if (item == items.end() || !CanPickUpItem(*item, itemTick, positions[slot]))
                continue;

            // 다른 요청 처리 이전의 획득 확정과 슬롯 해제
            if (item->spawn.kind == Protocol::ItemKind::Rebirth)
                lives[slot].hasRebirth = true;
            item->claimed = true;
            item->occupiedUntil = itemTick;
            itemScores[slot] += (std::min)(30, (std::numeric_limits<int>::max)() - itemScores[slot]);
            const Protocol::ItemPickedUp pickedUp{
                item->spawn.itemId, static_cast<std::uint8_t>(playerNumber), item->spawn.kind};
            const auto packet = Protocol::MakeItemPickedUpPacket(pickedUp);
            for (const auto& session : sessions)
                if (session)
                    sendQueue.Push({session, Protocol::SerializePacket(packet)});
            QueuePlayerScore(sessions, sendQueue, slot, baseScores[slot], itemScores[slot]);
            std::printf("[ItemPickedUp] Id=%u Player=%d Kind=%u\n", command.itemId,
                playerNumber, static_cast<unsigned int>(pickedUp.kind));
            continue;
        }

        case CommandType::BossDefeatTestRequested:
#ifdef _DEBUG
            if (gameStarted && sessions[0] && sessions[1] && sessions[slot] == command.session && bossWorld.enemy.hp > 0)
            {
                bossWorld.enemy.hp = 0;
                finishingPlayer = 0;
                bossWorld.meteor = {};
                for (auto& shot : bossWorld.redCircles)
                {
                    shot.active = false;
                    shot.explosion = false;
                }
                sendBossPosition({});
            }
#endif
            continue;

        case CommandType::BossHpTestRequested:
#ifdef _DEBUG
            if (gameStarted && sessions[0] && sessions[1] &&
                sessions[slot] == command.session &&
                bossWorld.enemy.hp > BossPhaseTwoHp)
            {
                bossWorld.enemy.hp = BossPhaseTwoHp + 1;
                sendBossPosition({});
            }
#endif
            continue;

        case CommandType::BossHitReported:
        {
            if (!gameStarted || !sessions[0] || !sessions[1] ||
                sessions[slot] != command.session || bossWorld.enemy.hp == 0)
                continue;

            const int acceptedHits = (std::min)(command.bossHits, bossWorld.enemy.hp);
            creditedBossHits[slot] += acceptedHits;
            bossWorld.enemy.hp -= acceptedHits;

            if (bossWorld.enemy.hp == 0)
            {
                finishingPlayer = playerNumber;
                bossWorld.meteor = {};
                for (auto& shot : bossWorld.redCircles)
                {
                    shot.active = false;
                    shot.explosion = false;
                }
            }

            sendBossPosition({});
            continue;
        }

        case CommandType::StartRequested:
        {
            if (gameStarted || pendingStartRequestId != 0 ||
                sessions[slot] != command.session ||
                hostPlayerNumber != playerNumber || !sessions[0] || !sessions[1])
                continue;

            if (++nextStartRequestId == 0)
                ++nextStartRequestId;

            pendingStartRequestId = nextStartRequestId;
            pendingGuestSlot = 1 - slot;
            const auto packet = Protocol::MakeStartConsentPacket(
                Protocol::StartConsentPromptType, pendingStartRequestId);
            sendQueue.Push({
                sessions[pendingGuestSlot], Protocol::SerializePacket(packet)
            });
            continue;
        }

        case CommandType::StartConsentAnswered:
            if (gameStarted || pendingStartRequestId == 0 ||
                command.startRequestId != pendingStartRequestId ||
                slot != pendingGuestSlot || sessions[slot] != command.session ||
                !sessions[0] || !sessions[1] || hostPlayerNumber != 2 - slot)
                continue;

            pendingStartRequestId = 0;
            pendingGuestSlot = -1;
            if (!command.startAccepted)
                continue;

            gameStarted = true;
            resetRound();
            returnedMask = 0;
            nextBossUpdate = Clock::now() + bossInterval;
            nextBossShot = Clock::now() + std::chrono::seconds(1);
            for (const auto& session : sessions)
                sendQueue.Push({session, Protocol::SerializePacket(
                    Protocol::GameStartedPacket{Protocol::GameStartedType})});
            QueuePauseState(sessions, sendQueue, pauseStatus);
            sendBossPosition({});
            std::printf("[Game] Start approved for both players\n");
            continue;

        case CommandType::Disconnected:
        {
            if (sessions[slot] != command.session)
                continue; // 현재 슬롯과 일치하지 않는 이탈 명령 제외

            const bool interruptedRound = gameStarted && bossWorld.enemy.hp > 0;
            if (PauseControl::IsPaused(pauseStatus.state))
                resumeClocks(Clock::now());
            pauseStatus = {};
            deferredCommands = {};
            pendingStartRequestId = 0;
            pendingGuestSlot = -1;

            positions[slot] = {};
            hasPosition[slot] = false;
            positionUpdatedAt[slot] = {};
            baseScores[slot] = 0;
            itemScores[slot] = 0;
            latestHp[slot] = -1;
            lives[slot] = {};
            bossWorld.players[slot].alive = false;
            sessions[slot].reset();
            returnedMask &= static_cast<std::uint8_t>(~(1 << slot));
            if (gameStarted && bossWorld.enemy.hp == 0 && allReturned())
            {
                gameStarted = false;
                resetRound();
            }
            QueuePauseState(sessions, sendQueue, pauseStatus); // 이탈한 슬롯의 세션 참조 해제

            if (hostPlayerNumber == playerNumber)
            {
                const int otherSlot = 1 - slot; // 상대 슬롯 인덱스 계산
                hostPlayerNumber = sessions[otherSlot] ? otherSlot + 1 : 0; // 방장 이전 또는 해제
            }
            if (interruptedRound)
            {
                gameStarted = false;
                resetRound();
                returnedMask = 0;
                for (int i = 0; i < MAX_PLAYERS; ++i)
                {
                    if (sessions[i])
                        returnedMask |= static_cast<std::uint8_t>(1u << i);
                }

                QueueLobbyState(sessions, hostPlayerNumber, sendQueue);
                QueueLobbyReturnState(sessions, sendQueue, returnedMask, true, true);
                continue;
            }

            std::printf("[GameLoop] Slot %d 접속 종료\n", command.slot + 1);
            break;
        }
        }

        std::printf("[Lobby] P1:%c P2:%c 방장: P%d\n",
            sessions[0] ? 'O' : 'X', sessions[1] ? 'O' : 'X', hostPlayerNumber);

        if (!sessions[0] && !sessions[1])
            gameStarted = false;
        QueueLobbyReturnState(sessions, sendQueue, returnedMask, !gameStarted);
        QueueLobbyState(sessions, hostPlayerNumber, sendQueue); // 변경된 대기방 상태의 송신 예약
    }
}

void SendLoop(std::stop_token stop, SendCommandQueue& sendQueue)
{
    using Clock = std::chrono::steady_clock;
    SendCommand command{};
    while (!stop.stop_requested() && sendQueue.WaitPop(stop, command))
    {
        if (!command.target || command.packet.empty())
        {
            command = {};
            continue;
        }

        const SOCKET socket = command.target->socket;
        const char* bytes = reinterpret_cast<const char*>(command.packet.data());
        const std::size_t length = command.packet.size(); // 패킷 종류별 실제 바이트 길이
        std::size_t sent = 0;
        const auto deadline = Clock::now() + std::chrono::seconds(1); // 연결별 송신 제한 시각
        while (sent < length && !stop.stop_requested() && Clock::now() < deadline)
        {
            const int remaining = static_cast<int>((std::min)(
                length - sent, static_cast<std::size_t>((std::numeric_limits<int>::max)())));
            const int result = send(socket, bytes + sent, remaining, 0);
            if (result > 0)
            {
                sent += static_cast<std::size_t>(result);
                continue;
            }
            if (result != SOCKET_ERROR || WSAGetLastError() != WSAEWOULDBLOCK)
                break;

            fd_set writable;
            FD_ZERO(&writable);
            FD_SET(socket, &writable);
            timeval timeout{0, 50000}; // 쓰기 가능 여부의 최대 50ms 대기
            if (select(0, nullptr, &writable, nullptr, &timeout) == SOCKET_ERROR)
                break;
        }
        if (sent != length)
            shutdown(socket, SD_BOTH); // 미완료 패킷 연결의 송수신 중단
        command = {}; // 처리한 세션과 패킷의 참조 해제
    }
}
