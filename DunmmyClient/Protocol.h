#pragma once
/*=============================================================================
  DummyClient/Protocol.h (Protobuf version)

  Uses the same .proto file as the server side.
  Add GameProtocol.pb.h / .pb.cc to the DunmmyClient project as well.

  Packet layout:
    [ PacketHeader (4 bytes) ] [ Protobuf serialized body (variable) ]
=============================================================================*/
#include "PacketProtocol.h"
#include "GameProtocol.pb.h"

// ============================================================
//  Client-side serialize / deserialize helper
// ============================================================
class ClientProtoPacket
{
public:
    // Build a send buffer from any Protobuf message
    template<typename MsgType>
    static vector<uint8_t> Serialize(GameProtocol::PacketID packetId, const MsgType& msg)
    {
        const int bodySize  = static_cast<int>(msg.ByteSizeLong());
        const int totalSize = sizeof(PacketHeader) + bodySize;

        vector<uint8_t> buffer(totalSize);

        PacketHeader* header = reinterpret_cast<PacketHeader*>(buffer.data());
        header->size = static_cast<uint16_t>(totalSize);
        header->id   = static_cast<uint16_t>(packetId);

        if (bodySize > 0)
            msg.SerializeToArray(buffer.data() + sizeof(PacketHeader), bodySize);

        return buffer;
    }

    // Parse a Protobuf message from a raw receive buffer
    template<typename MsgType>
    static bool Deserialize(const uint8_t* buffer, int len, MsgType& outMsg)
    {
        if (len < static_cast<int>(sizeof(PacketHeader)))
            return false;

        const uint8_t* body    = buffer + sizeof(PacketHeader);
        const int      bodyLen = len - static_cast<int>(sizeof(PacketHeader));
        return outMsg.ParseFromArray(body, bodyLen);
    }

    // Convenience packet builders
    static vector<uint8_t> MakeLogin(const string& name)
    {
        GameProtocol::C_LOGIN pkt;
        pkt.set_name(name);
        return Serialize(GameProtocol::PKT_C_LOGIN, pkt);
    }

    static vector<uint8_t> MakeMove(float x, float y, float z,
                                     float dirX = 0.f, float dirZ = 0.f)
    {
        GameProtocol::C_MOVE pkt;
        pkt.mutable_position()->set_x(x);
        pkt.mutable_position()->set_y(y);
        pkt.mutable_position()->set_z(z);
        pkt.set_dir_x(dirX);
        pkt.set_dir_z(dirZ);
        return Serialize(GameProtocol::PKT_C_MOVE, pkt);
    }

    static vector<uint8_t> MakeAttack(uint64_t targetId)
    {
        GameProtocol::C_ATTACK pkt;
        pkt.set_target_id(targetId);
        return Serialize(GameProtocol::PKT_C_ATTACK, pkt);
    }

    static vector<uint8_t> MakeChat(const string& message)
    {
        GameProtocol::C_CHAT pkt;
        pkt.set_message(message);
        return Serialize(GameProtocol::PKT_C_CHAT, pkt);
    }


    static vector<uint8_t> MakeChannelList()
    {
        GameProtocol::C_CHANNEL_LIST pkt;
        return Serialize(GameProtocol::PKT_C_CHANNEL_LIST, pkt);
    }

    static vector<uint8_t> MakeChannelMove(uint32_t targetServerId)
    {
        GameProtocol::C_CHANNEL_MOVE pkt;
        pkt.set_target_server_id(targetServerId);
        return Serialize(GameProtocol::PKT_C_CHANNEL_MOVE, pkt);
    }

    static vector<uint8_t> MakeLoginWithToken(const string& name, const string& authToken)
    {
        GameProtocol::C_LOGIN pkt;
        pkt.set_name(name);
        pkt.set_token(authToken);
        return Serialize(GameProtocol::PKT_C_LOGIN, pkt);
    }
};
