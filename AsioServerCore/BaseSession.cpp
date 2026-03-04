#include "pch.h"
#include "BaseSession.h"
#include "BaseService.h"
#include "ReceiveBuffer.h"

BaseSession::BaseSession(boost::asio::io_context& io_context)
	: _strand(boost::asio::make_strand(io_context))
	, _recvBuffer(4096)
{
}

BaseSession::~BaseSession()
{
	std::cout << "[BaseSession] Destroyed [ID: " << _sessionId << "]" << std::endl;
}

void BaseSession::SetSocket(std::shared_ptr<asio_tcp_socket> socket)
{
	_socket = socket;
}

bool BaseSession::Connect()
{
	return false;
}

bool BaseSession::Start()
{
	if (!_socket || !_socket->is_open())
	{
		std::cerr << "[ERROR] Socket is not open!" << std::endl;
		return false;
	}

	_connected = true;

	ProcessConnect();
	RegisterRecv();

	return true;
}

void BaseSession::Disconnect(const char* reason)
{
	if (!_connected.exchange(false))
		return;

	std::cout << "[BaseSession] Disconnect [ID: " << _sessionId << ", Reason: " << reason << "]" << std::endl;

	if (_socket && _socket->is_open())
	{
		boost::system::error_code ec;
		_socket->shutdown(boost::asio::ip::tcp::socket::shutdown_both, ec);
		_socket->close(ec);
	}

	ProcessDisconnect();
}

void BaseSession::Send(SendBufferRef sendBuffer)
{
	if (!IsConnected())
		return;

	if (!sendBuffer)
		return;

	bool shouldRegisterSend = false;

	{
		std::lock_guard<std::mutex> lock(_sendMutex);
		_sendQueue.push(sendBuffer);

		if (_sendQueue.size() == 1)
		{
			shouldRegisterSend = true;
		}
	}

	if (shouldRegisterSend && !_sending.exchange(true))
	{
		RegisterSend();
	}
}

void BaseSession::RegisterRecv()
{
	if (!IsConnected())
		return;

	_recvBuffer.Clean();

	_socket->async_read_some(
		boost::asio::buffer(_recvBuffer.WritePos(), _recvBuffer.FreeSize()),
		boost::asio::bind_executor(_strand,
			[self = shared_from_this()](boost::system::error_code ec, std::size_t length)
			{
				self->ProcessRecv(ec, length);
			}
		)
	);
}

void BaseSession::RegisterSend()
{
	if (!IsConnected())
	{
		_sending = false;
		return;
	}

	SendBufferRef sendBuffer;

	{
		std::lock_guard<std::mutex> lock(_sendMutex);

		if (_sendQueue.empty())
		{
			_sending = false;
			return;
		}

		sendBuffer = _sendQueue.front();
	}

	boost::asio::async_write(*_socket,
		boost::asio::buffer(sendBuffer->Buffer(), sendBuffer->WriteSize()),
		boost::asio::bind_executor(_strand,
			[self = shared_from_this(), sendBuffer](boost::system::error_code ec, std::size_t length)
			{
				self->ProcessSend(ec, length);
			}
		)
	);
}

void BaseSession::ProcessConnect()
{
	OnConnected();
}

void BaseSession::ProcessDisconnect()
{
	OnDisconnected();

	if (auto service = _service.lock())
	{
		service->ReleaseSession(shared_from_this());
	}
}

void BaseSession::ProcessRecv(boost::system::error_code ec, std::size_t length)
{
	if (ec)
	{
		std::cerr << "[ERROR] Recv failed [ID: " << _sessionId << "]: " << ec.message() << std::endl;
		Disconnect("Recv Error");
		return;
	}

	if (length == 0)
	{
		Disconnect("Recv 0");
		return;
	}

	if (!_recvBuffer.OnWrite(static_cast<int32>(length)))
	{
		std::cerr << "[ERROR] OnWrite overflow [ID: " << _sessionId << "]" << std::endl;
		Disconnect("OnWrite Error");
		return;
	}

	int32 dataSize = _recvBuffer.DataSize();
	int32 processLen = OnReceive(_recvBuffer.ReadPos(), dataSize);

	if (processLen < 0 || dataSize < processLen || _recvBuffer.OnRead(processLen) == false)
	{
		std::cerr << "[ERROR] OnRead overflow [ID: " << _sessionId << "]" << std::endl;
		Disconnect("OnRead Error");
		return;
	}

	_recvBuffer.Clean();
	RegisterRecv();
}

void BaseSession::ProcessSend(boost::system::error_code ec, std::size_t length)
{
	{
		std::lock_guard<std::mutex> lock(_sendMutex);

		if (!_sendQueue.empty())
		{
			_sendQueue.pop();
		}
	}

	if (ec)
	{
		std::cerr << "[ERROR] Send failed [ID: " << _sessionId << "]: " << ec.message() << std::endl;
		_sending = false;
		Disconnect("Send Error");
		return;
	}

	OnSend(static_cast<int32>(length));

	bool hasMore = false;
	{
		std::lock_guard<std::mutex> lock(_sendMutex);
		hasMore = !_sendQueue.empty();
	}

	if (hasMore)
	{
		RegisterSend();
	}
	else
	{
		_sending = false;
	}
}
