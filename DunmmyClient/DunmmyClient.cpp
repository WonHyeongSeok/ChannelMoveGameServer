// DunmmyClient.cpp  --  Portfolio demo & stress test client
// Boost.Asio async TCP client.  Protobuf packet serialization via ClientProtoPacket helpers.

#include "pch.h"
#include "Protocol.h"
#include <boost/asio.hpp>
#include <iostream>
#include <thread>
#include <chrono>
#include <vector>
#include <memory>
#include <atomic>
#include <mutex>
#include <iomanip>
#ifdef _WIN32
#include <windows.h>
#endif

// --- ANSI color codes --------------------------------------------------------
// These work on Windows 10+ when virtual terminal processing is enabled.
#define CLR_GREEN  "\033[92m"   // bright green   -- channel move events
#define CLR_YELLOW "\033[93m"   // bright yellow  -- departure / warnings
#define CLR_CYAN   "\033[96m"   // bright cyan    -- informational
#define CLR_RED    "\033[91m"   // bright red     -- errors
#define CLR_RESET  "\033[0m"

static void EnableAnsiColors()
{
#ifdef _WIN32
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD mode = 0;
    if (GetConsoleMode(h, &mode))
        SetConsoleMode(h, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
#endif
}

// Shared stats for ChannelMoveStressTest
struct StressStats
{
	atomic<int>  totalMoves    { 0 };
	atomic<int>  failedMoves   { 0 };
	atomic<int>  activeClients { 0 };
	atomic<bool> done          { false };
};

using namespace std;
using boost::asio::ip::tcp;

// -----------------------------------------------------------------------------
// GameClient  --  single async TCP client with full packet dispatch
// -----------------------------------------------------------------------------
class GameClient
{
public:
	GameClient(boost::asio::io_context& io_context, int clientId)
		: _ioContext(io_context)
		, _socket(io_context)
		, _clientId(clientId)
		, _recvBuffer(4096)
	{
	}

	void Connect(const string& host, const string& port)
	{
		_host = host;
		_port = port;

		tcp::resolver resolver(_socket.get_executor());
		auto endpoints = resolver.resolve(host, port);

		boost::asio::async_connect(_socket, endpoints,
			[this](boost::system::error_code ec, tcp::endpoint ep)
			{
				if (!ec)
				{
					cout << "[Client " << _clientId << "] Connected to " << ep << endl;
					_connected = true;
					DoRead();
				}
				else
				{
					cerr << "[Client " << _clientId << "] Connect failed: " << ec.message() << endl;
				}
			});
	}

	// -- Send helpers ----------------------------------------------------------

	void SendLogin(const string& name)
	{
		_playerName = name;
		auto buf = ClientProtoPacket::MakeLogin(name);
		SendRaw(buf);
		cout << "[Client " << _clientId << "] LOGIN sent [Name: " << name << "]" << endl;
	}

	// Login with a channel-move auth token (GS-B reconnect)
	void SendLoginWithToken(const string& name, const string& authToken)
	{
		_playerName = name;
		auto buf = ClientProtoPacket::MakeLoginWithToken(name, authToken);
		SendRaw(buf);
		cout << "[Client " << _clientId << "] LOGIN(token) sent [Name: " << name << "]" << endl;
	}

	void SendChannelList()
	{
		auto buf = ClientProtoPacket::MakeChannelList();
		SendRaw(buf);
		cout << "[Client " << _clientId << "] C_CHANNEL_LIST sent" << endl;
	}

	void SendChannelMove(uint32_t targetServerId)
	{
		auto buf = ClientProtoPacket::MakeChannelMove(targetServerId);
		SendRaw(buf);
		cout << "[Client " << _clientId << "] C_CHANNEL_MOVE sent [target=" << targetServerId << "]" << endl;
	}

	void SendMove(float x, float y, float z)
	{
		auto buf = ClientProtoPacket::MakeMove(x, y, z);
		SendRaw(buf);
	}

	void SendChat(const string& message)
	{
		auto buf = ClientProtoPacket::MakeChat(message);
		SendRaw(buf);
		cout << "[Client " << _clientId << "] CHAT sent: \"" << message << "\"" << endl;
	}

	void SendAttack(unsigned long long targetId)
	{
		auto buf = ClientProtoPacket::MakeAttack(targetId);
		SendRaw(buf);
		cout << "[Client " << _clientId << "] ATTACK sent [Target: " << targetId << "]" << endl;
	}

	// Attack the first other player we know about (populated from S_PLAYER_LIST)
	void AttackFirstKnownPlayer()
	{
		lock_guard<mutex> lock(_playersMutex);
		for (auto id : _knownPlayerIds)
		{
			if (id != _myPlayerId)
			{
				SendAttack(id);
				return;
			}
		}
		cout << "[Client " << _clientId << "] No other players known yet" << endl;
	}

	// -- State accessors -------------------------------------------------------

	uint64_t  GetMyPlayerId()     const { return _myPlayerId; }
	string    GetPlayerName()     const { return _playerName; }
	bool      IsConnected()       const { return _connected; }
	bool      HasChannelMoved()   const { return _channelMoved; }
	int       KnownPlayerCount()
	{
		lock_guard<mutex> lock(_playersMutex);
		return static_cast<int>(_knownPlayerIds.size());
	}

private:
	// -- Raw send --------------------------------------------------------------

	void SendRaw(const vector<uint8_t>& data)
	{
		auto dataCopy = make_shared<vector<uint8_t>>(data);
		boost::asio::async_write(_socket,
			boost::asio::buffer(*dataCopy),
			[this, dataCopy](boost::system::error_code ec, size_t)
			{
				if (ec)
					cerr << "[Client " << _clientId << "] Send failed: " << ec.message() << endl;
			});
	}

	// -- Receive loop ----------------------------------------------------------

	void DoRead()
	{
		_socket.async_read_some(
			boost::asio::buffer(_recvBuffer),
			[this](boost::system::error_code ec, size_t bytesTransferred)
			{
				if (!ec)
				{
					_recvBufferPos += bytesTransferred;
					ProcessPackets();
					// If Reconnect() was called inside ProcessPackets(),
					// _reconnecting is true and the new socket is not yet connected.
					// DoRead() will be called again from the async_connect callback.
					if (!_reconnecting)
						DoRead();
				}
				else
				{
					if (ec != boost::asio::error::operation_aborted)
						cerr << "[Client " << _clientId << "] Read error: " << ec.message() << endl;
					_connected = false;
				}
			});
	}

	void ProcessPackets()
	{
		while (_recvBufferPos >= sizeof(PacketHeader))
		{
			PacketHeader* header = reinterpret_cast<PacketHeader*>(&_recvBuffer[0]);

			if (_recvBufferPos < header->size)
				break;

			HandlePacket(header);

			_recvBufferPos -= header->size;
			if (_recvBufferPos > 0)
				memmove(&_recvBuffer[0], &_recvBuffer[header->size], _recvBufferPos);
		}
	}

	// -- Packet dispatch -------------------------------------------------------

	void HandlePacket(PacketHeader* header)
	{
		const uint8_t* raw = reinterpret_cast<const uint8_t*>(header);
		const int      len = static_cast<int>(header->size);

		switch (header->id)
		{
		case GameProtocol::PKT_S_LOGIN:
		{
			GameProtocol::S_LOGIN pkt;
			if (ClientProtoPacket::Deserialize(raw, len, pkt))
			{
				_myPlayerId = pkt.player_id();
				cout << "[Client " << _clientId << "] S_LOGIN  "
					<< "[PlayerId=" << _myPlayerId
					<< ", Success=" << (pkt.success() ? "true" : "false") << "]" << endl;
			}
			break;
		}

		case GameProtocol::PKT_S_ENTER_GAME:
		{
			GameProtocol::S_ENTER_GAME pkt;
			if (ClientProtoPacket::Deserialize(raw, len, pkt))
			{
				const auto& pos = pkt.position();
				if (_bounceMode)
				{
					string gs = (_port == "8080") ? "GS-A [port 8080]" : "GS-B [port 8081]";
					cout << CLR_GREEN
					     << "  [* BOUNCE " << _bounceCount.load() << "/" << _targetBounces
					     << "] LOGGED IN -> " << gs
					     << "  HP=" << pkt.my_info().hp() << "/" << pkt.my_info().max_hp()
					     << CLR_RESET << endl;

					if (_bounceCount.load() < _targetBounces)
						ScheduleBouncedChannelMove();
					else
						cout << CLR_GREEN << "\n  * All " << _bounceCount.load()
						     << " bounces complete!" << CLR_RESET << endl;
				}
				else if (!_stressMode)
				{
					cout << "[Client " << _clientId << "] S_ENTER_GAME "
						<< "[HP=" << pkt.my_info().hp() << "/" << pkt.my_info().max_hp()
						<< "  Pos=(" << pos.x() << "," << pos.y() << "," << pos.z() << ")]" << endl;
				}

				// Stress mode: schedule next channel move after a short stay
				if (_stressMode && _myMoveCount.load() < _targetMoves)
					ScheduleNextChannelMove();
			}
			break;
		}

		case GameProtocol::PKT_S_LEAVE_GAME:
		{
			GameProtocol::S_LEAVE_GAME pkt;
			if (ClientProtoPacket::Deserialize(raw, len, pkt))
				cout << "[Client " << _clientId << "] S_LEAVE_GAME [PlayerId=" << pkt.player_id() << "]" << endl;
			break;
		}

		case GameProtocol::PKT_S_SPAWN_MONSTER:
		{
			GameProtocol::S_SPAWN_MONSTER pkt;
			if (ClientProtoPacket::Deserialize(raw, len, pkt) && pkt.has_monster())
			{
				const auto& m   = pkt.monster();
				const auto& pos = m.position();
				cout << "[Client " << _clientId << "] S_SPAWN_MONSTER "
					<< "[Id=" << m.monster_id()
					<< "  Type=" << m.monster_type()
					<< "  HP=" << m.hp() << "/" << m.max_hp()
					<< "  Pos=(" << pos.x() << "," << pos.z() << ")]" << endl;
			}
			break;
		}

		case GameProtocol::PKT_S_MOVE:
			// High-frequency -- suppressed to keep output readable
			break;

		case GameProtocol::PKT_S_ATTACK:
		{
			GameProtocol::S_ATTACK pkt;
			if (ClientProtoPacket::Deserialize(raw, len, pkt))
				cout << "[Client " << _clientId << "] S_ATTACK "
				<< "[Attacker=" << pkt.attacker_id()
				<< "  Target=" << pkt.target_id()
				<< "  Damage=" << pkt.damage() << "]" << endl;
			break;
		}

		case GameProtocol::PKT_S_HP_CHANGE:
		{
			GameProtocol::S_HP_CHANGE pkt;
			if (ClientProtoPacket::Deserialize(raw, len, pkt))
			{
				cout << "[Client " << _clientId << "] S_HP_CHANGE "
					<< "[" << (pkt.is_monster() ? "Monster" : "Player") << " " << pkt.object_id()
					<< "  HP=" << pkt.hp() << "/" << pkt.max_hp()
					<< "  Dmg=" << pkt.damage()
					<< (pkt.is_dead() ? "  *** DEAD ***" : "") << "]" << endl;
			}
			break;
		}

		case GameProtocol::PKT_S_CHAT:
		{
			GameProtocol::S_CHAT pkt;
			if (ClientProtoPacket::Deserialize(raw, len, pkt))
				cout << "[Client " << _clientId << "] S_CHAT "
				<< "[" << pkt.player_name() << "]: " << pkt.message() << endl;
			break;
		}

		case GameProtocol::PKT_S_PLAYER_LIST:
		{
			GameProtocol::S_PLAYER_LIST pkt;
			if (ClientProtoPacket::Deserialize(raw, len, pkt))
			{
				cout << "[Client " << _clientId << "] S_PLAYER_LIST ["
					<< pkt.players_size() << " players in room]" << endl;

				lock_guard<mutex> lock(_playersMutex);
				_knownPlayerIds.clear();
				for (int i = 0; i < pkt.players_size(); ++i)
				{
					const auto& p = pkt.players(i);
					_knownPlayerIds.push_back(p.player_id());
					cout << "  -> [" << p.player_id() << "] "
						<< p.name() << "  HP=" << p.hp() << "/" << p.max_hp() << endl;
				}
			}
			break;
		}

		case GameProtocol::PKT_S_CHANNEL_LIST:
		{
			GameProtocol::S_CHANNEL_LIST pkt;
			if (ClientProtoPacket::Deserialize(raw, len, pkt))
			{
				cout << "[Client " << _clientId << "] S_CHANNEL_LIST ["
					<< pkt.channels_size() << " channels]" << endl;
				for (int i = 0; i < pkt.channels_size(); ++i)
				{
					const auto& ch = pkt.channels(i);
					cout << "  [" << ch.server_id() << "] "
						<< ch.channel_name()
						<< "  " << ch.current_players() << "/" << ch.max_players()
						<< (ch.available() ? "  (available)" : "  (FULL)") << endl;
				}
				// Auto-move to second channel if this is an auto demo
				if (_autoChannelMove && pkt.channels_size() >= 2)
				{
					uint32_t target = pkt.channels(1).server_id();
					cout << "[Client " << _clientId << "] [AutoDemo] Moving to channel " << target << endl;
					SendChannelMove(target);
				}

				// Bounce mode: pick the server that's NOT the current one (alternate by index)
				if (_bounceMode && pkt.channels_size() >= 2 && _bounceCount.load() < _targetBounces)
				{
					// Even bounces -> channels(1), odd bounces -> channels(0)
					int  idx      = (_bounceCount.load() % 2 == 0) ? 1 : 0;
					auto ch       = pkt.channels(idx);
					string curGs  = (_port == "8080") ? "GS-A" : "GS-B";
					string targGs = (idx == 1)        ? "GS-B" : "GS-A";
					cout << CLR_YELLOW
					     << "  [BOUNCE " << (_bounceCount.load() + 1) << "/" << _targetBounces << "]"
					     << " " << curGs << " -> " << targGs
					     << " (serverId=" << ch.server_id() << ")"
					     << CLR_RESET << endl;
					SendChannelMove(ch.server_id());
				}

				// Stress mode: ping-pong between channels
				if (_stressMode && pkt.channels_size() >= 2 && _myMoveCount.load() < _targetMoves)
				{
					// Even moves -> channels(1), odd -> channels(0)
					int idx = (_myMoveCount.load() % 2 == 0) ? 1 : 0;
					const auto& ch = pkt.channels(idx);
					if (ch.available())
					{
						SendChannelMove(ch.server_id());
					}
					else
					{
						// target full, try the other side
						int alt = 1 - idx;
						if (pkt.channels(alt).available())
							SendChannelMove(pkt.channels(alt).server_id());
						else if (_stats)
							_stats->failedMoves.fetch_add(1);
					}
				}
			}
			break;
		}

		case GameProtocol::PKT_S_CHANNEL_MOVE:
		{
			GameProtocol::S_CHANNEL_MOVE pkt;
			if (ClientProtoPacket::Deserialize(raw, len, pkt))
			{
				if (!pkt.success())
				{
					cout << "[Client " << _clientId << "] S_CHANNEL_MOVE FAILED: "
						<< pkt.message() << endl;
					break;
				}

				string targetIp   = pkt.target_ip();
				string targetPort = to_string(pkt.target_port());
				string authToken  = pkt.token();

				if (_bounceMode)
				{
					_bounceCount.fetch_add(1);
					string curGs  = (_port == "8080") ? "GS-A" : "GS-B";
					string targGs = (pkt.target_port() == 8080) ? "GS-A" : "GS-B";
					cout << CLR_GREEN
					     << "  [* CHANNEL MOVE #" << _bounceCount.load()
					     << "] " << curGs << " -> " << targGs
					     << " (" << targetIp << ":" << targetPort << ")"
					     << CLR_RESET << endl;
				}
				else if (_stressMode)
				{
					_myMoveCount.fetch_add(1);
					if (_stats) _stats->totalMoves.fetch_add(1);
				}
				else
				{
					cout << "[Client " << _clientId << "] S_CHANNEL_MOVE OK -> "
						<< targetIp << ":" << targetPort
						<< "  token=" << authToken.substr(0, 8) << "..." << endl;
				}

				if (_stressMode && _myMoveCount.load() >= _targetMoves)
				{
					// Done -- stop moving
					if (_stats) _stats->activeClients.fetch_sub(1);
					break;
				}

				Reconnect(targetIp, targetPort, authToken);
			}
			break;
		}

		default:
			cout << "[Client " << _clientId << "] Unknown PacketID=" << header->id << endl;
			break;
		}
	}

	// -- Channel-move reconnect ------------------------------------------------
	// 1. Close old socket
	// 2. Connect a new socket to GS-B
	// 3. Log in with the channel-move token (GS-B loads character from Redis)

	void Reconnect(const string& ip, const string& port, const string& authToken)
	{
		if (_bounceMode)
		{
			string gs = (port == "8080") ? "GS-A" : "GS-B";
			cout << CLR_CYAN
			     << "  [Reconnect] Connecting to " << gs
			     << " (" << ip << ":" << port << ")..."
			     << CLR_RESET << endl;
		}

		// Signal DoRead() not to re-issue async_read_some after ProcessPackets()
		// returns — the socket is being replaced and is not yet connected.
		// DoRead() will be re-issued from the async_connect callback below.
		_reconnecting  = true;

		_channelToken  = authToken;
		_host          = ip;
		_port          = port;
		_recvBufferPos = 0;

		boost::system::error_code ec;
		_socket.close(ec);

		_socket = tcp::socket(_ioContext);

		tcp::resolver resolver(_ioContext);
		boost::system::error_code resolveEc;
		auto endpoints = resolver.resolve(ip, port, resolveEc);
		if (resolveEc)
		{
			_reconnecting = false;
			cerr << "[Client " << _clientId << "] Reconnect resolve failed: "
				<< resolveEc.message() << endl;
			return;
		}

		boost::asio::async_connect(_socket, endpoints,
			[this, authToken](boost::system::error_code ec, tcp::endpoint ep)
			{
				_reconnecting = false;
				if (!ec)
				{
					cout << "[Client " << _clientId << "] *** Reconnected to " << ep
						<< " (channel move complete) ***" << endl;
					_channelMoved  = true;
					_connected     = true;
					DoRead();   // safe: socket is now connected
					// GS-B loads character state from Redis using this token
					SendLoginWithToken(_playerName, authToken);
				}
				else
				{
					cerr << "[Client " << _clientId << "] Reconnect failed: "
						<< ec.message() << endl;
				}
			});
	}

public:
	// Enable automatic channel-move after receiving S_CHANNEL_LIST
	void SetAutoChannelMove(bool enable) { _autoChannelMove = enable; }

	// Enable bounce demo mode: client bounces between GS-A and GS-B with color output
	void EnableBounceMode(int targetBounces, int stayMs)
	{
		_bounceMode     = true;
		_targetBounces  = targetBounces;
		_bounceStayMs   = stayMs;
	}
	int GetBounceCount() const { return _bounceCount.load(); }

	// Enable stress mode: client repeatedly bounces between channels
	// targetMoves : how many channel moves each client performs before stopping
	// intervalMs  : milliseconds to wait on each server before moving again
	// stats       : shared statistics object updated across all clients
	void EnableStressMode(int targetMoves, int intervalMs,
	                      shared_ptr<StressStats> stats)
	{
		_stressMode     = true;
		_targetMoves    = targetMoves;
		_moveIntervalMs = intervalMs;
		_stats          = stats;
		stats->activeClients.fetch_add(1);
	}

	int GetMoveCount() const { return _myMoveCount.load(); }

private:
	boost::asio::io_context& _ioContext;
	tcp::socket              _socket;
	int                      _clientId;
	vector<char>             _recvBuffer;
	size_t                   _recvBufferPos = 0;

	uint64_t  _myPlayerId     = 0;
	string    _playerName;
	string    _channelToken;
	string    _host;
	string    _port;

	// Schedule a channel list request after _moveIntervalMs (stress mode)
	void ScheduleNextChannelMove()
	{
		auto timer = make_shared<boost::asio::steady_timer>(
			_ioContext, chrono::milliseconds(_moveIntervalMs));
		timer->async_wait([this, timer](boost::system::error_code ec) {
			if (!ec && _stressMode && _myMoveCount.load() < _targetMoves)
				SendChannelList();
		});
	}

	// Schedule a channel list request after _bounceStayMs (bounce demo mode)
	void ScheduleBouncedChannelMove()
	{
		auto timer = make_shared<boost::asio::steady_timer>(
			_ioContext, chrono::milliseconds(_bounceStayMs));
		timer->async_wait([this, timer](boost::system::error_code ec) {
			if (!ec && _bounceMode && _bounceCount.load() < _targetBounces)
			{
				cout << CLR_CYAN
				     << "  [Stay complete] Requesting channel list..."
				     << CLR_RESET << endl;
				SendChannelList();
			}
		});
	}

	atomic<bool>      _connected      { false };
	atomic<bool>      _channelMoved   { false };
	atomic<bool>      _autoChannelMove{ false };
	atomic<bool>      _reconnecting   { false };  // true while socket is being replaced

	// Bounce demo mode
	atomic<bool>      _bounceMode    { false };
	atomic<int>       _bounceCount   { 0 };
	int               _targetBounces = 0;
	int               _bounceStayMs  = 2000;

	// Stress mode
	atomic<bool>      _stressMode    { false };
	atomic<int>       _myMoveCount   { 0 };
	int               _targetMoves   = 0;
	int               _moveIntervalMs= 2000;
	shared_ptr<StressStats> _stats;

	mutex             _playersMutex;
	vector<uint64_t>  _knownPlayerIds;
};


// -----------------------------------------------------------------------------
// Test scenarios
// -----------------------------------------------------------------------------

// -- 1. Single Client ---------------------------------------------------------

void SingleClientTest()
{
	cout << "\n========== [Test 1] Single Client ==========" << endl;

	boost::asio::io_context io;
	GameClient client(io, 0);
	client.Connect("127.0.0.1", "8080");

	thread t([&io]() { io.run(); });
	this_thread::sleep_for(chrono::seconds(1));

	client.SendLogin("TestPlayer");
	this_thread::sleep_for(chrono::milliseconds(500));

	cout << "\n[Test] Move x5..." << endl;
	for (int i = 0; i < 5; ++i)
	{
		client.SendMove(i * 10.f, 0.f, i * 10.f);
		this_thread::sleep_for(chrono::milliseconds(200));
	}

	client.SendChat("Hello from TestPlayer!");
	this_thread::sleep_for(chrono::milliseconds(300));

	cout << "\nPress Enter to exit..." << endl;
	cin.ignore(); cin.get();

	io.stop(); t.join();
}


// -- 2. Multi Client (broadcast verify) ---------------------------------------

void MultiClientTest(int clientCount)
{
	cout << "\n========== [Test 2] Multi Client (" << clientCount << " clients) ==========" << endl;

	boost::asio::io_context io;
	vector<shared_ptr<GameClient>> clients;

	for (int i = 0; i < clientCount; ++i)
	{
		auto c = make_shared<GameClient>(io, i);
		c->Connect("127.0.0.1", "8080");
		clients.push_back(c);
		this_thread::sleep_for(chrono::milliseconds(10));
	}

	thread t([&io]() { io.run(); });
	this_thread::sleep_for(chrono::seconds(2));

	for (int i = 0; i < clientCount; ++i)
	{
		clients[i]->SendLogin("Player" + to_string(i));
	}
	this_thread::sleep_for(chrono::seconds(1));

	cout << "\n[Test] Move rounds x10..." << endl;
	for (int round = 0; round < 10; ++round)
	{
		for (int i = 0; i < clientCount; ++i)
		{
			clients[i]->SendMove(
				static_cast<float>(rand() % 100),
				0.f,
				static_cast<float>(rand() % 100));
		}
		this_thread::sleep_for(chrono::milliseconds(100));
	}

	cout << "\n[Test] Chat broadcast (first 5 clients)..." << endl;
	for (int i = 0; i < min(5, clientCount); ++i)
	{
		clients[i]->SendChat("Broadcast from Player" + to_string(i));
		this_thread::sleep_for(chrono::milliseconds(200));
	}

	cout << "\nPress Enter to exit..." << endl;
	cin.ignore(); cin.get();

	io.stop(); t.join();
}


// -- 3. Load Test -------------------------------------------------------------

void LoadTest(int clientCount, int durationSec)
{
	cout << "\n========== [Test 3] Load Test ==========" << endl;
	cout << "  Clients  : " << clientCount << endl;
	cout << "  Duration : " << durationSec << " sec" << endl;

	boost::asio::io_context io;
	vector<shared_ptr<GameClient>> clients;

	for (int i = 0; i < clientCount; ++i)
	{
		auto c = make_shared<GameClient>(io, i);
		c->Connect("127.0.0.1", "8080");
		clients.push_back(c);
		this_thread::sleep_for(chrono::milliseconds(5));
	}

	thread t([&io]() { io.run(); });
	this_thread::sleep_for(chrono::seconds(2));

	for (int i = 0; i < clientCount; ++i)
		clients[i]->SendLogin("LoadTest" + to_string(i));

	this_thread::sleep_for(chrono::seconds(1));

	atomic<int> totalPackets = 0;
	auto startTime = chrono::steady_clock::now();

	for (int sec = 0; sec < durationSec; ++sec)
	{
		auto loopStart = chrono::steady_clock::now();
		int sent = 0;

		for (int i = 0; i < clientCount; ++i)
		{
			for (int j = 0; j < 10; ++j)
			{
				clients[i]->SendMove(
					static_cast<float>(rand() % 100),
					0.f,
					static_cast<float>(rand() % 100));
				++sent; ++totalPackets;
			}
		}

		auto remaining = chrono::seconds(1) - (chrono::steady_clock::now() - loopStart);
		if (remaining.count() > 0)
			this_thread::sleep_for(remaining);

		cout << "[LoadTest] sec " << (sec + 1)
			<< " | packets=" << sent
			<< " | cumulative=" << totalPackets.load() << endl;
	}

	auto durationMs = chrono::duration_cast<chrono::milliseconds>(
		chrono::steady_clock::now() - startTime).count();

	cout << "\n========== Load Test Results ==========" << endl;
	cout << "  Clients       : " << clientCount << endl;
	cout << "  Total packets : " << totalPackets << endl;
	cout << "  Duration      : " << durationMs << " ms" << endl;
	cout << "  Avg PPS       : " << (totalPackets * 1000 / durationMs) << endl;
	cout << "========================================" << endl;

	cout << "\nPress Enter to exit..." << endl;
	cin.get();

	io.stop(); t.join();
}


// -- 4. Channel Move (manual server ID input) ---------------------------------

void ChannelMoveTest()
{
	cout << "\n========== [Test 4] Channel Move (manual) ==========" << endl;
	cout << "  Prereq: GS-A (8080) + GS-B (8081) + ChannelServer (9090) running" << endl;

	boost::asio::io_context io;
	GameClient client(io, 0);
	client.Connect("127.0.0.1", "8080");

	thread t([&io]() { io.run(); });
	this_thread::sleep_for(chrono::seconds(1));

	client.SendLogin("ChannelTester");
	this_thread::sleep_for(chrono::seconds(1));

	client.SendChannelList();
	this_thread::sleep_for(chrono::seconds(1));

	uint32_t targetId;
	cout << "\nEnter target server ID: ";
	cin >> targetId;

	client.SendChannelMove(targetId);

	cout << "\n[Waiting for auto-reconnect to GS-B...]  (press Enter to quit)" << endl;
	cin.ignore(); cin.get();

	io.stop(); t.join();
}


// -- C. Channel Bounce Demo -- repeated GS-A <-> GS-B with color output ----------
// Perfect for screen recording: every move prints bright colors so the
// channel-move lifecycle is clearly visible in each console window.
//   DummyClient  -> green/yellow lines showing each move step
//   GS-A / GS-B  -> green box on MOVE OUT (yellow) / MOVE IN (green)
//   ChannelServer -> green box with live player counts per server

void ChannelBounceDemo(int bounces = 6, int stayMs = 2500)
{
	EnableAnsiColors();   // ensure ANSI codes render in this console

	cout << CLR_GREEN
	     << "\n+------------------------------------------------------+\n"
	     << "|       CHANNEL BOUNCE DEMO  (GS-A <-> GS-B)          |\n"
	     << "+------------------------------------------------------+"
	     << CLR_RESET << "\n";
	cout << CLR_CYAN
	     << "  Bounces  : " << bounces << "\n"
	     << "  Stay     : " << stayMs << " ms per server\n"
	     << "  Prereq   : ChannelServer(9090) + GS-A(8080) + GS-B(8081)\n"
	     << "\n"
	     << "  Redis monitoring (run in a separate window):\n"
	     << "    redis-cli monitor\n"
	     << "  Or watch only player cache keys:\n"
	     << "    redis-cli --scan --pattern \"player:*:cache\"\n"
	     << CLR_RESET << "\n";
	cout << "  Starting in 2 seconds...\n\n";
	this_thread::sleep_for(chrono::seconds(2));

	boost::asio::io_context io;
	GameClient client(io, 1);
	client.EnableBounceMode(bounces, stayMs);
	client.Connect("127.0.0.1", "8080");

	thread t([&io]() { io.run(); });
	this_thread::sleep_for(chrono::seconds(1));

	cout << CLR_CYAN << "  [BounceDemo] Logging in as BouncePlayer on GS-A..."
	     << CLR_RESET << endl;
	client.SendLogin("BouncePlayer");

	cout << CLR_CYAN
	     << "\n  [BounceDemo] Running... press Enter to stop early"
	     << CLR_RESET << endl;
	cin.ignore(); cin.get();

	cout << CLR_GREEN
	     << "\n+------------------------------------------------------+\n"
	     << "|  BOUNCE DEMO COMPLETE                                |\n"
	     << "|  Total bounces executed : " << client.GetBounceCount() << "\n"
	     << "+------------------------------------------------------+"
	     << CLR_RESET << "\n";

	io.stop(); t.join();
}


// -- 5. Channel Move AUTO demo (no input needed -- great for screen recording) --

void ChannelMoveAutoDemo()
{
	cout << "\n========== [Demo 5] Channel Move AUTO Demo ==========" << endl;
	cout << "  Prereq: GS-A (8080) + GS-B (8081) + ChannelServer (9090) running" << endl;
	cout << "  Script: login -> move x3 -> chat -> channel list -> auto move -> login on GS-B -> move x3" << endl;
	cout << "  Starting in 2 seconds..." << endl;
	this_thread::sleep_for(chrono::seconds(2));

	boost::asio::io_context io;
	GameClient client(io, 1);

	// Tell the client to automatically pick channel 2 when the list arrives
	client.SetAutoChannelMove(true);
	client.Connect("127.0.0.1", "8080");

	thread t([&io]() { io.run(); });
	this_thread::sleep_for(chrono::seconds(1));

	// -- Phase 1: activity on GS-A --------------------------------------------
	cout << "\n[AutoDemo] Phase 1 -- GS-A" << endl;
	client.SendLogin("AutoDemoPlayer");
	this_thread::sleep_for(chrono::seconds(1));

	cout << "[AutoDemo] Moving around on GS-A..." << endl;
	for (int i = 0; i < 3; ++i)
	{
		client.SendMove(i * 15.f, 0.f, i * 15.f);
		this_thread::sleep_for(chrono::milliseconds(300));
	}

	client.SendChat("About to move to another channel!");
	this_thread::sleep_for(chrono::milliseconds(500));

	// Requesting channel list triggers auto-move inside HandlePacket
	cout << "\n[AutoDemo] Requesting channel list (auto-move will trigger)..." << endl;
	client.SendChannelList();

	// Wait for reconnect to GS-B to complete
	this_thread::sleep_for(chrono::seconds(3));

	// -- Phase 2: activity on GS-B (character loaded from Redis) -------------
	cout << "\n[AutoDemo] Phase 2 -- GS-B (character state loaded from Redis)" << endl;
	if (client.HasChannelMoved())
	{
		client.SendChat("Arrived on GS-B! Character loaded from Redis.");
		this_thread::sleep_for(chrono::milliseconds(500));

		cout << "[AutoDemo] Moving around on GS-B..." << endl;
		for (int i = 0; i < 3; ++i)
		{
			client.SendMove(100.f + i * 10.f, 0.f, 100.f + i * 10.f);
			this_thread::sleep_for(chrono::milliseconds(300));
		}
	}
	else
	{
		cout << "[AutoDemo] Channel move did not complete -- is GS-B running?" << endl;
	}

	cout << "\n========== Auto Demo Complete! ==========" << endl;
	cout << "Press Enter to exit..." << endl;
	cin.ignore(); cin.get();

	io.stop(); t.join();
}


// -- 6. Combat Demo (2 clients fight each other) ------------------------------

void CombatDemo()
{
	cout << "\n========== [Demo 6] Combat Demo (2 clients) ==========" << endl;
	cout << "  Script: A & B login -> A attacks B -> B attacks A -> watch HP change packets" << endl;
	cout << "  Starting in 2 seconds..." << endl;
	this_thread::sleep_for(chrono::seconds(2));

	boost::asio::io_context io;
	auto clientA = make_shared<GameClient>(io, 0);
	auto clientB = make_shared<GameClient>(io, 1);

	clientA->Connect("127.0.0.1", "8080");
	this_thread::sleep_for(chrono::milliseconds(100));
	clientB->Connect("127.0.0.1", "8080");

	thread t([&io]() { io.run(); });
	this_thread::sleep_for(chrono::seconds(1));

	cout << "\n[Combat] Both clients logging in..." << endl;
	clientA->SendLogin("Warrior_A");
	this_thread::sleep_for(chrono::milliseconds(300));
	clientB->SendLogin("Warrior_B");
	this_thread::sleep_for(chrono::seconds(1));

	// Move them close to each other
	cout << "\n[Combat] Moving players close together..." << endl;
	clientA->SendMove(10.f, 0.f, 10.f);
	clientB->SendMove(12.f, 0.f, 10.f);
	this_thread::sleep_for(chrono::milliseconds(500));

	// A attacks B using ID learned from S_PLAYER_LIST
	cout << "\n[Combat] Round 1 -- Warrior_A attacks Warrior_B..." << endl;
	clientA->AttackFirstKnownPlayer();
	this_thread::sleep_for(chrono::milliseconds(600));

	// B attacks A
	cout << "\n[Combat] Round 2 -- Warrior_B attacks Warrior_A..." << endl;
	clientB->AttackFirstKnownPlayer();
	this_thread::sleep_for(chrono::milliseconds(600));

	// Exchange 3 more rounds
	for (int round = 3; round <= 5; ++round)
	{
		cout << "\n[Combat] Round " << round << "..." << endl;
		clientA->AttackFirstKnownPlayer();
		this_thread::sleep_for(chrono::milliseconds(300));
		clientB->AttackFirstKnownPlayer();
		this_thread::sleep_for(chrono::milliseconds(600));
	}

	clientA->SendChat("Good fight!");
	this_thread::sleep_for(chrono::milliseconds(500));
	clientB->SendChat("Well played!");
	this_thread::sleep_for(chrono::milliseconds(500));

	cout << "\n========== Combat Demo Complete! ==========" << endl;
	cout << "Press Enter to exit..." << endl;
	cin.ignore(); cin.get();

	io.stop(); t.join();
}


// -- A. Channel Move Stress Test -----------------------------------------------
// N clients each perform M channel moves between GS-A and GS-B repeatedly.
// Prints a live progress line every 2 seconds + final stats.
void ChannelMoveStressTest(int clientCount = 100, int movesPerClient = 10, int intervalMs = 1500)
{
	cout << "\n";
	cout << "============================================================" << endl;
	cout << "  Channel Move Stress Test" << endl;
	cout << "  Clients         : " << clientCount << endl;
	cout << "  Moves/client    : " << movesPerClient << endl;
	cout << "  Stay interval   : " << intervalMs << " ms" << endl;
	cout << "  Total expected  : " << clientCount * movesPerClient << " moves" << endl;
	cout << "  Prereq: ChannelServer(9090) + GS-A(8080) + GS-B(8081) running" << endl;
	cout << "============================================================" << endl;
	cout << "  Starting in 2 seconds..." << endl;
	this_thread::sleep_for(chrono::seconds(2));

	auto stats = make_shared<StressStats>();

	// Use 4 io_context threads for concurrency
	boost::asio::io_context io;
	auto work = make_shared<boost::asio::io_context::work>(io);

	vector<thread> ioThreads;
	for (int i = 0; i < 4; ++i)
		ioThreads.emplace_back([&io]() { io.run(); });

	// Create clients
	vector<shared_ptr<GameClient>> clients;
	clients.reserve(clientCount);

	cout << "\n[Stress] Connecting " << clientCount << " clients to GS-A..." << endl;
	for (int i = 0; i < clientCount; ++i)
	{
		auto c = make_shared<GameClient>(io, i);
		c->EnableStressMode(movesPerClient, intervalMs, stats);
		c->Connect("127.0.0.1", "8080");
		clients.push_back(c);
		this_thread::sleep_for(chrono::milliseconds(10)); // stagger connections
	}

	// Login all clients
	this_thread::sleep_for(chrono::seconds(2));
	cout << "[Stress] Logging in..." << endl;
	for (int i = 0; i < clientCount; ++i)
	{
		clients[i]->SendLogin("StressClient" + to_string(i));
		if (i % 10 == 9)
			this_thread::sleep_for(chrono::milliseconds(50));
	}

	// Monitor progress
	auto startTime   = chrono::steady_clock::now();
	int  totalTarget = clientCount * movesPerClient;
	int  prevMoves   = 0;

	cout << "\n[Stress] Test running -- press Ctrl+C to abort early\n" << endl;

	while (stats->activeClients.load() > 0)
	{
		this_thread::sleep_for(chrono::seconds(2));

		int  moves   = stats->totalMoves.load();
		int  failed  = stats->failedMoves.load();
		int  active  = stats->activeClients.load();
		auto elapsed = chrono::duration_cast<chrono::seconds>(
			chrono::steady_clock::now() - startTime).count();
		int  mps     = (elapsed > 0) ? (moves / (int)elapsed) : 0;
		int  delta   = moves - prevMoves;
		prevMoves    = moves;

		cout << "\r  elapsed=" << setw(4) << elapsed << "s"
		     << "  moves=" << setw(5) << moves << "/" << totalTarget
		     << "  active=" << setw(3) << active
		     << "  failed=" << setw(3) << failed
		     << "  rate=" << setw(3) << (delta / 2) << "/s"
		     << "  avg=" << setw(3) << mps << "/s"
		     << "          " << flush;
	}

	auto totalMs = chrono::duration_cast<chrono::milliseconds>(
		chrono::steady_clock::now() - startTime).count();

	cout << "\n\n============================================================" << endl;
	cout << "  Stress Test Results" << endl;
	cout << "  Clients          : " << clientCount << endl;
	cout << "  Moves/client     : " << movesPerClient << endl;
	cout << "  Total moves done : " << stats->totalMoves.load() << endl;
	cout << "  Failed moves     : " << stats->failedMoves.load() << endl;
	cout << "  Duration         : " << totalMs << " ms" << endl;
	cout << "  Avg moves/sec    : " << (stats->totalMoves.load() * 1000 / max(1LL, (long long)totalMs)) << endl;
	cout << "============================================================" << endl;

	work.reset();
	for (auto& t : ioThreads) t.join();
}

// -- 7. Portfolio Full Demo (all features in one scripted run) -----------------

void PortfolioDemo()
{
	cout << "\n";
	cout << "============================================================" << endl;
	cout << "  PORTFOLIO DEMO  --  Boost.Asio Game Server" << endl;
	cout << "  Feature coverage:" << endl;
	cout << "    1. Multi-client concurrent connection" << endl;
	cout << "    2. Protobuf packet serialization / dispatch" << endl;
	cout << "    3. Broadcast (chat / S_PLAYER_LIST / S_LEAVE_GAME)" << endl;
	cout << "    4. Combat  (S_ATTACK / S_HP_CHANGE)" << endl;
	cout << "    5. Channel Move  (CS token + Redis character restore)" << endl;
	cout << "============================================================" << endl;
	cout << "  Prereq: GS-A (8080) + GS-B (8081) + ChannelServer (9090)" << endl;
	cout << "  Starting in 3 seconds..." << endl;
	this_thread::sleep_for(chrono::seconds(3));

	boost::asio::io_context io;
	auto alice  = make_shared<GameClient>(io, 0);
	auto bob    = make_shared<GameClient>(io, 1);
	auto mover  = make_shared<GameClient>(io, 2);  // will do channel move

	// Connect all three
	cout << "\n[Portfolio] Step 1 -- Connect 3 clients" << endl;
	alice->Connect("127.0.0.1", "8080");
	this_thread::sleep_for(chrono::milliseconds(50));
	bob->Connect("127.0.0.1", "8080");
	this_thread::sleep_for(chrono::milliseconds(50));
	mover->SetAutoChannelMove(true);
	mover->Connect("127.0.0.1", "8080");

	thread t([&io]() { io.run(); });
	this_thread::sleep_for(chrono::seconds(1));

	// Login
	cout << "\n[Portfolio] Step 2 -- Login" << endl;
	alice->SendLogin("Alice");
	this_thread::sleep_for(chrono::milliseconds(200));
	bob->SendLogin("Bob");
	this_thread::sleep_for(chrono::milliseconds(200));
	mover->SendLogin("Mover");
	this_thread::sleep_for(chrono::seconds(1));

	// Movement
	cout << "\n[Portfolio] Step 3 -- Movement (broadcast)" << endl;
	for (int i = 0; i < 4; ++i)
	{
		alice->SendMove(i * 5.f, 0.f, 0.f);
		bob->SendMove(0.f, 0.f, i * 5.f);
		this_thread::sleep_for(chrono::milliseconds(200));
	}

	// Chat broadcast
	cout << "\n[Portfolio] Step 4 -- Chat broadcast" << endl;
	alice->SendChat("Hello everyone!");
	this_thread::sleep_for(chrono::milliseconds(400));
	bob->SendChat("Hey Alice!");
	this_thread::sleep_for(chrono::milliseconds(400));
	mover->SendChat("I am about to switch channels...");
	this_thread::sleep_for(chrono::milliseconds(500));

	// Combat
	cout << "\n[Portfolio] Step 5 -- Combat (Alice vs Bob)" << endl;
	alice->AttackFirstKnownPlayer();
	this_thread::sleep_for(chrono::milliseconds(500));
	bob->AttackFirstKnownPlayer();
	this_thread::sleep_for(chrono::milliseconds(500));
	alice->AttackFirstKnownPlayer();
	this_thread::sleep_for(chrono::milliseconds(500));

	// Channel move
	cout << "\n[Portfolio] Step 6 -- Channel Move (Mover -> GS-B)" << endl;
	mover->SendChannelList();   // auto-move triggers inside HandlePacket
	this_thread::sleep_for(chrono::seconds(3));

	if (mover->HasChannelMoved())
	{
		mover->SendChat("I moved to GS-B! My character was restored from Redis.");
		this_thread::sleep_for(chrono::milliseconds(500));
		mover->SendMove(200.f, 0.f, 200.f);
		this_thread::sleep_for(chrono::milliseconds(300));
	}

	// Alice and Bob notice Mover left
	this_thread::sleep_for(chrono::milliseconds(500));
	alice->SendChat("Mover left our channel.");
	this_thread::sleep_for(chrono::milliseconds(400));

	cout << "\n============================================================" << endl;
	cout << "  PORTFOLIO DEMO COMPLETE" << endl;
	cout << "============================================================" << endl;
	cout << "Press Enter to exit..." << endl;
	cin.ignore(); cin.get();

	io.stop(); t.join();
}


// -----------------------------------------------------------------------------
// main
// -----------------------------------------------------------------------------

int main()
{
	EnableAnsiColors();  // enable green/yellow ANSI output on Windows 10+

	cout << "============================================" << endl;
	cout << "    Boost.Asio Game Server  --  Test Client" << endl;
	cout << "============================================" << endl;
	cout << "  [1] Single Client Test" << endl;
	cout << "  [2] Multi Client Test (10 clients)" << endl;
	cout << "  [3] Multi Client Test (100 clients)" << endl;
	cout << "  [4] Load Test (100 clients, 10 sec)" << endl;
	cout << "  [5] Load Test (1000 clients, 10 sec)" << endl;
	cout << "  [6] Custom Load Test" << endl;
	cout << "  [7] Channel Move Test (manual)" << endl;
	cout << "  [8] Channel Move AUTO Demo  <-- portfolio" << endl;
	cout << "  [9] Combat Demo  (2 clients)" << endl;
	cout << "  [0] Portfolio Full Demo  (all features)" << endl;
	cout << CLR_GREEN
	     << "  [C] Channel BOUNCE Demo (GS-A<->GS-B x6, color output)  <-- screen record"
	     << CLR_RESET << endl;
	cout << CLR_GREEN
	     << "  [D] Channel BOUNCE Demo (custom bounces)"
	     << CLR_RESET << endl;
	cout << "  [A] Channel Move Stress Test (100 clients x 10 moves)  <-- stress" << endl;
	cout << "  [B] Channel Move Stress Test (custom)" << endl;
	cout << "============================================" << endl;

	char choice;
	cout << "Select: ";
	cin >> choice;
	choice = static_cast<char>(toupper(static_cast<unsigned char>(choice)));

	try
	{
		switch (choice)
		{
		case '1':  SingleClientTest();          break;
		case '2':  MultiClientTest(10);         break;
		case '3':  MultiClientTest(100);        break;
		case '4':  LoadTest(100, 10);           break;
		case '5':  LoadTest(1000, 10);          break;
		case '7':  ChannelMoveTest();           break;
		case '8':  ChannelMoveAutoDemo();       break;
		case '9':  CombatDemo();               break;
		case '0':  PortfolioDemo();            break;
		case '6':
		{
			int clients, duration;
			cout << "Clients: ";       cin >> clients;
			cout << "Duration(sec): "; cin >> duration;
			LoadTest(clients, duration);
			break;
		}
		case 'C':  ChannelBounceDemo(6, 2500);   break;
		case 'D':
		{
			int bounces, stayMs;
			cout << "Bounces        : "; cin >> bounces;
			cout << "Stay time (ms) : "; cin >> stayMs;
			ChannelBounceDemo(bounces, stayMs);
			break;
		}
		case 'A':  ChannelMoveStressTest(100, 10, 1500);  break;
		case 'B':
		{
			int clients, moves, interval;
			cout << "Clients       : "; cin >> clients;
			cout << "Moves/client  : "; cin >> moves;
			cout << "Interval (ms) : "; cin >> interval;
			ChannelMoveStressTest(clients, moves, interval);
			break;
		}
		default:
			cout << "Invalid choice" << endl;
			break;
		}
	}
	catch (exception& e)
	{
		cerr << "Exception: " << e.what() << endl;
	}

	return 0;
}
