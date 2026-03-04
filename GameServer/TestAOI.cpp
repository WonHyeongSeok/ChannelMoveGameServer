#include "pch.h"
#include "InterestManager.h"
#include "SpatialGrid.h"
#include "Player.h"

void TestAOI()
{
	std::cout << "========================================" << std::endl;
	std::cout << "  Interest Management Test" << std::endl;
	std::cout << "========================================" << std::endl;

	GSpatialGrid = new SpatialGrid(100.0f);
	GInterestManager = new InterestManager(500.0f);

	vector<shared_ptr<Player>> players;

	std::cout << "[Test] Creating 100 players..." << std::endl;
	for (int32 i = 0; i < 100; ++i)
	{
		shared_ptr<Player> player = make_shared<Player>();
		player->SetPlayerId(i);
		player->SetName("Player_" + std::to_string(i));

		float x = static_cast<float>(i * 50);
		float y = 0.0f;
		float z = 0.0f;

		player->SetPosition(x, y, z);
		GSpatialGrid->Add(player);

		players.push_back(player);
	}

	std::cout << "[Test] Player 0 position: (0, 0, 0)" << std::endl;
	std::cout << "[Test] Updating interest for Player 0..." << std::endl;
	
	GInterestManager->UpdateInterest(players[0]);
	
	int32 visibleCount = GInterestManager->GetVisibleCount(players[0]);
	std::cout << "[Test] Player 0 sees " << visibleCount << " objects (expected: ~10)" << std::endl;

	vector<shared_ptr<GameObject>> visibleObjects;
	GInterestManager->GetVisibleObjects(players[0], visibleObjects);
	
	std::cout << "[Test] Visible players:" << std::endl;
	for (auto& obj : visibleObjects)
	{
		if (obj->GetObjectType() == GameObjectType::Player)
		{
			shared_ptr<Player> p = static_pointer_cast<Player>(obj);
			std::cout << "  - " << p->GetName() << " at (" 
				<< p->GetPosition().x << ", " 
				<< p->GetPosition().y << ", " 
				<< p->GetPosition().z << ")" << std::endl;
		}
	}

	std::cout << "[Test] Moving Player 0 to (1000, 0, 0)..." << std::endl;
	players[0]->MoveTo(1000.0f, 0.0f, 0.0f);
	GInterestManager->UpdateInterest(players[0]);

	visibleCount = GInterestManager->GetVisibleCount(players[0]);
	std::cout << "[Test] After move, Player 0 sees " << visibleCount << " objects" << std::endl;

	std::cout << "[Test] Bandwidth Test:" << std::endl;
	std::cout << "  Without AOI: Broadcast to all 100 players" << std::endl;
	std::cout << "  With AOI: Broadcast to " << visibleCount << " visible players" << std::endl;
	
	float reduction = (1.0f - (float)visibleCount / 100.0f) * 100.0f;
	std::cout << "  Bandwidth reduction: " << reduction << "%" << std::endl;

	std::cout << "[Test] Performance test (1000 updates)..." << std::endl;
	auto start = std::chrono::high_resolution_clock::now();

	for (int32 i = 0; i < 1000; ++i)
	{
		GInterestManager->UpdateInterest(players[i % 100]);
	}

	auto end = std::chrono::high_resolution_clock::now();
	auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);

	std::cout << "[Test] 1000 updates completed in " << duration.count() << " ms" << std::endl;
	std::cout << "[Test] Average: " << (duration.count() / 1000.0) << " ms per update" << std::endl;

	std::cout << "[Test] Cleaning up..." << std::endl;
	for (auto& player : players)
	{
		GSpatialGrid->Remove(player);
	}

	delete GInterestManager;
	delete GSpatialGrid;
	
	GInterestManager = nullptr;
	GSpatialGrid = nullptr;

	std::cout << "[Test] Test completed!" << std::endl;
	std::cout << "========================================" << std::endl;
}
