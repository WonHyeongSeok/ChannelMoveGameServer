#pragma once
#include "PacketProtocol.h"
#include "SendBuffer.h"
#include "GameProtocol.pb.h"

/*=============================================================================
  ProtoPacket.h

  Role: Utility for converting Protobuf messages <-> network send buffers

  Packet layout:
    [ PacketHeader (4 bytes) ][ Protobuf serialized bytes (variable) ]

     - header.size : total packet size including header
     - header.id   : PacketID (GameProtocol::PacketID enum)

  Advantages over legacy C-style structs:
    - No fixed-length string limits (chat messages, player names, etc.)
    - Backward-compatible field additions
    - Type safety and automatic serialization
=============================================================================*/

class ProtoPacket
{
public:
    /*----------------------------------------------------------
      Serialize: Protobuf message -> SendBufferRef

      Usage:
        GameProtocol::S_CHAT chatMsg;
        chatMsg.set_player_id(playerId);
        chatMsg.set_message("hello");
        auto sendBuf = ProtoPacket::Serialize(GameProtocol::PKT_S_CHAT, chatMsg);
        session->Send(sendBuf);
    ----------------------------------------------------------*/
    template<typename MsgType>
    static SendBufferRef Serialize(GameProtocol::PacketID packetId, const MsgType& msg)
    {
        const int32 bodySize  = static_cast<int32>(msg.ByteSizeLong());
        const int32 totalSize = sizeof(PacketHeader) + bodySize;

        SendBufferRef sendBuffer = GSendBufferManager->Open(totalSize);
        if (!sendBuffer)
            return nullptr;

        uint8* buffer = sendBuffer->Buffer();

        // Write header
        PacketHeader* header = reinterpret_cast<PacketHeader*>(buffer);
        header->size = static_cast<uint16>(totalSize);
        header->id   = static_cast<uint16>(packetId);

        // Serialize protobuf body after the header
        if (bodySize > 0)
        {
            if (!msg.SerializeToArray(buffer + sizeof(PacketHeader), bodySize))
            {
                std::cerr << "[ProtoPacket] SerializeToArray failed! PacketID=" << packetId << std::endl;
                return nullptr;
            }
        }

        sendBuffer->Close(totalSize);
        return sendBuffer;
    }

    /*----------------------------------------------------------
      Deserialize: raw recv buffer -> Protobuf message

      Usage:
        GameProtocol::C_MOVE moveMsg;
        if (!ProtoPacket::Deserialize(buffer, len, moveMsg))
            return;  // parse failed
    ----------------------------------------------------------*/
    template<typename MsgType>
    static bool Deserialize(const BYTE* buffer, int32 len, MsgType& outMsg)
    {
        if (len < static_cast<int32>(sizeof(PacketHeader)))
            return false;

        const BYTE* body    = buffer + sizeof(PacketHeader);
        const int32 bodyLen = len - static_cast<int32>(sizeof(PacketHeader));

        if (bodyLen < 0)
            return false;

        return outMsg.ParseFromArray(body, bodyLen);
    }

    /*----------------------------------------------------------
      FillVector3: helper to set x/y/z on a Vector3 message
    ----------------------------------------------------------*/
    static GameProtocol::Vector3* MakeVector3(float x, float y, float z)
    {
        auto* v = new GameProtocol::Vector3();
        v->set_x(x);
        v->set_y(y);
        v->set_z(z);
        return v;
    }

    static void FillVector3(GameProtocol::Vector3* v, float x, float y, float z)
    {
        v->set_x(x);
        v->set_y(y);
        v->set_z(z);
    }

    /*----------------------------------------------------------
      MakePlayerInfo: build a PlayerInfo message
    ----------------------------------------------------------*/
    static GameProtocol::PlayerInfo MakePlayerInfo(
        uint64 playerId, const std::string& name,
        float x, float y, float z,
        int32 hp, int32 maxHp)
    {
        GameProtocol::PlayerInfo info;
        info.set_player_id(playerId);
        info.set_name(name);
        info.set_hp(hp);
        info.set_max_hp(maxHp);
        FillVector3(info.mutable_position(), x, y, z);
        return info;
    }

    /*----------------------------------------------------------
      MakeMonsterInfo: build a MonsterInfo message
    ----------------------------------------------------------*/
    static GameProtocol::MonsterInfo MakeMonsterInfo(
        uint64 monsterId, int32 monsterType,
        float x, float y, float z,
        int32 hp, int32 maxHp)
    {
        GameProtocol::MonsterInfo info;
        info.set_monster_id(monsterId);
        info.set_monster_type(monsterType);
        info.set_hp(hp);
        info.set_max_hp(maxHp);
        FillVector3(info.mutable_position(), x, y, z);
        return info;
    }
};
