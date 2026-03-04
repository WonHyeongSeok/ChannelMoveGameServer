#pragma once

class GameSession;

/*-----------------------
	GameSessionManager
------------------------*/

class GameSessionManager
{
public:
	GameSessionManager() = default;
	~GameSessionManager() = default;

	void Add(shared_ptr<GameSession> session);
	void Remove(shared_ptr<GameSession> session);
	void Broadcast(shared_ptr<GameSession> exceptSession, function<void(shared_ptr<GameSession>)> action);
	shared_ptr<GameSession> Find(uint64 playerId);
	int32 GetSessionCount();

	void DisconnectAll(const std::string& reason = "Server shutdown");

private:
	USE_LOCK;
	set<shared_ptr<GameSession>> _sessions;
	unordered_map<uint64, shared_ptr<GameSession>> _playerIdToSession;
};

extern GameSessionManager* GGameSessionManager;
