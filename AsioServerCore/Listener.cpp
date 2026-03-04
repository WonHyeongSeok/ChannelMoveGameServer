#include "pch.h"
#include "Listener.h"
#include "BaseService.h"
#include "BaseSession.h"

Listener::Listener(boost::asio::io_context& io_context, NetAddress address, shared_ptr<BaseService> service)
	: _io_context(io_context)
	, _acceptor(io_context)
	, _address(address)
	, _service(service)
{
}

Listener::~Listener()
{
	CloseSocket();
}

bool Listener::StartAccept()
{
	try
	{
		boost::asio::ip::tcp::endpoint endpoint(
			boost::asio::ip::address::from_string(_address.GetIpAddress()),
			_address.GetPort()
		);

		_acceptor.open(endpoint.protocol());
		_acceptor.set_option(boost::asio::ip::tcp::acceptor::reuse_address(true));
		_acceptor.bind(endpoint);
		_acceptor.listen(boost::asio::socket_base::max_listen_connections);

		std::cout << "[Listener] Started on "
			<< _address.GetIpAddress() << ":" << _address.GetPort() << std::endl;

		DoAccept();

		return true;
	}
	catch (const boost::system::system_error& e)
	{
		std::cerr << "[ERROR] Listener failed: " << e.what() << std::endl;
		return false;
	}
}

void Listener::CloseSocket()
{
	if (_acceptor.is_open())
	{
		boost::system::error_code ec;
		_acceptor.close(ec);
	}
}

void Listener::DoAccept()
{
	auto socket = make_shared<asio_tcp_socket>(_io_context);

	_acceptor.async_accept(*socket,
		[this, socket](boost::system::error_code ec)
		{
			OnAsyncAccept(ec, socket);
		}
	);
}

void Listener::OnAsyncAccept(boost::system::error_code ec, std::shared_ptr<asio_tcp_socket> socket)
{
	if (ec)
	{
		std::cerr << "[ERROR] Accept failed: " << ec.message() << std::endl;
		DoAccept();
		return;
	}

	std::cout << "[Listener] New connection!" << std::endl;

	shared_ptr<BaseService> service = _service.lock();
	if (!service)
	{
		std::cerr << "[ERROR] Service expired!" << std::endl;
		return;
	}

	shared_ptr<BaseSession> session = service->CreateSession();
	if (!session)
	{
		std::cerr << "[ERROR] Failed to create session!" << std::endl;
		DoAccept();
		return;
	}

	session->SetSocket(socket);

	if (!session->Start())
	{
		std::cerr << "[ERROR] Failed to start session!" << std::endl;
		DoAccept();
		return;
	}

	service->AddSession(session);

	DoAccept();
}
