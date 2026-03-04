#include "pch.h"
#include "BaseService.h"
#include "LoginSession.h"
#include "LSAuthManager.h"
#include "ThreadManager.h"
#include "GlobalQueue.h"
#include "JobTimer.h"
#include <NetAddress.h>
#include "../GameServer/DBManager.h"
#include "../GameServer/DBWorker.h"
#include "../GameServer/AuthTokenManager.h"
#include "../GameServer/Logger.h"

// ============================================================
//  LoginServer  (Tier 4 — separated auth entry point)
//
//  Architecture
//  ────────────
//  Client  ──C_LOGIN──►  LoginServer :7080
//          ◄─S_LOGIN_REDIRECT──  (token + game server IP:port)
//          ──C_LOGIN (with token)──►  GameServer :8080
//          ◄─S_ENTER_GAME──
//
//  The LoginServer shares the same SQLite DB file as the
//  GameServer ("gameserver.db") — in production these would be
//  different processes on different machines connected via MySQL
//  and Redis; here they're collocated for simplicity.
//
//  The auth token is registered in AuthTokenManager (which both
//  LoginServer and GameServer can reach when running in the same
//  process or via shared memory).  For true process separation,
//  replace AuthTokenManager cross-registration with a Redis SET.
// ============================================================

// Port the LoginServer listens on
static constexpr uint16 LS_PORT = 7080;

int main()
{
    LOG_INFO("========================================");
    LOG_INFO("          Asio Login Server             ");
    LOG_INFO("========================================");

    // Start the DB worker thread BEFORE opening the DB
    DBWorker::Instance().Start();
    LOG_INFO("[LS Init] DBWorker started");

    if (DBManager::Instance().Open("gameserver.db"))
        LOG_INFO("[LS Init] DB opened");
    else
        LOG_WARN("[LS Init] DB unavailable -- tokens will still be issued");

    // Periodic purge of expired tokens (every 60 s)
    std::thread purgeThread([]()
    {
        while (true)
        {
            std::this_thread::sleep_for(std::chrono::seconds(60));
            LSAuthManager::Instance().PurgeExpired();
            AuthTokenManager::Instance().PurgeExpired();
        }
    });
    purgeThread.detach();

    GSendBufferManager = new SendBufferManager();
    GThreadManager     = new ThreadManager();
    GJobTimer          = new JobTimer();
    GGlobalQueue       = new GlobalQueue();

    boost::asio::io_context io_context;

    shared_ptr<ServerService> service = make_shared<ServerService>(
        io_context,
        NetAddress(L"0.0.0.0", LS_PORT),
        [](boost::asio::io_context& ctx) -> shared_ptr<BaseSession>
        {
            return make_shared<LoginSession>(ctx);
        },
        500   // max concurrent login connections
    );

    if (!service->Start())
    {
        LOG_ERROR("[LoginServer] Failed to start on port " << LS_PORT);
        return -1;
    }

    LOG_INFO("[LoginServer] Listening on port " << LS_PORT);

    int32 threadCount = std::max(2, static_cast<int32>(std::thread::hardware_concurrency()));
    vector<std::thread> ioThreads;
    for (int32 i = 0; i < threadCount; ++i)
        ioThreads.emplace_back([&io_context]() { io_context.run(); });

    LOG_INFO("[LoginServer] Ready. Press q to quit.");

    while (true)
    {
        char ch;
        std::cin >> ch;
        if (ch == 'q' || ch == 'Q')
            break;
    }

    LOG_INFO("[LoginServer] Shutting down...");
    io_context.stop();
    for (auto& t : ioThreads)
        if (t.joinable()) t.join();

    GThreadManager->Join();
    service->CloseService();

    DBWorker::Instance().Stop();
    DBManager::Instance().Close();

    delete GSendBufferManager;
    delete GThreadManager;
    delete GJobTimer;
    delete GGlobalQueue;

    LOG_INFO("[LoginServer] Shutdown complete"); Logger::Instance().Close();
    return 0;
}
