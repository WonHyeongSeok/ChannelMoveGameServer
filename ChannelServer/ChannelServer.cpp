#include "pch.h"
#include "ChannelSession.h"
#include "ChannelManager.h"

// ============================================================
//  ChannelServer — entry point  (Boost.Asio 기반)
//
//  GameServer들이 접속 등록하는 내부 서버 (기본 포트 9090).
//  Usage: ChannelServer.exe [config-path]
// ============================================================

int main(int argc, char* argv[])
{
    // CoreGlobal.cpp의 static 초기화가 GSendBufferManager, GThreadManager 등을 자동 생성.
    // (AsioServerCore.lib 링크 시 포함)

    // ---- Config ----
    std::string cfgPath = "channel_server.cfg";
    if (argc >= 2)
        cfgPath = argv[1];

    auto& cfg = ServerConfig::Instance();
    if (!cfg.Load(cfgPath))
        LOG_WARN("ChannelServer: config not found ('" << cfgPath << "'), using defaults");

    uint16_t listenPort = cfg.GetUInt16("channel_server", "port", 9090);

    LOG_INFO("================================================");
    LOG_INFO(" ChannelServer starting on port " << listenPort);
    LOG_INFO("================================================");

    // ---- Boost.Asio io_context ----
    boost::asio::io_context io_context;

    // ---- Session factory — io_context 를 생성자에 전달 ----
    auto sessionFactory = [&io_context](boost::asio::io_context& ctx)
        -> shared_ptr<BaseSession>
    {
        return std::make_shared<ChannelSession>(ctx);
    };

    // ---- ServerService ----
    auto serverService = std::make_shared<ServerService>(
        io_context,
        NetAddress(L"0.0.0.0", listenPort),
        sessionFactory,
        /*maxSession=*/64
    );

    if (!serverService->Start())
    {
        LOG_ERROR("ChannelServer: failed to start on port " << listenPort);
        return 1;
    }

    LOG_INFO("ChannelServer: listening on port " << listenPort);

    // ---- Maintenance thread: 30초마다 만료 토큰 제거 ----
    std::thread maintenance([]()
    {
        while (true)
        {
            std::this_thread::sleep_for(std::chrono::seconds(30));
            ChannelManager::Instance().PurgeExpiredTokens();
        }
    });
    maintenance.detach();

    LOG_INFO("ChannelServer: running  (Ctrl+C to stop)");

    // ---- Worker threads ----
    uint32_t workerCount = std::max(2u, std::thread::hardware_concurrency());
    std::vector<std::thread> workers;
    workers.reserve(workerCount);

    for (uint32_t i = 0; i < workerCount; ++i)
    {
        workers.emplace_back([&io_context]()
        {
            io_context.run();
        });
    }

    for (auto& t : workers)
        t.join();

    Logger::Instance().Close();
    return 0;
}
