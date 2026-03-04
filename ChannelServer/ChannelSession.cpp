#include "pch.h"
#include "ChannelSession.h"
#include "ChannelManager.h"
#include "ChannelPacketHandler.h"

// ============================================================
//  Wire format helpers
// ============================================================
namespace
{
    inline uint16_t ReadU16(const BYTE* p)
    {
        return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
    }
    inline uint32_t ReadU32(const BYTE* p)
    {
        return  static_cast<uint32_t>(p[0])
              | (static_cast<uint32_t>(p[1]) << 8)
              | (static_cast<uint32_t>(p[2]) << 16)
              | (static_cast<uint32_t>(p[3]) << 24);
    }
    inline uint64_t ReadU64(const BYTE* p)
    {
        return  static_cast<uint64_t>(p[0])
              | (static_cast<uint64_t>(p[1]) << 8)
              | (static_cast<uint64_t>(p[2]) << 16)
              | (static_cast<uint64_t>(p[3]) << 24)
              | (static_cast<uint64_t>(p[4]) << 32)
              | (static_cast<uint64_t>(p[5]) << 40)
              | (static_cast<uint64_t>(p[6]) << 48)
              | (static_cast<uint64_t>(p[7]) << 56);
    }
    inline void WriteU16(BYTE* p, uint16_t v)
    {
        p[0] = v & 0xFF; p[1] = (v >> 8) & 0xFF;
    }
}

// ============================================================
//  Constructor
// ============================================================
ChannelSession::ChannelSession(boost::asio::io_context& io_context)
    : PacketSession(io_context)
{
}

// ============================================================
//  OnConnected / OnDisconnected
// ============================================================
void ChannelSession::OnConnected()
{
    LOG_INFO("ChannelSession: GameServer connected");
}

void ChannelSession::OnDisconnected()
{
    if (_serverId != 0)
    {
        ChannelManager::Instance().UnregisterServer(_serverId);
        ChannelPacketHandler::UnregisterSession(_serverId);
        LOG_INFO("ChannelSession: GS unregistered on disconnect  id=" << _serverId);
    }
    else
    {
        LOG_INFO("ChannelSession: unnamed GS disconnected");
    }
}

// ============================================================
//  OnRecvPacket
//  PacketSession이 헤더 파싱을 완료하고 [header+body] 전달.
// ============================================================
void ChannelSession::OnRecvPacket(BYTE* buffer, int32 len)
{
    if (len < static_cast<int32>(sizeof(PacketHeader)))
        return;

    PacketHeader* header = reinterpret_cast<PacketHeader*>(buffer);
    uint16_t pktId  = header->id;

    const BYTE* body    = buffer + sizeof(PacketHeader);
    uint16_t    bodyLen = static_cast<uint16_t>(len - static_cast<int32>(sizeof(PacketHeader)));

    switch (static_cast<CsPktId>(pktId))
    {
    case CsPktId::GS_REGISTER:     HandleGsRegister (body, bodyLen); break;
    case CsPktId::GS_HEARTBEAT:    HandleGsHeartbeat(body, bodyLen); break;
    case CsPktId::MOVE_REQUEST:    HandleMoveRequest (body, bodyLen); break;
    case CsPktId::GS_LIST_REQUEST: HandleListRequest (body, bodyLen); break;
    default:
        LOG_WARN("ChannelSession: unknown pktId=" << pktId);
        break;
    }
}

// ============================================================
//  HandleGsRegister
//  Body: uint32 server_id | uint16 port | uint32 max_players |
//        uint16 ip_len | char[] ip | uint16 name_len | char[] channel_name
// ============================================================
void ChannelSession::HandleGsRegister(const BYTE* body, uint16_t bodyLen)
{
    if (bodyLen < 12)
    {
        LOG_WARN("ChannelSession: GS_REGISTER body too short (" << bodyLen << ")");
        return;
    }

    const BYTE* p = body;
    uint32_t serverId   = ReadU32(p); p += 4;
    uint16_t port       = ReadU16(p); p += 2;
    uint32_t maxPlayers = ReadU32(p); p += 4;
    uint16_t ipLen      = ReadU16(p); p += 2;

    if (bodyLen < static_cast<uint16_t>(12 + ipLen + 2))
        return;
    std::string ip(reinterpret_cast<const char*>(p), ipLen); p += ipLen;

    uint16_t nameLen = ReadU16(p); p += 2;
    if (bodyLen < static_cast<uint16_t>(12 + ipLen + 2 + nameLen))
        return;
    std::string channelName(reinterpret_cast<const char*>(p), nameLen);

    _serverId = serverId;
    ChannelManager::Instance().RegisterServer(serverId, ip,
        static_cast<uint16_t>(port), channelName, static_cast<int32_t>(maxPlayers));

    ChannelPacketHandler::RegisterSession(serverId,
        std::static_pointer_cast<ChannelSession>(shared_from_this()));

    // Notify all connected GS servers that the topology changed.
    // Without this, existing GS servers (e.g. GS-A) never learn that
    // a new GS (e.g. GS-B) joined and their channel-list cache stays stale.
    ChannelPacketHandler::BroadcastServerList();

    LOG_INFO("ChannelSession: GS " << serverId << " registered -> broadcast sent to all GS");
}

