#pragma once

struct Vector3
{
	float x = 0.0f;
	float y = 0.0f;
	float z = 0.0f;

	Vector3() = default;
	Vector3(float x, float y, float z) : x(x), y(y), z(z) {}

	float DistanceTo(const Vector3& other) const
	{
		float dx = x - other.x;
		float dy = y - other.y;
		float dz = z - other.z;
		return sqrt(dx * dx + dy * dy + dz * dz);
	}

	Vector3 operator+(const Vector3& other) const
	{
		return Vector3(x + other.x, y + other.y, z + other.z);
	}

	Vector3 operator-(const Vector3& other) const
	{
		return Vector3(x - other.x, y - other.y, z - other.z);
	}
};

enum class GameObjectType : uint8
{
	None = 0,
	Player = 1,
	Monster = 2,
	NPC = 3,
	Item = 4,
	Projectile = 5,
};

class GameObject : public enable_shared_from_this<GameObject>
{
public:
	GameObject(GameObjectType type);
	virtual ~GameObject();

	uint64 GetObjectId() const { return _objectId; }
	GameObjectType GetObjectType() const { return _objectType; }

	const Vector3& GetPosition() const { return _position; }
	void SetPosition(const Vector3& pos);
	void SetPosition(float x, float y, float z);

	virtual void Update(float deltaTime);

protected:
	uint64 _objectId = 0;
	GameObjectType _objectType = GameObjectType::None;
	Vector3 _position;
	
	static atomic<uint64> s_idGenerator;
};
