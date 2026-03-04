#include "pch.h"
#include "PacketHandler.h"
#include "ProtoPacket.h"
#include "GameSession.h"
#include "GameRoom.h"
#include "Player.h"
#include "GameProtocol.pb.h"
#include "ChannelServerConnector.h"

// ============================================================
//  HandlePacket -- dispatch incoming packet by ID
// ============================================================
void PacketHandler::HandlePacket(shared_ptr<GameSession> session, BYTE* buffer, int32 len)
{
	if (len < static_cast<int32>(sizeof(PacketHeader)))
	{
		std::cerr << "[PacketHandler] Packet too small: " << len << std::endl;
		return;
	}

	PacketHeader* header   = reinterpret_cast<PacketHeader*>(buffer);
	uint16        packetId = header->id;

	switch (packetId)
	{
	case GameProtocol::PKT_C_LOGIN:
		Handle_C_LOGIN(session, buffer, len);
		break;
	case GameProtocol::PKT_C_MOVE:
		Handle_C_MOVE(session, buffer, len);
		break;
	case GameProtocol::PKT_C_ATTACK:
		Handle_C_ATTACK(session, buffer, len);
		break;
	case GameProtocol::PKT_C_CHAT:
		Handle_C_CHAT(session, buffer, len);
		break;
	case GameProtocol::PKT_C_ZONE_TRANSFER:
		Handle_C_ZONE_TRANSFER(session, buffer, len);
		break;

	// Party
	case GameProtocol::PKT_C_PARTY_INVITE:
		Handle_C_PARTY_INVITE(session, buffer, len);
		break;
	case GameProtocol::PKT_C_PARTY_RESPOND:
		Handle_C_PARTY_RESPOND(session, buffer, len);
		break;
	case GameProtocol::PKT_C_PARTY_LEAVE:
		Handle_C_PARTY_LEAVE(session, buffer, len);
		break;

	// Item
	case GameProtocol::PKT_C_PICKUP_ITEM:
		Handle_C_PICKUP_ITEM(session, buffer, len);
		break;
	case GameProtocol::PKT_C_USE_ITEM:
		Handle_C_USE_ITEM(session, buffer, len);
		break;

	// Skill
	case GameProtocol::PKT_C_USE_SKILL:
		Handle_C_USE_SKILL(session, buffer, len);
		break;

	// Quest
	case GameProtocol::PKT_C_ACCEPT_QUEST:
		Handle_C_ACCEPT_QUEST(session, buffer, len);
		break;
	case GameProtocol::PKT_C_COMPLETE_QUEST:
		Handle_C_COMPLETE_QUEST(session, buffer, len);
		break;

	// NPC / Shop
	case GameProtocol::PKT_C_NPC_INTERACT:
		Handle_C_NPC_INTERACT(session, buffer, len);
		break;
	case GameProtocol::PKT_C_SHOP_BUY:
		Handle_C_SHOP_BUY(session, buffer, len);
		break;

	// Guild
	case GameProtocol::PKT_C_GUILD_CREATE:
		Handle_C_GUILD_CREATE(session, buffer, len);
		break;
	case GameProtocol::PKT_C_GUILD_INVITE:
		Handle_C_GUILD_INVITE(session, buffer, len);
		break;
	case GameProtocol::PKT_C_GUILD_RESPOND:
		Handle_C_GUILD_RESPOND(session, buffer, len);
		break;
	case GameProtocol::PKT_C_GUILD_LEAVE:
		Handle_C_GUILD_LEAVE(session, buffer, len);
		break;

	// Ranking
	case GameProtocol::PKT_C_GET_RANKING:
		Handle_C_GET_RANKING(session, buffer, len);
		break;

	// Channel system (Tier 5)
	case GameProtocol::PKT_C_CHANNEL_LIST:
		Handle_C_CHANNEL_LIST(session, buffer, len);
		break;
	case GameProtocol::PKT_C_CHANNEL_MOVE:
		Handle_C_CHANNEL_MOVE(session, buffer, len);
		break;

	default:
		std::cerr << "[PacketHandler] Unknown PacketID: " << packetId << std::endl;
		break;
	}
}

