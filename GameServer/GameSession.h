#pragma once
#include "PacketSession.h"
#include "Player.h"

class GameRoom;

class GameSession : public PacketSession
{
public:
	GameSession(boost::asio::io_context& io_context);
	virtual ~GameSession();

	virtual void OnConnected() override;
	virtual void OnDisconnected() override;
	virtual void OnSend(int32 len) override;

	virtual void OnRecvPacket(BYTE* buffer, int32 len) override;

	// ---- Core handlers ----
	void HandleLogin(const char* name, const char* token = "");
	void HandleMove(float x, float y, float z);
	void HandleAttack(uint64 targetId);
	void HandleChat(const char* message, int32 channel = 0, const char* targetName = "");
	void HandleZoneTransfer(int32 targetZoneId);

	// ---- Party handlers ----
	void HandlePartyInvite (const char* targetName);
	void HandlePartyRespond(bool accept);
	void HandlePartyLeave  ();

	// ---- Item handlers ----
	void HandlePickupItem(uint64 dropId);
	void HandleUseItem   (int32 itemId);

	// ---- Skill handler ----
	void HandleUseSkill(int32 skillId, uint64 targetId);

	// ---- Quest handlers ----
	void HandleAcceptQuest (int32 questId);
	void HandleCompleteQuest(int32 questId, int32 npcId);

	// ---- NPC / Shop handlers ----
	void HandleNpcInteract(int32 npcId);
	void HandleShopBuy    (int32 npcId, int32 itemId);

	// ---- Guild handlers ----
	void HandleGuildCreate (const string& guildName);
	void HandleGuildInvite (const string& targetName);
	void HandleGuildRespond(bool accept);
	void HandleGuildLeave  ();

	// ---- Ranking handler ----
	void HandleGetRanking(int32 sortType, int32 count);

	// ---- Accessors ----
	shared_ptr<Player>   GetPlayer() { return _player; }
	shared_ptr<GameRoom> GetRoom()   { return _room.lock(); }
	void SetRoom(shared_ptr<GameRoom> room) { _room = room; }

private:
	bool               _loggedIn = false;
	shared_ptr<Player> _player;
	weak_ptr<GameRoom> _room;
};
