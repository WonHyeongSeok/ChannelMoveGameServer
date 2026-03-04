#include "pch.h"
#include "ChannelPacketHandler.h"

// ============================================================
//  Static member definitions
// ============================================================
std::unordered_map<uint32_t, ChannelSessionRef> ChannelPacketHandler::_sessions;
std::mutex ChannelPacketHandler::_mutex;

// ============================================================
//  RegisterSession
// ============================================================
void ChannelPacketHandler::RegisterSession(uint32_t serverId, ChannelSessionRef session)
{
    std::lock_guard<std::mutex> lock(_mutex);
    _sessions[serverId] = std::move(session);
    LOG_INFO("ChannelPacketHandler: session registered for server " << serverId);
}

// ============================================================
//  UnregisterSession
// ============================================================
void ChannelPacketHandler::UnregisterSession(uint32_t serverId)
{
    std::lock_guard<std::mutex> lock(_mutex);
    _sessions.erase(serverId);
}

// ============================================================
//  SendMoveNotifyToServer
//
//  CS -> GS-B notification that a player is about to arrive.
//  Body layout:
//    uint64  player_id
//    uint16  token_len
//    char[]  token
// ============================================================
void ChannelPacketHandler::SendMoveNotifyToServer(uint32_t targetServerId,
                                                   uint64_t playerId,
                                                   const std::string& token)
{
    ChannelSessionRef targetSession;
    {
        std::lock_guard<std::mutex> lock(_mutex);
        auto it = _sessions.find(targetServerId);
        if (it == _sessions.end())
        {
            LOG_WARN("ChannelPacketHandler: no session for server " << targetServerId);
            return;
        }
        targetSession = it->second;
    }

    // Build payload
    uint16_t tokLen  = static_cast<uint16_t>(token.size());
    uint16_t bodyLen = 8 + 2 + tokLen;

    std::vector<BYTE> body(bodyLen);
    BYTE* p = body.data();

    for (int i = 0; i < 8; ++i) { *p++ = (playerId >> (i * 8)) & 0xFF; }
    *p++ = tokLen & 0xFF; *p++ = (tokLen >> 8) & 0xFF;
    std::memcpy(p, token.data(), tokLen);

    // Build the packet: [uint16 totalSize][uint16 pktId][body]
    uint16_t totalSz = static_cast<uint16_t>(sizeof(PacketHeader) + bodyLen);
    uint16_t pktId   = static_cast<uint16_t>(CsPktId::MOVE_NOTIFY);

    auto sendBuf = GSendBufferManager->Open(totalSz);
    BYTE* raw    = sendBuf->Buffer();
    raw[0] = totalSz & 0xFF;   raw[1] = (totalSz >> 8) & 0xFF;
    raw[2] = pktId   & 0xFF;   raw[3] = (pktId   >> 8) & 0xFF;
    std::memcpy(raw + sizeof(PacketHeader), body.data(), bodyLen);
    sendBuf->Close(totalSz);

    targetSession->Send(sendBuf);

    LOG_INFO("ChannelPacketHandler: MOVE_NOTIFY sent to server "
             << targetServerId << "  player=" << playerId);
}

// ============================================================
//  BroadcastServerList
//
//  Sends CS_SERVER_LIST to every connected GS so their caches
//  are updated immediately when a new GS joins or leaves.
// ============================================================
void ChannelPacketHandler::BroadcastServerList()
{
    std::vector<ChannelSessionRef> targets;
    {
        std::lock_guard<std::mutex> lock(_mutex);
        targets.reserve(_sessions.size());
        for (auto& [id, session] : _sessions)
            targets.push_back(session);
    }

    for (auto& session : targets)
        session->SendServerList();

    LOG_INFO("ChannelPacketHandler: BroadcastServerList -> "
             << targets.size() << " GS(s) notified");
}
