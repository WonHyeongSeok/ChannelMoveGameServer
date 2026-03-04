#pragma once
#include "PacketSession.h"

// ============================================================
//  LoginSession
//
//  Represents one client connection to the LoginServer.
//  Lifecycle: Connect -> C_LS_LOGIN -> S_LOGIN_REDIRECT -> Disconnect.
//  Each session is short-lived (seconds).
// ============================================================
class LoginSession : public PacketSession
{
public:
    explicit LoginSession(boost::asio::io_context& io_context);
    virtual ~LoginSession();

    virtual void OnConnected()    override;
    virtual void OnDisconnected() override;
    virtual void OnSend(int32 len) override;
    virtual void OnRecvPacket(BYTE* buffer, int32 len) override;

    bool IsAuthenticated() const { return _authenticated; }
    void SetAuthenticated(bool v) { _authenticated = v; }

private:
    bool _authenticated = false;
};
