#pragma once
#include "GameObject.h"

class Player;

enum class AOIEventType : uint8
{
	Enter = 1,
	Leave = 2,
	Move = 3,
};

struct AOIEvent
{
	AOIEventType type;
	shared_ptr<GameObject> obj;
	Vector3 position;
};

class InterestManager
{
public:
	InterestManager(float viewDistance = 500.0f);
	~InterestManager();

	void UpdateInterest(shared_ptr<Player> player);
	
	void GetVisibleObjects(shared_ptr<Player> player, vector<shared_ptr<GameObject>>& out);
	int32 GetVisibleCount(shared_ptr<Player> player);

	void Clear();
	void ClearPlayer(shared_ptr<Player> player);

private:
	void ProcessEvents(shared_ptr<Player> player, 
		const set<shared_ptr<GameObject>>& oldVisible,
		const set<shared_ptr<GameObject>>& newVisible,
		vector<AOIEvent>& events);

	void OnEnterView(shared_ptr<Player> player, shared_ptr<GameObject> obj);
	void OnLeaveView(shared_ptr<Player> player, shared_ptr<GameObject> obj);
	void OnMoveInView(shared_ptr<Player> player, shared_ptr<GameObject> obj);

private:
	float _viewDistance;
	unordered_map<shared_ptr<Player>, set<shared_ptr<GameObject>>> _visibleObjects;
	USE_LOCK;
};

extern InterestManager* GInterestManager;
