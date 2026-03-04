#include "pch.h"
#include "GameObject.h"
#include "SpatialGrid.h"

atomic<uint64> GameObject::s_idGenerator = 1;

GameObject::GameObject(GameObjectType type)
	: _objectType(type)
{
	_objectId = s_idGenerator.fetch_add(1);
}

GameObject::~GameObject()
{
}

void GameObject::SetPosition(const Vector3& pos)
{
	Vector3 oldPos = _position;
	_position = pos;

	if (GSpatialGrid)
	{
		GSpatialGrid->Update(shared_from_this(), oldPos);
	}
}

void GameObject::SetPosition(float x, float y, float z)
{
	SetPosition(Vector3(x, y, z));
}

void GameObject::Update(float deltaTime)
{
}
