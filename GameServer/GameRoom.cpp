#include "pch.h"
#include "GameRoom.h"
#include "GameSession.h"
#include "SpatialGrid.h"
#include "InterestManager.h"
#include "PacketHandler.h"
#include "MonsterManager.h"
#include "ZoneManager.h"
#include "ZoneShardManager.h"
#include "PartyManager.h"
#include "Party.h"
#include "ItemManager.h"
#include "SkillManager.h"
#include "SkillData.h"
#include "QuestManager.h"
#include "NpcManager.h"
#include "GuildManager.h"
#include "RankingManager.h"
#include "RankingCache.h"
#include "DBManager.h"
#include "DBWorker.h"
#include "ChannelServerConnector.h"
#include "IRedisClient.h"
#include "ServerConfig.h"

// Static member definition
atomic<uint64> GameRoom::_nextDropId{ 1 };

GameRoom::GameRoom(int32 roomId)
	: _roomId(roomId)
{
	_spatialGrid     = make_shared<SpatialGrid>(100.0f);
	_interestManager = make_shared<InterestManager>(500.0f);

	std::cout << "[GameRoom] Created [RoomId: " << _roomId << "]" << std::endl;
	// NOTE: SpawnInitialMonsters() is deferred to the first Update() tick
	//       because shared_from_this() is invalid inside a constructor.
}

GameRoom::~GameRoom()
{
	std::cout << "[GameRoom] Destroyed [RoomId: " << _roomId << "]" << std::endl;
}

// ============================================================
//  EnterRoom
// ============================================================
void GameRoom::EnterRoom(shared_ptr<GameSession> session)
{
	WRITE_LOCK;

	shared_ptr<Player> player = session->GetPlayer();
	if (!player)
		return;

	uint64 playerId = player->GetPlayerId();

	_players[playerId]  = player;
	_sessions[playerId] = session;

	if (_spatialGrid)
		_spatialGrid->Add(player);

	std::cout << "[GameRoom] Player entered [RoomId: " << _roomId
		<< ", PlayerId: " << playerId
		<< ", TotalPlayers: " << _players.size() << "]" << std::endl;
}

// ============================================================
//  LeaveRoom
// ============================================================
void GameRoom::LeaveRoom(uint64 playerId)
{
	WRITE_LOCK;

	auto playerIt = _players.find(playerId);
	if (playerIt == _players.end())
		return;

	shared_ptr<Player> player = playerIt->second;

	if (_spatialGrid)
		_spatialGrid->Remove(player);

	if (_interestManager)
		_interestManager->ClearPlayer(player);

	_players.erase(playerId);
	_sessions.erase(playerId);

	std::cout << "[GameRoom] Player left [RoomId: " << _roomId
		<< ", PlayerId: " << playerId
		<< ", TotalPlayers: " << _players.size() << "]" << std::endl;

	auto sendBuffer = PacketHandler::Make_S_LEAVE_GAME(playerId);
	Broadcast(sendBuffer);
}

// ============================================================
//  HandleLogin
// ============================================================
void GameRoom::HandleLogin(shared_ptr<GameSession> session, string name)
{
	shared_ptr<Player> player = session->GetPlayer();
	if (!player)
		return;

	uint64 playerId = player->GetPlayerId();

	player->SetName(name);
	player->SetPosition(0.0f, 0.0f, 0.0f);

	std::cout << "[GameRoom] Login [RoomId: " << _roomId
		<< ", PlayerId: " << playerId << ", Name: " << name << "]" << std::endl;

	// (1) Login success
	{
		auto buf = PacketHandler::Make_S_LOGIN(playerId, true);
		session->Send(buf);
	}

	// (2) Enter-game info (own HP and name)
	{
		const auto& stat = player->GetStat();
		auto buf = PacketHandler::Make_S_ENTER_GAME(
			playerId, 0.f, 0.f, 0.f, name, stat.hp, stat.maxHp);
		session->Send(buf);
	}

	// (3) Existing player list
	{
		vector<shared_ptr<Player>> existingPlayers;
		for (auto& [id, p] : _players)
			if (id != playerId) existingPlayers.push_back(p);
		if (!existingPlayers.empty())
		{
			auto buf = PacketHandler::Make_S_PLAYER_LIST(existingPlayers);
			session->Send(buf);
		}
	}

	// (4) Notify others of new player
	{
		const auto& stat = player->GetStat();
		auto buf = PacketHandler::Make_S_ENTER_GAME(
			playerId, 0.f, 0.f, 0.f, name, stat.hp, stat.maxHp);
		Broadcast(buf, playerId);
	}

	// (5) Existing alive monsters
	for (auto& [mid, monster] : _monsters)
	{
		if (monster->IsDead())
			continue;
		const auto& mpos  = monster->GetPosition();
		const auto& mstat = monster->GetStat();
		auto buf = PacketHandler::Make_S_SPAWN_MONSTER(
			mid,
			static_cast<int32>(monster->GetMonsterType()),
			mpos.x, mpos.y, mpos.z,
			mstat.hp, mstat.maxHp);
		session->Send(buf);
	}

	if (_interestManager)
		_interestManager->UpdateInterest(player);
}

// ============================================================
//  HandleMove
// ============================================================
void GameRoom::HandleMove(uint64 playerId, float x, float y, float z)
{
	shared_ptr<Player> player = FindPlayer(playerId);
	if (!player)
		return;

	player->MoveTo(x, y, z);

	if (_interestManager)
		_interestManager->UpdateInterest(player);

	auto sendBuffer = PacketHandler::Make_S_MOVE(playerId, x, y, z);
	BroadcastToVisible(playerId, sendBuffer);
}

// ============================================================
//  AwardExpAndLevelUp
//  Distributes exp to the attacker (and party members in the room).
//  Each recipient may level up; S_EXP_CHANGE + S_LEVEL_UP + S_MP_CHANGE are sent.
// ============================================================
void GameRoom::AwardExpAndLevelUp(uint64 attackerId, int32 expGain)
{
	// Collect recipients: attacker + any party members in this room
	vector<uint64> recipients;

	auto party = PartyManager::Instance().FindPartyByPlayer(attackerId);
	if (party)
	{
		for (uint64 memberId : party->GetMembers())
		{
			if (FindPlayer(memberId))
				recipients.push_back(memberId);
		}
	}
	else
	{
		recipients.push_back(attackerId);
	}

	// Split exp evenly (minimum 1 each)
	int32 sharedExp = max(1, expGain / static_cast<int32>(recipients.size()));

	for (uint64 memberId : recipients)
	{
		shared_ptr<Player>      member  = FindPlayer(memberId);
		shared_ptr<GameSession> session = FindSession(memberId);
		if (!member || !session)
			continue;

		member->AddExp(sharedExp);

		// Notify this member of exp gain
		session->Send(PacketHandler::Make_S_EXP_CHANGE(
			memberId,
			sharedExp,
			member->GetExp(),
			Player::LevelUpExpRequired(member->GetLevel()),
			member->GetLevel()));

		// Check for level-up
		if (member->TryLevelUp())
		{
			const auto& stat = member->GetStat();

			std::cout << "[GameRoom] Player leveled up [PlayerId: " << memberId
				<< ", Lv: " << member->GetLevel() << "]" << std::endl;

			// Broadcast level-up to all players
			Broadcast(PacketHandler::Make_S_LEVEL_UP(
				memberId,
				member->GetLevel(),
				stat.maxHp,
				stat.attack,
				stat.defense,
				stat.maxMp));

			// Sync HP (full heal on level-up)
			Broadcast(PacketHandler::Make_S_HP_CHANGE(
				memberId, false, stat.hp, stat.maxHp, 0, false));

			// Sync MP (full restore on level-up)
			session->Send(PacketHandler::Make_S_MP_CHANGE(
				memberId, stat.mp, stat.maxMp));

			// Update ranking: level changed, so invalidate the cache now.
			RankingCache::Instance().UpdateRank(
				member->GetPlayerId(), member->GetName(),
				member->GetLevel(), member->GetKillCount());
		}
	}
}

