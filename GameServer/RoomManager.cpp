#include "pch.h"
#include "RoomManager.h"

RoomManager* GRoomManager = nullptr;

shared_ptr<GameRoom> RoomManager::GetOrCreateRoom(int32 roomId)
{
	WRITE_LOCK;

	auto it = _rooms.find(roomId);
	if (it != _rooms.end())
	{
		return it->second;
	}

	shared_ptr<GameRoom> room = make_shared<GameRoom>(roomId);
	_rooms[roomId] = room;

	std::cout << "[RoomManager] Room created [RoomId: " << roomId << "]" << std::endl;

	return room;
}

shared_ptr<GameRoom> RoomManager::FindRoom(int32 roomId)
{
	READ_LOCK;

	auto it = _rooms.find(roomId);
	if (it == _rooms.end())
		return nullptr;

	return it->second;
}

void RoomManager::DestroyRoom(int32 roomId)
{
	WRITE_LOCK;

	auto it = _rooms.find(roomId);
	if (it == _rooms.end())
		return;

	std::cout << "[RoomManager] Room destroyed [RoomId: " << roomId << "]" << std::endl;

	_rooms.erase(it);
}

void RoomManager::Update(float deltaTime)
{
	READ_LOCK;

	for (auto& pair : _rooms)
	{
		shared_ptr<GameRoom> room = pair.second;
		room->DoAsync(&GameRoom::Update, deltaTime);
	}
}

int32 RoomManager::GetRoomCount()
{
	READ_LOCK;
	return static_cast<int32>(_rooms.size());
}

int32 RoomManager::GetTotalPlayerCount()
{
	READ_LOCK;

	int32 totalPlayers = 0;
	for (auto& pair : _rooms)
	{
		totalPlayers += pair.second->GetPlayerCount();
	}

	return totalPlayers;
}
