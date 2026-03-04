#pragma once
#include <atomic>
#include <thread>
#include <chrono>

class RoomManager;

class TickManager
{
public:
	TickManager(uint32 tickRate = 20);
	~TickManager();

	void Start();
	void Stop();
	
	uint32 GetTickRate() const { return _tickRate; }
	float GetDeltaTime() const { return _deltaTime; }
	uint64 GetTotalTicks() const { return _totalTicks; }

private:
	void TickLoop();

private:
	uint32 _tickRate;					// Tick per second (default: 20)
	float _deltaTime;					// Time per tick in seconds (default: 0.05 = 50ms)
	atomic<bool> _running{ false };
	std::thread _tickThread;
	atomic<uint64> _totalTicks{ 0 };
};

extern TickManager* GTickManager;
