#include "pch.h"
#include "ChannelServerConnector.h"

// ============================================================
//  Wire helpers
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
    inline void WriteU32(BYTE* p, uint32_t v)
    {
        p[0] = v & 0xFF; p[1] = (v >> 8) & 0xFF;
        p[2] = (v >> 16) & 0xFF; p[3] = (v >> 24) & 0xFF;
    }
    inline void WriteU64(BYTE* p, uint64_t v)
    {
        for (int i = 0; i < 8; ++i) p[i] = (v >> (i * 8)) & 0xFF;
    }
}

// ============================================================
//  Singleton
// ============================================================
ChannelServerConnector& ChannelServerConnector::Instance()
{
    static ChannelServerConnector instance;
    return instance;
}

// ============================================================
//  Start
// ============================================================
void ChannelServerConnector::Start(const std::string& csIp, uint16_t csPort,
                                    uint32_t myServerId,
                                    const std::string& myIp,  uint16_t myPort,
                                    const std::string& channelName,
                                    int32_t maxPlayers)
{
    _csIp        = csIp;
    _csPort      = csPort;
    _myServerId  = myServerId;
    _myIp        = myIp;
    _myPort      = myPort;
    _channelName = channelName;
    _maxPlayers  = maxPlayers;

    if (!Connect(csIp, csPort))
    {
        LOG_ERROR("ChannelServerConnector: failed to connect to CS "
                  << csIp << ":" << csPort);
        return;
    }

    _running = true;
    SendGsRegister();
    RequestServerList();   // fetch initial channel list right after registration

    _heartbeatThread = std::thread(&ChannelServerConnector::HeartbeatLoop, this);
    _recvThread      = std::thread(&ChannelServerConnector::RecvLoop,      this);

    LOG_INFO("ChannelServerConnector: connected to CS "
             << csIp << ":" << csPort
             << "  serverId=" << myServerId);
}

// ============================================================
//  Stop
// ============================================================
void ChannelServerConnector::Stop()
{
    _running = false;
    if (_socket != INVALID_SOCKET)
    {
        ::closesocket(_socket);
        _socket = INVALID_SOCKET;
    }
    if (_heartbeatThread.joinable()) _heartbeatThread.join();
    if (_recvThread.joinable())       _recvThread.join();
}