// ============================================================
//  HandleGsHeartbeat
//  Body: uint32 server_id | int32 current_players
// ============================================================
void ChannelSession::HandleGsHeartbeat(const BYTE* body, uint16_t bodyLen)
{
    if (bodyLen < 8) return;
    uint32_t serverId = ReadU32(body);
    int32_t  count    = static_cast<int32_t>(ReadU32(body + 4));
    ChannelManager::Instance().UpdatePlayerCount(serverId, count);
}

// ============================================================
//  HandleMoveRequest
//  Body: uint64 player_id | uint32 target_server_id
// ============================================================
void ChannelSession::HandleMoveRequest(const BYTE* body, uint16_t bodyLen)
{
    if (bodyLen < 12)
    {
        LOG_WARN("ChannelSession: MOVE_REQUEST body too short");
        return;
    }

    uint64_t playerId       = ReadU64(body);
    uint32_t targetServerId = ReadU32(body + 8);

    auto targetOpt = ChannelManager::Instance().GetServer(targetServerId);
    if (!targetOpt)
    {
        LOG_WARN("ChannelSession: target server not found id=" << targetServerId);
        SendMoveResponse(playerId, false, "", "", 0, "Target server not found");
        return;
    }
    if (!targetOpt->available())
    {
        LOG_WARN("ChannelSession: target server full id=" << targetServerId);
        SendMoveResponse(playerId, false, "", "", 0, "Target server is full");
        return;
    }

    std::string token = ChannelManager::Instance().IssueTransferToken(playerId, targetServerId);

    SendMoveNotify(targetServerId, playerId, token);
    SendMoveResponse(playerId, true, token, targetOpt->ip, targetOpt->port, "OK");

    LOG_INFO("ChannelSession: channel move authorised"
             << "  player=" << playerId
             << "  target=" << targetServerId
             << "  token=" << token.substr(0, 8) << "...");

    // Green console marker — show all server player counts for screen recording
    {
        auto servers = ChannelManager::Instance().GetServerList();
        std::cout << "\033[92m"   // bright green
                  << "+--------------------------------------------------+\n"
                  << "| [*] [ChannelServer] CHANNEL MOVE APPROVED        |\n"
                  << "|     player=" << playerId
                  << "  -> server " << targetServerId << "\n"
                  << "|     Server status:\n";
        for (const auto& s : servers)
        {
            std::cout << "|       [" << s.channelName << "]"
                      << "  players=" << s.currentPlayers << "/" << s.maxPlayers
                      << (s.available() ? "  (available)" : "  (FULL)") << "\n";
        }
        std::cout << "+--------------------------------------------------+"
                  << "\033[0m" << std::endl;
    }
}

// ============================================================
//  BuildRawPacket
// ============================================================
SendBufferRef ChannelSession::BuildRawPacket(CsPktId id,
                                              const BYTE* body,
                                              uint16_t bodyLen)
{
    uint16_t totalSz = static_cast<uint16_t>(sizeof(PacketHeader) + bodyLen);
    SendBufferRef sendBuf = GSendBufferManager->Open(totalSz);

    BYTE* p = sendBuf->Buffer();
    WriteU16(p,     totalSz);
    WriteU16(p + 2, static_cast<uint16_t>(id));
    if (bodyLen > 0 && body)
        std::memcpy(p + sizeof(PacketHeader), body, bodyLen);

    sendBuf->Close(totalSz);
    return sendBuf;
}