// ============================================================
//  SpawnDrops
//  Rolls drops for a dead monster and places them as world drops.
// ============================================================
void GameRoom::SpawnDrops(const Vector3& position, int32 monsterType)
{
	auto drops = ItemManager::Instance().RollDrops(monsterType);
	for (const auto& item : drops)
	{
		uint64 dropId = _nextDropId.fetch_add(1);

		// Slightly scatter the drop position
		Vector3 dropPos = position;
		dropPos.x += static_cast<float>(dropId % 3) * 0.5f;
		dropPos.z += static_cast<float>((dropId / 3) % 3) * 0.5f;

		_worldDrops[dropId] = { dropId, item, dropPos };

		Broadcast(PacketHandler::Make_S_ITEM_DROP(
			dropId, item.itemId, item.quantity,
			dropPos.x, dropPos.y, dropPos.z));
	}
}

// ============================================================
//  HandleAttack
// ============================================================
void GameRoom::HandleAttack(uint64 playerId, uint64 targetId)
{
	shared_ptr<Player> attacker = FindPlayer(playerId);
	if (!attacker)
		return;

	std::cout << "[GameRoom] Attack [RoomId: " << _roomId
		<< ", Attacker: " << playerId << ", Target: " << targetId << "]" << std::endl;

	// ---- vs Monster ----
	auto targetMonster = FindMonster(targetId);
	if (targetMonster)
	{
		if (targetMonster->IsDead())
			return;

		const int32 rawDamage    = attacker->GetStat().attack;
		const int32 actualDamage = max(1, rawDamage - targetMonster->GetStat().defense);
		targetMonster->TakeDamage(actualDamage);

		const auto& mstat  = targetMonster->GetStat();
		const bool  isDead = targetMonster->IsDead();

		Broadcast(PacketHandler::Make_S_ATTACK(playerId, targetId, actualDamage));
		Broadcast(PacketHandler::Make_S_HP_CHANGE(
			targetId, true, mstat.hp, mstat.maxHp, actualDamage, isDead));

		if (isDead)
		{
			int32 monsterType = static_cast<int32>(targetMonster->GetMonsterType());

			// Award exp (with party sharing and level-up)
			AwardExpAndLevelUp(playerId, mstat.exp);

			// Spawn item drops
			SpawnDrops(targetMonster->GetPosition(), monsterType);

			// Update kill count + ranking (via cache so next query is invalidated)
			attacker->AddKill();
			RankingCache::Instance().UpdateRank(
				attacker->GetPlayerId(), attacker->GetName(),
				attacker->GetLevel(), attacker->GetKillCount());

			// Quest progress: KillMonster objectives
			for (auto& qp : attacker->GetQuestList())
			{
				if (qp.done || !qp.accepted)
					continue;
				const QuestTemplate* tmpl = QuestManager::Instance().GetQuest(qp.questId);
				if (!tmpl)
					continue;
				if (tmpl->objective.type != QuestObjectiveType::KillMonster)
					continue;
				if (tmpl->objective.targetId != monsterType)
					continue;

				qp.progress++;
				bool justDone = (qp.progress >= tmpl->objective.required);
				if (justDone)
					qp.done = true;

				// Persist progress asynchronously
				int64 accountId = attacker->GetAccountId();
				int32 qId = qp.questId;
				int32 prog = qp.progress;
				bool  done = qp.done;
				DBWorker::Instance().Post([accountId, qId, prog, done]()
				{
					DBManager::Instance().SaveQuestProgress(accountId, qId, prog, done);
				});

				// Notify client
				auto session = FindSession(playerId);
				if (session)
				{
					session->Send(PacketHandler::Make_S_QUEST_PROGRESS(
						qp.questId, qp.progress, tmpl->objective.required, qp.done));
				}

				break;  // one quest update per kill is enough
			}
		}

		return;
	}

	// ---- vs Player ----
	shared_ptr<Player> target = FindPlayer(targetId);
	if (!target || target->IsDead())
		return;

	const int32 rawDamage    = attacker->GetStat().attack;
	const int32 actualDamage = max(1, rawDamage - target->GetStat().defense);
	target->TakeDamage(actualDamage);

	const auto& stat   = target->GetStat();
	const bool  isDead = target->IsDead();

	std::cout << "[GameRoom] Damage [Target: " << targetId
		<< ", Dmg: " << actualDamage
		<< ", HP: " << stat.hp << "/" << stat.maxHp
		<< ", Dead: " << (isDead ? "YES" : "NO") << "]" << std::endl;

	{
		auto buf = PacketHandler::Make_S_ATTACK(playerId, targetId, actualDamage);
		BroadcastToVisible(playerId, buf);
	}

	{
		auto buf = PacketHandler::Make_S_HP_CHANGE(
			targetId, false, stat.hp, stat.maxHp, actualDamage, isDead);
		BroadcastToVisible(targetId, buf);
	}

	if (isDead)
	{
		target->StartRespawnTimer();
		std::cout << "[GameRoom] Player died [PlayerId: " << targetId
			<< "] -- respawn in " << Player::RESPAWN_TIME << "s" << std::endl;
	}
}

// ============================================================
//  HandleChat
// ============================================================
void GameRoom::HandleChat(uint64 playerId, string message, int32 channel, string targetName)
{
	shared_ptr<Player> player = FindPlayer(playerId);
	if (!player)
		return;

	const string& senderName = player->GetName();

	if (channel == 2)   // Party chat
	{
		auto party = PartyManager::Instance().FindPartyByPlayer(playerId);
		if (!party)
		{
			// Not in a party -- echo an error back
			auto senderSession = FindSession(playerId);
			if (senderSession)
				senderSession->Send(PacketHandler::Make_S_CHAT(
					0, "[System]", "You are not in a party.", channel));
			return;
		}

		// Send only to party members who are in this room
		string displayMsg = string("[Party] ") + message;
		for (uint64 memberId : party->GetMembers())
		{
			auto memberSession = FindSession(memberId);
			if (memberSession)
				memberSession->Send(PacketHandler::Make_S_CHAT(
					playerId, senderName, displayMsg, channel));
		}
		return;
	}

	if (channel == 4)   // Guild chat
	{
		auto guild = GuildManager::Instance().FindGuildByPlayer(playerId);
		if (!guild)
		{
			auto senderSession = FindSession(playerId);
			if (senderSession)
				senderSession->Send(PacketHandler::Make_S_CHAT(
					0, "[System]", "You are not in a guild.", channel));
			return;
		}

		string displayMsg = string("[Guild] ") + message;
		for (const auto& m : guild->GetMembers())
		{
			auto ms = FindSession(m.playerId);
			if (ms)
				ms->Send(PacketHandler::Make_S_CHAT(
					playerId, senderName, displayMsg, channel));
		}
		return;
	}

	if (channel == 1)   // Whisper
	{
		shared_ptr<Player>      targetPlayer;
		shared_ptr<GameSession> targetSession;
		{
			READ_LOCK;
			for (auto& [id, p] : _players)
			{
				if (p->GetName() == targetName)
				{
					targetPlayer = p;
					auto sit = _sessions.find(id);
					if (sit != _sessions.end())
						targetSession = sit->second;
					break;
				}
			}
		}

		if (!targetSession)
		{
			auto errBuf = PacketHandler::Make_S_CHAT(
				0, "[System]",
				"[Whisper] '" + targetName + "' is not online.",
				channel);
			auto senderSession = FindSession(playerId);
			if (senderSession) senderSession->Send(errBuf);
			return;
		}

		auto toTarget = PacketHandler::Make_S_CHAT(playerId, senderName, message, channel);
		targetSession->Send(toTarget);

		auto toSelf = PacketHandler::Make_S_CHAT(playerId, senderName, message, channel);
		auto senderSession = FindSession(playerId);
		if (senderSession) senderSession->Send(toSelf);
	}
	else
	{
		// Normal / Global -- broadcast to room
		string displayMsg = (channel == 3) ? string("[Global] ") + message : message;

		std::cout << "[GameRoom] Chat ch=" << channel
			<< " [" << senderName << "]: " << message << std::endl;

		auto sendBuffer = PacketHandler::Make_S_CHAT(playerId, senderName, displayMsg, channel);
		Broadcast(sendBuffer);
	}
}