// ============================================================
//  Client -> Server handlers
// ============================================================

void PacketHandler::Handle_C_LOGIN(shared_ptr<GameSession> session, BYTE* buffer, int32 len)
{
	GameProtocol::C_LOGIN pkt;
	if (!ProtoPacket::Deserialize(buffer, len, pkt))
	{
		std::cerr << "[PacketHandler] C_LOGIN parse failed" << std::endl;
		return;
	}

	std::cout << "[PacketHandler] C_LOGIN [Name: " << pkt.name()
		<< ", HasToken: " << (!pkt.token().empty() ? "yes" : "no") << "]" << std::endl;

	session->HandleLogin(pkt.name().c_str(), pkt.token().c_str());
}

void PacketHandler::Handle_C_MOVE(shared_ptr<GameSession> session, BYTE* buffer, int32 len)
{
	GameProtocol::C_MOVE pkt;
	if (!ProtoPacket::Deserialize(buffer, len, pkt))
	{
		std::cerr << "[PacketHandler] C_MOVE parse failed" << std::endl;
		return;
	}

	const auto& pos = pkt.position();
	session->HandleMove(pos.x(), pos.y(), pos.z());
}

void PacketHandler::Handle_C_ATTACK(shared_ptr<GameSession> session, BYTE* buffer, int32 len)
{
	GameProtocol::C_ATTACK pkt;
	if (!ProtoPacket::Deserialize(buffer, len, pkt))
	{
		std::cerr << "[PacketHandler] C_ATTACK parse failed" << std::endl;
		return;
	}

	session->HandleAttack(pkt.target_id());
}

void PacketHandler::Handle_C_CHAT(shared_ptr<GameSession> session, BYTE* buffer, int32 len)
{
	GameProtocol::C_CHAT pkt;
	if (!ProtoPacket::Deserialize(buffer, len, pkt))
	{
		std::cerr << "[PacketHandler] C_CHAT parse failed" << std::endl;
		return;
	}

	session->HandleChat(pkt.message().c_str(),
	                    static_cast<int32>(pkt.channel()),
	                    pkt.target_name().c_str());
}

void PacketHandler::Handle_C_ZONE_TRANSFER(shared_ptr<GameSession> session, BYTE* buffer, int32 len)
{
	GameProtocol::C_ZONE_TRANSFER pkt;
	if (!ProtoPacket::Deserialize(buffer, len, pkt))
	{
		std::cerr << "[PacketHandler] C_ZONE_TRANSFER parse failed" << std::endl;
		return;
	}

	session->HandleZoneTransfer(pkt.target_zone_id());
}

// ---- Party ----

void PacketHandler::Handle_C_PARTY_INVITE(shared_ptr<GameSession> session, BYTE* buffer, int32 len)
{
	GameProtocol::C_PARTY_INVITE pkt;
	if (!ProtoPacket::Deserialize(buffer, len, pkt))
	{
		std::cerr << "[PacketHandler] C_PARTY_INVITE parse failed" << std::endl;
		return;
	}

	session->HandlePartyInvite(pkt.target_name().c_str());
}

void PacketHandler::Handle_C_PARTY_RESPOND(shared_ptr<GameSession> session, BYTE* buffer, int32 len)
{
	GameProtocol::C_PARTY_RESPOND pkt;
	if (!ProtoPacket::Deserialize(buffer, len, pkt))
	{
		std::cerr << "[PacketHandler] C_PARTY_RESPOND parse failed" << std::endl;
		return;
	}

	session->HandlePartyRespond(pkt.accept());
}

void PacketHandler::Handle_C_PARTY_LEAVE(shared_ptr<GameSession> session, BYTE* buffer, int32 len)
{
	// C_PARTY_LEAVE has no payload -- just notify the session
	session->HandlePartyLeave();
}

// ---- Item ----

