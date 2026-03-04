#pragma once
#include <unordered_map>
#include <set>
#include "GameObject.h"

struct GridCell
{
	int32 x;
	int32 y;

	GridCell() : x(0), y(0) {}
	GridCell(int32 x, int32 y) : x(x), y(y) {}

	bool operator==(const GridCell& other) const
	{
		return x == other.x && y == other.y;
	}

	bool operator!=(const GridCell& other) const
	{
		return !(*this == other);
	}
};

namespace std
{
	template<>
	struct hash<GridCell>
	{
		size_t operator()(const GridCell& cell) const
		{
			return hash<int32>()(cell.x) ^ (hash<int32>()(cell.y) << 1);
		}
	};
}

class SpatialGrid
{
public:
	SpatialGrid(float cellSize = 100.0f);
	~SpatialGrid();

	void Add(shared_ptr<GameObject> obj);
	void Remove(shared_ptr<GameObject> obj);
	void Update(shared_ptr<GameObject> obj, const Vector3& oldPos);

	void GetObjectsInRange(const Vector3& center, float radius, vector<shared_ptr<GameObject>>& out);
	void GetObjectsInCell(const GridCell& cell, vector<shared_ptr<GameObject>>& out);
	int32 GetTotalObjectCount() const;

	void Clear();

	GridCell GetCell(const Vector3& pos) const;

private:
	void GetCellsInRadius(const Vector3& center, float radius, vector<GridCell>& out);

private:
	float _cellSize;
	unordered_map<GridCell, set<shared_ptr<GameObject>>> _grid;
	unordered_map<shared_ptr<GameObject>, GridCell> _objectToCell;
	USE_LOCK;
};

extern SpatialGrid* GSpatialGrid;
