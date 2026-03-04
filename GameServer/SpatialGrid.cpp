#include "pch.h"
#include "SpatialGrid.h"

SpatialGrid* GSpatialGrid = nullptr;

SpatialGrid::SpatialGrid(float cellSize)
	: _cellSize(cellSize)
{
}

SpatialGrid::~SpatialGrid()
{
	Clear();
}

void SpatialGrid::Add(shared_ptr<GameObject> obj)
{
	if (!obj)
		return;

	WRITE_LOCK;

	GridCell cell = GetCell(obj->GetPosition());

	_grid[cell].insert(obj);
	_objectToCell[obj] = cell;
}

void SpatialGrid::Remove(shared_ptr<GameObject> obj)
{
	if (!obj)
		return;

	WRITE_LOCK;

	auto it = _objectToCell.find(obj);
	if (it == _objectToCell.end())
		return;

	GridCell cell = it->second;

	auto gridIt = _grid.find(cell);
	if (gridIt != _grid.end())
	{
		gridIt->second.erase(obj);

		if (gridIt->second.empty())
		{
			_grid.erase(gridIt);
		}
	}

	_objectToCell.erase(it);
}

void SpatialGrid::Update(shared_ptr<GameObject> obj, const Vector3& oldPos)
{
	if (!obj)
		return;

	GridCell oldCell = GetCell(oldPos);
	GridCell newCell = GetCell(obj->GetPosition());

	if (oldCell == newCell)
		return;

	WRITE_LOCK;

	auto it = _objectToCell.find(obj);
	if (it == _objectToCell.end())
	{
		Add(obj);
		return;
	}

	auto oldGridIt = _grid.find(oldCell);
	if (oldGridIt != _grid.end())
	{
		oldGridIt->second.erase(obj);

		if (oldGridIt->second.empty())
		{
			_grid.erase(oldGridIt);
		}
	}

	_grid[newCell].insert(obj);
	_objectToCell[obj] = newCell;
}

void SpatialGrid::GetObjectsInRange(const Vector3& center, float radius, vector<shared_ptr<GameObject>>& out)
{
	READ_LOCK;

	vector<GridCell> cells;
	GetCellsInRadius(center, radius, cells);

	for (const GridCell& cell : cells)
	{
		auto it = _grid.find(cell);
		if (it == _grid.end())
			continue;

		for (const auto& obj : it->second)
		{
			float distance = obj->GetPosition().DistanceTo(center);
			if (distance <= radius)
			{
				out.push_back(obj);
			}
		}
	}
}

void SpatialGrid::GetObjectsInCell(const GridCell& cell, vector<shared_ptr<GameObject>>& out)
{
	READ_LOCK;

	auto it = _grid.find(cell);
	if (it == _grid.end())
		return;

	for (const auto& obj : it->second)
	{
		out.push_back(obj);
	}
}

int32 SpatialGrid::GetTotalObjectCount() const
{
	READ_LOCK;
	return static_cast<int32>(_objectToCell.size());
}

void SpatialGrid::Clear()
{
	WRITE_LOCK;

	_grid.clear();
	_objectToCell.clear();
}

GridCell SpatialGrid::GetCell(const Vector3& pos) const
{
	int32 cellX = static_cast<int32>(floor(pos.x / _cellSize));
	int32 cellY = static_cast<int32>(floor(pos.z / _cellSize));

	return GridCell(cellX, cellY);
}

void SpatialGrid::GetCellsInRadius(const Vector3& center, float radius, vector<GridCell>& out)
{
	GridCell centerCell = GetCell(center);

	int32 cellRadius = static_cast<int32>(ceil(radius / _cellSize));

	for (int32 x = centerCell.x - cellRadius; x <= centerCell.x + cellRadius; ++x)
	{
		for (int32 y = centerCell.y - cellRadius; y <= centerCell.y + cellRadius; ++y)
		{
			out.push_back(GridCell(x, y));
		}
	}
}