void PacketHandler::Handle_C_PICKUP_ITEM(shared_ptr<GameSession> session, BYTE* buffer, int32 len)
{
	GameProtocol::C_PICKUP_ITEM pkt;
	if (!ProtoPacket::Deserialize(buffer, len, pkt))
	{
		std::cerr << "[PacketHandler] C_PICKUP_ITEM parse failed" << std::endl;
		return;
	}

	session->HandlePickupItem(pkt.drop_id());
}

void PacketHandler::Handle_C_USE_ITEM(shared_ptr<GameSession> session, BYTE* buffer, int32 len)
{
	GameProtocol::C_USE_ITEM pkt;
	if (!ProtoPacket::Deserialize(buffer, len, pkt))
	{
		std::cerr << "[PacketHandler] C_USE_ITEM parse failed" << std::endl;
		return;
	}

	session->HandleUseItem(pkt.item_id());
}

// ---- Skill ----

void PacketHandler::Handle_C_USE_SKILL(shared_ptr<GameSession> session, BYTE* buffer, int32 len)
{
	GameProtocol::C_USE_SKILL pkt;
	if (!ProtoPacket::Deserialize(buffer, len, pkt))
	{
		std::cerr << "[PacketHandler] C_USE_SKILL parse failed" << std::endl;
		return;
	}

	session->HandleUseSkill(pkt.skill_id(), pkt.target_id());
}

// ============================================================
//  Server -> Client packet factory functions
// ============================================================

SendBufferRef PacketHandler::Make_S_LOGIN(uint64 playerId, bool success, const string& msg)
{
	GameProtocol::S_LOGIN pkt;
	pkt.set_player_id(playerId);
	pkt.set_success(success);
	if (!msg.empty())
		pkt.set_msg(msg);

	return ProtoPacket::Serialize(GameProtocol::PKT_S_LOGIN, pkt);
}

SendBufferRef PacketHandler::Make_S_ENTER_GAME(
	uint64 playerId, float x, float y, float z,
	const string& name, int32 hp, int32 maxHp)
{
	GameProtocol::S_ENTER_GAME pkt;
	pkt.set_player_id(playerId);
	ProtoPacket::FillVector3(pkt.mutable_position(), x, y, z);

	auto* info = pkt.mutable_my_info();
	info->set_player_id(playerId);
	info->set_name(name);
	info->set_hp(hp);
	info->set_max_hp(maxHp);
	ProtoPacket::FillVector3(info->mutable_position(), x, y, z);

	return ProtoPacket::Serialize(GameProtocol::PKT_S_ENTER_GAME, pkt);
}

SendBufferRef PacketHandler::Make_S_LEAVE_GAME(uint64 playerId)
{
	GameProtocol::S_LEAVE_GAME pkt;
	pkt.set_player_id(playerId);
	return ProtoPacket::Serialize(GameProtocol::PKT_S_LEAVE_GAME, pkt);
}

SendBufferRef PacketHandler::Make_S_MOVE(
	uint64 playerId, float x, float y, float z, float dirX, float dirZ)
{
	GameProtocol::S_MOVE pkt;
	pkt.set_player_id(playerId);
	ProtoPacket::FillVector3(pkt.mutable_position(), x, y, z);
	pkt.set_dir_x(dirX);
	pkt.set_dir_z(dirZ);
	return ProtoPacket::Serialize(GameProtocol::PKT_S_MOVE, pkt);
}

SendBufferRef PacketHandler::Make_S_ATTACK(uint64 attackerId, uint64 targetId, int32 damage)
{
	GameProtocol::S_ATTACK pkt;
	pkt.set_attacker_id(attackerId);
	pkt.set_target_id(targetId);
	pkt.set_damage(damage);
	return ProtoPacket::Serialize(GameProtocol::PKT_S_ATTACK, pkt);
}

SendBufferRef PacketHandler::Make_S_CHAT(
	uint64 playerId, const string& playerName, const string& message, int32 channel)
{
	GameProtocol::S_CHAT pkt;
	pkt.set_player_id  (playerId);
	pkt.set_player_name(playerName);
	pkt.set_message    (message);
	pkt.set_channel    (static_cast<GameProtocol::ChatChannel>(channel));
	return ProtoPacket::Serialize(GameProtocol::PKT_S_CHAT, pkt);
}

