// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "Core/CommonMacros.h"
#include "Log/Logger.h"
#include "OSNetwork.h"
#include "String/StringUtil.h"

#if PLATFORM_LINUX
#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

namespace
{
using hbe::String;

bool FillAddress(const OS::NetworkEndpoint& endpoint, sockaddr_in& out)
{
	out = sockaddr_in{};
	out.sin_family = AF_INET;
	out.sin_port = htons(endpoint.port);

	if (endpoint.address.IsEmpty())
	{
		out.sin_addr.s_addr = INADDR_ANY;

		return true;
	}

	return inet_pton(AF_INET, endpoint.address.c_str(), &out.sin_addr) == 1;
}

bool ReadAddress(const sockaddr_in& value, OS::NetworkEndpoint& out)
{
	char buffer[INET_ADDRSTRLEN] = {};

	if (inet_ntop(AF_INET, &value.sin_addr, buffer, sizeof(buffer)) == nullptr)
	{
		return false;
	}

	out.address = String(buffer);
	out.port = ntohs(value.sin_port);

	return true;
}
} // namespace

namespace OS
{
NetworkEndpoint::NetworkEndpoint(const char* addressValue, uint16_t portValue) noexcept
	: address(addressValue)
	, port(portValue)
{
}

bool NetworkEndpoint::IsValid() const noexcept
{
	return !address.IsEmpty();
}

String NetworkEndpoint::ToString() const
{
	return address + ":" + port;
}

Socket::Socket() noexcept = default;

Socket::Socket(Socket&& rhs) noexcept
	: id(rhs.id)
	, protocol(rhs.protocol)
	, connected(rhs.connected)
{
	rhs.id = 0;
	rhs.connected = false;
}

Socket& Socket::operator=(Socket&& rhs) noexcept
{
	if (this == &rhs)
	{
		return *this;
	}

	Close();

	id = rhs.id;
	protocol = rhs.protocol;
	connected = rhs.connected;

	rhs.id = 0;
	rhs.connected = false;

	return *this;
}

Socket::~Socket()
{
	Close();
}

bool Socket::IsValid() const noexcept
{
	return id != 0;
}

void Socket::Close()
{
	if (id == 0)
	{
		return;
	}

	::close(static_cast<int>(id));
	id = 0;
	connected = false;
}

uint64_t Socket::GetId() const noexcept
{
	return id;
}

bool Socket::Bind(const NetworkEndpoint& endpoint) noexcept
{
	using namespace hbe;
	using namespace StringUtil;
	static auto log = Logger::Get(ToFunctionName(__PRETTY_FUNCTION__));

	if (unlikely(!IsValid()))
	{
		log.OutWarning([](auto& ls) { ls << "Bind on an invalid socket."; });

		return false;
	}

	sockaddr_in address{};

	if (unlikely(!FillAddress(endpoint, address)))
	{
		log.OutWarning([&endpoint](auto& ls)
		{ ls << "Bind refused the endpoint " << endpoint.ToString().c_str() << '.'; });

		return false;
	}

	if (unlikely(::bind(static_cast<int>(id), reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0))
	{
		log.OutWarning([error = errno](auto& ls) { ls << "Bind failed. Reason(" << std::strerror(error) << ')'; });

		return false;
	}

	return true;
}

bool Socket::Listen(uint32_t backlog) noexcept
{
	using namespace hbe;
	using namespace StringUtil;
	static auto log = Logger::Get(ToFunctionName(__PRETTY_FUNCTION__));

	if (unlikely(!IsValid() || protocol != ENetworkProtocol::Tcp))
	{
		log.OutWarning([](auto& ls) { ls << "Listen needs an open TCP socket."; });

		return false;
	}

	if (unlikely(::listen(static_cast<int>(id), static_cast<int>(backlog)) != 0))
	{
		log.OutWarning([error = errno](auto& ls) { ls << "Listen failed. Reason(" << std::strerror(error) << ')'; });

		return false;
	}

	return true;
}

bool Socket::Connect(const NetworkEndpoint& endpoint) noexcept
{
	using namespace hbe;
	using namespace StringUtil;
	static auto log = Logger::Get(ToFunctionName(__PRETTY_FUNCTION__));

	if (unlikely(!IsValid()))
	{
		log.OutWarning([](auto& ls) { ls << "Connect on an invalid socket."; });

		return false;
	}

	sockaddr_in address{};

	if (unlikely(!FillAddress(endpoint, address)))
	{
		log.OutWarning([&endpoint](auto& ls)
		{ ls << "Connect refused the endpoint " << endpoint.ToString().c_str() << '.'; });

		return false;
	}

	if (unlikely(::connect(static_cast<int>(id), reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0))
	{
		log.OutWarning([error = errno](auto& ls) { ls << "Connect failed. Reason(" << std::strerror(error) << ')'; });

		return false;
	}

	connected = true;

	return true;
}

bool Socket::Connect(hbe::StaticString host, uint16_t port) noexcept
{
	NetworkEndpoint endpoint;

	if (unlikely(!ResolveHost(host, endpoint)))
	{
		return false;
	}

	endpoint.port = port;

	return Connect(endpoint);
}

bool Socket::Accept(Socket& outSocket) noexcept
{
	NetworkEndpoint peer;

	return Accept(outSocket, peer);
}

bool Socket::Accept(Socket& outSocket, NetworkEndpoint& outPeer) noexcept
{
	using namespace hbe;
	using namespace StringUtil;
	static auto log = Logger::Get(ToFunctionName(__PRETTY_FUNCTION__));

	if (unlikely(!IsValid() || protocol != ENetworkProtocol::Tcp))
	{
		log.OutWarning([](auto& ls) { ls << "Accept needs an open TCP socket."; });

		return false;
	}

	sockaddr_in peer{};
	socklen_t peerBytes = sizeof(peer);
	const int accepted = ::accept(static_cast<int>(id), reinterpret_cast<sockaddr*>(&peer), &peerBytes);

	if (unlikely(accepted < 0))
	{
		log.OutWarning([error = errno](auto& ls) { ls << "Accept failed. Reason(" << std::strerror(error) << ')'; });

		return false;
	}

	outSocket.Close();
	outSocket.id = static_cast<uint64_t>(accepted);
	outSocket.protocol = protocol;
	outSocket.connected = true;
	ReadAddress(peer, outPeer);

	return true;
}

std::size_t Socket::Send(const void* buffer, std::size_t bytes) noexcept
{
	using namespace hbe;
	using namespace StringUtil;
	static auto log = Logger::Get(ToFunctionName(__PRETTY_FUNCTION__));

	if (unlikely(!IsValid() || buffer == nullptr || bytes == 0))
	{
		return 0;
	}

	const ssize_t sent = ::send(static_cast<int>(id), buffer, bytes, 0);

	if (unlikely(sent < 0))
	{
		log.OutWarning([error = errno](auto& ls) { ls << "Send failed. Reason(" << std::strerror(error) << ')'; });

		return 0;
	}

	return static_cast<std::size_t>(sent);
}

std::size_t Socket::SendTo(const void* buffer, std::size_t bytes, const NetworkEndpoint& peer) noexcept
{
	using namespace hbe;
	using namespace StringUtil;
	static auto log = Logger::Get(ToFunctionName(__PRETTY_FUNCTION__));

	if (unlikely(!IsValid() || buffer == nullptr || bytes == 0))
	{
		return 0;
	}

	sockaddr_in address{};

	if (unlikely(!FillAddress(peer, address)))
	{
		log.OutWarning([&peer](auto& ls) { ls << "SendTo refused the endpoint " << peer.ToString().c_str() << '.'; });

		return 0;
	}

	const ssize_t sent = ::sendto(static_cast<int>(id), buffer, bytes, 0, reinterpret_cast<const sockaddr*>(&address),
								  sizeof(address));

	if (unlikely(sent < 0))
	{
		log.OutWarning([error = errno](auto& ls) { ls << "SendTo failed. Reason(" << std::strerror(error) << ')'; });

		return 0;
	}

	return static_cast<std::size_t>(sent);
}

std::size_t Socket::Receive(void* outBuffer, std::size_t bytes) noexcept
{
	EReceiveResult result;

	return Receive(outBuffer, bytes, result);
}

std::size_t Socket::Receive(void* outBuffer, std::size_t bytes, EReceiveResult& outResult) noexcept
{
	outResult = EReceiveResult::Failed;

	if (unlikely(!IsValid() || outBuffer == nullptr || bytes == 0))
	{
		return 0;
	}

	const ssize_t received = ::recv(static_cast<int>(id), outBuffer, bytes, 0);

	if (received >= 0)
	{
		outResult = (protocol == ENetworkProtocol::Tcp && received == 0) ? EReceiveResult::Disconnected
																		 : EReceiveResult::Completed;

		return static_cast<std::size_t>(received);
	}

	outResult = (errno == EAGAIN || errno == EWOULDBLOCK) ? EReceiveResult::WouldBlock : EReceiveResult::Failed;

	return 0;
}

std::size_t Socket::ReceiveFrom(void* outBuffer, std::size_t bytes, NetworkEndpoint& outPeer) noexcept
{
	EReceiveResult result;

	return ReceiveFrom(outBuffer, bytes, outPeer, result);
}

std::size_t Socket::ReceiveFrom(void* outBuffer, std::size_t bytes, NetworkEndpoint& outPeer,
								EReceiveResult& outResult) noexcept
{
	outResult = EReceiveResult::Failed;

	if (unlikely(!IsValid() || outBuffer == nullptr || bytes == 0))
	{
		return 0;
	}

	sockaddr_in peer{};
	socklen_t peerBytes = sizeof(peer);
	const ssize_t received =
			::recvfrom(static_cast<int>(id), outBuffer, bytes, 0, reinterpret_cast<sockaddr*>(&peer), &peerBytes);

	if (received >= 0)
	{
		outResult = EReceiveResult::Completed;
		ReadAddress(peer, outPeer);

		return static_cast<std::size_t>(received);
	}

	outResult = (errno == EAGAIN || errno == EWOULDBLOCK) ? EReceiveResult::WouldBlock : EReceiveResult::Failed;

	return 0;
}

bool Socket::SetBlocking(bool blocking) noexcept
{
	using namespace hbe;
	using namespace StringUtil;
	static auto log = Logger::Get(ToFunctionName(__PRETTY_FUNCTION__));

	if (unlikely(!IsValid()))
	{
		return false;
	}

	const int flags = ::fcntl(static_cast<int>(id), F_GETFL, 0);

	if (unlikely(flags < 0))
	{
		log.OutWarning([error = errno](auto& ls)
		{ ls << "SetBlocking read failed. Reason(" << std::strerror(error) << ')'; });

		return false;
	}

	const int updated = blocking ? (flags & ~O_NONBLOCK) : (flags | O_NONBLOCK);

	if (unlikely(::fcntl(static_cast<int>(id), F_SETFL, updated) != 0))
	{
		log.OutWarning([error = errno](auto& ls)
		{ ls << "SetBlocking write failed. Reason(" << std::strerror(error) << ')'; });

		return false;
	}

	return true;
}

bool Socket::SetReceiveTimeout(uint32_t milliSecs) noexcept
{
	using namespace hbe;
	using namespace StringUtil;
	static auto log = Logger::Get(ToFunctionName(__PRETTY_FUNCTION__));

	if (unlikely(!IsValid()))
	{
		return false;
	}

	timeval timeout{};
	timeout.tv_sec = static_cast<time_t>(milliSecs / 1000);
	timeout.tv_usec = static_cast<suseconds_t>((milliSecs % 1000) * 1000);

	if (unlikely(::setsockopt(static_cast<int>(id), SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) != 0))
	{
		log.OutWarning([error = errno](auto& ls)
		{ ls << "SetReceiveTimeout failed. Reason(" << std::strerror(error) << ')'; });

		return false;
	}

	return true;
}

bool Socket::Shutdown() noexcept
{
	using namespace hbe;
	using namespace StringUtil;
	static auto log = Logger::Get(ToFunctionName(__PRETTY_FUNCTION__));

	if (unlikely(!IsValid() || protocol != ENetworkProtocol::Tcp))
	{
		return false;
	}

	if (unlikely(::shutdown(static_cast<int>(id), SHUT_WR) != 0))
	{
		log.OutWarning([error = errno](auto& ls) { ls << "Shutdown failed. Reason(" << std::strerror(error) << ')'; });

		return false;
	}

	return true;
}

bool Socket::GetLocalEndpoint(NetworkEndpoint& outEndpoint) const noexcept
{
	if (unlikely(!IsValid()))
	{
		return false;
	}

	sockaddr_in address{};
	socklen_t addressBytes = sizeof(address);

	if (unlikely(::getsockname(static_cast<int>(id), reinterpret_cast<sockaddr*>(&address), &addressBytes) != 0))
	{
		return false;
	}

	return ReadAddress(address, outEndpoint);
}

bool Socket::IsConnected() const noexcept
{
	return connected;
}

bool CreateSocket(Socket& outSocket, ENetworkProtocol protocol, ENetworkAddressFamily family) noexcept
{
	using namespace hbe;
	using namespace StringUtil;
	static auto log = Logger::Get(ToFunctionName(__PRETTY_FUNCTION__));

	if (unlikely(family != ENetworkAddressFamily::IPv4))
	{
		log.OutWarning([](auto& ls) { ls << "Only IPv4 sockets are supported in this phase."; });

		return false;
	}

	const int type = protocol == ENetworkProtocol::Tcp ? SOCK_STREAM : SOCK_DGRAM;
	const int handle = ::socket(AF_INET, type, 0);

	if (unlikely(handle < 0))
	{
		log.OutWarning([error = errno](auto& ls)
		{ ls << "Socket creation failed. Reason(" << std::strerror(error) << ')'; });

		return false;
	}

	outSocket.Close();
	outSocket.id = static_cast<uint64_t>(handle);
	outSocket.protocol = protocol;
	outSocket.connected = false;

	return true;
}

bool ResolveHost(hbe::StaticString host, NetworkEndpoint& outEndpoint) noexcept
{
	using namespace hbe;
	using namespace StringUtil;
	static auto log = Logger::Get(ToFunctionName(__PRETTY_FUNCTION__));

	addrinfo hints{};
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_STREAM;

	addrinfo* results = nullptr;

	if (unlikely(::getaddrinfo(host.c_str(), nullptr, &hints, &results) != 0 || results == nullptr))
	{
		log.OutWarning([&host](auto& ls) { ls << "Host resolution failed for " << host << '.'; });

		return false;
	}

	const bool resolved = ReadAddress(*reinterpret_cast<const sockaddr_in*>(results->ai_addr), outEndpoint);
	::freeaddrinfo(results);

	return resolved;
}
} // namespace OS

#endif // PLATFORM_LINUX
