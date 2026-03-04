#include "pch.h"
#include "NetAddress.h"
#include <Windows.h>

NetAddress::NetAddress(const std::wstring& ip, uint16 port)
	: _port(port)
{
	if (!ip.empty())
	{
		int size = WideCharToMultiByte(CP_UTF8, 0, ip.c_str(), -1, NULL, 0, NULL, NULL);
		if (size > 0)
		{
			_ipAddress.resize(size - 1);
			WideCharToMultiByte(CP_UTF8, 0, ip.c_str(), -1, &_ipAddress[0], size, NULL, NULL);
		}
	}
}

NetAddress::NetAddress(const std::string& ip, uint16 port)
	: _ipAddress(ip)
	, _port(port)
{
}

std::wstring NetAddress::GetIpAddressW() const
{
	if (_ipAddress.empty())
		return L"";

	int size = MultiByteToWideChar(CP_UTF8, 0, _ipAddress.c_str(), -1, NULL, 0);
	if (size > 0)
	{
		std::wstring result(size - 1, 0);
		MultiByteToWideChar(CP_UTF8, 0, _ipAddress.c_str(), -1, &result[0], size);
		return result;
	}

	return L"";
}
