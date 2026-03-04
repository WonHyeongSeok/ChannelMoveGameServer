#pragma once

// Max players per party
static constexpr int32 MAX_PARTY_SIZE = 4;

// ============================================================
//  Party
//  Groups up to MAX_PARTY_SIZE players.
//  Tracks leader; promotes the next member when leader leaves.
// ============================================================
class Party
{
public:
	explicit Party(uint64 leaderId);

	uint64 GetPartyId()    const { return _partyId; }
	uint64 GetLeaderId()   const { return _leaderId; }
	int32  GetMemberCount()const { return static_cast<int32>(_members.size()); }
	bool   IsFull()        const { return static_cast<int32>(_members.size()) >= MAX_PARTY_SIZE; }

	bool HasMember(uint64 playerId) const;

	const vector<uint64>& GetMembers() const { return _members; }

	// Returns false if full or already a member
	bool AddMember(uint64 playerId);

	// Returns false if not a member.
	// Automatically promotes _members[0] as leader when the current leader leaves.
	bool RemoveMember(uint64 playerId);

private:
	uint64         _partyId;
	uint64         _leaderId;
	vector<uint64> _members;

	static atomic<uint64> _nextId;
};