// ============================================================
//  SendMoveResponse  (CS -> GS-A)
//  Body: uint64 player_id | uint8 success | uint16 port |
//        uint16 ip_len + ip | uint16 tok_len + token |
//        uint16 msg_len + message
// ============================================================
void ChannelSession::SendMoveResponse(uint64_t playerId, bool success,
                                       const std::string& token,
                                       const std::string& targetIp,
                                       uint16_t targetPort,
                                       const std::string& message)
{
    uint16_t ipLen  = static_cast<uint16_t>(targetIp.size());
    uint16_t tokLen = static_cast<uint16_t>(token.size());
    uint16_t msgLen = static_cast<uint16_t>(message.size());
    uint16_t bodyLen = 8 + 1 + 2 + 2 + ipLen + 2 + tokLen + 2 + msgLen;

    std::vector<BYTE> buf(bodyLen);
    BYTE* p = buf.data();

    for (int i = 0; i < 8; ++i) { *p++ = static_cast<BYTE>((playerId >> (i * 8)) & 0xFF); }
    *p++ = success ? 1 : 0;
    WriteU16(p, targetPort); p += 2;
    WriteU16(p, ipLen);      p += 2;
    std::memcpy(p, targetIp.data(), ipLen); p += ipLen;
    WriteU16(p, tokLen);     p += 2;
    std::memcpy(p, token.data(), tokLen); p += tokLen;
    WriteU16(p, msgLen);     p += 2;
    std::memcpy(p, message.data(), msgLen);

    Send(BuildRawPacket(CsPktId::MOVE_RESPONSE, buf.data(), bodyLen));
}

// ============================================================
//  SendMoveNotify  — ChannelPacketHandler
// ============================================================
void ChannelSession::SendMoveNotify(uint32_t targetServerId,
                                     uint64_t playerId,
                                     const std::string& token)
{
    ChannelPacketHandler::SendMoveNotifyToServer(targetServerId, playerId, token);
}

// ============================================================
//  HandleListRequest  (GS -> CS: GS_LIST_REQUEST)
//  No body required — just respond with the full server list.
// ============================================================
void ChannelSession::HandleListRequest(const BYTE* /*body*/, uint16_t /*bodyLen*/)
{
    LOG_INFO("ChannelSession: GS_LIST_REQUEST from server id=" << _serverId);
    SendServerList();
}

// ============================================================
//  SendServerList  (CS -> GS: CS_SERVER_LIST)
//
//  Body format:
//    uint16  server_count
//    per server:
//      uint32  server_id
//      uint16  port
//      int32   current_players
//      int32   max_players
//      uint8   available  (1/0)
//      uint16  ip_len   + char[] ip
//      uint16  name_len + char[] channel_name
// ============================================================
void ChannelSession::SendServerList()
{
    auto servers = ChannelManager::Instance().GetServerList();

    // Calculate body size
    uint16_t bodyLen = 2; // server_count (uint16)
    for (const auto& s : servers)
    {
        bodyLen += static_cast<uint16_t>(
            4 + 2 + 4 + 4 + 1 +
            2 + s.ip.size() +
            2 + s.channelName.size());
    }

    std::vector<BYTE> buf(bodyLen);
    BYTE* p = buf.data();

    WriteU16(p, static_cast<uint16_t>(servers.size())); p += 2;
    for (const auto& s : servers)
    {
        uint16_t ipLen   = static_cast<uint16_t>(s.ip.size());
        uint16_t nameLen = static_cast<uint16_t>(s.channelName.size());

        // uint32 server_id
        p[0] = s.serverId & 0xFF; p[1] = (s.serverId >> 8) & 0xFF;
        p[2] = (s.serverId >> 16) & 0xFF; p[3] = (s.serverId >> 24) & 0xFF; p += 4;

        // uint16 port
        WriteU16(p, s.port); p += 2;

        // int32 current_players
        uint32_t cp = static_cast<uint32_t>(s.currentPlayers);
        p[0] = cp & 0xFF; p[1] = (cp >> 8) & 0xFF;
        p[2] = (cp >> 16) & 0xFF; p[3] = (cp >> 24) & 0xFF; p += 4;

        // int32 max_players
        uint32_t mp = static_cast<uint32_t>(s.maxPlayers);
        p[0] = mp & 0xFF; p[1] = (mp >> 8) & 0xFF;
        p[2] = (mp >> 16) & 0xFF; p[3] = (mp >> 24) & 0xFF; p += 4;
        // uint8 available
        *p++ = s.available() ? 1 : 0;

        // ip
        WriteU16(p, ipLen); p += 2;
        std::memcpy(p, s.ip.data(), ipLen); p += ipLen;
        // name
        WriteU16(p, nameLen); p += 2;
        std::memcpy(p, s.channelName.data(), nameLen); p += nameLen;
    }

    Send(BuildRawPacket(CsPktId::CS_SERVER_LIST, buf.data(), bodyLen));
    LOG_INFO("ChannelSession: CS_SERVER_LIST sent (" << servers.size() << " servers) to GS " << _serverId);
}