// ============================================================
//  Broadcast helpers
// ============================================================
void GameRoom::Broadcast(SendBufferRef sendBuffer, uint64 exceptPlayerId)
{
	READ_LOCK;

	for (auto& pair : _sessions)
	{
		if (pair.first == exceptPlayerId)
			continue;
		pair.second->Send(sendBuffer);
	}
}

void GameRoom::BroadcastToVisible(uint64 playerId, SendBufferRef sendBuffer)
{
	shared_ptr<Player> player = FindPlayer(playerId);
	if (!player)
		return;

	if (!_interestManager)
	{
		Broadcast(sendBuffer);
		return;
	}

	vector<shared_ptr<GameObject>> visibleObjects;
	_interestManager->GetVisibleObjects(player, visibleObjects);

	for (auto& obj : visibleObjects)
	{
		if (obj->GetObjectType() != GameObjectType::Player)
			continue;

		shared_ptr<Player> targetPlayer   = static_pointer_cast<Player>(obj);
		uint64             targetPlayerId = targetPlayer->GetPlayerId();

		auto session = FindSession(targetPlayerId);
		if (session)
			session->Send(sendBuffer);
	}
}

// ============================================================
//  Update
// ============================================================
void GameRoom::Update(float deltaTime)
{
	// Lazy monster spawn: cannot use shared_from_this() in constructor
	if (!_monstersSpawned)
	{
		_monstersSpawned = true;
		SpawnInitialMonsters();
	}

	// Update players (read-only)
	{
		READ_LOCK;
		for (auto& pair : _players)
			pair.second->Update(deltaTime);
	}

	// Respawn check: outside the lock because RespawnPlayer calls Broadcast()
	CheckPlayerRespawns();

	// Monster AI: outside the lock to avoid re-entrancy
	UpdateMonsters(deltaTime);
}

int32 GameRoom::GetPlayerCount()
{
	READ_LOCK;
	return static_cast<int32>(_players.size());
}

shared_ptr<Player> GameRoom::FindPlayer(uint64 playerId)
{
	READ_LOCK;
	auto it = _players.find(playerId);
	if (it == _players.end())
		return nullptr;
	return it->second;
}

shared_ptr<GameSession> GameRoom::FindSession(uint64 playerId)
{
	READ_LOCK;
	auto it = _sessions.find(playerId);
	if (it == _sessions.end())
		return nullptr;
	return it->second;
}

// ============================================================
//  SpawnInitialMonsters
// ============================================================
void GameRoom::SpawnInitialMonsters()
{
	const auto& spawnPoints = MonsterManager::Instance().GetDefaultSpawnPoints();
	for (const auto& sp : spawnPoints)
		SpawnMonster(sp.type, sp.x, sp.y, sp.z);
}

// ============================================================
//  SpawnMonster
// ============================================================
void GameRoom::SpawnMonster(MonsterType type, float x, float y, float z)
{
	weak_ptr<GameRoom> roomRef(static_pointer_cast<GameRoom>(shared_from_this()));
	auto monster = MonsterManager::Instance().CreateMonster(type, x, y, z, roomRef);
	if (!monster)
		return;

	uint64 monsterId = monster->GetMonsterId();
	_monsters[monsterId] = monster;

	const auto& stat = monster->GetStat();
	auto buf = PacketHandler::Make_S_SPAWN_MONSTER(
		monsterId, static_cast<int32>(type), x, y, z, stat.hp, stat.maxHp);
	Broadcast(buf);
}

// ============================================================
//  UpdateMonsters
// ============================================================
void GameRoom::UpdateMonsters(float deltaTime)
{
	for (auto& [id, monster] : _monsters)
		monster->Update(deltaTime);
}

// ============================================================
//  FindMonster
// ============================================================
shared_ptr<Monster> GameRoom::FindMonster(uint64 monsterId)
{
	auto it = _monsters.find(monsterId);
	if (it == _monsters.end())
		return nullptr;
	return it->second;
}

// ============================================================
//  FindNearestPlayer
// ============================================================
shared_ptr<Player> GameRoom::FindNearestPlayer(const Vector3& pos, float maxRange)
{
	shared_ptr<Player> nearest;
	float nearestDist = maxRange;

	for (auto& [id, player] : _players)
	{
		if (player->IsDead())
			continue;
		float dist = pos.DistanceTo(player->GetPosition());
		if (dist < nearestDist)
		{
			nearestDist = dist;
			nearest     = player;
		}
	}
	return nearest;
}

// ============================================================
//  MonsterAttackPlayer
// ============================================================
void GameRoom::MonsterAttackPlayer(uint64 monsterId, uint64 targetPlayerId, int32 rawDamage)
{
	auto target = FindPlayer(targetPlayerId);
	if (!target || target->IsDead())
		return;

	const int32 actualDamage = max(1, rawDamage - target->GetStat().defense);
	target->TakeDamage(actualDamage);

	const auto& stat   = target->GetStat();
	const bool  isDead = target->IsDead();

	std::cout << "[GameRoom] Monster " << monsterId << " attacked Player " << targetPlayerId
		<< " [Dmg: " << actualDamage
		<< ", HP: "  << stat.hp << "/" << stat.maxHp
		<< (isDead ? " DEAD" : "") << "]" << std::endl;

	Broadcast(PacketHandler::Make_S_ATTACK(monsterId, targetPlayerId, actualDamage));
	Broadcast(PacketHandler::Make_S_HP_CHANGE(
		targetPlayerId, false, stat.hp, stat.maxHp, actualDamage, isDead));

	if (isDead)
	{
		target->StartRespawnTimer();
		std::cout << "[GameRoom] Player killed by Monster [PlayerId: " << targetPlayerId
			<< "] -- respawn in " << Player::RESPAWN_TIME << "s" << std::endl;
	}
}

// ============================================================
//  BroadcastMonsterMove
// ============================================================
void GameRoom::BroadcastMonsterMove(uint64 monsterId, float x, float y, float z)
{
	auto buf = PacketHandler::Make_S_MOVE(monsterId, x, y, z);
	Broadcast(buf);
}

// ============================================================
//  BroadcastMonsterDead
// ============================================================
void GameRoom::BroadcastMonsterDead(uint64 monsterId)
{
	auto monster = FindMonster(monsterId);
	if (!monster)
		return;

	const auto& stat = monster->GetStat();
	auto buf = PacketHandler::Make_S_HP_CHANGE(
		monsterId, true, 0, stat.maxHp, 0, true);
	Broadcast(buf);
}