SendBufferRef PacketHandler::Make_S_HP_CHANGE(
	uint64 objectId, bool isMonster,
	int32 hp, int32 maxHp, int32 damage, bool isDead)
{
	GameProtocol::S_HP_CHANGE pkt;
	pkt.set_object_id(objectId);
	pkt.set_is_monster(isMonster);
	pkt.set_hp(hp);
	pkt.set_max_hp(maxHp);
	pkt.set_damage(damage);
	pkt.set_is_dead(isDead);
	return ProtoPacket::Serialize(GameProtocol::PKT_S_HP_CHANGE, pkt);
}

SendBufferRef PacketHandler::Make_S_SPAWN_MONSTER(
	uint64 monsterId, int32 monsterType,
	float x, float y, float z, int32 hp, int32 maxHp)
{
	GameProtocol::S_SPAWN_MONSTER pkt;
	auto* info = pkt.mutable_monster();
	info->set_monster_id(monsterId);
	info->set_monster_type(monsterType);
	info->set_hp(hp);
	info->set_max_hp(maxHp);
	ProtoPacket::FillVector3(info->mutable_position(), x, y, z);
	return ProtoPacket::Serialize(GameProtocol::PKT_S_SPAWN_MONSTER, pkt);
}

SendBufferRef PacketHandler::Make_S_PLAYER_LIST(const vector<shared_ptr<Player>>& players)
{
	GameProtocol::S_PLAYER_LIST pkt;
	for (const auto& p : players)
	{
		if (!p) continue;
		auto* info = pkt.add_players();
		info->set_player_id(p->GetPlayerId());
		info->set_name(p->GetName());
		info->set_hp(p->GetStat().hp);
		info->set_max_hp(p->GetStat().maxHp);
		const auto& pos = p->GetPosition();
		ProtoPacket::FillVector3(info->mutable_position(), pos.x, pos.y, pos.z);
	}
	return ProtoPacket::Serialize(GameProtocol::PKT_S_PLAYER_LIST, pkt);
}

SendBufferRef PacketHandler::Make_S_EXP_CHANGE(
	uint64 playerId,
	int32 expGained, int32 currentExp,
	int32 expNeeded, int32 currentLevel)
{
	GameProtocol::S_EXP_CHANGE pkt;
	pkt.set_player_id    (playerId);
	pkt.set_exp_gained   (expGained);
	pkt.set_current_exp  (currentExp);
	pkt.set_exp_needed   (expNeeded);
	pkt.set_current_level(currentLevel);
	return ProtoPacket::Serialize(GameProtocol::PKT_S_EXP_CHANGE, pkt);
}

SendBufferRef PacketHandler::Make_S_LEVEL_UP(
	uint64 playerId, int32 newLevel,
	int32 newMaxHp, int32 newAttack, int32 newDefense, int32 newMaxMp)
{
	GameProtocol::S_LEVEL_UP pkt;
	pkt.set_player_id  (playerId);
	pkt.set_new_level  (newLevel);
	pkt.set_new_max_hp (newMaxHp);
	pkt.set_new_attack (newAttack);
	pkt.set_new_defense(newDefense);
	pkt.set_new_max_mp (newMaxMp);
	return ProtoPacket::Serialize(GameProtocol::PKT_S_LEVEL_UP, pkt);
}

SendBufferRef PacketHandler::Make_S_RESPAWN(
	uint64 playerId, float x, float y, float z, int32 hp, int32 maxHp)
{
	GameProtocol::S_RESPAWN pkt;
	pkt.set_player_id(playerId);
	ProtoPacket::FillVector3(pkt.mutable_position(), x, y, z);
	pkt.set_hp    (hp);
	pkt.set_max_hp(maxHp);
	return ProtoPacket::Serialize(GameProtocol::PKT_S_RESPAWN, pkt);
}

