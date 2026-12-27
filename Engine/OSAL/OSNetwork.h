// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>

#include "String/StaticString.h"
#include "String/String.h"


namespace OS
{
/// API reference: docs/OSAL/ENetworkProtocol/index.html
enum class ENetworkProtocol : uint8_t
{
	Tcp,
	Udp
};

/// API reference: docs/OSAL/ENetworkAddressFamily/index.html
enum class ENetworkAddressFamily : uint8_t
{
	IPv4,
	IPv6
};

/// API reference: docs/OSAL/EReceiveResult/index.html
enum class EReceiveResult : uint8_t
{
	Completed,
	Disconnected,
	WouldBlock,
	Failed
};

/// API reference: docs/OSAL/NetworkEndpoint/index.html
class NetworkEndpoint final
{
public:
	hbe::String address;
	uint16_t port = 0;

	NetworkEndpoint() noexcept = default;
	NetworkEndpoint(const char* addressValue, uint16_t portValue) noexcept;

	[[nodiscard]] bool IsValid() const noexcept;
	[[nodiscard]] hbe::String ToString() const;
};

/// API reference: docs/OSAL/Socket/index.html
class Socket final
{
private:
	uint64_t id = 0;
	ENetworkProtocol protocol = ENetworkProtocol::Tcp;
	bool connected = false;

public:
	Socket() noexcept;
	Socket(Socket&& rhs) noexcept;
	Socket& operator=(Socket&& rhs) noexcept;
	Socket(const Socket&) = delete;
	Socket& operator=(const Socket&) = delete;
	~Socket();

	bool IsValid() const noexcept;
	void Close();
	[[nodiscard]] uint64_t GetId() const noexcept;

	bool Bind(const NetworkEndpoint& endpoint) noexcept;
	bool Listen(uint32_t backlog) noexcept;
	bool Connect(const NetworkEndpoint& endpoint) noexcept;
	bool Connect(hbe::StaticString host, uint16_t port) noexcept;
	bool Accept(Socket& outSocket) noexcept;
	bool Accept(Socket& outSocket, NetworkEndpoint& outPeer) noexcept;

	std::size_t Send(const void* buffer, std::size_t bytes) noexcept;
	std::size_t SendTo(const void* buffer, std::size_t bytes, const NetworkEndpoint& peer) noexcept;
	std::size_t Receive(void* outBuffer, std::size_t bytes) noexcept;
	std::size_t Receive(void* outBuffer, std::size_t bytes, EReceiveResult& outResult) noexcept;
	std::size_t ReceiveFrom(void* outBuffer, std::size_t bytes, NetworkEndpoint& outPeer) noexcept;
	std::size_t ReceiveFrom(void* outBuffer, std::size_t bytes, NetworkEndpoint& outPeer,
		EReceiveResult& outResult) noexcept;

	bool SetBlocking(bool blocking) noexcept;
	bool SetReceiveTimeout(uint32_t milliSecs) noexcept;
	bool Shutdown() noexcept;

	[[nodiscard]] bool GetLocalEndpoint(NetworkEndpoint& outEndpoint) const noexcept;
	[[nodiscard]] bool IsConnected() const noexcept;

	friend bool CreateSocket(Socket& outSocket, ENetworkProtocol protocol, ENetworkAddressFamily family) noexcept;
};

bool CreateSocket(Socket& outSocket, ENetworkProtocol protocol, ENetworkAddressFamily family) noexcept;
bool ResolveHost(hbe::StaticString host, NetworkEndpoint& outEndpoint) noexcept;
} // namespace OS

#ifdef TEST_ENABLED
#include "Test/TestCollection.h"

namespace hbe
{
class OSNetworkTest final : public TestCollection
{
public:
	OSNetworkTest() noexcept;

protected:
	void Prepare() override;
};
} // namespace hbe
#endif // TEST_ENABLED
