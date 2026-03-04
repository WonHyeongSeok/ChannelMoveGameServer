#include "pch.h"
#include "SpatialGrid.h"
#include "Player.h"

void TestSpatialGrid()
{
	std::cout << "========================================" << std::endl;
	std::cout << "  Spatial Grid Test" << std::endl;
	std::cout << "========================================" << std::endl;

	GSpatialGrid = new SpatialGrid(100.0f);

	vector<shared_ptr<Player>> players;

	std::cout << "[Test] Creating 1000 players..." << std::endl;
	for (int32 i = 0; i < 1000; ++i)
	{
		shared_ptr<Player> player = make_shared<Player>();
		player->SetPlayerId(i);
		player->SetName("Player_" + std::to_string(i));

		float x = static_cast<float>(rand() % 10000);
		float y = 0.0f;
		float z = static_cast<float>(rand() % 10000);

		player->SetPosition(x, y, z);
		GSpatialGrid->Add(player);

		players.push_back(player);
	}

	std::cout << "[Test] Total objects in grid: " << GSpatialGrid->GetTotalObjectCount() << std::endl;

	std::cout << "[Test] Finding nearby players (radius 500)..." << std::endl;
	Vector3 searchPos(5000.0f, 0.0f, 5000.0f);
	vector<shared_ptr<GameObject>> nearbyObjects;

	auto start = std::chrono::high_resolution_clock::now();
	GSpatialGrid->GetObjectsInRange(searchPos, 500.0f, nearbyObjects);
	auto end = std::chrono::high_resolution_clock::now();

	auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start);

	std::cout << "[Test] Found " << nearbyObjects.size() << " objects" << std::endl;
	std::cout << "[Test] Search time: " << duration.count() << " microseconds" << std::endl;

	std::cout << "[Test] Moving player to new position..." << std::endl;
	players[0]->MoveTo(1000.0f, 0.0f, 1000.0f);

	std::cout << "[Test] Searching at new position..." << std::endl;
	nearbyObjects.clear();
	GSpatialGrid->GetObjectsInRange(Vector3(1000.0f, 0.0f, 1000.0f), 500.0f, nearbyObjects);
	std::cout << "[Test] Found " << nearbyObjects.size() << " objects" << std::endl;

	std::cout << "[Test] Performance test (10000 searches)..." << std::endl;
	start = std::chrono::high_resolution_clock::now();

	for (int32 i = 0; i < 10000; ++i)
	{
		Vector3 randomPos(
			static_cast<float>(rand() % 10000),
			0.0f,
			static_cast<float>(rand() % 10000)
		);

		nearbyObjects.clear();
		GSpatialGrid->GetObjectsInRange(randomPos, 500.0f, nearbyObjects);
	}

	end = std::chrono::high_resolution_clock::now();
	auto totalDuration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);

	std::cout << "[Test] 10000 searches completed in " << totalDuration.count() << " ms" << std::endl;
	std::cout << "[Test] Average: " << (totalDuration.count() / 10000.0) << " ms per search" << std::endl;

	std::cout << "[Test] Cleaning up..." << std::endl;
	for (auto& player : players)
	{
		GSpatialGrid->Remove(player);
	}

	std::cout << "[Test] Total objects after cleanup: " << GSpatialGrid->GetTotalObjectCount() << std::endl;

	delete GSpatialGrid;
	GSpatialGrid = nullptr;

	std::cout << "[Test] Test completed!" << std::endl;
	std::cout << "========================================" << std::endl;
}
