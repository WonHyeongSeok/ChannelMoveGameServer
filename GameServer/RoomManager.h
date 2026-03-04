#pragma once
#include "GameRoom.h"

class RoomManager
{
public:
	RoomManager() = default;
	~RoomManager() = default;

	shared_ptr<GameRoom> GetOrCreateRoom(int32 roomId);
	shared_ptr<GameRoom> FindRoom(int32 roomId);
	void DestroyRoom(int32 roomId);
	
	void Update(float deltaTime);
	
	int32 GetRoomCount();
	int32 GetTotalPlayerCount();

private:
	USE_LOCK;
	unordered_map<int32, shared_ptr<GameRoom>> _rooms;
};

extern RoomManager* GRoomManager;
