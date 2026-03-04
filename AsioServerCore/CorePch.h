#pragma once

// Types
#include "Types.h"

// STL
#include <vector>
#include <list>
#include <queue>
#include <stack>
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <iostream>
#include <string>
#include <mutex>
#include <array>
#include <condition_variable>
#include <memory>
#include <functional>
#include <atomic>

// Boost.Asio
#include <boost/asio.hpp>

// Windows
#include <windows.h>

using namespace std;

// Core Headers
#include "CoreMacro.h"
#include "CoreTLS.h"
#include "CoreGlobal.h"
#include "Container.h"
#include "Lock.h"
#include "ObjectPool.h"
#include "TypeCast.h"
#include "Memory.h"
#include "SendBuffer.h"
#include "JobQueue.h"

// Boost.Asio Type Definitions
using asio_context = boost::asio::io_context;
using asio_tcp = boost::asio::ip::tcp;
using asio_tcp_socket = boost::asio::basic_stream_socket<boost::asio::ip::tcp>;
using asioTcpSocketPtr = std::shared_ptr<asio_tcp_socket>;

// Network Headers
#include "ReceiveBuffer.h"
using SendBufferPtr = std::shared_ptr<SendBuffer>;

#include "BaseSession.h"
using BaseSessionPtr = std::shared_ptr<BaseSession>;