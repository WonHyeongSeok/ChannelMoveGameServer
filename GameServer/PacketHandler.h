#pragma once
#include "GameProtocol.pb.h"
#include "ItemData.h"
#include "RankingManager.h"

class GameSession;
class Player;

/*=============================================================================
  PacketHandler (Protobuf version)

  Role: Deserializes incoming packets into Protobuf messages
        and dispatches them to the appropriate GameRoom handler.

  Flow:
    PacketSession::OnRecvPacket()
      -> PacketHandler::HandlePacket()
        -> Handle_C_LOGIN / Handle_C_MOVE / ...
          -> GameRoom::DoAsync(&GameRoom::HandleXxx, ...)
=============================================================================*/

class PacketHandler
{
public:
    // Entry point called by PacketSession on every received packet
    static void HandlePacket(shared_ptr<GameSession> session, BYTE* buffer, int32 len);

private:
    // ---- Client -> Server handlers ----
    static void Handle_C_LOGIN         (shared_ptr<GameSession> session, BYTE* buffer, int32 len);
    static void Handle_C_MOVE          (shared_ptr<GameSession> session, BYTE* buffer, int32 len);
    static void Handle_C_ATTACK        (shared_ptr<GameSession> session, BYTE* buffer, int32 len);
    static void Handle_C_CHAT          (shared_ptr<GameSession> session, BYTE* buffer, int32 len);
    static void Handle_C_ZONE_TRANSFER (shared_ptr<GameSession> session, BYTE* buffer, int32 len);

    // Party
    static void Handle_C_PARTY_INVITE  (shared_ptr<GameSession> session, BYTE* buffer, int32 len);
    static void Handle_C_PARTY_RESPOND (shared_ptr<GameSession> session, BYTE* buffer, int32 len);
    static void Handle_C_PARTY_LEAVE   (shared_ptr<GameSession> session, BYTE* buffer, int32 len);

    // Item
    static void Handle_C_PICKUP_ITEM   (shared_ptr<GameSession> session, BYTE* buffer, int32 len);
    static void Handle_C_USE_ITEM      (shared_ptr<GameSession> session, BYTE* buffer, int32 len);

    // Skill
    static void Handle_C_USE_SKILL     (shared_ptr<GameSession> session, BYTE* buffer, int32 len);

    // Quest
    static void Handle_C_ACCEPT_QUEST  (shared_ptr<GameSession> session, BYTE* buffer, int32 len);
    static void Handle_C_COMPLETE_QUEST(shared_ptr<GameSession> session, BYTE* buffer, int32 len);

    // NPC / Shop
    static void Handle_C_NPC_INTERACT  (shared_ptr<GameSession> session, BYTE* buffer, int32 len);
    static void Handle_C_SHOP_BUY      (shared_ptr<GameSession> session, BYTE* buffer, int32 len);

    // Guild
    static void Handle_C_GUILD_CREATE  (shared_ptr<GameSession> session, BYTE* buffer, int32 len);
    static void Handle_C_GUILD_INVITE  (shared_ptr<GameSession> session, BYTE* buffer, int32 len);
    static void Handle_C_GUILD_RESPOND (shared_ptr<GameSession> session, BYTE* buffer, int32 len);
    static void Handle_C_GUILD_LEAVE   (shared_ptr<GameSession> session, BYTE* buffer, int32 len);

    // Ranking
    static void Handle_C_GET_RANKING   (shared_ptr<GameSession> session, BYTE* buffer, int32 len);

    // Channel system (Tier 5)
    static void Handle_C_CHANNEL_LIST  (shared_ptr<GameSession> session, BYTE* buffer, int32 len);
    static void Handle_C_CHANNEL_MOVE  (shared_ptr<GameSession> session, BYTE* buffer, int32 len);

public:
    // ---- Server -> Client packet factory functions ----

    static SendBufferRef Make_S_LOGIN     (uint64 playerId, bool success,
                                           const string& msg = "");

    static SendBufferRef Make_S_ENTER_GAME(uint64 playerId,
                                           float x, float y, float z,
                                           const string& name, int32 hp, int32 maxHp);

    static SendBufferRef Make_S_LEAVE_GAME(uint64 playerId);

    static SendBufferRef Make_S_MOVE      (uint64 playerId,
                                           float x, float y, float z,
                                           float dirX = 0.f, float dirZ = 0.f);

    static SendBufferRef Make_S_ATTACK    (uint64 attackerId, uint64 targetId, int32 damage);