// ============================================================
//  BroadcastMonsterRespawn
// ============================================================
void GameRoom::BroadcastMonsterRespawn(uint64 monsterId)
{
	auto monster = FindMonster(monsterId);
	if (!monster)
		return;

	const auto& pos  = monster->GetPosition();
	const auto& stat = monster->GetStat();

	auto buf = PacketHandler::Make_S_SPAWN_MONSTER(
		monsterId,
		static_cast<int32>(monster->GetMonsterType()),
		pos.x, pos.y, pos.z,
		stat.hp, stat.maxHp);
	Broadcast(buf);
}

// ============================================================
//  CheckPlayerRespawns
// ============================================================
void GameRoom::CheckPlayerRespawns()
{
	vector<uint64> toRespawn;
	{
		READ_LOCK;
		for (auto& [id, player] : _players)
		{
			if (player->IsRespawnReady())
				toRespawn.push_back(id);
		}
	}

	for (uint64 id : toRespawn)
		RespawnPlayer(id);
}

// ============================================================
//  RespawnPlayer
// ============================================================
void GameRoom::RespawnPlayer(uint64 playerId)
{
	auto player = FindPlayer(playerId);
	if (!player || !player->IsRespawnReady())
		return;

	const float rx = 0.0f, ry = 0.0f, rz = 0.0f;

	player->GetStat().hp = player->GetStat().maxHp;
	player->MoveTo(rx, ry, rz);
	player->ClearRespawn();

	std::cout << "[GameRoom] Player respawned [PlayerId: " << playerId
		<< ", HP: " << player->GetStat().hp << "/" << player->GetStat().maxHp << "]" << std::endl;

	auto buf = PacketHandler::Make_S_RESPAWN(
		playerId, rx, ry, rz,
		player->GetStat().hp, player->GetStat().maxHp);
	Broadcast(buf);
}

// ============================================================
//  HandleZoneTransfer
// ============================================================
void GameRoom::HandleZoneTransfer(shared_ptr<GameSession> session, int32 targetZoneId)
{
	if (!session)
		return;

	shared_ptr<Player> player = session->GetPlayer();
	if (!player)
		return;

	const ZoneInfo* targetZoneInfo = ZoneManager::Instance().GetZoneInfo(targetZoneId);
	if (!targetZoneInfo)
	{
		std::cerr << "[GameRoom] HandleZoneTransfer: unknown zone " << targetZoneId << std::endl;
		return;
	}

	uint64 playerId = player->GetPlayerId();

	Vector3 spawnPos = ZoneManager::Instance().GetPortalSpawn(_roomId, targetZoneId);
	if (spawnPos.x == 0.f && spawnPos.y == 0.f && spawnPos.z == 0.f)
		spawnPos = targetZoneInfo->defaultSpawnPos;

	std::cout << "[GameRoom] Zone transfer [PlayerId: " << playerId
		<< ", From: Zone " << _roomId << " -> Zone " << targetZoneId
		<< " '" << targetZoneInfo->zoneName << "']" << std::endl;

	LeaveRoom(playerId);

	// Use ZoneShardManager to pick the least-populated shard for the target zone.
	shared_ptr<GameRoom> targetRoom = ZoneShardManager::Instance().GetShardForZone(targetZoneId);
	session->SetRoom(targetRoom);

	string zoneName = targetZoneInfo->zoneName;
	float  sx = spawnPos.x, sy = spawnPos.y, sz = spawnPos.z;
	targetRoom->DoAsync(&GameRoom::EnterRoom,      session);
	targetRoom->DoAsync(&GameRoom::HandleZoneEntry, session, zoneName, sx, sy, sz);
}

// ============================================================
//  HandleZoneEntry
// ============================================================
void GameRoom::HandleZoneEntry(shared_ptr<GameSession> session,
                                string zoneName, float spawnX, float spawnY, float spawnZ)
{
	if (!session)
		return;

	shared_ptr<Player> player = session->GetPlayer();
	if (!player)
		return;

	uint64       playerId = player->GetPlayerId();
	const string& name   = player->GetName();

	player->MoveTo(spawnX, spawnY, spawnZ);

	// (1) Zone change notification
	{
		auto buf = PacketHandler::Make_S_ZONE_CHANGE(_roomId, zoneName, spawnX, spawnY, spawnZ);
		session->Send(buf);
	}

	// (2) Enter-game with new position
	{
		const auto& stat = player->GetStat();
		auto buf = PacketHandler::Make_S_ENTER_GAME(
			playerId, spawnX, spawnY, spawnZ, name, stat.hp, stat.maxHp);
		session->Send(buf);
	}

	// (3) Existing players in this zone
	{
		vector<shared_ptr<Player>> existingPlayers;
		for (auto& [id, p] : _players)
			if (id != playerId) existingPlayers.push_back(p);
		if (!existingPlayers.empty())
		{
			auto buf = PacketHandler::Make_S_PLAYER_LIST(existingPlayers);
			session->Send(buf);
		}
	}

	// (4) Notify others of new arrival
	{
		const auto& stat = player->GetStat();
		auto buf = PacketHandler::Make_S_ENTER_GAME(
			playerId, spawnX, spawnY, spawnZ, name, stat.hp, stat.maxHp);
		Broadcast(buf, playerId);
	}

	// (5) Alive monsters in this zone
	for (auto& [mid, monster] : _monsters)
	{
		if (monster->IsDead())
			continue;
		const auto& mpos  = monster->GetPosition();
		const auto& mstat = monster->GetStat();
		auto buf = PacketHandler::Make_S_SPAWN_MONSTER(
			mid, static_cast<int32>(monster->GetMonsterType()),
			mpos.x, mpos.y, mpos.z, mstat.hp, mstat.maxHp);
		session->Send(buf);
	}

	std::cout << "[GameRoom] Zone entry complete [RoomId: " << _roomId
		<< ", PlayerId: " << playerId << ", Zone: " << zoneName
		<< ", Spawn: (" << spawnX << ", " << spawnY << ", " << spawnZ << ")]" << std::endl;
}

// ============================================================
//  HandlePartyInvite
//  Sends a party invitation to targetName's session (must be in same room).
// ============================================================
void GameRoom::HandlePartyInvite(uint64 playerId, string targetName)
{
	shared_ptr<Player> inviter = FindPlayer(playerId);
	if (!inviter)
		return;

	// Find target by name in this room
	shared_ptr<Player>      targetPlayer;
	shared_ptr<GameSession> targetSession;
	{
		READ_LOCK;
		for (auto& [id, p] : _players)
		{
			if (p->GetName() == targetName)
			{
				targetPlayer = p;
				auto sit = _sessions.find(id);
				if (sit != _sessions.end())
					targetSession = sit->second;
				break;
			}
		}
	}

	auto inviterSession = FindSession(playerId);

	if (!targetPlayer || !targetSession)
	{
		if (inviterSession)
			inviterSession->Send(PacketHandler::Make_S_CHAT(
				0, "[System]", "Player '" + targetName + "' not found.", 0));
		return;
	}

	uint64 targetId = targetPlayer->GetPlayerId();

	// Check target is not already in a party
	if (PartyManager::Instance().FindPartyByPlayer(targetId))
	{
		if (inviterSession)
			inviterSession->Send(PacketHandler::Make_S_CHAT(
				0, "[System]", targetName + " is already in a party.", 0));
		return;
	}

	// Get or create the inviter's party
	shared_ptr<Party> party = PartyManager::Instance().FindPartyByPlayer(playerId);
	if (!party)
		party = PartyManager::Instance().CreateParty(playerId);

	if (party->IsFull())
	{
		if (inviterSession)
			inviterSession->Send(PacketHandler::Make_S_CHAT(
				0, "[System]", "Your party is full.", 0));
		return;
	}

	// Register the pending invite
	PartyManager::Instance().AddPendingInvite(targetId, party->GetPartyId(), playerId);

	// Send invitation to target
	targetSession->Send(PacketHandler::Make_S_PARTY_INVITE(
		playerId, inviter->GetName(), party->GetPartyId()));

	std::cout << "[GameRoom] Party invite [Inviter: " << inviter->GetName()
		<< " -> " << targetName << "]" << std::endl;
}