SendBufferRef PacketHandler::Make_S_ZONE_CHANGE(
	int32 zoneId, const string& zoneName, float x, float y, float z)
{
	GameProtocol::S_ZONE_CHANGE pkt;
	pkt.set_zone_id  (zoneId);
	pkt.set_zone_name(zoneName);
	ProtoPacket::FillVector3(pkt.mutable_spawn_position(), x, y, z);
	return ProtoPacket::Serialize(GameProtocol::PKT_S_ZONE_CHANGE, pkt);
}

// ---- Party factories ----

SendBufferRef PacketHandler::Make_S_PARTY_INVITE(
	uint64 inviterId, const string& inviterName, uint64 partyId)
{
	GameProtocol::S_PARTY_INVITE pkt;
	pkt.set_inviter_id  (inviterId);
	pkt.set_inviter_name(inviterName);
	pkt.set_party_id    (partyId);
	return ProtoPacket::Serialize(GameProtocol::PKT_S_PARTY_INVITE, pkt);
}

SendBufferRef PacketHandler::Make_S_PARTY_RESULT(
	bool success, const string& message, const vector<uint64>& memberIds)
{
	GameProtocol::S_PARTY_RESULT pkt;
	pkt.set_success(success);
	pkt.set_message(message);
	for (uint64 id : memberIds)
		pkt.add_member_ids(id);
	return ProtoPacket::Serialize(GameProtocol::PKT_S_PARTY_RESULT, pkt);
}

SendBufferRef PacketHandler::Make_S_PARTY_UPDATE(
	const vector<uint64>& memberIds, const string& message)
{
	GameProtocol::S_PARTY_UPDATE pkt;
	for (uint64 id : memberIds)
		pkt.add_member_ids(id);
	pkt.set_message(message);
	return ProtoPacket::Serialize(GameProtocol::PKT_S_PARTY_UPDATE, pkt);
}

// ---- Item factories ----

SendBufferRef PacketHandler::Make_S_ITEM_DROP(
	uint64 dropId, int32 itemId, int32 quantity,
	float x, float y, float z)
{
	GameProtocol::S_ITEM_DROP pkt;
	pkt.set_drop_id (dropId);
	pkt.set_item_id (itemId);
	pkt.set_quantity(quantity);
	ProtoPacket::FillVector3(pkt.mutable_position(), x, y, z);
	return ProtoPacket::Serialize(GameProtocol::PKT_S_ITEM_DROP, pkt);
}

SendBufferRef PacketHandler::Make_S_INVENTORY_UPDATE(const vector<ItemInstance>& inventory)
{
	GameProtocol::S_INVENTORY_UPDATE pkt;
	for (const auto& inst : inventory)
	{
		auto* msg = pkt.add_items();
		msg->set_instance_id(inst.instanceId);
		msg->set_item_id    (inst.itemId);
		msg->set_quantity   (inst.quantity);
	}
	return ProtoPacket::Serialize(GameProtocol::PKT_S_INVENTORY_UPDATE, pkt);
}

// ---- Skill factories ----

SendBufferRef PacketHandler::Make_S_SKILL_USED(
	uint64 playerId, int32 skillId, uint64 targetId, int32 effectValue)
{
	GameProtocol::S_SKILL_USED pkt;
	pkt.set_player_id   (playerId);
	pkt.set_skill_id    (skillId);
	pkt.set_target_id   (targetId);
	pkt.set_effect_value(effectValue);
	return ProtoPacket::Serialize(GameProtocol::PKT_S_SKILL_USED, pkt);
}

SendBufferRef PacketHandler::Make_S_MP_CHANGE(uint64 playerId, int32 mp, int32 maxMp)
{
	GameProtocol::S_MP_CHANGE pkt;
	pkt.set_player_id(playerId);
	pkt.set_mp    (mp);
	pkt.set_max_mp(maxMp);
	return ProtoPacket::Serialize(GameProtocol::PKT_S_MP_CHANGE, pkt);
}

// ============================================================
//  Quest handlers
// ============================================================

