#include "pch.h"
#include "GameSessionManager.h"
#include "GameSession.h"

GameSessionManager* GGameSessionManager = nullptr;

void GameSessionManager::Add(shared_ptr<GameSession> session)
{
	WRITE_LOCK;
	_sessions.insert(session);

	if (session->GetPlayer())
	{
		uint64 playerId = session->GetPlayer()->GetPlayerId();
		_playerIdToSession[playerId] = session;
	}
}

void GameSessionManager::Remove(shared_ptr<GameSession> session)
{
	WRITE_LOCK;
	if (session->GetPlayer())
	{
		uint64 playerId = session->GetPlayer()->GetPlayerId();
		_playerIdToSession.erase(playerId);
	}

	_sessions.erase(session);
}

void GameSessionManager::Broadcast(shared_ptr<GameSession> exceptSession, function<void(shared_ptr<GameSession>)> action)
{
	READ_LOCK;

	for (auto& session : _sessions)
	{
		if (session == exceptSession)
			continue;

		action(session);
	}
}

shared_ptr<GameSession> GameSessionManager::Find(uint64 playerId)
{
	READ_LOCK;

	auto it = _playerIdToSession.find(playerId);
	if (it == _playerIdToSession.end())
		return nullptr;

	return it->second;
}

int32 GameSessionManager::GetSessionCount()
{
	READ_LOCK;
	return static_cast<int32>(_sessions.size());
}

void GameSessionManager::DisconnectAll(const std::string& reason)
{
	// Take a snapshot first, then call Disconnect outside the lock.
	// The Disconnect → OnDisconnected → Remove chain may re-acquire the same
	// lock, so holding it while calling Disconnect would cause a deadlock.
	vector<shared_ptr<GameSession>> snapshot;
	{
		READ_LOCK;
		snapshot.assign(_sessions.begin(), _sessions.end());
	}

	std::cout << "[SessionManager] Disconnecting " << snapshot.size()
	          << " session(s): " << reason << std::endl;

	for (auto& session : snapshot)
		session->Disconnect(reason.c_str());
}