    static SendBufferRef Make_S_CHAT      (uint64 playerId, const string& playerName,
                                           const string& message, int32 channel = 0);

    static SendBufferRef Make_S_HP_CHANGE (uint64 objectId, bool isMonster,
                                           int32 hp, int32 maxHp,
                                           int32 damage, bool isDead);

    static SendBufferRef Make_S_SPAWN_MONSTER(uint64 monsterId, int32 monsterType,
                                              float x, float y, float z,
                                              int32 hp, int32 maxHp);

    static SendBufferRef Make_S_PLAYER_LIST(const vector<shared_ptr<Player>>& players);

    // Exp gain -- sent only to the player who gained exp
    static SendBufferRef Make_S_EXP_CHANGE(uint64 playerId,
                                            int32 expGained, int32 currentExp,
                                            int32 expNeeded, int32 currentLevel);

    // Level-up -- broadcast to all players in the room (includes new_max_mp)
    static SendBufferRef Make_S_LEVEL_UP  (uint64 playerId, int32 newLevel,
                                            int32 newMaxHp, int32 newAttack,
                                            int32 newDefense, int32 newMaxMp);

    // Respawn -- sent to revived player + broadcast to room
    static SendBufferRef Make_S_RESPAWN   (uint64 playerId,
                                            float x, float y, float z,
                                            int32 hp, int32 maxHp);

    // Zone change -- sent to the transferring player after room entry
    static SendBufferRef Make_S_ZONE_CHANGE(int32 zoneId, const string& zoneName,
                                             float x, float y, float z);

    // Party
    static SendBufferRef Make_S_PARTY_INVITE (uint64 inviterId, const string& inviterName,
                                               uint64 partyId);
    static SendBufferRef Make_S_PARTY_RESULT (bool success, const string& message,
                                               const vector<uint64>& memberIds);
    static SendBufferRef Make_S_PARTY_UPDATE (const vector<uint64>& memberIds,
                                               const string& message);

    // Item
    static SendBufferRef Make_S_ITEM_DROP        (uint64 dropId, int32 itemId, int32 quantity,
                                                   float x, float y, float z);
    static SendBufferRef Make_S_INVENTORY_UPDATE (const vector<ItemInstance>& inventory);

    // Skill
    static SendBufferRef Make_S_SKILL_USED (uint64 playerId, int32 skillId,
                                             uint64 targetId, int32 effectValue);
    static SendBufferRef Make_S_MP_CHANGE  (uint64 playerId, int32 mp, int32 maxMp);

    // Quest
    static SendBufferRef Make_S_QUEST_ACCEPTED(bool success, int32 questId,
                                                const string& msg = "");
    static SendBufferRef Make_S_QUEST_COMPLETE(bool success, int32 questId,
                                               const string& questName,
                                               int32 expReward, int32 goldReward,
                                               const string& msg = "");
    static SendBufferRef Make_S_QUEST_PROGRESS(int32 questId, int32 progress,
                                               int32 required, bool completed);

    // NPC
    static SendBufferRef Make_S_NPC_DIALOG   (int32 npcId, const string& npcName,
                                               const string& dialog,
                                               int32 questId,
                                               const vector<pair<int32,int32>>& shopItems);
    static SendBufferRef Make_S_SHOP_RESULT  (bool success, const string& msg,
                                               int32 goldLeft,
                                               const vector<ItemInstance>& inv);

    // Guild
    static SendBufferRef Make_S_GUILD_INVITE (uint64 guildId, const string& guildName,
                                               uint64 inviterId, const string& inviterName);
    static SendBufferRef Make_S_GUILD_UPDATE (uint64 guildId, const string& guildName,
                                               const vector<uint64>& memberIds,
                                               const string& msg);
    static SendBufferRef Make_S_GUILD_RESULT (bool success, const string& msg, uint64 guildId);

    // Ranking
    static SendBufferRef Make_S_RANKING_LIST (int32 sortType,
                                               const vector<RankEntry>& entries);

    // Channel system
    // ChannelInfo entry: { serverId, channelName, currentPlayers, maxPlayers, available }
    struct ChannelEntry {
        uint32_t serverId;
        std::string channelName;
        int32_t  currentPlayers;
        int32_t  maxPlayers;
    };
    static SendBufferRef Make_S_CHANNEL_LIST (const vector<ChannelEntry>& channels);
    static SendBufferRef Make_S_CHANNEL_MOVE (bool success,
                                               const std::string& targetIp,
                                               uint32_t targetPort,
                                               const std::string& token,
                                               const std::string& message = "");
};
