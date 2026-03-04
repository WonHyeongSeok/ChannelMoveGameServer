#include "pch.h"
#include "GameSession.h"
#include "PacketHandler.h"
#include "GameSessionManager.h"
#include "GameRoom.h"
#include "RoomManager.h"
#include "DBManager.h"
#include "DBWorker.h"
#include "ZoneManager.h"
#include "AuthTokenManager.h"
#include "IRedisClient.h"
#include "ServerConfig.h"

// ============================================================
//  Lightweight JSON parser (dedicated to channel-move Redis cache)
//
//  Expected format:
//    {"id":1,"name":"P","x":0.0,"y":0.0,"z":0.0,
//     "hp":100,"maxHp":100,"mp":50,"maxMp":50,
//     "level":1,"exp":0,"gold":0}
// ============================================================
namespace
{
    bool JsonGetInt(const string& json, const string& key, int64& out)
    {
        string search = "\"" + key + "\":";
        auto pos = json.find(search);
        if (pos == string::npos) return false;
        pos += search.size();
        while (pos < json.size() && json[pos] == ' ') ++pos;
        size_t end = pos;
        if (end < json.size() && json[end] == '-') ++end;
        while (end < json.size() && std::isdigit(static_cast<unsigned char>(json[end]))) ++end;
        if (end == pos) return false;
        out = std::stoll(json.substr(pos, end - pos));
        return true;
    }

    bool JsonGetFloat(const string& json, const string& key, float& out)
    {
        string search = "\"" + key + "\":";
        auto pos = json.find(search);
        if (pos == string::npos) return false;
        pos += search.size();
        while (pos < json.size() && json[pos] == ' ') ++pos;
        size_t end = pos;
        if (end < json.size() && json[end] == '-') ++end;
        while (end < json.size() &&
               (std::isdigit(static_cast<unsigned char>(json[end])) || json[end] == '.')) ++end;
        if (end == pos) return false;
        out = std::stof(json.substr(pos, end - pos));
        return true;
    }

    bool JsonGetString(const string& json, const string& key, string& out)
    {
        string search = "\"" + key + "\":\"";
        auto pos = json.find(search);
        if (pos == string::npos) return false;
        pos += search.size();
        auto end = json.find('"', pos);
        if (end == string::npos) return false;
        out = json.substr(pos, end - pos);
        return true;
    }

    // Restore a Player from a Redis JSON snapshot. Returns true on success.
    bool LoadPlayerFromJson(const string& json, shared_ptr<Player> player)
    {
        int64 id = 0;
        if (!JsonGetInt(json, "id", id)) return false;
        player->SetPlayerId(static_cast<uint64>(id));

        string name;
        if (JsonGetString(json, "name", name)) player->SetName(name);

        float x = 0.f, y = 0.f, z = 0.f;
        JsonGetFloat(json, "x", x);
        JsonGetFloat(json, "y", y);
        JsonGetFloat(json, "z", z);
        player->MoveTo(x, y, z);

        int64 v = 0;
        if (JsonGetInt(json, "hp",    v)) player->GetStat().hp    = static_cast<int32>(v);
        if (JsonGetInt(json, "maxHp", v)) player->GetStat().maxHp = static_cast<int32>(v);
        if (JsonGetInt(json, "mp",    v)) player->GetStat().mp    = static_cast<int32>(v);
        if (JsonGetInt(json, "maxMp", v)) player->GetStat().maxMp = static_cast<int32>(v);
        if (JsonGetInt(json, "level", v)) player->SetLevel(static_cast<int32>(v));
        if (JsonGetInt(json, "exp",   v)) player->SetExp  (static_cast<int32>(v));
        if (JsonGetInt(json, "gold",  v)) player->SetGold (static_cast<int32>(v));

        return true;
    }
} // anonymous namespace

GameSession::GameSession(boost::asio::io_context& io_context)
	: PacketSession(io_context)
{
}

GameSession::~GameSession()
{
	std::cout << "[GameSession] Destroyed" << std::endl;
}

void GameSession::OnConnected()
{
	std::cout << "[GameSession] Connected [ID: " << GetSessionId() << "]" << std::endl;

	_player = make_shared<Player>();
	_player->SetPlayerId(GetSessionId());
}

