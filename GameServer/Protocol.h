#pragma once
#include "PacketProtocol.h"

enum PacketID : uint16
{
	ID_C_LOGIN = 1,
	ID_C_MOVE = 3,
	ID_C_ATTACK = 5,
	ID_C_CHAT = 7,

	ID_S_LOGIN = 2,
	ID_S_MOVE = 4,
	ID_S_ATTACK = 6,
	ID_S_CHAT = 8,

	ID_S_ENTER_GAME = 10,
	ID_S_LEAVE_GAME = 11,
};

#pragma pack(push, 1)

struct PKT_C_LOGIN
{
	PacketHeader header;
	char name[20];
};

struct PKT_S_LOGIN
{
	PacketHeader header;
	uint64 playerId;
	bool success;
};

struct PKT_C_MOVE
{
	PacketHeader header;
	float x;
	float y;
	float z;
};

struct PKT_S_MOVE
{
	PacketHeader header;
	uint64 playerId;
	float x;
	float y;
	float z;
};

struct PKT_C_ATTACK
{
	PacketHeader header;
	uint64 targetId;
};

struct PKT_S_ATTACK
{
	PacketHeader header;
	uint64 attackerId;
	uint64 targetId;
};

struct PKT_C_CHAT
{
	PacketHeader header;
	char message[100];
};

struct PKT_S_CHAT
{
	PacketHeader header;
	uint64 playerId;
	char playerName[20];
	char message[100];
};

struct PKT_S_ENTER_GAME
{
	PacketHeader header;
	uint64 playerId;
	float posX;
	float posY;
	float posZ;
};

struct PKT_S_LEAVE_GAME
{
	PacketHeader header;
	uint64 playerId;
};

#pragma pack(pop)