void PacketHandler::Handle_C_ACCEPT_QUEST(shared_ptr<GameSession> session, BYTE* buffer, int32 len)
{
	GameProtocol::C_ACCEPT_QUEST pkt;
	if (!ProtoPacket::Deserialize(buffer, len, pkt))
	{
		std::cerr << "[PacketHandler] C_ACCEPT_QUEST parse failed" << std::endl;
		return;
	}
	session->HandleAcceptQuest(pkt.quest_id());
}

void PacketHandler::Handle_C_COMPLETE_QUEST(shared_ptr<GameSession> session, BYTE* buffer, int32 len)
{
	GameProtocol::C_COMPLETE_QUEST pkt;
	if (!ProtoPacket::Deserialize(buffer, len, pkt))
	{
		std::cerr << "[PacketHandler] C_COMPLETE_QUEST parse failed" << std::endl;
		return;
	}
	session->HandleCompleteQuest(pkt.quest_id(), pkt.npc_id());
}

// ============================================================
//  NPC / Shop handlers
// ============================================================

void PacketHandler::Handle_C_NPC_INTERACT(shared_ptr<GameSession> session, BYTE* buffer, int32 len)
{
	GameProtocol::C_NPC_INTERACT pkt;
	if (!ProtoPacket::Deserialize(buffer, len, pkt))
	{
		std::cerr << "[PacketHandler] C_NPC_INTERACT parse failed" << std::endl;
		return;
	}
	session->HandleNpcInteract(pkt.npc_id());
}

void PacketHandler::Handle_C_SHOP_BUY(shared_ptr<GameSession> session, BYTE* buffer, int32 len)
{
	GameProtocol::C_SHOP_BUY pkt;
	if (!ProtoPacket::Deserialize(buffer, len, pkt))
	{
		std::cerr << "[PacketHandler] C_SHOP_BUY parse failed" << std::endl;
		return;
	}
	session->HandleShopBuy(pkt.npc_id(), pkt.item_id());
}

// ============================================================
//  Guild handlers
// ============================================================

void PacketHandler::Handle_C_GUILD_CREATE(shared_ptr<GameSession> session, BYTE* buffer, int32 len)
{
	GameProtocol::C_GUILD_CREATE pkt;
	if (!ProtoPacket::Deserialize(buffer, len, pkt))
	{
		std::cerr << "[PacketHandler] C_GUILD_CREATE parse failed" << std::endl;
		return;
	}
	session->HandleGuildCreate(pkt.guild_name());
}

void PacketHandler::Handle_C_GUILD_INVITE(shared_ptr<GameSession> session, BYTE* buffer, int32 len)
{
	GameProtocol::C_GUILD_INVITE pkt;
	if (!ProtoPacket::Deserialize(buffer, len, pkt))
	{
		std::cerr << "[PacketHandler] C_GUILD_INVITE parse failed" << std::endl;
		return;
	}
	session->HandleGuildInvite(pkt.target_name());
}

void PacketHandler::Handle_C_GUILD_RESPOND(shared_ptr<GameSession> session, BYTE* buffer, int32 len)
{
	GameProtocol::C_GUILD_RESPOND pkt;
	if (!ProtoPacket::Deserialize(buffer, len, pkt))
	{
		std::cerr << "[PacketHandler] C_GUILD_RESPOND parse failed" << std::endl;
		return;
	}
	session->HandleGuildRespond(pkt.accept());
}

void PacketHandler::Handle_C_GUILD_LEAVE(shared_ptr<GameSession> session, BYTE* buffer, int32 len)
{
	session->HandleGuildLeave();
}

// ============================================================
//  Ranking handler
// ============================================================

void PacketHandler::Handle_C_GET_RANKING(shared_ptr<GameSession> session, BYTE* buffer, int32 len)
{
	GameProtocol::C_GET_RANKING pkt;
	if (!ProtoPacket::Deserialize(buffer, len, pkt))
	{
		std::cerr << "[PacketHandler] C_GET_RANKING parse failed" << std::endl;
		return;
	}
	session->HandleGetRanking(pkt.sort_type(), pkt.count());
}

// ============================================================
//  Quest factory functions
// ============================================================