void GameSession::OnDisconnected()
{
	std::cout << "[GameSession] Disconnected [ID: " << GetSessionId() << "]" << std::endl;

	// Fire-and-forget async save -- captures shared_ptr so player stays alive
	// on the DB thread even after _player is cleared below.
	auto player = _player;
	if (player)
	{
		DBWorker::Instance().Post([player]()
		{
			DBManager::Instance().SaveCharacter(player);
		});
	}

	shared_ptr<GameRoom> room = GetRoom();
	if (room && _player)
	{
		uint64 playerId = _player->GetPlayerId();
		room->DoAsync(&GameRoom::LeaveRoom, playerId);
	}

	GGameSessionManager->Remove(static_pointer_cast<GameSession>(shared_from_this()));

	_player = nullptr;
}

void GameSession::OnSend(int32 len)
{
}

void GameSession::OnRecvPacket(BYTE* buffer, int32 len)
{
	PacketHandler::HandlePacket(static_pointer_cast<GameSession>(shared_from_this()), buffer, len);
}

// ============================================================
//  HandleLogin
// ============================================================
void GameSession::HandleLogin(const char* name, const char* token)
{
	if (_loggedIn)
		return;

	// ---- Token validation ----
	// Empty token  = direct connection for development (allowed when LoginServer is absent).
	// Channel-move token = stored via StoreToken() with an empty playerName field.
	string tokenStr      = token ? token : "";
	bool   isChannelMove = false;
	uint64 cmPlayerId    = 0;

	if (!tokenStr.empty())
	{
		AuthTokenInfo info;
		if (!AuthTokenManager::Instance().ConsumeToken(tokenStr, info))
		{
			LOG_WARN("[GameSession] Invalid/expired token  SessionId=" << GetSessionId());
			auto failBuf = PacketHandler::Make_S_LOGIN(0, false, "Invalid auth token");
			Send(failBuf);
			Disconnect("Invalid auth token");
			return;
		}
		// StoreToken() saves playerName as "" to distinguish channel-move tokens
		isChannelMove = info.playerName.empty();
		cmPlayerId    = info.playerId;
		LOG_INFO("[GameSession] Token OK  channelMove=" << isChannelMove
		         << "  player=" << cmPlayerId);
	}

	_loggedIn = true;

	if (!_player)
	{
		_player = make_shared<Player>();
		_player->SetPlayerId(GetSessionId());
	}

	GGameSessionManager->Add(static_pointer_cast<GameSession>(shared_from_this()));

	shared_ptr<GameRoom> room = GRoomManager->GetOrCreateRoom(1);
	SetRoom(room);

	auto   session = static_pointer_cast<GameSession>(shared_from_this());
	auto   player  = _player;
	string nameStr = name;

	LOG_INFO("[GameSession] Login  SessionId=" << GetSessionId() << "  Name=" << nameStr);

	// ---- Channel move: attempt to restore character from Redis ----
	if (isChannelMove && cmPlayerId != 0)
	{
		string redisKey  = "player:" + std::to_string(cmPlayerId) + ":cache";
		string cachedJson;

		if (GRedis->Get(redisKey, cachedJson) && LoadPlayerFromJson(cachedJson, player))
		{
			GRedis->Del(redisKey);   // one-time cache — delete after loading

			// If the client sent an empty name, use the name stored in Redis
			if (nameStr.empty() && !player->GetName().empty())
				nameStr = player->GetName();

			LOG_INFO("[GameSession] Channel move: loaded from Redis  player=" << cmPlayerId
			         << "  hp=" << player->GetStat().hp
			         << "  level=" << player->GetLevel());

			// Green console marker for screen recording
			{
				auto gsName = ServerConfig::Instance().GetString("server", "channel_name", "GS");
				std::cout << "\033[92m"
				          << "+--------------------------------------------+\n"
				          << "| [*] CHANNEL MOVE IN  -> [" << gsName << "]\n"
				          << "|     player=" << cmPlayerId
				          << "  name=" << nameStr
				          << "  hp=" << player->GetStat().hp
				          << "/" << player->GetStat().maxHp << "\n"
				          << "+--------------------------------------------+"
				          << "\033[0m" << std::endl;
			}

			// Enter room immediately — no DB load required
			room->DoAsync(&GameRoom::EnterRoom,   session);
			room->DoAsync(&GameRoom::HandleLogin, session, nameStr);
			return;
		}

		LOG_WARN("[GameSession] Channel move: Redis miss (key=" << redisKey
		         << "), falling back to DB");
	}

	// ---- Normal login: load character from DB ----
	DBWorker::Instance().PostWithCallback(
		[player, nameStr]()
		{
			if (DBManager::Instance().IsOpen())
				DBManager::Instance().LoadOrCreateCharacter(nameStr, player);
		},
		room,
		[session, nameStr]()
		{
			auto room = session->GetRoom();
			if (!room)
				return;
			room->DoAsync(&GameRoom::EnterRoom,   session);
			room->DoAsync(&GameRoom::HandleLogin, session, nameStr);
		}
	);
}

