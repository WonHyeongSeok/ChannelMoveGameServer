#include "pch.h"
#include "Protocol.h"
#include <boost/asio.hpp>
#include <thread>
#include <atomic>
#include <chrono>

using boost::asio::ip::tcp;

class TestClient
{
public:
	TestClient(boost::asio::io_context& io_context, const std::string& host, const std::string& port, int clientId)
		: _socket(io_context), _resolver(io_context), _clientId(clientId)
	{
		DoConnect(host, port);
	}

	void SendLogin(const std::string& name)
	{
		PKT_C_LOGIN_DATA packet;
		packet.header.size = sizeof(PKT_C_LOGIN_DATA);
		packet.header.id = PKT_C_LOGIN;
		::strcpy_s(packet.name, name.c_str());

		boost::asio::async_write(_socket,
			boost::asio::buffer(&packet, sizeof(packet)),
			[this](boost::system::error_code ec, std::size_t)
			{
				if (ec)
				{
					std::cerr << "[Client " << _clientId << "] Login send failed: " << ec.message() << std::endl;
				}
			});
	}

	void SendMove(float x, float y, float z)
	{
		PKT_C_MOVE_DATA packet;
		packet.header.size = sizeof(PKT_C_MOVE_DATA);
		packet.header.id = PKT_C_MOVE;
		packet.x = x;
		packet.y = y;
		packet.z = z;

		boost::asio::async_write(_socket,
			boost::asio::buffer(&packet, sizeof(packet)),
			[this](boost::system::error_code ec, std::size_t)
			{
				if (ec)
				{
					std::cerr << "[Client " << _clientId << "] Move send failed: " << ec.message() << std::endl;
				}
			});
	}

	void SendChat(const std::string& message)
	{
		PKT_C_CHAT_DATA packet;
		packet.header.size = sizeof(PKT_C_CHAT_DATA);
		packet.header.id = PKT_C_CHAT;
		::strcpy_s(packet.message, message.c_str());

		boost::asio::async_write(_socket,
			boost::asio::buffer(&packet, sizeof(packet)),
			[this](boost::system::error_code ec, std::size_t)
			{
				if (ec)
				{
					std::cerr << "[Client " << _clientId << "] Chat send failed: " << ec.message() << std::endl;
				}
			});
	}

private:
	void DoConnect(const std::string& host, const std::string& port)
	{
		auto endpoints = _resolver.resolve(host, port);

		boost::asio::async_connect(_socket, endpoints,
			[this](boost::system::error_code ec, tcp::endpoint)
			{
				if (!ec)
				{
					std::cout << "[Client " << _clientId << "] Connected!" << std::endl;
					DoRead();
				}
				else
				{
					std::cerr << "[Client " << _clientId << "] Connect failed: " << ec.message() << std::endl;
				}
			});
	}

	void DoRead()
	{
		_socket.async_read_some(boost::asio::buffer(_data),
			[this](boost::system::error_code ec, std::size_t length)
			{
				if (!ec)
				{
					// 패킷 수신 (간단히 로그만)
					std::cout << "[Client " << _clientId << "] Received " << length << " bytes" << std::endl;
					DoRead();
				}
				else if (ec != boost::asio::error::operation_aborted)
				{
					std::cerr << "[Client " << _clientId << "] Read error: " << ec.message() << std::endl;
				}
			});
	}

	tcp::socket _socket;
	tcp::resolver _resolver;
	int _clientId;
	char _data[1024];
};

// ========== 메인 ==========

