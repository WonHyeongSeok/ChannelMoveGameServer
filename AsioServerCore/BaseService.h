#pragma once
#include <boost/asio.hpp>
#include <memory>
#include <functional>
#include "NetAddress.h"
using asio_tcp = boost::asio::ip::tcp;
using asio_tcp_socket = asio_tcp::socket;

enum class ServiceType : uint8
{
	Server,
	Client
};


using SessionFactory = function<shared_ptr<BaseSession>(boost::asio::io_context&)>;

class BaseService : public enable_shared_from_this<BaseService>
{
public:
	BaseService(
		boost::asio::io_context& io_context,
		NetAddress address,
		SessionFactory sessionFactory,
		int32 maxSessionCount = 100
	);
	
	virtual ~BaseService();

	virtual bool Start() = 0;
	virtual void CloseService();

	void SetSessionFactory(SessionFactory func) { _sessionFactory = func; }
	bool CanStart() { return _sessionFactory != nullptr; }
	virtual void Broadcast(SendBufferRef sendBuffer);

	int32 GetCurrentSessionCount() { return _sessionCount; }
	int32 GetMaxSessionCount() { return _maxSessionCount; }
	boost::asio::io_context& GetIoContext() { return _io_context; }

public:
	shared_ptr<BaseSession> CreateSession();
	void AddSession(shared_ptr<BaseSession> session);
	void ReleaseSession(shared_ptr<BaseSession> session);

protected:
	boost::asio::io_context& _io_context;
	NetAddress _address;
	
	USE_LOCK;
	set<shared_ptr<BaseSession>> _sessions;
	int32 _sessionCount = 0;
	int32 _maxSessionCount = 0;
	SessionFactory _sessionFactory;
};

class Listener;

class ServerService : public BaseService
{
public:
	ServerService(
		boost::asio::io_context& io_context,
		NetAddress address,
		SessionFactory sessionFactory,
		int32 maxSessionCount = 100
	);
	
	virtual ~ServerService();

	virtual bool Start() override;
	virtual void CloseService() override;

private:
	shared_ptr<Listener> _listener;
};

class ClientService : public BaseService
{
public:
	ClientService(
		boost::asio::io_context& io_context,
		NetAddress address,
		SessionFactory sessionFactory,
		int32 maxSessionCount = 1
	);

	virtual bool Start() override;
};