// ============================================================
//  HandleMove
// ============================================================
void GameSession::HandleMove(float x, float y, float z)
{
	if (!_loggedIn || !_player)
		return;

	shared_ptr<GameRoom> room = GetRoom();
	if (!room)
		return;

	uint64 playerId = _player->GetPlayerId();
	room->DoAsync(&GameRoom::HandleMove, playerId, x, y, z);
}

// ============================================================
//  HandleAttack
// ============================================================
void GameSession::HandleAttack(uint64 targetId)
{
	if (!_loggedIn || !_player)
		return;

	shared_ptr<GameRoom> room = GetRoom();
	if (!room)
		return;

	uint64 playerId = _player->GetPlayerId();
	room->DoAsync(&GameRoom::HandleAttack, playerId, targetId);
}

// ============================================================
//  HandleChat
// ============================================================
void GameSession::HandleChat(const char* message, int32 channel, const char* targetName)
{
	if (!_loggedIn || !_player)
		return;

	shared_ptr<GameRoom> room = GetRoom();
	if (!room)
		return;

	uint64 playerId = _player->GetPlayerId();
	room->DoAsync(&GameRoom::HandleChat, playerId,
	              string(message), channel, string(targetName ? targetName : ""));
}

// ============================================================
//  HandleZoneTransfer
// ============================================================
void GameSession::HandleZoneTransfer(int32 targetZoneId)
{
	if (!_loggedIn || !_player)
		return;

	if (!ZoneManager::Instance().GetZoneInfo(targetZoneId))
	{
		std::cerr << "[GameSession] HandleZoneTransfer: unknown zoneId=" << targetZoneId << std::endl;
		return;
	}

	shared_ptr<GameRoom> room = GetRoom();
	if (!room)
		return;

	auto self = static_pointer_cast<GameSession>(shared_from_this());
	room->DoAsync(&GameRoom::HandleZoneTransfer, self, targetZoneId);
}

// ============================================================
//  HandlePartyInvite
// ============================================================
void GameSession::HandlePartyInvite(const char* targetName)
{
	if (!_loggedIn || !_player)
		return;

	shared_ptr<GameRoom> room = GetRoom();
	if (!room)
		return;

	uint64 playerId = _player->GetPlayerId();
	room->DoAsync(&GameRoom::HandlePartyInvite, playerId, string(targetName));
}

// ============================================================
//  HandlePartyRespond
// ============================================================
void GameSession::HandlePartyRespond(bool accept)
{
	if (!_loggedIn || !_player)
		return;

	shared_ptr<GameRoom> room = GetRoom();
	if (!room)
		return;

	uint64 playerId = _player->GetPlayerId();
	room->DoAsync(&GameRoom::HandlePartyRespond, playerId, accept);
}

// ============================================================
//  HandlePartyLeave
// ============================================================
void GameSession::HandlePartyLeave()
{
	if (!_loggedIn || !_player)
		return;

	shared_ptr<GameRoom> room = GetRoom();
	if (!room)
		return;

	uint64 playerId = _player->GetPlayerId();
	room->DoAsync(&GameRoom::HandlePartyLeave, playerId);
}

// ============================================================
//  HandlePickupItem
// ============================================================
void GameSession::HandlePickupItem(uint64 dropId)
{
	if (!_loggedIn || !_player)
		return;

	shared_ptr<GameRoom> room = GetRoom();
	if (!room)
		return;

	uint64 playerId = _player->GetPlayerId();
	room->DoAsync(&GameRoom::HandlePickupItem, playerId, dropId);
}

// ============================================================
//  HandleUseItem
// ============================================================
void GameSession::HandleUseItem(int32 itemId)
{
	if (!_loggedIn || !_player)
		return;

	shared_ptr<GameRoom> room = GetRoom();
	if (!room)
		return;

	uint64 playerId = _player->GetPlayerId();
	room->DoAsync(&GameRoom::HandleUseItem, playerId, itemId);
}