// ============================================================
//  HandlePartyRespond
//  Player accepts or declines a pending party invitation.
// ============================================================
void GameRoom::HandlePartyRespond(uint64 playerId, bool accept)
{
	PendingInvite invite;
	if (!PartyManager::Instance().GetPendingInvite(playerId, invite))
		return;   // No pending invite

	PartyManager::Instance().ClearPendingInvite(playerId);

	auto inviterSession = FindSession(invite.inviterId);

	if (!accept)
	{
		// Notify inviter of rejection
		if (inviterSession)
		{
			shared_ptr<Player> p = FindPlayer(playerId);
			string name = p ? p->GetName() : "Player";
			inviterSession->Send(PacketHandler::Make_S_PARTY_RESULT(
				false, name + " declined the invitation.", {}));
		}
		return;
	}

	// Accept: join the party via PartyManager so _playerToParty is updated
	if (!PartyManager::Instance().JoinParty(playerId, invite.partyId))
	{
		auto session = FindSession(playerId);
		if (session)
			session->Send(PacketHandler::Make_S_PARTY_RESULT(
				false, "Party no longer available or is full.", {}));
		return;
	}

	shared_ptr<Party> party = PartyManager::Instance().FindParty(invite.partyId);
	if (!party)
		return;

	const vector<uint64>& members = party->GetMembers();

	std::cout << "[GameRoom] Party formed [PartyId: " << party->GetPartyId()
		<< ", Members: " << members.size() << "]" << std::endl;

	// Notify all current members
	for (uint64 memberId : members)
	{
		auto session = FindSession(memberId);
		if (session)
			session->Send(PacketHandler::Make_S_PARTY_RESULT(
				true, "Party updated.", vector<uint64>(members.begin(), members.end())));
	}
}

// ============================================================
//  HandlePartyLeave
// ============================================================
void GameRoom::HandlePartyLeave(uint64 playerId)
{
	uint64 partyId = PartyManager::Instance().LeaveParty(playerId);
	if (partyId == 0)
		return;   // Was not in a party

	// Notify the leaving player
	auto session = FindSession(playerId);
	if (session)
		session->Send(PacketHandler::Make_S_PARTY_UPDATE({}, "You left the party."));

	// Notify remaining members still in this room
	shared_ptr<Party> party = PartyManager::Instance().FindParty(partyId);
	if (party)
	{
		for (uint64 memberId : party->GetMembers())
		{
			auto memberSession = FindSession(memberId);
			if (memberSession)
			{
				shared_ptr<Player> leavingPlayer = FindPlayer(playerId);
				string leaverName = leavingPlayer ? leavingPlayer->GetName() : "A player";

				memberSession->Send(PacketHandler::Make_S_PARTY_UPDATE(
					vector<uint64>(party->GetMembers().begin(), party->GetMembers().end()),
					leaverName + " left the party."));
			}
		}
	}

	std::cout << "[GameRoom] Player " << playerId << " left party " << partyId << std::endl;
}

// ============================================================
//  HandlePickupItem
// ============================================================
void GameRoom::HandlePickupItem(uint64 playerId, uint64 dropId)
{
	shared_ptr<Player>      player  = FindPlayer(playerId);
	shared_ptr<GameSession> session = FindSession(playerId);
	if (!player || !session)
		return;

	auto dropIt = _worldDrops.find(dropId);
	if (dropIt == _worldDrops.end())
		return;   // Drop already picked up by someone else

	ItemInstance item = dropIt->second.item;
	_worldDrops.erase(dropIt);

	player->AddItem(item);

	std::cout << "[GameRoom] Item picked up [PlayerId: " << playerId
		<< ", ItemId: " << item.itemId << ", Qty: " << item.quantity << "]" << std::endl;

	// Send updated inventory to the player
	session->Send(PacketHandler::Make_S_INVENTORY_UPDATE(player->GetInventory()));
}

// ============================================================
//  HandleUseItem
//  Consumes one unit of an item from inventory and applies its effect.
// ============================================================
void GameRoom::HandleUseItem(uint64 playerId, int32 itemId)
{
	shared_ptr<Player>      player  = FindPlayer(playerId);
	shared_ptr<GameSession> session = FindSession(playerId);
	if (!player || !session)
		return;

	// Find item in inventory and remove one quantity
	const auto& inv = player->GetInventory();
	uint64 instanceId = 0;
	for (const auto& inst : inv)
	{
		if (inst.itemId == itemId)
		{
			instanceId = inst.instanceId;
			break;
		}
	}

	if (instanceId == 0)
		return;   // Not in inventory

	// Get template for effect values
	const ItemTemplate* tmpl = ItemManager::Instance().GetTemplate(itemId);
	if (!tmpl)
		return;

	// Apply effect
	if (tmpl->hpRestore > 0)
	{
		player->Heal(tmpl->hpRestore);

		const auto& stat = player->GetStat();
		Broadcast(PacketHandler::Make_S_HP_CHANGE(
			playerId, false, stat.hp, stat.maxHp, 0, false));

		std::cout << "[GameRoom] Item used [PlayerId: " << playerId
			<< ", ItemId: " << itemId
			<< ", Heal: " << tmpl->hpRestore
			<< ", HP: " << stat.hp << "/" << stat.maxHp << "]" << std::endl;
	}

	// Remove one unit from inventory
	player->RemoveItem(instanceId);

	// Send updated inventory
	session->Send(PacketHandler::Make_S_INVENTORY_UPDATE(player->GetInventory()));
}

