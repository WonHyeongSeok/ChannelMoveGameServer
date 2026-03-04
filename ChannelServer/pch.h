#pragma once

// ============================================================
//  ChannelServer — Precompiled Header
//  Boost.Asio 기반 (GameServer / AsioServerCore 동일 엔진)
// ============================================================

#define WIN32_LEAN_AND_MEAN

// AsioServerCore 엔진 헤더 (Types, STL, Boost.Asio, SendBuffer, JobQueue 등 포함)
#include "CorePch.h"
#include "NetAddress.h"
#include "BaseService.h"
#include "BaseSession.h"
#include "PacketSession.h"
#include "PacketProtocol.h"   // PacketHeader 정의

// 추가 STL (CorePch에 없는 것만)
#include <sstream>
#include <fstream>
#include <optional>
#include <filesystem>
#include <random>
#include <iomanip>
#include <shared_mutex>
#include <chrono>

// Protobuf generated code
#include "GameProtocol.pb.h"

// Shared GameServer utilities
#include "../GameServer/Logger.h"
#include "../GameServer/ServerConfig.h"
