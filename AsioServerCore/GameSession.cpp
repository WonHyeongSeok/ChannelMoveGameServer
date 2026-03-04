#include "pch.h"
#include "GameSession.h"
#include "GameSessionManager.h"
#include "PacketHandler.h"
#include "Protocol.h"

GameSession::~GameSession()
{
	std::cout << "[GameSession] Destroyed" << std::endl;
}

void GameSession::OnConnected()
{
	std::cout << "[GameSession] Connected [ID: " << GetSessionId() << "]" << std::endl;
}

void GameSession::OnDisconnected()
{
	std::cout << "[GameSession] Disconnected [ID: " << GetSessionId() << "]" << std::endl;

	if (_loggedIn && _playerId > 0)
	{
		// 다른 플레이어들에게 퇴장 알림
		GGameSessionManager->Broadcast(nullptr, [this](shared_ptr<GameSession> session) {
			session->SendPlayerLeave(_playerId);
		});
		
		GGameSessionManager->Remove(static_pointer_cast<GameSession>(shared_from_this()));
	}
}

void GameSession::OnSend(int32 len)
{
	// 전송 완료
}

void GameSession::OnRecvPacket(BYTE* buffer, int32 len)
{
	// PacketHandler로 위임
	PacketHandler::HandlePacket(static_pointer_cast<GameSession>(shared_from_this()), buffer, len);
}

// ========== 패킷 핸들러 구현 ==========

void GameSession::HandleLogin(const char* name)
{
	if (_loggedIn)
	{
		std::cerr << "[WARNING] Already logged in" << std::endl;
		return;
	}

	// 이름 복사
	::memcpy(_playerName, name, sizeof(_playerName) - 1);
	_playerName[sizeof(_playerName) - 1] = '\0';

	// 플레이어 ID 생성
	_playerId = GetSessionId();

	// 초기 위치
	_x = 0.0f;
	_y = 0.0f;
	_z = 0.0f;

	_loggedIn = true;

	std::cout << "[GameSession] Login success [Name: " << _playerName << ", ID: " << _playerId << "]" << std::endl;

	// 로그인 성공 응답
	SendLoginOK(_playerId);

	// 스탯 전송
	SendPlayerStat(_hp, _maxHp, _mp, _maxMp, _attack, _defense, _level, _exp);

	// 세션 매니저에 추가
	GGameSessionManager->Add(static_pointer_cast<GameSession>(shared_from_this()));

	// 다른 플레이어들에게 입장 알림
	GGameSessionManager->Broadcast(nullptr, [this](shared_ptr<GameSession> session) {
		session->SendPlayerEnter(_playerId, _playerName, _x, _y, _z);
	});
}

void GameSession::HandleMove(float x, float y, float z)
{
	if (!_loggedIn)
	{
		std::cerr << "[WARNING] Not logged in" << std::endl;
		return;
	}

	// 위치 업데이트
	_x = x;
	_y = y;
	_z = z;

	std::cout << "[GameSession] Move [Player: " << _playerId << ", Pos: (" << _x << ", " << _y << ", " << _z << ")]" << std::endl;

	// 모든 플레이어에게 브로드캐스트
	GGameSessionManager->Broadcast(nullptr, [this](shared_ptr<GameSession> session) {
		session->SendMove(_playerId, _x, _y, _z);
	});
}

void GameSession::HandleAttack(uint64 targetId, int32 damage)
{
	if (!_loggedIn)
	{
		std::cerr << "[WARNING] Not logged in" << std::endl;
		return;
	}

	std::cout << "[GameSession] Attack [Attacker: " << _playerId << ", Target: " << targetId << ", Damage: " << damage << "]" << std::endl;

	// 모든 플레이어에게 브로드캐스트
	GGameSessionManager->Broadcast(nullptr, [this, targetId, damage](shared_ptr<GameSession> session) {
		session->SendAttack(_playerId, targetId, damage);
	});
}

void GameSession::HandleChat(const char* message)
{
	if (!_loggedIn)
	{
		std::cerr << "[WARNING] Not logged in" << std::endl;
		return;
	}

	std::cout << "[GameSession] Chat [Player: " << _playerName << ", Message: " << message << "]" << std::endl;

	// 모든 플레이어에게 브로드캐스트
	GGameSessionManager->Broadcast(nullptr, [this, message](shared_ptr<GameSession> session) {
		session->SendChat(_playerId, _playerName, message);
	});
}