// ============================================================
//  Connect — blocking Winsock connect
// ============================================================
bool ChannelServerConnector::Connect(const std::string& ip, uint16_t port)
{
    _socket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (_socket == INVALID_SOCKET)
    {
        LOG_ERROR("ChannelServerConnector: socket() failed " << ::WSAGetLastError());
        return false;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port   = ::htons(port);
    ::inet_pton(AF_INET, ip.c_str(), &addr.sin_addr);

    if (::connect(_socket, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR)
    {
        LOG_ERROR("ChannelServerConnector: connect() failed " << ::WSAGetLastError());
        ::closesocket(_socket);
        _socket = INVALID_SOCKET;
        return false;
    }
    return true;
}

// ============================================================
//  SendGsRegister
//
//  Body:
//    uint32  server_id
//    uint16  port
//    uint32  max_players
//    uint16  ip_len
//    char[]  ip
//    uint16  name_len
//    char[]  channel_name
// ============================================================
void ChannelServerConnector::SendGsRegister()
{
    uint16_t ipLen   = static_cast<uint16_t>(_myIp.size());
    uint16_t nameLen = static_cast<uint16_t>(_channelName.size());
    uint16_t bodyLen = 4 + 2 + 4 + 2 + ipLen + 2 + nameLen;

    std::vector<BYTE> body(bodyLen);
    BYTE* p = body.data();

    WriteU32(p, _myServerId);          p += 4;
    WriteU16(p, _myPort);              p += 2;
    WriteU32(p, static_cast<uint32_t>(_maxPlayers)); p += 4;
    WriteU16(p, ipLen);                p += 2;
    std::memcpy(p, _myIp.data(), ipLen); p += ipLen;
    WriteU16(p, nameLen);              p += 2;
    std::memcpy(p, _channelName.data(), nameLen);

    auto pkt = BuildPacket(CsClientPktId::GS_REGISTER, body.data(), bodyLen);
    SendRaw(pkt.data(), static_cast<int32_t>(pkt.size()));
}

// ============================================================
//  HeartbeatLoop  — sends GS_HEARTBEAT every 5 seconds
//
//  Body:
//    uint32  server_id
//    int32   current_players
// ============================================================
void ChannelServerConnector::HeartbeatLoop()
{
    while (_running)
    {
        std::this_thread::sleep_for(std::chrono::seconds(5));
        if (!_running) break;

        BYTE body[8];
        WriteU32(body,     _myServerId);
        WriteU32(body + 4, static_cast<uint32_t>(_playerCount.load()));

        auto pkt = BuildPacket(CsClientPktId::GS_HEARTBEAT, body, 8);
        if (!SendRaw(pkt.data(), static_cast<int32_t>(pkt.size())))
        {
            LOG_ERROR("ChannelServerConnector: heartbeat send failed, CS connection lost");
            break;
        }
    }
}

// ============================================================
//  RecvLoop  — reads from CS socket and dispatches packets
// ============================================================
void ChannelServerConnector::RecvLoop()
{
    std::vector<BYTE> recvBuf;
    recvBuf.reserve(4096);

    BYTE tmp[1024];
    while (_running)
    {
        int32_t n = ::recv(_socket, reinterpret_cast<char*>(tmp), sizeof(tmp), 0);
        if (n <= 0)
        {
            if (_running)
                LOG_ERROR("ChannelServerConnector: CS connection closed (recv=" << n << ")");
            _running = false;
            break;
        }
        recvBuf.insert(recvBuf.end(), tmp, tmp + n);

        // Parse packets
        size_t consumed = 0;
        while (recvBuf.size() - consumed >= 4)
        {
            const BYTE* p   = recvBuf.data() + consumed;
            uint16_t totalSz = ReadU16(p);
            uint16_t pktId   = ReadU16(p + 2);

            if (totalSz < 4)
            {
                LOG_ERROR("ChannelServerConnector: bad packet from CS size=" << totalSz);
                _running = false;
                break;
            }
            if (recvBuf.size() - consumed < totalSz)
                break;  // wait for more

            const BYTE* body    = p + 4;
            uint16_t    bodyLen = totalSz - 4;
            OnPacket(pktId, body, bodyLen);
            consumed += totalSz;
        }

        if (consumed > 0)
            recvBuf.erase(recvBuf.begin(),
                          recvBuf.begin() + static_cast<ptrdiff_t>(consumed));
    }
}

// ============================================================
//  OnPacket
// ============================================================
void ChannelServerConnector::OnPacket(uint16_t pktId, const BYTE* body, uint16_t bodyLen)
{
    switch (static_cast<CsClientPktId>(pktId))
    {
    case CsClientPktId::MOVE_RESPONSE:  OnMoveResponse(body, bodyLen); break;
    case CsClientPktId::MOVE_NOTIFY:    OnMoveNotify  (body, bodyLen); break;
    case CsClientPktId::CS_SERVER_LIST: OnServerList  (body, bodyLen); break;
    default:
        LOG_WARN("ChannelServerConnector: unknown pkt from CS id=" << pktId);
        break;
    }
}

// ============================================================
//  OnMoveResponse  (CS -> GS-A)
//
//  Body:
//    uint64  player_id
//    uint8   success
//    uint16  target_port
//    uint16  ip_len
//    char[]  target_ip
//    uint16  token_len
//    char[]  token
//    uint16  msg_len
//    char[]  message
// ============================================================
void ChannelServerConnector::OnMoveResponse(const BYTE* body, uint16_t bodyLen)
{
    if (bodyLen < 11)
    {
        LOG_WARN("ChannelServerConnector: MOVE_RESPONSE too short");
        return;
    }
    const BYTE* p = body;
    uint64_t playerId   = ReadU64(p); p += 8;
    bool     success    = (*p++ != 0);
    uint16_t targetPort = ReadU16(p); p += 2;

    uint16_t ipLen = ReadU16(p); p += 2;
    std::string targetIp(reinterpret_cast<const char*>(p), ipLen); p += ipLen;

    uint16_t tokLen = ReadU16(p); p += 2;
    std::string token(reinterpret_cast<const char*>(p), tokLen); p += tokLen;

    uint16_t msgLen = ReadU16(p); p += 2;
    std::string message(reinterpret_cast<const char*>(p), msgLen);

    MoveRequestResult result;
    result.success    = success;
    result.token      = token;
    result.targetIp   = targetIp;
    result.targetPort = targetPort;
    result.message    = message;

    // Find and invoke the pending callback
    std::lock_guard<std::mutex> lock(_pendingMutex);
    auto it = _pending.find(playerId);
    if (it != _pending.end())
    {
        it->second.callback(result);
        _pending.erase(it);
    }
    else
    {
        LOG_WARN("ChannelServerConnector: MOVE_RESPONSE for unknown player " << playerId);
    }
}

// ============================================================
//  OnMoveNotify  (CS -> GS-B)
//
//  Body:
//    uint64  player_id
//    uint16  token_len
//    char[]  token
// ============================================================
void ChannelServerConnector::OnMoveNotify(const BYTE* body, uint16_t bodyLen)
{
    if (bodyLen < 10)
    {
        LOG_WARN("ChannelServerConnector: MOVE_NOTIFY too short");
        return;
    }
    uint64_t playerId = ReadU64(body);
    uint16_t tokLen   = ReadU16(body + 8);
    std::string token(reinterpret_cast<const char*>(body + 10), tokLen);

    LOG_INFO("ChannelServerConnector: MOVE_NOTIFY  player=" << playerId
             << "  token=" << token.substr(0, 8) << "...");

    std::lock_guard<std::mutex> lock(_notifyCbMutex);
    if (_moveNotifyCb)
        _moveNotifyCb(playerId, token);
}

// ============================================================
//  RequestChannelMove
// ============================================================
void ChannelServerConnector::RequestChannelMove(
    uint64_t playerId,
    uint32_t targetServerId,
    std::function<void(const MoveRequestResult&)> callback)
{
    // Register pending request
    {
        std::lock_guard<std::mutex> lock(_pendingMutex);
        PendingMoveRequest req;
        req.playerId = playerId;
        req.callback = std::move(callback);
        _pending[playerId] = std::move(req);
    }

    // Body: uint64 player_id + uint32 target_server_id = 12 bytes
    BYTE body[12];
    WriteU64(body,     playerId);
    WriteU32(body + 8, targetServerId);

    auto pkt = BuildPacket(CsClientPktId::MOVE_REQUEST, body, 12);
    if (!SendRaw(pkt.data(), static_cast<int32_t>(pkt.size())))
    {
        LOG_ERROR("ChannelServerConnector: failed to send MOVE_REQUEST");
        // Invoke callback with failure
        MoveRequestResult fail;
        fail.success = false;
        fail.message = "CS connection lost";
        callback(fail);

        std::lock_guard<std::mutex> lock(_pendingMutex);
        _pending.erase(playerId);
    }
}

// ============================================================
//  SetMoveNotifyCallback
// ============================================================
void ChannelServerConnector::SetMoveNotifyCallback(
    std::function<void(uint64_t, const std::string&)> cb)
{
    std::lock_guard<std::mutex> lock(_notifyCbMutex);
    _moveNotifyCb = std::move(cb);
}

// ============================================================
//  SetPlayerCount
// ============================================================
void ChannelServerConnector::SetPlayerCount(int32_t count)
{
    _playerCount = count;
}

// ============================================================
//  SendRaw
// ============================================================
bool ChannelServerConnector::SendRaw(const BYTE* data, int32_t len)
{
    if (_socket == INVALID_SOCKET) return false;
    int32_t sent = 0;
    while (sent < len)
    {
        int32_t n = ::send(_socket,
                           reinterpret_cast<const char*>(data + sent),
                           len - sent, 0);
        if (n <= 0)
        {
            LOG_ERROR("ChannelServerConnector: send() failed " << ::WSAGetLastError());
            return false;
        }
        sent += n;
    }
    return true;
}

// ============================================================
//  BuildPacket
// ============================================================
std::vector<BYTE> ChannelServerConnector::BuildPacket(CsClientPktId id,
                                                       const BYTE*   body,
                                                       uint16_t      bodyLen)
{
    uint16_t totalSz = 4 + bodyLen;
    std::vector<BYTE> buf(totalSz);
    WriteU16(buf.data(),     totalSz);
    WriteU16(buf.data() + 2, static_cast<uint16_t>(id));
    if (bodyLen > 0 && body)
        std::memcpy(buf.data() + 4, body, bodyLen);
    return buf;
}

// ============================================================
//  RequestServerList  —  send GS_LIST_REQUEST (no body)
// ============================================================
void ChannelServerConnector::RequestServerList()
{
    auto pkt = BuildPacket(CsClientPktId::GS_LIST_REQUEST, nullptr, 0);
    if (SendRaw(pkt.data(), static_cast<int32_t>(pkt.size())))
        LOG_INFO("ChannelServerConnector: GS_LIST_REQUEST sent to CS");
    else
        LOG_WARN("ChannelServerConnector: GS_LIST_REQUEST send failed");
}

// ============================================================
//  GetCachedChannelList  —  returns the last snapshot from CS
// ============================================================
std::vector<CachedServerInfo> ChannelServerConnector::GetCachedChannelList() const
{
    std::lock_guard<std::mutex> lock(_serverListMutex);
    return _cachedServerList;
}

// ============================================================
//  OnServerList  (CS -> GS: CS_SERVER_LIST)
//
//  Body format (mirrors SendServerList in ChannelSession.cpp):
//    uint16  server_count
//    per server:
//      uint32  server_id
//      uint16  port
//      int32   current_players
//      int32   max_players
//      uint8   available
//      uint16  ip_len   + char[] ip
//      uint16  name_len + char[] channel_name
// ============================================================
void ChannelServerConnector::OnServerList(const BYTE* body, uint16_t bodyLen)
{
    if (bodyLen < 2) return;
    const BYTE* p = body;

    uint16_t count = ReadU16(p); p += 2;

    std::vector<CachedServerInfo> list;
    list.reserve(count);

    for (uint16_t i = 0; i < count; ++i)
    {
        if (static_cast<size_t>(p - body) + 13 > bodyLen) break;

        CachedServerInfo info;
        info.serverId = ReadU32(p); p += 4;
        info.port     = ReadU16(p); p += 2;
        info.currentPlayers = static_cast<int32_t>(ReadU32(p)); p += 4;
        info.maxPlayers     = static_cast<int32_t>(ReadU32(p)); p += 4;
        info.available      = (*p++ != 0);

        uint16_t ipLen = ReadU16(p); p += 2;
        if (static_cast<size_t>(p - body) + ipLen > bodyLen) break;
        info.ip.assign(reinterpret_cast<const char*>(p), ipLen); p += ipLen;

        uint16_t nameLen = ReadU16(p); p += 2;
        if (static_cast<size_t>(p - body) + nameLen > bodyLen) break;
        info.channelName.assign(reinterpret_cast<const char*>(p), nameLen); p += nameLen;

        list.push_back(std::move(info));
    }

    {
        std::lock_guard<std::mutex> lock(_serverListMutex);
        _cachedServerList = std::move(list);
    }

    LOG_INFO("ChannelServerConnector: CS_SERVER_LIST received — "
             << _cachedServerList.size() << " servers cached");
}
