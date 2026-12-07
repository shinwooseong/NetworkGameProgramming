#pragma once
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <queue>
#include <stop_token>
#include <memory>
#include <chrono>
#include <cstdint>
#include "../../Shared/Protocol.h"

struct ClientSession;

enum class CommandType       // 큐에 넣을 명령의 종류를 정의
{
    Connected,              // 클라이언트가 접속했을 때
    Disconnected,           // 클라이언트 연결 종료
    StartRequested,         // 게임 시작 요청
    StartConsentAnswered,   // 상대 플레이어의 시작 동의 응답
    ScoreUpdated,
    BossHitReported,
    PlayerShotFired,
    BossHpTestRequested,
    BossDefeatTestRequested,
    PositionUpdated,        // 플레이어 좌표 갱신
    ItemPickupRequested,    // 아이템 획득 요청
    HpUpdated,              // 플레이어 체력 변경
    DeathReported,          // 플레이어 사망 보고
    PauseVoted,             // 일시정지 또는 재개 동의
    ReturnLobbyRequested    // 결과 화면에서 메인화면으로 복귀
};

struct GameCommand           // 큐에 들어가는 명령
{
    CommandType type;       // 접속인지 이탈인지 저장
    int slot;               // ReceiveLoop의 clients 배열 인덱스(0 또는 1)
    std::shared_ptr<ClientSession> session; // 연결 참조
    float x = 0.0f; // 수신된 가로 좌표
    float y = 0.0f; // 수신된 세로 좌표
    int score = 0;
    std::uint32_t itemId = 0; // 획득 요청 아이템 고유 번호
    int hp = 0; // 변경 후 현재 체력
    int bossHits = 0;
    bool isDead = false;
    Protocol::PauseVoteRequest pauseVote{};
	std::uint32_t startRequestId = 0; // 게임 시작 요청 고유 번호
    bool startAccepted = false;
};

class GameCommandQueue
{
public:
    void Push(GameCommand command);
    bool WaitPop(std::stop_token stop, GameCommand& command,
        std::chrono::steady_clock::time_point deadline);

private:
    std::queue<GameCommand> commands;      
    std::mutex mutex;                            
    std::condition_variable_any ready;            
};