// ========== 전송 헬퍼 구현 ==========

void GameSession::SendLoginOK(uint64 playerId)
{
	PKT_S_LOGIN_DATA packet;
	packet.header.size = sizeof(PKT_S_LOGIN_DATA);
	packet.header.id = PKT_S_LOGIN;
	packet.playerId = playerId;
	packet.success = true;
	::strcpy_s(packet.message, "Login Success!");

	SendBufferRef sendBuffer = MakePacket(packet);
	Send(sendBuffer);
}

void GameSession::SendLoginFail(const char* reason)
{
	PKT_S_LOGIN_DATA packet;
	packet.header.size = sizeof(PKT_S_LOGIN_DATA);
	packet.header.id = PKT_S_LOGIN;
	packet.playerId = 0;
	packet.success = false;
	::strcpy_s(packet.message, reason);

	SendBufferRef sendBuffer = MakePacket(packet);
	Send(sendBuffer);
}

void GameSession::SendMove(uint64 playerId, float x, float y, float z)
{
	PKT_S_MOVE_DATA packet;
	packet.header.size = sizeof(PKT_S_MOVE_DATA);
	packet.header.id = PKT_S_MOVE;
	packet.playerId = playerId;
	packet.x = x;
	packet.y = y;
	packet.z = z;

	SendBufferRef sendBuffer = MakePacket(packet);
	Send(sendBuffer);
}

void GameSession::SendAttack(uint64 attackerId, uint64 targetId, int32 damage)
{
	PKT_S_ATTACK_DATA packet;
	packet.header.size = sizeof(PKT_S_ATTACK_DATA);
	packet.header.id = PKT_S_ATTACK;
	packet.attackerId = attackerId;
	packet.targetId = targetId;
	packet.damage = damage;

	SendBufferRef sendBuffer = MakePacket(packet);
	Send(sendBuffer);
}

void GameSession::SendChat(uint64 playerId, const char* playerName, const char* message)
{
	PKT_S_CHAT_DATA packet;
	packet.header.size = sizeof(PKT_S_CHAT_DATA);
	packet.header.id = PKT_S_CHAT;
	packet.playerId = playerId;
	::strcpy_s(packet.playerName, playerName);
	::strcpy_s(packet.message, message);

	SendBufferRef sendBuffer = MakePacket(packet);
	Send(sendBuffer);
}

void GameSession::SendPlayerEnter(uint64 playerId, const char* playerName, float x, float y, float z)
{
	PKT_S_PLAYER_ENTER_DATA packet;
	packet.header.size = sizeof(PKT_S_PLAYER_ENTER_DATA);
	packet.header.id = PKT_S_PLAYER_ENTER;
	packet.playerId = playerId;
	::strcpy_s(packet.playerName, playerName);
	packet.x = x;
	packet.y = y;
	packet.z = z;

	SendBufferRef sendBuffer = MakePacket(packet);
	Send(sendBuffer);
}

void GameSession::SendPlayerLeave(uint64 playerId)
{
	PKT_S_PLAYER_LEAVE_DATA packet;
	packet.header.size = sizeof(PKT_S_PLAYER_LEAVE_DATA);
	packet.header.id = PKT_S_PLAYER_LEAVE;
	packet.playerId = playerId;

	SendBufferRef sendBuffer = MakePacket(packet);
	Send(sendBuffer);
}

void GameSession::SendPlayerStat(int32 hp, int32 maxHp, int32 mp, int32 maxMp, int32 attack, int32 defense, int32 level, int32 exp)
{
	PKT_S_PLAYER_STAT_DATA packet;
	packet.header.size = sizeof(PKT_S_PLAYER_STAT_DATA);
	packet.header.id = PKT_S_PLAYER_STAT;
	packet.hp = hp;
	packet.maxHp = maxHp;
	packet.mp = mp;
	packet.maxMp = maxMp;
	packet.attack = attack;
	packet.defense = defense;
	packet.level = level;
	packet.exp = exp;

	SendBufferRef sendBuffer = MakePacket(packet);
	Send(sendBuffer);
}