SendBufferRef PacketHandler::Make_S_QUEST_ACCEPTED(bool success, int32 questId, const string& msg)
{
	GameProtocol::S_QUEST_ACCEPTED pkt;
	pkt.set_success (success);
	pkt.set_quest_id(questId);
	pkt.set_message (msg);
	return ProtoPacket::Serialize(GameProtocol::PKT_S_QUEST_ACCEPTED, pkt);
}

SendBufferRef PacketHandler::Make_S_QUEST_COMPLETE(
	bool success, int32 questId, const string& questName,
	int32 expReward, int32 goldReward, const string& msg)
{
	GameProtocol::S_QUEST_COMPLETE pkt;
	pkt.set_success   (success);
	pkt.set_quest_id  (questId);
	pkt.set_quest_name(questName);
	pkt.set_exp_reward (expReward);
	pkt.set_gold_reward(goldReward);
	pkt.set_message   (msg);
	return ProtoPacket::Serialize(GameProtocol::PKT_S_QUEST_COMPLETE, pkt);
}

SendBufferRef PacketHandler::Make_S_QUEST_PROGRESS(
	int32 questId, int32 progress, int32 required, bool completed)
{
	GameProtocol::S_QUEST_PROGRESS pkt;
	pkt.set_quest_id (questId);
	pkt.set_progress (progress);
	pkt.set_required (required);
	pkt.set_completed(completed);
	return ProtoPacket::Serialize(GameProtocol::PKT_S_QUEST_PROGRESS, pkt);
}

// ============================================================
//  NPC factory functions
// ============================================================

SendBufferRef PacketHandler::Make_S_NPC_DIALOG(
	int32 npcId, const string& npcName, const string& dialog,
	int32 questId, const vector<pair<int32,int32>>& shopItems)
{
	GameProtocol::S_NPC_DIALOG pkt;
	pkt.set_npc_id     (npcId);
	pkt.set_npc_name   (npcName);
	pkt.set_dialog_text(dialog);
	pkt.set_quest_id   (questId);
	for (const auto& [itemId, price] : shopItems)
	{
		auto* entry = pkt.add_shop_items();
		entry->set_item_id(itemId);
		entry->set_price  (price);
	}
	return ProtoPacket::Serialize(GameProtocol::PKT_S_NPC_DIALOG, pkt);
}

SendBufferRef PacketHandler::Make_S_SHOP_RESULT(
	bool success, const string& msg, int32 goldLeft,
	const vector<ItemInstance>& inv)
{
	GameProtocol::S_SHOP_RESULT pkt;
	pkt.set_success  (success);
	pkt.set_message  (msg);
	pkt.set_gold_left(goldLeft);
	for (const auto& inst : inv)
	{
		auto* m = pkt.add_inventory();
		m->set_instance_id(inst.instanceId);
		m->set_item_id    (inst.itemId);
		m->set_quantity   (inst.quantity);
	}
	return ProtoPacket::Serialize(GameProtocol::PKT_S_SHOP_RESULT, pkt);
}

// ============================================================
//  Guild factory functions
// ============================================================

SendBufferRef PacketHandler::Make_S_GUILD_INVITE(
	uint64 guildId, const string& guildName,
	uint64 inviterId, const string& inviterName)
{
	GameProtocol::S_GUILD_INVITE pkt;
	pkt.set_guild_id    (guildId);
	pkt.set_guild_name  (guildName);
	pkt.set_inviter_id  (inviterId);
	pkt.set_inviter_name(inviterName);
	return ProtoPacket::Serialize(GameProtocol::PKT_S_GUILD_INVITE, pkt);
}

SendBufferRef PacketHandler::Make_S_GUILD_UPDATE(
	uint64 guildId, const string& guildName,
	const vector<uint64>& memberIds, const string& msg)
{
	GameProtocol::S_GUILD_UPDATE pkt;
	pkt.set_guild_id  (guildId);
	pkt.set_guild_name(guildName);
	for (uint64 id : memberIds)
		pkt.add_member_ids(id);
	pkt.set_message(msg);
	return ProtoPacket::Serialize(GameProtocol::PKT_S_GUILD_UPDATE, pkt);
}

