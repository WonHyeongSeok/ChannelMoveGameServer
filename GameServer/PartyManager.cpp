#include "pch.h"
#include "PartyManager.h"

PartyManager& PartyManager::Instance()
{
	static PartyManager instance;
	return instance;
}

shared_ptr<Party> PartyManager::CreateParty(uint64 leaderId)
{
	WRITE_LOCK;
	auto party = make_shared<Party>(leaderId);
	_parties[party->GetPartyId()]  = party;
	_playerToParty[leaderId]       = party->GetPartyId();
	std::cout << "[PartyManager] Party " << party->GetPartyId()
		<< " created by player " << leaderId << std::endl;
	return party;
}

shared_ptr<Party> PartyManager::FindParty(uint64 partyId)
{
	READ_LOCK;
	auto it = _parties.find(partyId);
	return (it != _parties.end()) ? it->second : nullptr;
}

shared_ptr<Party> PartyManager::FindPartyByPlayer(uint64 playerId)
{
	READ_LOCK;
	auto mapIt = _playerToParty.find(playerId);
	if (mapIt == _playerToParty.end())
		return nullptr;
	auto pit = _parties.find(mapIt->second);
	return (pit != _parties.end()) ? pit->second : nullptr;
}

bool PartyManager::JoinParty(uint64 playerId, uint64 partyId)
{
	WRITE_LOCK;

	// Player must not already be in a party
	if (_playerToParty.count(playerId))
		return false;

	auto pit = _parties.find(partyId);
	if (pit == _parties.end())
		return false;

	if (!pit->second->AddMember(playerId))
		return false;   // Full or already a member

	_playerToParty[playerId] = partyId;

	std::cout << "[PartyManager] Player " << playerId
		<< " joined party " << partyId << std::endl;
	return true;
}

uint64 PartyManager::LeaveParty(uint64 playerId)
{
	WRITE_LOCK;

	auto mapIt = _playerToParty.find(playerId);
	if (mapIt == _playerToParty.end())
		return 0;

	uint64 partyId = mapIt->second;
	_playerToParty.erase(mapIt);

	auto pit = _parties.find(partyId);
	if (pit == _parties.end())
		return partyId;

	pit->second->RemoveMember(playerId);

	// Disband if no members remain
	if (pit->second->GetMemberCount() == 0)
	{
		std::cout << "[PartyManager] Party " << partyId << " disbanded (empty)" << std::endl;
		_parties.erase(pit);
	}

	return partyId;
}

void PartyManager::DisbandParty(uint64 partyId)
{
	WRITE_LOCK;

	auto pit = _parties.find(partyId);
	if (pit == _parties.end())
		return;

	for (uint64 memberId : pit->second->GetMembers())
		_playerToParty.erase(memberId);

	std::cout << "[PartyManager] Party " << partyId << " disbanded" << std::endl;
	_parties.erase(pit);
}

void PartyManager::AddPendingInvite(uint64 inviteeId, uint64 partyId, uint64 inviterId)
{
	WRITE_LOCK;
	_pendingInvites[inviteeId] = { partyId, inviterId };
}

bool PartyManager::GetPendingInvite(uint64 inviteeId, PendingInvite& outInvite) const
{
	READ_LOCK;
	auto it = _pendingInvites.find(inviteeId);
	if (it == _pendingInvites.end())
		return false;
	outInvite = it->second;
	return true;
}

void PartyManager::ClearPendingInvite(uint64 inviteeId)
{
	WRITE_LOCK;
	_pendingInvites.erase(inviteeId);
}