// ============================================================
//  HandleUseSkill
// ============================================================
void GameSession::HandleUseSkill(int32 skillId, uint64 targetId)
{
	if (!_loggedIn || !_player)
		return;

	shared_ptr<GameRoom> room = GetRoom();
	if (!room)
		return;

	uint64 playerId = _player->GetPlayerId();
	room->DoAsync(&GameRoom::HandleUseSkill, playerId, skillId, targetId);
}

// ============================================================
//  HandleAcceptQuest
// ============================================================
void GameSession::HandleAcceptQuest(int32 questId)
{
	if (!_loggedIn || !_player)
		return;

	shared_ptr<GameRoom> room = GetRoom();
	if (!room)
		return;

	uint64 playerId = _player->GetPlayerId();
	room->DoAsync(&GameRoom::HandleAcceptQuest, playerId, questId);
}

// ============================================================
//  HandleCompleteQuest
// ============================================================
void GameSession::HandleCompleteQuest(int32 questId, int32 npcId)
{
	if (!_loggedIn || !_player)
		return;

	shared_ptr<GameRoom> room = GetRoom();
	if (!room)
		return;

	uint64 playerId = _player->GetPlayerId();
	room->DoAsync(&GameRoom::HandleCompleteQuest, playerId, questId, npcId);
}

// ============================================================
//  HandleNpcInteract
// ============================================================
void GameSession::HandleNpcInteract(int32 npcId)
{
	if (!_loggedIn || !_player)
		return;

	shared_ptr<GameRoom> room = GetRoom();
	if (!room)
		return;

	uint64 playerId = _player->GetPlayerId();
	room->DoAsync(&GameRoom::HandleNpcInteract, playerId, npcId);
}

// ============================================================
//  HandleShopBuy
// ============================================================
void GameSession::HandleShopBuy(int32 npcId, int32 itemId)
{
	if (!_loggedIn || !_player)
		return;

	shared_ptr<GameRoom> room = GetRoom();
	if (!room)
		return;

	uint64 playerId = _player->GetPlayerId();
	room->DoAsync(&GameRoom::HandleShopBuy, playerId, npcId, itemId);
}

// ============================================================
//  HandleGuildCreate
// ============================================================
void GameSession::HandleGuildCreate(const string& guildName)
{
	if (!_loggedIn || !_player)
		return;

	shared_ptr<GameRoom> room = GetRoom();
	if (!room)
		return;

	uint64 playerId = _player->GetPlayerId();
	room->DoAsync(&GameRoom::HandleGuildCreate, playerId, guildName);
}

// ============================================================
//  HandleGuildInvite
// ============================================================
void GameSession::HandleGuildInvite(const string& targetName)
{
	if (!_loggedIn || !_player)
		return;

	shared_ptr<GameRoom> room = GetRoom();
	if (!room)
		return;

	uint64 playerId = _player->GetPlayerId();
	room->DoAsync(&GameRoom::HandleGuildInvite, playerId, targetName);
}

// ============================================================
//  HandleGuildRespond
// ============================================================
void GameSession::HandleGuildRespond(bool accept)
{
	if (!_loggedIn || !_player)
		return;

	shared_ptr<GameRoom> room = GetRoom();
	if (!room)
		return;

	uint64 playerId = _player->GetPlayerId();
	room->DoAsync(&GameRoom::HandleGuildRespond, playerId, accept);
}

// ============================================================
//  HandleGuildLeave
// ============================================================
void GameSession::HandleGuildLeave()
{
	if (!_loggedIn || !_player)
		return;

	shared_ptr<GameRoom> room = GetRoom();
	if (!room)
		return;

	uint64 playerId = _player->GetPlayerId();
	room->DoAsync(&GameRoom::HandleGuildLeave, playerId);
}

// ============================================================
//  HandleGetRanking
// ============================================================
void GameSession::HandleGetRanking(int32 sortType, int32 count)
{
	if (!_loggedIn || !_player)
		return;

	shared_ptr<GameRoom> room = GetRoom();
	if (!room)
		return;

	uint64 playerId = _player->GetPlayerId();
	room->DoAsync(&GameRoom::HandleGetRanking, playerId, sortType, count);
}