SendBufferRef PacketHandler::Make_S_GUILD_RESULT(bool success, const string& msg, uint64 guildId)
{
	GameProtocol::S_GUILD_RESULT pkt;
	pkt.set_success (success);
	pkt.set_message (msg);
	pkt.set_guild_id(guildId);
	return ProtoPacket::Serialize(GameProtocol::PKT_S_GUILD_RESULT, pkt);
}

// ============================================================
//  Ranking factory function
// ============================================================

SendBufferRef PacketHandler::Make_S_RANKING_LIST(
	int32 sortType, const vector<RankEntry>& entries)
{
	GameProtocol::S_RANKING_LIST pkt;
	pkt.set_sort_type(sortType);
	for (const auto& e : entries)
	{
		auto* re = pkt.add_entries();
		re->set_player_id  (e.playerId);
		re->set_player_name(e.playerName);
		re->set_level      (e.level);
		re->set_kill_count (e.killCount);
	}
	return ProtoPacket::Serialize(GameProtocol::PKT_S_RANKING_LIST, pkt);
}

// ============================================================
//  Channel system (Tier 5)
// ============================================================

// Handle_C_CHANNEL_LIST
//   Client requests the list of available game server channels.
//   We ask the ChannelServerConnector for the current snapshot.
void PacketHandler::Handle_C_CHANNEL_LIST(
    shared_ptr<GameSession> session, BYTE* /*buffer*/, int32 /*len*/)
{
    // Pull the server list from ChannelServerConnector's last known state.
    // In a production setup this would be fetched from the ChannelServer;
    // here we expose whatever is cached in the connector.
    // For simplicity the GameRoom caches the last channel list from CS.
    auto player = session->GetPlayer();
    if (!player) return;

    auto room = session->GetRoom();   // GetRoom은 GameSession에 있음
    if (!room) return;

    room->DoAsync(&GameRoom::HandleChannelList, session);
}

// Handle_C_CHANNEL_MOVE
//   Client wants to move to a specific channel (game server).
void PacketHandler::Handle_C_CHANNEL_MOVE(
    shared_ptr<GameSession> session, BYTE* buffer, int32 len)
{
    GameProtocol::C_CHANNEL_MOVE pkt;
    if (!pkt.ParseFromArray(buffer + sizeof(PacketHeader),
                            len    - sizeof(PacketHeader)))
    {
        LOG_WARN("PacketHandler: failed to parse C_CHANNEL_MOVE");
        return;
    }

    auto player = session->GetPlayer();
    if (!player) return;

    auto room = session->GetRoom();   // GetRoom은 GameSession에 있음
    if (!room) return;

    room->DoAsync(&GameRoom::HandleChannelMove, session,
                  static_cast<uint32_t>(pkt.target_server_id()));
}

// Make_S_CHANNEL_LIST
SendBufferRef PacketHandler::Make_S_CHANNEL_LIST(
    const vector<ChannelEntry>& channels)
{
    GameProtocol::S_CHANNEL_LIST pkt;
    for (const auto& ch : channels)
    {
        auto* info = pkt.add_channels();
        info->set_server_id      (ch.serverId);
        info->set_channel_name   (ch.channelName);
        info->set_current_players(ch.currentPlayers);
        info->set_max_players    (ch.maxPlayers);
        info->set_available      (ch.currentPlayers < ch.maxPlayers);
    }
    return ProtoPacket::Serialize(GameProtocol::PKT_S_CHANNEL_LIST, pkt);
}

// Make_S_CHANNEL_MOVE
SendBufferRef PacketHandler::Make_S_CHANNEL_MOVE(
    bool success,
    const std::string& targetIp,
    uint32_t targetPort,
    const std::string& token,
    const std::string& message)
{
    GameProtocol::S_CHANNEL_MOVE pkt;
    pkt.set_success    (success);
    pkt.set_target_ip  (targetIp);
    pkt.set_target_port(targetPort);
    pkt.set_token      (token);
    pkt.set_message    (message);
    return ProtoPacket::Serialize(GameProtocol::PKT_S_CHANNEL_MOVE, pkt);
}
