#pragma once
#include <boost/asio.hpp>

class BaseService;
class BaseSession;

class Listener : public enable_shared_from_this<Listener>
{
public:
	Listener(boost::asio::io_context& io_context, NetAddress address, shared_ptr<BaseService> service);
	~Listener();

	bool StartAccept();
	void CloseSocket();

private:
	void DoAccept();
	void OnAsyncAccept(boost::system::error_code ec, std::shared_ptr<asio_tcp_socket> socket);

private:
	boost::asio::io_context& _io_context;
	boost::asio::ip::tcp::acceptor _acceptor;
	NetAddress _address;
	weak_ptr<BaseService> _service;
};
