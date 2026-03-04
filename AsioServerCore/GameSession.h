#pragma once
#include "PacketSession.h"

class GameSession : public PacketSession
{
public:
	// io_context만 받는 생성자
	GameSession(boost::asio::io_context& io_context)
		: PacketSession(io_context)
	{
	}

	virtual ~GameSession();

	// BaseSession 오버라이드
	virtual void OnConnected() override;
	virtual void OnDisconnected() override;
	virtual void OnSend(int32 len) override;

	// PacketSession 오버라이드
	virtual void OnRecvPacket(BYTE* buffer, int32 len) override;

public:
	// 패킷 핸들러들 (PacketHandler에서 호출)
	void HandleLogin(const char* name);
	void HandleMove(float x, float y, float z);
	void HandleAttack(uint64 targetId, int32 damage);
	void HandleChat(const char* message);

	// 전송 헬퍼들
	void SendLoginOK(uint64 playerId);
	void SendLoginFail(const char* reason);
	void SendMove(uint64 playerId, float x, float y, float z);
	void SendAttack(uint64 attackerId, uint64 targetId, int32 damage);
	void SendChat(uint64 playerId, const char* playerName, const char* message);
	void SendPlayerEnter(uint64 playerId, const char* playerName, float x, float y, float z);
	void SendPlayerLeave(uint64 playerId);
	void SendPlayerStat(int32 hp, int32 maxHp, int32 mp, int32 maxMp, int32 attack, int32 defense, int32 level, int32 exp);

private:
	uint64 _playerId = 0;
	char _playerName[20] = {};
	float _x = 0.0f;
	float _y = 0.0f;
	float _z = 0.0f;
	bool _loggedIn = false;

	// 스탯
	int32 _hp = 100;
	int32 _maxHp = 100;
	int32 _mp = 50;
	int32 _maxMp = 50;
	int32 _attack = 10;
	int32 _defense = 5;
	int32 _level = 1;
	int32 _exp = 0;
};
