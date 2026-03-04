#pragma once
#include <boost/asio.hpp>
#include <memory>
#include <atomic>
#include <queue>
#include <mutex>

using asio_tcp = boost::asio::ip::tcp;
using asio_tcp_socket = asio_tcp::socket;

class BaseService;
class ReceiveBuffer;

class BaseSession : public enable_shared_from_this<BaseSession>
{
public:
	BaseSession(boost::asio::io_context& io_context);
	virtual ~BaseSession();

	void SetService(shared_ptr<BaseService> service) { _service = service; }
	void SetSocket(std::shared_ptr<asio_tcp_socket> socket);
	std::shared_ptr<asio_tcp_socket> GetSocket() { return _socket; }

	bool IsConnected() { return _connected; }
	void SetSessionId(uint64 id) { _sessionId = id; }
	uint64 GetSessionId() { return _sessionId; }

	bool Connect();
	bool Start();
	void Disconnect(const char* reason);

	void Send(SendBufferRef sendBuffer);

	// Post a function to this session's strand.
	// Use this when calling Send() from a non-io_context thread
	// (e.g., from ChannelServerConnector::RecvLoop callback).
	void PostToStrand(std::function<void()> fn)
	{
		boost::asio::post(_strand, std::move(fn));
	}

protected:
	virtual void OnConnected() { }
	virtual int32 OnReceive(BYTE* buffer, int32 len) { return len; }
	virtual void OnSend(int32 len) { }
	virtual void OnDisconnected() { }

private:
	void RegisterRecv();
	void RegisterSend();
	void ProcessConnect();
	void ProcessDisconnect();
	void ProcessRecv(boost::system::error_code ec, std::size_t length);
	void ProcessSend(boost::system::error_code ec, std::size_t length);

private:
	weak_ptr<BaseService> _service;
	std::shared_ptr<asio_tcp_socket> _socket;
	atomic<bool> _connected = false;
	uint64 _sessionId = 0;

	ReceiveBuffer _recvBuffer;
	boost::asio::strand<boost::asio::io_context::executor_type> _strand;

	std::queue<SendBufferRef> _sendQueue;
	std::mutex _sendMutex;
	atomic<bool> _sending{ false };
};
