#include "GameCommandQueue.h"

void GameCommandQueue::Push(GameCommand command) 
{
    {
        std::lock_guard<std::mutex> lock(mutex); // 큐를 쓰기 전에 잠금
        commands.push(command);                 // 새 명령을 큐에 push
    } 

    ready.notify_one();                         // 게임 연산 스레드 깨우기
}

bool GameCommandQueue::WaitPop(std::stop_token stop, GameCommand& command,
    std::chrono::steady_clock::time_point deadline)
{
    std::unique_lock lock(mutex);
    const auto hasCommand = [this] { return !commands.empty(); };
    const bool available =
        deadline == (std::chrono::steady_clock::time_point::max)()
            ? ready.wait(lock, stop, hasCommand)
            : ready.wait_until(lock, stop, deadline, hasCommand);

    if (!available || stop.stop_requested())
        return false;

    command = commands.front();
    commands.pop();
    return true;
}