void RunLoadTest(int clientCount, int packetsPerSecond)
{
	boost::asio::io_context io_context;

	std::vector<std::shared_ptr<TestClient>> clients;

	// 클라이언트 생성
	std::cout << "[LoadTest] Creating " << clientCount << " clients..." << std::endl;

	for (int i = 0; i < clientCount; ++i)
	{
		auto client = std::make_shared<TestClient>(io_context, "127.0.0.1", "8080", i);
		clients.push_back(client);

		// 너무 빠르게 접속하면 서버 부하 → 10ms 간격
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}

	// io_context 실행 (비동기 처리)
	std::thread ioThread([&io_context]() {
		io_context.run();
	});

	// 모든 클라이언트 로그인 대기
	std::this_thread::sleep_for(std::chrono::seconds(2));

	std::cout << "[LoadTest] Sending login packets..." << std::endl;

	// 로그인
	for (int i = 0; i < clientCount; ++i)
	{
		std::string name = "Player" + std::to_string(i);
		clients[i]->SendLogin(name);
	}

	std::this_thread::sleep_for(std::chrono::seconds(1));

	std::cout << "[LoadTest] Starting packet send loop..." << std::endl;
	std::cout << "[LoadTest] Target: " << packetsPerSecond << " packets/sec" << std::endl;

	// 패킷 전송 루프
	std::atomic<int> totalPackets = 0;

	auto startTime = std::chrono::steady_clock::now();

	for (int sec = 0; sec < 10; ++sec) // 10초간 테스트
	{
		auto loopStart = std::chrono::steady_clock::now();

		int packetsThisSecond = 0;

		// 1초 동안 목표 패킷 수 전송
		while (packetsThisSecond < packetsPerSecond)
		{
			int clientIdx = packetsThisSecond % clientCount;

			// 랜덤 패킷 전송 (Move 또는 Chat)
			if (packetsThisSecond % 2 == 0)
			{
				float x = static_cast<float>(rand() % 100);
				float y = static_cast<float>(rand() % 100);
				float z = static_cast<float>(rand() % 100);
				clients[clientIdx]->SendMove(x, y, z);
			}
			else
			{
				clients[clientIdx]->SendChat("Test message");
			}

			packetsThisSecond++;
			totalPackets++;
		}

		// 1초 대기
		auto elapsed = std::chrono::steady_clock::now() - loopStart;
		auto remaining = std::chrono::seconds(1) - elapsed;

		if (remaining.count() > 0)
		{
			std::this_thread::sleep_for(remaining);
		}

		std::cout << "[LoadTest] Second " << (sec + 1) << ": Sent " << packetsThisSecond << " packets (Total: " << totalPackets << ")" << std::endl;
	}

	auto endTime = std::chrono::steady_clock::now();
	auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime).count();

	std::cout << "\n========== Load Test Results ==========" << std::endl;
	std::cout << "Clients: " << clientCount << std::endl;
	std::cout << "Total packets: " << totalPackets << std::endl;
	std::cout << "Duration: " << duration << " ms" << std::endl;
	std::cout << "Average PPS: " << (totalPackets * 1000 / duration) << std::endl;
	std::cout << "=======================================" << std::endl;

	// 종료 대기
	std::cout << "\nPress Enter to disconnect..." << std::endl;
	std::cin.get();

	io_context.stop();
	ioThread.join();
}

int main(int argc, char* argv[])
{
	std::cout << "========== Boost.Asio Test Client ==========" << std::endl;
	std::cout << "1. Single Client Test" << std::endl;
	std::cout << "2. Load Test (100 clients, 1000 pps)" << std::endl;
	std::cout << "3. Load Test (1000 clients, 10000 pps)" << std::endl;
	std::cout << "4. Custom Load Test" << std::endl;
	std::cout << "============================================" << std::endl;

	int choice;
	std::cout << "Select: ";
	std::cin >> choice;

	try
	{
		switch (choice)
		{
		case 1:
		{
			boost::asio::io_context io_context;
			TestClient client(io_context, "127.0.0.1", "8080", 0);

			std::thread ioThread([&io_context]() {
				io_context.run();
			});

			std::this_thread::sleep_for(std::chrono::seconds(1));

			client.SendLogin("TestPlayer");

			std::this_thread::sleep_for(std::chrono::milliseconds(500));

			// 테스트 패킷들
			for (int i = 0; i < 10; ++i)
			{
				client.SendMove(i * 10.0f, 0.0f, 0.0f);
				std::this_thread::sleep_for(std::chrono::milliseconds(100));
			}

			client.SendChat("Hello, World!");

			std::cout << "\nPress Enter to disconnect..." << std::endl;
			std::cin.ignore();
			std::cin.get();

			io_context.stop();
			ioThread.join();
			break;
		}
		case 2:
			RunLoadTest(100, 1000);
			break;
		case 3:
			RunLoadTest(1000, 10000);
			break;
		case 4:
		{
			int clients, pps;
			std::cout << "Clients: ";
			std::cin >> clients;
			std::cout << "Packets/sec: ";
			std::cin >> pps;
			RunLoadTest(clients, pps);
			break;
		}
		default:
			std::cout << "Invalid choice" << std::endl;
			break;
		}
	}
	catch (std::exception& e)
	{
		std::cerr << "Exception: " << e.what() << std::endl;
	}

	return 0;
}
