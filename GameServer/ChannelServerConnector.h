#pragma once
#include "pch.h"

// ============================================================
//  ChannelServerConnector
//
//  GameServer-side outbound TCP client that connects to the
//  ChannelServer on startup and maintains the connection.
//
//  Responsibilities:
//    1. Register this GS with the ChannelServer (GS_REGISTER).
//    2. Send periodic heartbeats with the current player count.
//    3. Request a channel transfer on behalf of a player
//       (MOVE_REQUEST) and return the token+address to the caller.
//    4. Receive MOVE_NOTIFY from CS and prepare to accept an
//       incoming player.
//
//  Internal packet IDs (mirror of CsPktId in ChannelSession.h):
//    GS_REGISTER   = 1000
//    GS_HEARTBEAT  = 1001
//    MOVE_REQUEST  = 1002
//    MOVE_RESPONSE = 1003
//    MOVE_NOTIFY   = 1004
// ============================================================

// Matches CsPktId in ChannelSession.h
enum class CsClientPktId : uint16_t
{
    GS_REGISTER     = 1000,
    GS_HEARTBEAT    = 1001,
    MOVE_REQUEST    = 1002,
    MOVE_RESPONSE   = 1003,
    MOVE_NOTIFY     = 1004,
    GS_LIST_REQUEST = 1005,  // GS -> CS: request full server list
    CS_SERVER_LIST  = 1006,  // CS -> GS: server list response
};

// One entry in the cached channel list
struct CachedServerInfo
{
    uint32_t    serverId       = 0;
    std::string ip;
    uint16_t    port           = 0;
    std::string channelName;
    int32_t     currentPlayers = 0;
    int32_t     maxPlayers     = 0;
    bool        available      = true;
};

// Result of a MOVE_REQUEST
struct MoveRequestResult
{
    bool        success = false;
    std::string token;
    std::string targetIp;
    uint16_t    targetPort = 0;
    std::string message;
};

// ============================================================
//  PendingMoveRequest  — awaits MOVE_RESPONSE from CS
// ============================================================
struct PendingMoveRequest
{
    uint64_t playerId = 0;
    std::function<void(const MoveRequestResult&)> callback;
};

// ============================================================
//  ChannelServerConnector  (singleton)
// ============================================================
class ChannelServerConnector
{
public:
    static ChannelServerConnector& Instance();

    // Connect to ChannelServer and send GS_REGISTER.
    // Called once during GameServer startup.
    void Start(const std::string& csIp, uint16_t csPort,
               uint32_t myServerId,
               const std::string& myIp,  uint16_t myPort,
               const std::string& channelName,
               int32_t maxPlayers);

    // Stop heartbeat thread and close the socket.
    void Stop();

    // Request a channel transfer for a player.
    // callback is invoked on the IO thread when the response arrives.
    void RequestChannelMove(uint64_t playerId,
                            uint32_t targetServerId,
                            std::function<void(const MoveRequestResult&)> callback);

    // Register a callback invoked when CS tells this GS to expect
    // an incoming player (MOVE_NOTIFY).
    // cb(playerId, token)
    void SetMoveNotifyCallback(
        std::function<void(uint64_t playerId, const std::string& token)> cb);

    // Called by GameRoom / GameSession to update the heartbeat count.
    void SetPlayerCount(int32_t count);

    // Request an updated server list from CS (async — updates internal cache).
    void RequestServerList();

    // Returns the last server list received from CS.
    std::vector<CachedServerInfo> GetCachedChannelList() const;

private:
    ChannelServerConnector() = default;
    ~ChannelServerConnector() { Stop(); }

    bool Connect(const std::string& ip, uint16_t port);
    void SendGsRegister();
    void HeartbeatLoop();
    void RecvLoop();

    // Send raw bytes
    bool SendRaw(const BYTE* data, int32_t len);

    // Build a packet: [uint16 totalSize][uint16 id][body]
    std::vector<BYTE> BuildPacket(CsClientPktId id,
                                   const BYTE* body, uint16_t bodyLen);

    // Handle incoming packets from CS
    void OnPacket(uint16_t pktId, const BYTE* body, uint16_t bodyLen);
    void OnMoveResponse(const BYTE* body, uint16_t bodyLen);
    void OnMoveNotify  (const BYTE* body, uint16_t bodyLen);
    void OnServerList  (const BYTE* body, uint16_t bodyLen);

    // ---- Config ----
    std::string  _csIp;
    uint16_t     _csPort     = 9090;
    uint32_t     _myServerId = 0;
    std::string  _myIp;
    uint16_t     _myPort     = 8080;
    std::string  _channelName;
    int32_t      _maxPlayers = 10;

    // ---- State ----
    SOCKET       _socket     = INVALID_SOCKET;
    std::atomic<int32_t>  _playerCount{ 0 };
    std::atomic<bool>     _running{ false };

    std::thread  _heartbeatThread;
    std::thread  _recvThread;

    // ---- Pending move requests ----
    std::mutex   _pendingMutex;
    std::unordered_map<uint64_t, PendingMoveRequest> _pending; // keyed by playerId

    // ---- MOVE_NOTIFY callback ----
    std::mutex   _notifyCbMutex;
    std::function<void(uint64_t, const std::string&)> _moveNotifyCb;

    // ---- Cached channel list (updated by CS_SERVER_LIST response) ----
    mutable std::mutex            _serverListMutex;
    std::vector<CachedServerInfo> _cachedServerList;
};
