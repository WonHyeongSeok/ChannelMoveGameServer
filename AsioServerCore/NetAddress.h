#pragma once
#include <string>

class NetAddress
{
public:
	NetAddress() = default;
	NetAddress(const std::wstring& ip, uint16 port);
	NetAddress(const std::string& ip, uint16 port);

	std::string GetIpAddress() const { return _ipAddress; }
	uint16 GetPort() const { return _port; }
	std::wstring GetIpAddressW() const;
	bool IsValid() const { return !_ipAddress.empty() && _port > 0; }

private:
	std::string _ipAddress;
	uint16 _port = 0;
};
