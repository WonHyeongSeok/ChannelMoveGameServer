#pragma once
#include "pch.h"



enum class CsPktId : uint16_t
{
    GS_REGISTER     = 1000,
    GS_HEARTBEAT    = 1001,
    MOVE_REQUEST    = 1002,
    MOVE_RESPONSE   = 1003,
    MOVE_NOTIFY     = 1004,
    GS_LIST_REQUEST = 1005,  // GS -> CS: request all registered servers
    CS_SERVER_LIST  = 1006,  // CS -> GS: response with full server list
};

class ChannelSession : public PacketSession
{
public:
    explicit ChannelSession(boost::asio::io_context& io_context);
    void SendServerList();
    uint32_t GetServerId() const { return _serverId; }

protected:
    void OnConnected()    override;
    void OnDisconnected() override;
    void OnRecvPacket(BYTE* buffer, int32 len) override;
    void OnSend(int32 len) override {}

private:
    void HandleGsRegister   (const BYTE* body, uint16_t bodyLen);
    void HandleGsHeartbeat  (const BYTE* body, uint16_t bodyLen);
    void HandleMoveRequest  (const BYTE* body, uint16_t bodyLen);
    void HandleListRequest  (const BYTE* body, uint16_t bodyLen);


    void SendMoveResponse(uint64_t playerId, bool success,
                          const std::string& token,
                          const std::string& targetIp,
                          uint16_t targetPort,
                          const std::string& message);

    void SendMoveNotify(uint32_t targetServerId,
                        uint64_t playerId,
                        const std::string& token);

    SendBufferRef BuildRawPacket(CsPktId id,
                                  const BYTE* body, uint16_t bodyLen);

    uint32_t _serverId = 0;
};

using ChannelSessionRef = std::shared_ptr<ChannelSession>;