// ============================================================
//  HandleUseSkill
//  Validates and applies a skill effect.
// ============================================================
void GameRoom::HandleUseSkill(uint64 playerId, int32 skillId, uint64 targetId)
{
	shared_ptr<Player>      player  = FindPlayer(playerId);
	shared_ptr<GameSession> session = FindSession(playerId);
	if (!player || !session)
		return;

	if (player->IsDead())
		return;

	const SkillTemplate* skill = SkillManager::Instance().GetSkill(skillId);
	if (!skill)
	{
		std::cerr << "[GameRoom] Unknown skillId=" << skillId << std::endl;
		return;
	}

	// Check cooldown
	if (player->IsOnCooldown(skillId))
	{
		std::cout << "[GameRoom] Skill on cooldown [PlayerId: " << playerId
			<< ", SkillId: " << skillId << "]" << std::endl;
		return;
	}

	// Check and consume MP
	if (!player->UseMp(skill->mpCost))
	{
		std::cout << "[GameRoom] Not enough MP [PlayerId: " << playerId
			<< ", Need: " << skill->mpCost
			<< ", Have: " << player->GetStat().mp << "]" << std::endl;
		return;
	}

	// Start cooldown
	player->SetCooldown(skillId, skill->cooldown);

	// Send MP change to player
	{
		const auto& stat = player->GetStat();
		session->Send(PacketHandler::Make_S_MP_CHANGE(playerId, stat.mp, stat.maxMp));
	}

	int32 effectValue = 0;

	if (skill->type == SkillType::SelfHeal)
	{
		// Heal self
		player->Heal(skill->power);
		effectValue = skill->power;

		const auto& stat = player->GetStat();
		Broadcast(PacketHandler::Make_S_HP_CHANGE(
			playerId, false, stat.hp, stat.maxHp, 0, false));

		std::cout << "[GameRoom] SelfHeal skill [PlayerId: " << playerId
			<< ", SkillId: " << skillId << ", Heal: " << effectValue << "]" << std::endl;
	}
	else if (skill->type == SkillType::SingleDamage)
	{
		shared_ptr<Player>  targetPlayer  = FindPlayer(targetId);
		shared_ptr<Monster> targetMonster = FindMonster(targetId);

		if (targetPlayer && !targetPlayer->IsDead())
		{
			int32 rawDmg    = static_cast<int32>(player->GetStat().attack * skill->power / 100.f);
			int32 actualDmg = max(1, rawDmg - targetPlayer->GetStat().defense);
			targetPlayer->TakeDamage(actualDmg);
			effectValue = actualDmg;

			const auto& stat   = targetPlayer->GetStat();
			const bool  isDead = targetPlayer->IsDead();
			Broadcast(PacketHandler::Make_S_HP_CHANGE(
				targetId, false, stat.hp, stat.maxHp, actualDmg, isDead));

			if (isDead)
				targetPlayer->StartRespawnTimer();
		}
		else if (targetMonster && !targetMonster->IsDead())
		{
			int32 rawDmg    = static_cast<int32>(player->GetStat().attack * skill->power / 100.f);
			int32 actualDmg = max(1, rawDmg - targetMonster->GetStat().defense);
			targetMonster->TakeDamage(actualDmg);
			effectValue = actualDmg;

			const auto& mstat  = targetMonster->GetStat();
			const bool  isDead = targetMonster->IsDead();
			Broadcast(PacketHandler::Make_S_HP_CHANGE(
				targetId, true, mstat.hp, mstat.maxHp, actualDmg, isDead));

			if (isDead)
			{
				AwardExpAndLevelUp(playerId, mstat.exp);
				SpawnDrops(targetMonster->GetPosition(),
				           static_cast<int32>(targetMonster->GetMonsterType()));
			}
		}

		std::cout << "[GameRoom] SingleDamage skill [PlayerId: " << playerId
			<< ", SkillId: " << skillId << ", Target: " << targetId
			<< ", Dmg: " << effectValue << "]" << std::endl;
	}
	else if (skill->type == SkillType::AoeDamage)
	{
		// Hit all monsters within skill->range
		int32 totalDmg = 0;
		const Vector3& casterPos = player->GetPosition();

		for (auto& [mid, monster] : _monsters)
		{
			if (monster->IsDead())
				continue;

			float dist = casterPos.DistanceTo(monster->GetPosition());
			if (dist > skill->range)
				continue;

			int32 rawDmg    = static_cast<int32>(player->GetStat().attack * skill->power / 100.f);
			int32 actualDmg = max(1, rawDmg - monster->GetStat().defense);
			monster->TakeDamage(actualDmg);
			totalDmg += actualDmg;

			const auto& mstat  = monster->GetStat();
			const bool  isDead = monster->IsDead();
			Broadcast(PacketHandler::Make_S_HP_CHANGE(
				mid, true, mstat.hp, mstat.maxHp, actualDmg, isDead));

			if (isDead)
			{
				AwardExpAndLevelUp(playerId, mstat.exp);
				SpawnDrops(monster->GetPosition(), static_cast<int32>(monster->GetMonsterType()));
			}
		}

		effectValue = totalDmg;

		std::cout << "[GameRoom] AoeDamage skill [PlayerId: " << playerId
			<< ", SkillId: " << skillId << ", TotalDmg: " << effectValue << "]" << std::endl;
	}

	// Broadcast skill usage notification
	Broadcast(PacketHandler::Make_S_SKILL_USED(playerId, skillId, targetId, effectValue));
}

// ============================================================
//  HandleAcceptQuest
// ============================================================
void GameRoom::HandleAcceptQuest(uint64 playerId, int32 questId)
{
	auto player = FindPlayer(playerId);
	if (!player)
		return;

	auto session = FindSession(playerId);
	if (!session)
		return;

	const QuestTemplate* tmpl = QuestManager::Instance().GetQuest(questId);
	if (!tmpl)
	{
		session->Send(PacketHandler::Make_S_QUEST_ACCEPTED(false, questId, "Quest not found"));
		return;
	}

	if (!player->AcceptQuest(questId))
	{
		session->Send(PacketHandler::Make_S_QUEST_ACCEPTED(false, questId, "Quest already active or completed"));
		return;
	}

	// Persist immediately
	int64 accountId = player->GetAccountId();
	DBWorker::Instance().Post([accountId, questId]()
	{
		DBManager::Instance().SaveQuestProgress(accountId, questId, 0, false);
	});

	session->Send(PacketHandler::Make_S_QUEST_ACCEPTED(true, questId, "Quest accepted: " + tmpl->name));

	std::cout << "[GameRoom] Player " << playerId << " accepted quest " << questId << std::endl;
}

// ============================================================
//  HandleCompleteQuest
// ============================================================
void GameRoom::HandleCompleteQuest(uint64 playerId, int32 questId, int32 npcId)
{
	auto player = FindPlayer(playerId);
	if (!player)
		return;

	auto session = FindSession(playerId);
	if (!session)
		return;

	const QuestTemplate* tmpl = QuestManager::Instance().GetQuest(questId);
	if (!tmpl)
	{
		session->Send(PacketHandler::Make_S_QUEST_COMPLETE(false, questId, "", 0, 0, "Quest not found"));
		return;
	}

	PlayerQuestProgress* qp = player->FindQuestProgress(questId);
	if (!qp || !qp->done)
	{
		session->Send(PacketHandler::Make_S_QUEST_COMPLETE(false, questId, tmpl->name, 0, 0, "Quest not completed"));
		return;
	}

	// Grant rewards
	player->AddExp(tmpl->expReward);
	player->AddGold(tmpl->goldReward);
	bool leveledUp = player->TryLevelUp();

	// Notify
	session->Send(PacketHandler::Make_S_QUEST_COMPLETE(
		true, questId, tmpl->name, tmpl->expReward, tmpl->goldReward,
		"Quest complete! EXP+" + std::to_string(tmpl->expReward) +
		" Gold+" + std::to_string(tmpl->goldReward)));

	if (leveledUp)
	{
		const auto& stat = player->GetStat();
		Broadcast(PacketHandler::Make_S_LEVEL_UP(
			playerId, player->GetLevel(),
			stat.maxHp, stat.attack, stat.defense, stat.maxMp));
	}

	// Persist quest state + character
	int64 accountId = player->GetAccountId();
	auto  pCopy     = player;
	DBWorker::Instance().Post([accountId, questId, pCopy]()
	{
		DBManager::Instance().SaveQuestProgress(accountId, questId, pCopy->FindQuestProgress(questId) ? pCopy->FindQuestProgress(questId)->progress : 0, true);
		DBManager::Instance().SaveCharacter(pCopy);
	});

	std::cout << "[GameRoom] Player " << playerId << " completed quest " << questId << std::endl;
}

