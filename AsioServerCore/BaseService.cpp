#include "pch.h"
#include "BaseService.h"
#include "BaseSession.h"
#include "Listener.h"

BaseService::BaseService(
	boost::asio::io_context& io_context,
	NetAddress address,
	SessionFactory sessionFactory,
	int32 maxSessionCount)
	: _io_context(io_context)
	, _address(address)
	, _sessionFactory(sessionFactory)
	, _maxSessionCount(maxSessionCount)
	, _sessionCount(0)
{
}

BaseService::~BaseService()
{
}

void BaseService::CloseService()
{
	WRITE_LOCK;
	_sessions.clear();
}

void BaseService::Broadcast(SendBufferRef sendBuffer)
{
	WRITE_LOCK;

	for (const shared_ptr<BaseSession>& session : _sessions)
	{
		session->Send(sendBuffer);
	}
}

shared_ptr<BaseSession> BaseService::CreateSession()
{
	shared_ptr<BaseSession> session = _sessionFactory(_io_context);
	
	if (!session)
	{
		std::cerr << "[ERROR] Session factory returned null!" << std::endl;
		return nullptr;
	}
	
	session->SetService(shared_from_this());

	if (_sessionCount >= _maxSessionCount)
	{
		std::cerr << "[ERROR] Session count exceeded!" << std::endl;
		return nullptr;
	}

	session->SetSessionId(++_sessionCount);

	return session;
}

void BaseService::AddSession(shared_ptr<BaseSession> session)
{
	WRITE_LOCK;
	_sessions.insert(session);
}

void BaseService::ReleaseSession(shared_ptr<BaseSession> session)
{
	WRITE_LOCK;
	_sessions.erase(session);
}

ServerService::ServerService(
	boost::asio::io_context& io_context,
	NetAddress address,
	SessionFactory sessionFactory,
	int32 maxSessionCount)
	: BaseService(io_context, address, sessionFactory, maxSessionCount)
{
}

ServerService::~ServerService()
{
	CloseService();
}

bool ServerService::Start()
{
	if (!CanStart())
	{
		std::cerr << "[ERROR] Session factory not set!" << std::endl;
		return false;
	}

	_listener = make_shared<Listener>(_io_context, _address, shared_from_this());

	if (!_listener->StartAccept())
	{
		std::cerr << "[ERROR] Failed to start listener!" << std::endl;
		return false;
	}

	std::cout << "[ServerService] Started on " << _address.GetIpAddress() 
	          << ":" << _address.GetPort() << std::endl;

	return true;
}

void ServerService::CloseService()
{
	BaseService::CloseService();
	
	if (_listener)
	{
		_listener->CloseSocket();
		_listener = nullptr;
	}
}

ClientService::ClientService(
	boost::asio::io_context& io_context,
	NetAddress address,
	SessionFactory sessionFactory,
	int32 maxSessionCount)
	: BaseService(io_context, address, sessionFactory, maxSessionCount)
{
}

bool ClientService::Start()
{
	if (!CanStart())
	{
		std::cerr << "[ERROR] Session factory not set!" << std::endl;
		return false;
	}

	shared_ptr<BaseSession> session = CreateSession();
	
	if (session == nullptr)
	{
		std::cerr << "[ERROR] Failed to create session!" << std::endl;
		return false;
	}

	if (!session->Connect())
	{
		std::cerr << "[ERROR] Failed to connect!" << std::endl;
		return false;
	}

	AddSession(session);

	std::cout << "[ClientService] Connected to " << _address.GetIpAddress() 
	          << ":" << _address.GetPort() << std::endl;

	return true;
}
