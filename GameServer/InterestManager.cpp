#include "pch.h"
#include "InterestManager.h"
#include "Player.h"
#include "SpatialGrid.h"
#include "GameSession.h"
#include "GameSessionManager.h"

InterestManager* GInterestManager = nullptr;

InterestManager::InterestManager(float viewDistance)
	: _viewDistance(viewDistance)
{
}

InterestManager::~InterestManager()
{
	Clear();
}

void InterestManager::UpdateInterest(shared_ptr<Player> player)
{
	if (!player)
		return;

	if (!GSpatialGrid)
		return;

	set<shared_ptr<GameObject>> oldVisible;
	set<shared_ptr<GameObject>> newVisible;

	{
		READ_LOCK;
		auto it = _visibleObjects.find(player);
		if (it != _visibleObjects.end())
		{
			oldVisible = it->second;
		}
	}

	vector<shared_ptr<GameObject>> nearbyObjects;
	GSpatialGrid->GetObjectsInRange(player->GetPosition(), _viewDistance, nearbyObjects);

	for (auto& obj : nearbyObjects)
	{
		if (obj == static_pointer_cast<GameObject>(player))
			continue;

		newVisible.insert(obj);
	}

	vector<AOIEvent> events;
	ProcessEvents(player, oldVisible, newVisible, events);

	{
		WRITE_LOCK;
		_visibleObjects[player] = newVisible;
	}

	for (auto& event : events)
	{
		switch (event.type)
		{
		case AOIEventType::Enter:
			OnEnterView(player, event.obj);
			break;
		case AOIEventType::Leave:
			OnLeaveView(player, event.obj);
			break;
		case AOIEventType::Move:
			OnMoveInView(player, event.obj);
			break;
		}
	}
}

void InterestManager::GetVisibleObjects(shared_ptr<Player> player, vector<shared_ptr<GameObject>>& out)
{
	if (!player)
		return;

	READ_LOCK;

	auto it = _visibleObjects.find(player);
	if (it == _visibleObjects.end())
		return;

	for (auto& obj : it->second)
	{
		out.push_back(obj);
	}
}

int32 InterestManager::GetVisibleCount(shared_ptr<Player> player)
{
	if (!player)
		return 0;

	READ_LOCK;

	auto it = _visibleObjects.find(player);
	if (it == _visibleObjects.end())
		return 0;

	return static_cast<int32>(it->second.size());
}

void InterestManager::Clear()
{
	WRITE_LOCK;
	_visibleObjects.clear();
}

void InterestManager::ClearPlayer(shared_ptr<Player> player)
{
	if (!player)
		return;

	WRITE_LOCK;
	_visibleObjects.erase(player);
}

void InterestManager::ProcessEvents(shared_ptr<Player> player,
	const set<shared_ptr<GameObject>>& oldVisible,
	const set<shared_ptr<GameObject>>& newVisible,
	vector<AOIEvent>& events)
{
	for (auto& obj : newVisible)
	{
		if (oldVisible.find(obj) == oldVisible.end())
		{
			AOIEvent event;
			event.type = AOIEventType::Enter;
			event.obj = obj;
			event.position = obj->GetPosition();
			events.push_back(event);
		}
		else
		{
			AOIEvent event;
			event.type = AOIEventType::Move;
			event.obj = obj;
			event.position = obj->GetPosition();
			events.push_back(event);
		}
	}

	for (auto& obj : oldVisible)
	{
		if (newVisible.find(obj) == newVisible.end())
		{
			AOIEvent event;
			event.type = AOIEventType::Leave;
			event.obj = obj;
			event.position = obj->GetPosition();
			events.push_back(event);
		}
	}
}

void InterestManager::OnEnterView(shared_ptr<Player> player, shared_ptr<GameObject> obj)
{
	if (obj->GetObjectType() != GameObjectType::Player)
		return;

	shared_ptr<Player> targetPlayer = static_pointer_cast<Player>(obj);

	auto session = GGameSessionManager->Find(player->GetPlayerId());
	if (!session)
		return;

	PKT_S_ENTER_GAME pkt;
	pkt.header.size = sizeof(PKT_S_ENTER_GAME);
	pkt.header.id = ID_S_ENTER_GAME;
	pkt.playerId = targetPlayer->GetPlayerId();
	pkt.posX = targetPlayer->GetPosition().x;
	pkt.posY = targetPlayer->GetPosition().y;
	pkt.posZ = targetPlayer->GetPosition().z;

	SendBufferRef sendBuffer = GSendBufferManager->Open(sizeof(pkt));
	memcpy(sendBuffer->Buffer(), &pkt, sizeof(pkt));
	sendBuffer->Close(sizeof(pkt));

	session->Send(sendBuffer);
}

void InterestManager::OnLeaveView(shared_ptr<Player> player, shared_ptr<GameObject> obj)
{
	if (obj->GetObjectType() != GameObjectType::Player)
		return;

	shared_ptr<Player> targetPlayer = static_pointer_cast<Player>(obj);

	auto session = GGameSessionManager->Find(player->GetPlayerId());
	if (!session)
		return;

	PKT_S_LEAVE_GAME pkt;
	pkt.header.size = sizeof(PKT_S_LEAVE_GAME);
	pkt.header.id = ID_S_LEAVE_GAME;
	pkt.playerId = targetPlayer->GetPlayerId();

	SendBufferRef sendBuffer = GSendBufferManager->Open(sizeof(pkt));
	memcpy(sendBuffer->Buffer(), &pkt, sizeof(pkt));
	sendBuffer->Close(sizeof(pkt));

	session->Send(sendBuffer);
}

void InterestManager::OnMoveInView(shared_ptr<Player> player, shared_ptr<GameObject> obj)
{
}
