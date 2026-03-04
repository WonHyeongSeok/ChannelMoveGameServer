#include "pch.h"
#include "PacketSession.h"
#include "PacketProtocol.h" 
PacketSession::PacketSession(boost::asio::io_context& io_context)
	: BaseSession(io_context)
{
}

PacketSession::~PacketSession()
{
}

int32 PacketSession::OnReceive(BYTE* buffer, int32 len)
{
	int32 processLen = 0;

	while (true)
	{
		int32 dataSize = len - processLen;

	
		if (dataSize < sizeof(PacketHeader))
			break;

		PacketHeader header = *(reinterpret_cast<PacketHeader*>(&buffer[processLen]));


		if (header.size > 4096)
		{
			std::cerr << "[ERROR] Invalid packet size: " << header.size << std::endl;
			return -1;
		}

		if (dataSize < header.size)
			break;

		OnRecvPacket(&buffer[processLen], header.size);

		processLen += header.size;
	}

	return processLen;
}
