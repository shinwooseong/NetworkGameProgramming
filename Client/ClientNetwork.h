// 11.11 생성
#pragma once
#include <stop_token>
#include <thread>
#include <winsock2.h>
#include <condition_variable>
#include <mutex>
#include <queue>
#include <chrono>
#include "../Shared/Protocol.h"
#pragma comment(lib, "ws2_32")

class ClientNetwork
{
public:
    static constexpr UINT LobbyChangedMessage = WM_APP + 1; // 로비 갱신 알림
    static constexpr UINT GameStartedMessage = WM_APP + 2; // 게임 시작 알림
    static constexpr UINT ConnectionLostMessage = WM_APP + 3; // 연결 종료 알림
    static constexpr UINT PositionChangedMessage = WM_APP + 4; // 상대 좌표 갱신 알림
    static constexpr UINT ScoreChangedMessage = WM_APP + 5; // 점수 변경
    static constexpr UINT ItemSpawnedMessage = WM_APP + 6; // 공통 아이템 생성 알림
    static constexpr UINT ItemPickedUpMessage = WM_APP + 7; // 아이템 획득 확정 알림
    static constexpr UINT HpChangedMessage = WM_APP + 8; // 상대 플레이어 현재 체력 알림


    static constexpr UINT BossPositionChangedMessage = WM_APP + 9;
    static constexpr UINT PlayerShotMessage = WM_APP + 10;
    static constexpr UINT DeathChangedMessage = WM_APP + 11; // 플레이어 사망 상태 알림
    static constexpr UINT RespawnChangedMessage = WM_APP + 12; // 부활 시간과 복귀 상태 알림
    static constexpr UINT PauseChangedMessage = WM_APP + 13; // 상호 동의 일시정지 상태 알림
    static constexpr UINT LobbyReturnMessage = WM_APP + 14; // 메인화면 복귀 승인과 대기 상태
    static constexpr UINT RoomFullMessage = WM_APP + 15; // 정원 초과 안내
    static constexpr UINT StartConsentMessage = WM_APP + 16;
    ClientNetwork() = default;
    ~ClientNetwork();

    ClientNetwork(const ClientNetwork&) = delete;
    ClientNetwork& operator=(const ClientNetwork&) = delete;

    bool Connect(const char* ipv4, unsigned short port, HWND window = nullptr);
    bool RequestStart();
    bool RequestReturnToLobby();
    void ResetRoundState();
    bool RequestPauseVote();
    bool PopPauseState(Protocol::PauseStatus& status, std::chrono::steady_clock::time_point& receivedAt);
    void ReplyStartConsent(std::uint32_t requestId, bool accepted);
    void SetLocalPosition(float x, float y);
    void StopPositionUpdates();

    void SetLocalScore(int score, int itemScore = 0); // 아이템 점수를 제외한 기본 점수 송신
    void SetLocalHp(int hp); // 변경된 현재 체력의 즉시 송신 요청
    void SetLocalDeath(bool isDead);
    bool PopRespawn(Protocol::PlayerRespawn& state);
    bool RequestItemPickup(std::uint32_t itemId);
    bool GetRemotePosition(Protocol::PlayerPosition& position);
    bool PopItemSpawn(Protocol::ItemSpawn& item);
    bool PopItemPickedUp(Protocol::ItemPickedUp& item);

	void ReportBossHits(int hits);  // 보스 명중 보고
    Protocol::BossPosition GetBossPosition();
    void RequestBossHpTest();
    void RequestBossDefeatTest();
    void SendPlayerShot(float x, float y);
    bool PopRemoteShot(Protocol::PlayerShot& shot);

    void Disconnect();

private:
    HWND window_ = nullptr; // 수신 알림 대상 창
    SOCKET sock = INVALID_SOCKET;    //소켓 번호
    bool winsockStarted = false;    //WSAStartup 성공 여부

    void ReceiveLoop(std::stop_token stop, SOCKET connectedSocket); // 대기방 패킷 수신 함수
    std::jthread receiveThread;                                    // 클라이언트 수신 스레드
    void SendLoop(std::stop_token stop, SOCKET connectedSocket);
    std::jthread sendThread;
    std::mutex stateMutex;
    std::condition_variable_any sendReady;
    bool startRequested = false;
    bool returnLobbyRequested = false;
    bool returningToLobby = false;
    std::queue<Protocol::StartConsentPacket> startConsentReplies;
    bool bossHpTestRequested = false;
    bool bossDefeatTestRequested = false;
    bool positionEnabled = false;
    float localX = 0.0f;
    float localY = 0.0f;
    Protocol::PlayerPosition remotePosition{};
    Protocol::BossPosition bossPosition{};
    std::queue<Protocol::PlayerShot> outgoingShots;
    std::queue<Protocol::PlayerShot> incomingShots;
    bool hasRemotePosition = false;
    std::queue<Protocol::ItemSpawn> itemSpawns; // 수신한 공통 아이템 생성 정보
    std::queue<std::uint32_t> pickupRequests; // 아이템 획득 요청 대기열
    std::queue<Protocol::ItemPickedUp> pickedUpItems; // 수신한 아이템 획득 결과

    int localScore = -1;        // 점수 0점인 경우 보내기 위해, -1 로 설정
    bool scorePending = false;
    int localHp = -1; // 마지막 송신 요청 체력
    std::queue<int> hpChanges; // 체력 변경 순서를 보존하는 송신 대기열
    int localDeath = -1;
    std::queue<bool> deathChanges;
    std::queue<Protocol::PlayerRespawn> respawnUpdates;
    Protocol::PauseStatus pauseStatus{};
    std::queue<Protocol::PauseVoteRequest> pauseVotes;
    struct PauseUpdate
    {
        Protocol::PauseStatus status;
        std::chrono::steady_clock::time_point receivedAt;
    };
    std::queue<PauseUpdate> pauseUpdates;


	int pendingBossHits = 0;    // 보스 명중 보고 횟수

};
