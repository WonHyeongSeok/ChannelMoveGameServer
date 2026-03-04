#include "pch.h"
#include "TickManager.h"
#include "RoomManager.h"

TickManager* GTickManager = nullptr;

TickManager::TickManager(uint32 tickRate)
	: _tickRate(tickRate)
{
	_deltaTime = 1.0f / static_cast<float>(_tickRate);
	std::cout << "[TickManager] Created [TickRate: " << _tickRate 
		<< " ticks/sec, DeltaTime: " << _deltaTime << "s]" << std::endl;
}

TickManager::~TickManager()
{
	Stop();
	std::cout << "[TickManager] Destroyed [TotalTicks: " << _totalTicks << "]" << std::endl;
}

void TickManager::Start()
{
	if (_running.exchange(true))
	{
		std::cout << "[TickManager] Already running!" << std::endl;
		return;
	}

	std::cout << "[TickManager] Starting..." << std::endl;

	_tickThread = std::thread([this]() {
		TickLoop();
	});

	std::cout << "[TickManager] Started!" << std::endl;
}

void TickManager::Stop()
{
	if (!_running.exchange(false))
		return;

	std::cout << "[TickManager] Stopping..." << std::endl;

	if (_tickThread.joinable())
		_tickThread.join();

	std::cout << "[TickManager] Stopped!" << std::endl;
}

void TickManager::TickLoop()
{
	using namespace std::chrono;

	const auto tickInterval = milliseconds(static_cast<int64>(1000.0f / _tickRate));
	auto nextTick = steady_clock::now() + tickInterval;

	std::cout << "[TickManager] Tick loop started [Interval: " 
		<< tickInterval.count() << "ms]" << std::endl;

	while (_running)
	{
		auto now = steady_clock::now();

		if (now >= nextTick)
		{
			if (GRoomManager)
			{
				GRoomManager->Update(_deltaTime);
			}

			_totalTicks++;
			if (_totalTicks % 200 == 0)
			{
				std::cout << "[TickManager] Tick: " << _totalTicks 
					<< " | Rooms: " << (GRoomManager ? GRoomManager->GetRoomCount() : 0)
					<< " | Players: " << (GRoomManager ? GRoomManager->GetTotalPlayerCount() : 0)
					<< std::endl;
			}


			nextTick += tickInterval;
			if (now > nextTick + tickInterval * 2)
			{
				std::cout << "[TickManager] WARNING: Tick is too slow! Skipping ahead..." << std::endl;
				nextTick = now + tickInterval;
			}
		}
		else
		{
			auto sleepTime = duration_cast<milliseconds>(nextTick - now);
			if (sleepTime.count() > 0)
			{
				std::this_thread::sleep_for(sleepTime);
			}
		}
	}

	std::cout << "[TickManager] Tick loop ended" << std::endl;
}
