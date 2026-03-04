#include "pch.h"
#include "Party.h"

atomic<uint64> Party::_nextId{ 1 };

Party::Party(uint64 leaderId)
	: _partyId(_nextId.fetch_add(1))
	, _leaderId(leaderId)
{
	_members.push_back(leaderId);
}

bool Party::HasMember(uint64 playerId) const
{
	return find(_members.begin(), _members.end(), playerId) != _members.end();
}

bool Party::AddMember(uint64 playerId)
{
	if (IsFull() || HasMember(playerId))
		return false;
	_members.push_back(playerId);
	return true;
}

bool Party::RemoveMember(uint64 playerId)
{
	auto it = find(_members.begin(), _members.end(), playerId);
	if (it == _members.end())
		return false;

	_members.erase(it);

	// Promote next member as leader if the leader left
	if (playerId == _leaderId && !_members.empty())
		_leaderId = _members.front();

	return true;
}
