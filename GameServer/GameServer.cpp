#include "pch.h"
#include "BaseService.h"
#include "GameSession.h"
#include "GameSessionManager.h"
#include "RoomManager.h"
#include "TickManager.h"
#include "ThreadManager.h"
#include "GlobalQueue.h"
#include "JobTimer.h"
#include <NetAddress.h>
#include "DBManager.h"
#include "DBWorker.h"
#include "MonsterManager.h"
#include "ZoneManager.h"
#include "ZoneShardManager.h"
#include "ItemManager.h"
#include "SkillManager.h"
#include "QuestManager.h"
#include "NpcManager.h"
#include "AuthTokenManager.h"
#include "ServerConfig.h"
#include "ChannelServerConnector.h"
#include "Logger.h"
#include "IRedisClient.h"
#include "RedisClientReal.h"
#include "RedisClientStub.h"

static std::atomic<bool> GShutdown{ false };

int main()
{
	
	auto& cfg = ServerConfig::Instance();
	if (!cfg.Load("server.cfg"))
		LOG_WARN("GameServer: server.cfg not found, using defaults");

	uint16_t listenPort  = cfg.GetUInt16("server",         "port",        8080);
	uint32_t myServerId  = static_cast<uint32_t>(cfg.GetInt("server",     "server_id",    1));
	int32_t  maxPlayers  = cfg.GetInt    ("server",         "max_players", 100);
	std::string chanName = cfg.GetString ("server",         "channel_name","Channel A");
	std::string csIp     = cfg.GetString ("channel_server", "ip",          "127.0.0.1");
	uint16_t csPort      = cfg.GetUInt16 ("channel_server", "port",        9090);

	LOG_INFO("================================================");
	LOG_INFO(" GameServer  id=" << myServerId
	         << "  ch=\"" << chanName << "\""
	         << "  port=" << listenPort);
	LOG_INFO("================================================");

	{
		std::string redisHost = cfg.GetString("redis", "host", "");
		int         redisPort = cfg.GetInt   ("redis", "port", 6379);

		if (!redisHost.empty())
		{
			if (RedisClientReal::Instance().Connect(redisHost, redisPort))
			{
				GRedis = &RedisClientReal::Instance();
				LOG_INFO("[Init] Redis (real) connected  " << redisHost << ":" << redisPort);
			}
			else
			{
				LOG_WARN("[Init] Redis connection failed — falling back to in-memory stub");
				RedisClientStub::Instance().Connect("stub", 0);
				GRedis = &RedisClientStub::Instance();
			}
		}
		else
		{
		
			RedisClientStub::Instance().Connect("stub", 0);
			LOG_INFO("[Init] Redis: no config, using in-memory stub");
		}
	}


	DBWorker::Instance().Start();
	LOG_INFO("[Init] DBWorker started");

	if (DBManager::Instance().Open("gameserver.db"))
	{
		MonsterManager::Instance().TryReloadFromDB();
	}
	else
	{
		LOG_WARN("[Init] DB unavailable -- using in-memory defaults");
	}

	ZoneManager::Instance().LoadZones();
	LOG_INFO("[Init] ZoneManager loaded");


	for (int32 zoneId = 1; zoneId <= 3; ++zoneId)
		ZoneShardManager::Instance().GetShardForZone(zoneId);
	LOG_INFO("[Init] ZoneShardManager seeded (3 zones)");

	ItemManager::Instance().LoadItems();
	LOG_INFO("[Init] ItemManager loaded");

	SkillManager::Instance().LoadSkills();
	LOG_INFO("[Init] SkillManager loaded");

	QuestManager::Instance().LoadQuests();
	LOG_INFO("[Init] QuestManager loaded");

	NpcManager::Instance().LoadNpcs();
	LOG_INFO("[Init] NpcManager loaded");

	GGameSessionManager = new GameSessionManager();
	LOG_INFO("[Init] GameSessionManager created");

	GRoomManager = new RoomManager();
	LOG_INFO("[Init] RoomManager created");

	GTickManager = new TickManager(20);
	LOG_INFO("[Init] TickManager created");

	GSendBufferManager = new SendBufferManager();
	LOG_INFO("[Init] SendBufferManager created");

	GThreadManager = new ThreadManager();
	LOG_INFO("[Init] ThreadManager created");

	GJobTimer = new JobTimer();
	LOG_INFO("[Init] JobTimer created");

	GGlobalQueue = new GlobalQueue();
	LOG_INFO("[Init] GlobalQueue created");

	ChannelServerConnector::Instance().SetMoveNotifyCallback(
	    [](uint64_t playerId, const std::string& token)
	    {
	        AuthTokenManager::Instance().StoreToken(token, static_cast<uint64>(playerId));
	        LOG_INFO("[ChannelMove] Incoming player "
	                 << playerId << " pre-authorised  token=" << token.substr(0, 8) << "...");
	    });

	std::string myPublicIp = cfg.GetString("server", "public_ip", "127.0.0.1");

	ChannelServerConnector::Instance().Start(
	    csIp, csPort,
	    myServerId,
	    myPublicIp, listenPort,
	    chanName,
	    maxPlayers);


	boost::asio::io_context io_context;

	shared_ptr<ServerService> service = make_shared<ServerService>(
		io_context,
		NetAddress(L"0.0.0.0", listenPort),
		[](boost::asio::io_context& io_ctx) -> shared_ptr<BaseSession> {
			return make_shared<GameSession>(io_ctx);
		},
		1000
	);

	if (!service->Start())
	{
		LOG_ERROR("[ERROR] Failed to start server!");
		delete GGameSessionManager;
		delete GRoomManager;
		delete GTickManager;
		delete GSendBufferManager;
		delete GThreadManager;
		delete GJobTimer;
		delete GGlobalQueue;
		return -1;
	}

	LOG_INFO("[Server] Started on port " << listenPort);

	int32 threadCount = std::thread::hardware_concurrency();
	LOG_INFO("[Server] I/O Thread count: " << threadCount);

	std::vector<std::thread> ioThreads;
	for (int32 i = 0; i < threadCount; ++i)
	{
		ioThreads.emplace_back([&io_context]() {
			io_context.run();
		});
	}

	LOG_INFO("[Server] Job Worker Thread count: " << threadCount);
	for (int32 i = 0; i < threadCount; ++i)
	{
		GThreadManager->Launch([&]()
		{
			while (!GShutdown)
			{
				LEndTickCount = ::GetTickCount64() + 50;

				JobQueueRef jobQueue = GGlobalQueue->Pop();
				if (jobQueue == nullptr)
				{
					std::this_thread::sleep_for(std::chrono::milliseconds(1));
					continue;
				}

				jobQueue->Execute();
			}


			while (true)
			{
				JobQueueRef jobQueue = GGlobalQueue->Pop();
				if (jobQueue == nullptr)
					break;
				jobQueue->Execute();
			}
		});
	}

	std::thread statsThread([&]()
	{
		while (!GShutdown)
		{

			for (int i = 0; i < 50 && !GShutdown; ++i)
				std::this_thread::sleep_for(std::chrono::milliseconds(100));

			if (GShutdown) break;

			int32 sessionCount = GGameSessionManager->GetSessionCount();
			int32 roomCount    = GRoomManager->GetRoomCount();
			int32 totalPlayers = GRoomManager->GetTotalPlayerCount();

			if (sessionCount > 0 || roomCount > 0)
			{
				LOG_INFO("[Stats] Sessions: " << sessionCount
					<< " | Rooms: " << roomCount
					<< " | Players: " << totalPlayers);
			}

			ChannelServerConnector::Instance().SetPlayerCount(totalPlayers);
		}
	});


	std::thread maintenanceThread([]()
	{
		while (!GShutdown)
		{
			for (int i = 0; i < 600 && !GShutdown; ++i)
				std::this_thread::sleep_for(std::chrono::milliseconds(100));

			if (GShutdown) break;

			AuthTokenManager::Instance().PurgeExpired();
			ZoneShardManager::Instance().PruneEmptyShards();
		}
	});

	GTickManager->Start();

	LOG_INFO("========================================");
	LOG_INFO("Server Ready! Press 'q' to quit");
	LOG_INFO("========================================");

	while (true)
	{
		char input;
		std::cin >> input;
		if (input == 'q' || input == 'Q')
			break;
	}

	LOG_INFO("[Shutdown] === Graceful shutdown initiated ===");

	GShutdown = true;
	LOG_INFO("[Shutdown] [1/8] Shutdown flag set");


	GTickManager->Stop();
	LOG_INFO("[Shutdown] [2/8] TickManager stopped");

	GGameSessionManager->DisconnectAll("Server is shutting down");

	std::this_thread::sleep_for(std::chrono::milliseconds(200));
	LOG_INFO("[Shutdown] [3/8] All sessions disconnected");

	io_context.stop();
	for (auto& thread : ioThreads)
	{
		if (thread.joinable())
			thread.join();
	}
	LOG_INFO("[Shutdown] [4/8] I/O threads joined");


	if (statsThread.joinable())       statsThread.join();
	if (maintenanceThread.joinable()) maintenanceThread.join();
	LOG_INFO("[Shutdown] [5/8] Background threads joined");

	GThreadManager->Join();
	service->CloseService();
	LOG_INFO("[Shutdown] [6/8] Worker threads joined");

	DBWorker::Instance().Stop();
	DBManager::Instance().Close();
	LOG_INFO("[Shutdown] [7/8] DBWorker drained and DB closed");

	ChannelServerConnector::Instance().Stop();
	RedisClientReal::Instance().Disconnect();

	delete GGameSessionManager;
	delete GRoomManager;
	delete GTickManager;
	delete GSendBufferManager;
	delete GThreadManager;
	delete GJobTimer;
	delete GGlobalQueue;

	LOG_INFO("[Shutdown] [8/8] Cleanup complete");
	LOG_INFO("[Shutdown] === Server shutdown complete ===");
	Logger::Instance().Close();

	return 0;
}
