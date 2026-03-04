#include "pch.h"
#include "../GameServer/Logger.h"
#include "LoginSession.h"
#include "LoginPacketHandler.h"

LoginSession::LoginSession(boost::asio::io_context& io_context)
    : PacketSession(io_context)
{
}

LoginSession::~LoginSession()
{
}

void LoginSession::OnConnected()
{
    LOG_INFO("[LoginSession] Client connected [ID: " << GetSessionId() << "]");
}

void LoginSession::OnDisconnected()
{
    LOG_INFO("[LoginSession] Client disconnected [ID: " << GetSessionId() << "]");
}

void LoginSession::OnSend(int32 len)
{
    // no-op for login server
}

void LoginSession::OnRecvPacket(BYTE* buffer, int32 len)
{
    LoginPacketHandler::HandlePacket(
        static_pointer_cast<LoginSession>(shared_from_this()),
        buffer, len);
}