// ============================================================
//  HandleNpcInteract
// ============================================================
void GameRoom::HandleNpcInteract(uint64 playerId, int32 npcId)
{
	auto player = FindPlayer(playerId);
	if (!player)
		return;

	auto session = FindSession(playerId);
	if (!session)
		return;

	const NpcTemplate* npc = NpcManager::Instance().GetNpc(npcId);
	if (!npc)
		return;

	// Build shop item list for the response
	vector<pair<int32,int32>> shopItems;
	for (const auto& si : npc->shopItems)
		shopItems.push_back({ si.itemId, si.price });

	// Generate dialog text based on NPC type
	string dialog;
	if (npc->type == NpcType::QuestGiver && npc->questId != 0)
	{
		const QuestTemplate* tmpl = QuestManager::Instance().GetQuest(npc->questId);
		if (tmpl)
		{
			const PlayerQuestProgress* qp = player->FindQuestProgress(npc->questId);
			if (!qp)
				dialog = "I have a task for you: " + tmpl->description;
			else if (qp->done)
				dialog = "You've done it! Please collect your reward.";
			else
				dialog = "Keep going: " + tmpl->description;
		}
	}
	else if (npc->type == NpcType::ShopKeeper)
	{
		dialog = "Welcome! What can I get for you?";
	}

	session->Send(PacketHandler::Make_S_NPC_DIALOG(
		npcId, npc->name, dialog,
		(npc->type == NpcType::QuestGiver) ? npc->questId : 0,
		shopItems));
}

// ============================================================
//  HandleShopBuy
// ============================================================
void GameRoom::HandleShopBuy(uint64 playerId, int32 npcId, int32 itemId)
{
	auto player = FindPlayer(playerId);
	if (!player)
		return;

	auto session = FindSession(playerId);
	if (!session)
		return;

	const NpcTemplate* npc = NpcManager::Instance().GetNpc(npcId);
	if (!npc || npc->type != NpcType::ShopKeeper)
	{
		session->Send(PacketHandler::Make_S_SHOP_RESULT(false, "Not a shop", player->GetGold(), player->GetInventory()));
		return;
	}

	// Find item in shop catalogue
	const ShopItem* found = nullptr;
	for (const auto& si : npc->shopItems)
	{
		if (si.itemId == itemId)
		{
			found = &si;
			break;
		}
	}

	if (!found)
	{
		session->Send(PacketHandler::Make_S_SHOP_RESULT(false, "Item not available", player->GetGold(), player->GetInventory()));
		return;
	}

	if (!player->SpendGold(found->price))
	{
		session->Send(PacketHandler::Make_S_SHOP_RESULT(false, "Not enough gold", player->GetGold(), player->GetInventory()));
		return;
	}

	// Create item instance with a unique ID
	static atomic<uint64> sShopInstanceId{ 100000 };  // separate range from monster drops
	const ItemTemplate* itemTmpl = ItemManager::Instance().GetTemplate(itemId);
	if (itemTmpl)
	{
		ItemInstance inst;
		inst.instanceId = sShopInstanceId.fetch_add(1);
		inst.itemId     = itemId;
		inst.quantity   = 1;
		player->AddItem(inst);
	}

	session->Send(PacketHandler::Make_S_SHOP_RESULT(true, "Purchased!", player->GetGold(), player->GetInventory()));
}

// ============================================================
//  HandleGuildCreate
// ============================================================
void GameRoom::HandleGuildCreate(uint64 playerId, string guildName)
{
	auto player = FindPlayer(playerId);
	if (!player)
		return;

	auto session = FindSession(playerId);
	if (!session)
		return;

	auto guild = GuildManager::Instance().CreateGuild(
		playerId, player->GetName(), guildName);

	if (!guild)
	{
		session->Send(PacketHandler::Make_S_GUILD_RESULT(false, "Already in a guild or name taken", 0));
		return;
	}

	player->SetGuildId(guild->GetGuildId());

	// Persist to DB
	uint64 gid  = guild->GetGuildId();
	uint64 lid  = playerId;
	string name = guildName;
	DBWorker::Instance().Post([gid, name, lid, player]()
	{
		DBManager::Instance().SaveGuild(gid, name, lid);
		DBManager::Instance().SaveGuildMember(gid, lid, static_cast<int32>(GuildRank::Leader));
		DBManager::Instance().SaveCharacter(player);
	});

	session->Send(PacketHandler::Make_S_GUILD_RESULT(true, "Guild '" + guildName + "' created!", gid));
	std::cout << "[GameRoom] Player " << playerId << " created guild '" << guildName << "'" << std::endl;
}

// ============================================================
//  HandleGuildInvite
// ============================================================
void GameRoom::HandleGuildInvite(uint64 playerId, string targetName)
{
	auto inviter = FindPlayer(playerId);
	if (!inviter)
		return;

	// Inviter must be in a guild
	auto guild = GuildManager::Instance().FindGuildByPlayer(playerId);
	if (!guild)
		return;

	// Find target in this room
	shared_ptr<Player>  targetPlayer  = nullptr;
	shared_ptr<GameSession> targetSession = nullptr;
	for (auto& [pid, p] : _players)
	{
		if (p->GetName() == targetName)
		{
			targetPlayer  = p;
			targetSession = FindSession(pid);
			break;
		}
	}

	if (!targetPlayer || !targetSession)
		return;

	GuildPendingInvite invite;
	invite.guildId     = guild->GetGuildId();
	invite.inviterId   = playerId;
	invite.inviterName = inviter->GetName();
	GuildManager::Instance().AddPendingInvite(targetPlayer->GetPlayerId(), invite);

	targetSession->Send(PacketHandler::Make_S_GUILD_INVITE(
		guild->GetGuildId(), guild->GetName(),
		playerId, inviter->GetName()));
}

// ============================================================
//  HandleGuildRespond
// ============================================================
void GameRoom::HandleGuildRespond(uint64 playerId, bool accept)
{
	auto player = FindPlayer(playerId);
	if (!player)
		return;

	auto session = FindSession(playerId);
	if (!session)
		return;

	GuildPendingInvite invite;
	if (!GuildManager::Instance().GetPendingInvite(playerId, invite))
	{
		session->Send(PacketHandler::Make_S_GUILD_RESULT(false, "No pending guild invite", 0));
		return;
	}
	GuildManager::Instance().ClearPendingInvite(playerId);

	if (!accept)
	{
		session->Send(PacketHandler::Make_S_GUILD_RESULT(false, "Invite declined", 0));
		return;
	}

	if (!GuildManager::Instance().JoinGuild(playerId, player->GetName(), invite.guildId))
	{
		session->Send(PacketHandler::Make_S_GUILD_RESULT(false, "Could not join guild (full or already in one)", 0));
		return;
	}

	player->SetGuildId(invite.guildId);

	auto guild = GuildManager::Instance().FindGuild(invite.guildId);

	// Collect all member IDs for S_GUILD_UPDATE
	vector<uint64> memberIds;
	if (guild)
		for (const auto& m : guild->GetMembers())
			memberIds.push_back(m.playerId);

	// Notify all guild members in this room
	for (uint64 mid : memberIds)
	{
		auto ms = FindSession(mid);
		if (ms)
			ms->Send(PacketHandler::Make_S_GUILD_UPDATE(
				invite.guildId,
				guild ? guild->GetName() : "",
				memberIds,
				player->GetName() + " joined the guild!"));
	}

	// Persist
	uint64 gid = invite.guildId;
	uint64 pid = playerId;
	DBWorker::Instance().Post([gid, pid, player]()
	{
		DBManager::Instance().SaveGuildMember(gid, pid, static_cast<int32>(GuildRank::Member));
		DBManager::Instance().SaveCharacter(player);
	});
}

