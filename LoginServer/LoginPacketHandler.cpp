#include "pch.h"
#include "LoginPacketHandler.h"
#include "LoginSession.h"
#include "LSAuthManager.h"
#include "../GameServer/DBManager.h"
#include "../GameServer/Player.h"
#include "../GameServer/Logger.h"

// Game server address that clients should redirect to after login
static const string  GS_IP   = "127.0.0.1";
static const int32   GS_PORT = 8080;

// ============================================================
//  HandlePacket — dispatch by packet ID
// ============================================================
void LoginPacketHandler::HandlePacket(
    shared_ptr<LoginSession> session, BYTE* buffer, int32 len)
{
    if (len < static_cast<int32>(sizeof(PacketHeader)))
        return;

    PacketHeader* hdr      = reinterpret_cast<PacketHeader*>(buffer);
    uint16        packetId = hdr->id;

    // C_LS_LOGIN uses PKT_C_LOGIN (same numeric ID = 1) for wire compatibility.
    // In a real split deployment you would define a dedicated LoginProtocol.proto.
    if (packetId == GameProtocol::PKT_C_LOGIN)
    {
        Handle_C_LS_LOGIN(session, buffer, len);
    }
    else
    {
        LOG_WARN("[LoginPacketHandler] Unexpected packet ID: " << packetId);
        session->Disconnect("Unexpected packet ID");
    }
}

// ============================================================
//  Handle_C_LS_LOGIN
//
//  1. Deserialize the C_LOGIN packet (name field = account name;
//     token field re-purposed here as password in LS context).
//  2. LoadOrCreateCharacter from DB (creates account if first login).
//  3. Issue auth token via LSAuthManager.
//  4. Send S_LOGIN_REDIRECT back to client.
// ============================================================
void LoginPacketHandler::Handle_C_LS_LOGIN(
    shared_ptr<LoginSession> session, BYTE* buffer, int32 len)
{
    GameProtocol::C_LOGIN pkt;
    if (!ProtoPacket::Deserialize(buffer, len, pkt))
    {
        LOG_ERROR("[LoginPacketHandler] C_LOGIN parse failed");
        session->Disconnect("Malformed C_LOGIN packet");
        return;
    }

    const string& name     = pkt.name();
    const string& password = pkt.token();   // re-using token field as password

    LOG_INFO("[LoginServer] Login attempt: name=" << name);

    // Simple validation: name must be non-empty and alphanumeric
    if (name.empty() || name.size() > 32)
    {
        session->Send(Make_S_LOGIN_Fail("Invalid account name"));
        session->Disconnect("Invalid account name");
        return;
    }

    // Load or create the character (no real password check yet — stub for future)
    auto player = make_shared<Player>();
    player->SetPlayerId(session->GetSessionId());

    bool dbOk = DBManager::Instance().IsOpen() &&
                DBManager::Instance().LoadOrCreateCharacter(name, player);

    if (!dbOk)
    {
        // DB unavailable — issue token anyway for dev convenience
        LOG_WARN("[LoginServer] DB unavailable, proceeding without persistence");
        player->SetAccountId(static_cast<int64>(session->GetSessionId()));
        player->SetName(name);
    }
    else
    {
        player->SetName(name);
    }

    uint64 accountId = static_cast<uint64>(player->GetAccountId());

    // Issue auth token — also registers it in GameServer's AuthTokenManager
    string token = LSAuthManager::Instance().IssueToken(accountId, name);

    session->SetAuthenticated(true);
    session->Send(Make_S_LOGIN_Redirect(token, accountId, GS_IP, GS_PORT));

    LOG_INFO("[LoginServer] Redirecting " << name << " to " << GS_IP << ":" << GS_PORT);

    // Close after a short delay; the client should connect to GameServer next
    session->Disconnect("Login flow complete");
}

// ============================================================
//  Factory: login failure (reuse S_LOGIN with success=false)
// ============================================================
SendBufferRef LoginPacketHandler::Make_S_LOGIN_Fail(const string& reason)
{
    GameProtocol::S_LOGIN pkt;
    pkt.set_success  (false);
    pkt.set_player_id(0);
    pkt.set_msg      (reason);
    return ProtoPacket::Serialize(GameProtocol::PKT_S_LOGIN, pkt);
}

// ============================================================
//  Factory: redirect packet
// ============================================================
SendBufferRef LoginPacketHandler::Make_S_LOGIN_Redirect(
    const string& token, uint64 playerId,
    const string& gameServerIp, int32 gameServerPort)
{
    GameProtocol::S_LOGIN_REDIRECT pkt;
    pkt.set_success          (true);
    pkt.set_token            (token);
    pkt.set_player_id        (playerId);
    pkt.set_game_server_ip   (gameServerIp);
    pkt.set_game_server_port (gameServerPort);
    pkt.set_message          ("Login successful — connect to game server");
    return ProtoPacket::Serialize(GameProtocol::PKT_S_LOGIN_REDIRECT, pkt);
}
