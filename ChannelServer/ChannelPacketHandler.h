#pragma once
#include "pch.h"
#include "ChannelSession.h"

// ============================================================
//  ChannelPacketHandler
//
//  Maintains a registry of active ChannelSessions (one per GS)
//  and provides helpers to send packets to specific game servers.
// ============================================================
class ChannelPacketHandler
{
public:
    // Called by ChannelSession after GS_REGISTER is processed.
    static void RegisterSession(uint32_t serverId, ChannelSessionRef session);

    // Called by ChannelSession::OnDisconnected.
    static void UnregisterSession(uint32_t serverId);

    // Called by ChannelSession::SendMoveNotify to reach GS-B.
    static void SendMoveNotifyToServer(uint32_t targetServerId,
                                       uint64_t playerId,
                                       const std::string& token);

    // Push the latest server list to every registered GS.
    // Called after any GS registers or disconnects so all GS caches stay fresh.
    static void BroadcastServerList();

private:
    // serverId -> session
    static std::unordered_map<uint32_t, ChannelSessionRef> _sessions;
    static std::mutex _mutex;
};
