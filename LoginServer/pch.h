#pragma once

#define WIN32_LEAN_AND_MEAN

// Engine core (STL, Lock, JobQueue, SendBuffer, etc.)
#include "CorePch.h"

// Packet header/type definitions
#include "Protocol.h"

// Protobuf generated header (shared with GameServer)
// pb.cc must NOT use precompiled headers — see LoginServer.vcxproj
#include "GameProtocol.pb.h"

// Serialization helper shared with GameServer
#include "ProtoPacket.h"
