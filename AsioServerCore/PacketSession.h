#pragma once
#include "BaseSession.h"

/*------------------
	PacketSession
-------------------*/

class PacketSession : public BaseSession
{
public:
	PacketSession(boost::asio::io_context& io_context);
	virtual ~PacketSession();
	virtual int32 OnReceive(BYTE* buffer, int32 len) override final;

protected:
	virtual void OnRecvPacket(BYTE* buffer, int32 len) = 0;
};
