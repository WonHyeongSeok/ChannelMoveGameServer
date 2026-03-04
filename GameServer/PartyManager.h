#pragma once
#include "Party.h"

// Pending party invitation waiting for a response
struct PendingInvite
{
	uint64 partyId;
	uint64 inviterId;
};

// ============================================================
//  PartyManager  (singleton)
//
//  Manages all active parties and pending invitations.
//  Thread-safe: all public methods are guarded by USE_LOCK.
// ============================================================
class PartyManager
{
public:
	static PartyManager& Instance();

	// Create a new party with leaderId as the sole initial member
	shared_ptr<Party> CreateParty(uint64 leaderId);

	// Look up by party ID; returns nullptr if not found
	shared_ptr<Party> FindParty(uint64 partyId);

	// Return the party the given player belongs to; nullptr = not in a party
	shared_ptr<Party> FindPartyByPlayer(uint64 playerId);

	// Add an existing player to an existing party; updates _playerToParty mapping.
	// Returns false if the party is full, doesn't exist, or player already in a party.
	bool JoinParty(uint64 playerId, uint64 partyId);

	// Remove a player from their party; disbands if empty after removal.
	// Returns the partyId the player was in (0 if not in any party).
	uint64 LeaveParty(uint64 playerId);

	// Disband a party and unmap all its members
	void DisbandParty(uint64 partyId);

	// ---- Invite bookkeeping ----
	void AddPendingInvite(uint64 inviteeId, uint64 partyId, uint64 inviterId);
	bool GetPendingInvite(uint64 inviteeId, PendingInvite& outInvite) const;
	void ClearPendingInvite(uint64 inviteeId);

private:
	PartyManager() = default;

	USE_LOCK;
	unordered_map<uint64, shared_ptr<Party>> _parties;        // partyId  -> Party
	unordered_map<uint64, uint64>            _playerToParty;  // playerId -> partyId
	unordered_map<uint64, PendingInvite>     _pendingInvites; // inviteeId -> invite
};
