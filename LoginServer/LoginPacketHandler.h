#pragma once
#include "GameProtocol.pb.h"

class LoginSession;

// ============================================================
//  LoginPacketHandler
//
//  Handles only the login-phase packets from the client.
//  After successful authentication the client is told to
//  connect to the GameServer with the issued auth token.
//
//  Supported incoming packets:
//    C_LS_LOGIN  (PKT_C_LS_LOGIN — defined in GameProtocol.proto)
//
//  Outgoing:
//    S_LOGIN_REDIRECT — success + token + game server address
//    S_LOGIN          — failure reason
// ============================================================
class LoginPacketHandler
{
public:
    static void HandlePacket(shared_ptr<LoginSession> session, BYTE* buffer, int32 len);

    // Factory: login failure
    static SendBufferRef Make_S_LOGIN_Fail(const string& reason);

    // Factory: redirect to game server
    static SendBufferRef Make_S_LOGIN_Redirect(
        const string& token, uint64 playerId,
        const string& gameServerIp, int32 gameServerPort);

private:
    static void Handle_C_LS_LOGIN(shared_ptr<LoginSession> session, BYTE* buffer, int32 len);
};