// ============================================================
//  HandleGuildLeave
// ============================================================
void GameRoom::HandleGuildLeave(uint64 playerId)
{
	auto player = FindPlayer(playerId);
	if (!player)
		return;

	uint64 guildId = GuildManager::Instance().LeaveGuild(playerId);
	if (guildId == 0)
		return;

	player->SetGuildId(0);

	auto guild = GuildManager::Instance().FindGuild(guildId);
	vector<uint64> remaining;
	if (guild)
		for (const auto& m : guild->GetMembers())
			remaining.push_back(m.playerId);

	// Notify remaining members
	for (uint64 mid : remaining)
	{
		auto ms = FindSession(mid);
		if (ms)
			ms->Send(PacketHandler::Make_S_GUILD_UPDATE(
				guildId,
				guild ? guild->GetName() : "",
				remaining,
				player->GetName() + " left the guild."));
	}

	// Persist
	uint64 gid = guildId;
	uint64 pid = playerId;
	DBWorker::Instance().Post([gid, pid, player]()
	{
		DBManager::Instance().RemoveGuildMember(gid, pid);
		DBManager::Instance().SaveCharacter(player);
	});
}

// ============================================================
//  HandleGetRanking
// ============================================================
void GameRoom::HandleGetRanking(uint64 playerId, int32 sortType, int32 count)
{
	auto session = FindSession(playerId);
	if (!session)
		return;

	if (count <= 0)
		count = 10;  // default top-10

	// Serve from cache (30 s TTL); cache rebuilds automatically on miss.
	vector<RankEntry> entries;
	if (sortType == 1)
		entries = RankingCache::Instance().GetTopByKills(count);
	else
		entries = RankingCache::Instance().GetTopByLevel(count);

	session->Send(PacketHandler::Make_S_RANKING_LIST(sortType, entries));
}

// ============================================================
//  Channel system (Tier 5)
// ============================================================

// HandleChannelList
//   Sends the current channel list (fetched from ChannelServerConnector)
//   to the requesting client.
void GameRoom::HandleChannelList(shared_ptr<GameSession> session)
{
    auto player = session->GetPlayer();
    if (!player) return;

    // Request the current server list from ChannelServer via Connector.
    // The connector stores the last known snapshot received from CS.
    // We build it from the ChannelServerConnector's cached data.
    // (In Tier 5 the CS pushes updates; for now we use the last heartbeat.)
    auto& connector = ChannelServerConnector::Instance();

    // Fetch the cached channel list from ChannelServerConnector.
    // The connector populates this cache by sending GS_LIST_REQUEST to CS
    // on startup and receiving CS_SERVER_LIST in response.
    // Also request a fresh update so the next query is up-to-date.
    connector.RequestServerList();

    auto cached = connector.GetCachedChannelList();
    vector<PacketHandler::ChannelEntry> channelList;
    channelList.reserve(cached.size());
    for (const auto& s : cached)
    {
        PacketHandler::ChannelEntry entry;
        entry.serverId       = s.serverId;
        entry.channelName    = s.channelName;
        entry.currentPlayers = s.currentPlayers;
        entry.maxPlayers     = s.maxPlayers;
        // available is computed automatically in Make_S_CHANNEL_LIST
        // as (currentPlayers < maxPlayers) — no field needed here
        channelList.push_back(entry);
    }

    session->Send(PacketHandler::Make_S_CHANNEL_LIST(channelList));

    LOG_INFO("GameRoom[" << _roomId << "] HandleChannelList sent to player "
             << player->GetPlayerId());
}

// HandleChannelMove
//   1. Serialize the player's character state to Redis.
//   2. Request a transfer token from ChannelServer.
//   3. Send S_CHANNEL_MOVE to client with IP/port/token of target GS.
//   4. Remove the player from this room (they will disconnect and reconnect).
void GameRoom::HandleChannelMove(shared_ptr<GameSession> session,
                                  uint32 targetServerId)
{
    auto player = session->GetPlayer();
    if (!player)
    {
        LOG_WARN("GameRoom::HandleChannelMove: session has no player");
        return;
    }

    uint64 playerId = player->GetPlayerId();

    LOG_INFO("GameRoom[" << _roomId << "] HandleChannelMove"
             << "  player=" << playerId
             << "  target=" << targetServerId);

    // Green console marker for screen recording
    {
        auto gsName = ServerConfig::Instance().GetString("server", "channel_name", "GS");
        std::cout << "\033[93m"   // bright yellow
                  << "+--------------------------------------------+\n"
                  << "| [*] CHANNEL MOVE OUT  <- [" << gsName << "]\n"
                  << "|     player=" << playerId
                  << "  name=" << player->GetName()
                  << "  -> serverID=" << targetServerId << "\n"
                  << "+--------------------------------------------+"
                  << "\033[0m" << std::endl;
    }

    // 1. Serialize character to Redis so GS-B can load without DB
    {
        std::string key = "player:" + std::to_string(playerId) + ":cache";

        // Build a simple JSON-like string (or use protobuf serialization)
        // For production use protobuf; here we use a lightweight format.
        std::ostringstream oss;
        oss << "{\"id\":" << playerId
            << ",\"name\":\"" << player->GetName() << "\""
            << ",\"x\":"      << player->GetPosition().x
            << ",\"y\":"      << player->GetPosition().y
            << ",\"z\":"      << player->GetPosition().z
            << ",\"hp\":"     << player->GetStat().hp
            << ",\"maxHp\":"  << player->GetStat().maxHp
            << ",\"mp\":"     << player->GetStat().mp
            << ",\"maxMp\":"  << player->GetStat().maxMp
            << ",\"level\":"  << player->GetLevel()
            << ",\"exp\":"    << player->GetExp()
            << ",\"gold\":"   << player->GetGold()
            << "}";

        GRedis->Set(key, oss.str(), /*ttlSeconds=*/60);
        LOG_INFO("GameRoom: player " << playerId << " serialised to Redis");
    }

    // 2. Request transfer token from ChannelServer
    //    The callback is invoked on the ChannelServerConnector::RecvLoop thread.
    //    IMPORTANT: PacketHandler::Make_*() calls GSendBufferManager->Open() which uses
    //    thread-local LSendBufferChunk and must run on a Boost.Asio io_context thread.
    //    We use PostToStrand() to marshal the send back to the session's strand.
    auto sessionRef = session;  // capture for lambda

    ChannelServerConnector::Instance().RequestChannelMove(
        playerId,
        targetServerId,
        [this, sessionRef, playerId](const MoveRequestResult& result)
        {
            // ── Post back to the session's Boost.Asio strand ──────────────────
            // This ensures Make_S_CHANNEL_MOVE and Send run on the io_context
            // thread, avoiding heap corruption from the custom memory pool being
            // accessed outside of io_context threads.
            sessionRef->PostToStrand([this, sessionRef, playerId, result]()
            {
                if (!result.success)
                {
                    LOG_WARN("GameRoom: channel move denied for player "
                             << playerId << "  msg=" << result.message);
                    sessionRef->Send(PacketHandler::Make_S_CHANNEL_MOVE(
                        false, "", 0, "", result.message));
                    return;
                }

                LOG_INFO("GameRoom: channel move approved for player " << playerId
                         << "  target=" << result.targetIp << ":" << result.targetPort);

                // 3. Send S_CHANNEL_MOVE to client (now on io_context strand)
                sessionRef->Send(PacketHandler::Make_S_CHANNEL_MOVE(
                    true,
                    result.targetIp,
                    result.targetPort,
                    result.token,
                    "Channel move approved. Reconnect to target server."));

                // 4. Remove player from this room
                DoAsync(&GameRoom::LeaveRoom, playerId);
            });
        });
}
