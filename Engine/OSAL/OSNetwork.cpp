// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "OSNetwork.h"

#include "Core/CommonMacros.h"
#include "String/StringUtil.h"

#ifdef TEST_ENABLED
#include <cstring>
#include <thread>

#include "Log/Logger.h"

namespace hbe
{
namespace
{
using namespace OS;

constexpr uint16_t AnyPort = 0;
constexpr size_t MaxDatagramBytes = 512;

void EchoServer(Socket* listening)
{
	Socket session;

	if (!listening->Accept(session))
	{
		return;
	}

	char buffer[MaxDatagramBytes];

	while (true)
	{
		EReceiveResult result = EReceiveResult::Failed;
		const size_t bytes = session.Receive(buffer, sizeof(buffer), result);

		if (result == EReceiveResult::Disconnected)
		{
			break;
		}

		if (result != EReceiveResult::Completed || bytes == 0)
		{
			break;
		}

		session.Send(buffer, bytes);
	}

	session.Shutdown();
	session.Close();
}
} // namespace

OSNetworkTest::OSNetworkTest() noexcept
	: TestCollection(StringUtil::ToCompactClassName(__PRETTY_FUNCTION__))
{
}

void OSNetworkTest::Prepare()
{
	using namespace OS;

	AddTest("TCP echo round trip on the loopback", [&, this](auto& ls)
	{
		Socket listening;
		if (!CreateSocket(listening, ENetworkProtocol::Tcp, ENetworkAddressFamily::IPv4))
		{
			ls << "The listening socket was not created." << lferr;

			return;
		}

		if (!listening.Bind(NetworkEndpoint("127.0.0.1", AnyPort)) || !listening.Listen(4))
		{
			ls << "The listening socket did not bind or listen." << lferr;

			return;
		}

		NetworkEndpoint local;
		if (!listening.GetLocalEndpoint(local) || local.port == 0)
		{
			ls << "The ephemeral port was not reported." << lferr;

			return;
		}

		std::thread serverThread(EchoServer, &listening);
		{
			Socket client;
			if (!CreateSocket(client, ENetworkProtocol::Tcp, ENetworkAddressFamily::IPv4))
			{
				ls << "The client socket was not created." << lferr;
				serverThread.join();

				return;
			}

			if (!client.Connect(local))
			{
				ls << "The client could not connect to " << local.ToString().c_str() << '.' << lferr;
				serverThread.join();

				return;
			}

			if (!client.IsConnected())
			{
				ls << "A connected socket does not report itself connected." << lferr;
				serverThread.join();

				return;
			}

			const char request[] = "ping over tcp";
			client.Send(request, sizeof(request) - 1);

			char response[32] = {};
			const size_t bytes = client.Receive(response, sizeof(response));

			if (bytes != sizeof(request) - 1 || std::memcmp(response, request, bytes) != 0)
			{
				ls << "The echo came back broken: '" << response << "'." << lferr;
				serverThread.join();

				return;
			}

			client.Shutdown();

			EReceiveResult result = EReceiveResult::Failed;
			client.Receive(response, sizeof(response), result);

			if (result != EReceiveResult::Disconnected)
			{
				ls << "The peer close was not observed after the shutdown." << lferr;
				serverThread.join();

				return;
			}

			client.Close();
		}

		serverThread.join();
		listening.Close();
	});

	AddTest("UDP datagram round trip on the loopback", [&, this](auto& ls)
	{
		Socket receiver;
		if (!CreateSocket(receiver, ENetworkProtocol::Udp, ENetworkAddressFamily::IPv4))
		{
			ls << "The receiving socket was not created." << lferr;

			return;
		}

		if (!receiver.Bind(NetworkEndpoint("127.0.0.1", AnyPort)))
		{
			ls << "The receiving socket did not bind." << lferr;

			return;
		}

		NetworkEndpoint local;
		if (!receiver.GetLocalEndpoint(local) || local.port == 0)
		{
			ls << "The ephemeral port was not reported." << lferr;

			return;
		}

		Socket sender;
		if (!CreateSocket(sender, ENetworkProtocol::Udp, ENetworkAddressFamily::IPv4))
		{
			ls << "The sending socket was not created." << lferr;

			return;
		}

		const char datagram[] = "ping over udp";

		if (sender.SendTo(datagram, sizeof(datagram) - 1, local) != sizeof(datagram) - 1)
		{
			ls << "The datagram did not leave." << lferr;

			return;
		}

		char buffer[MaxDatagramBytes] = {};
		NetworkEndpoint peer;

		if (receiver.ReceiveFrom(buffer, sizeof(buffer), peer) != sizeof(datagram) - 1 ||
			std::memcmp(buffer, datagram, sizeof(datagram) - 1) != 0)
		{
			ls << "The datagram came back broken." << lferr;

			return;
		}

		if (peer.port == 0)
		{
			ls << "The sender's endpoint was not reported." << lferr;

			return;
		}

		receiver.Close();
		sender.Close();
	});

	AddTest("A non-blocking socket answers would-block", [&, this](auto& ls)
	{
		Socket quiet;
		if (!CreateSocket(quiet, ENetworkProtocol::Udp, ENetworkAddressFamily::IPv4))
		{
			ls << "The socket was not created." << lferr;

			return;
		}

		if (!quiet.Bind(NetworkEndpoint("127.0.0.1", AnyPort)))
		{
			ls << "The socket did not bind." << lferr;

			return;
		}

		if (!quiet.SetBlocking(false))
		{
			ls << "The socket did not turn non-blocking." << lferr;

			return;
		}

		char buffer[16] = {};
		EReceiveResult result = EReceiveResult::Failed;
		quiet.Receive(buffer, sizeof(buffer), result);

		if (result != EReceiveResult::WouldBlock)
		{
			ls << "An empty non-blocking receive answered " << static_cast<int>(result) << '.' << lferr;

			return;
		}

		quiet.Close();
	});

	AddTest("A receive timeout fires on a quiet socket", [&, this](auto& ls)
	{
		Socket quiet;
		if (!CreateSocket(quiet, ENetworkProtocol::Udp, ENetworkAddressFamily::IPv4))
		{
			ls << "The socket was not created." << lferr;

			return;
		}

		if (!quiet.Bind(NetworkEndpoint("127.0.0.1", AnyPort)) || !quiet.SetReceiveTimeout(50))
		{
			ls << "The socket did not bind or set its timeout." << lferr;

			return;
		}

		char buffer[16] = {};
		EReceiveResult result = EReceiveResult::Failed;
		quiet.Receive(buffer, sizeof(buffer), result);

		if (result != EReceiveResult::WouldBlock)
		{
			ls << "A timed-out receive answered " << static_cast<int>(result) << '.' << lferr;

			return;
		}

		quiet.Close();
	});

	AddTest("Connect refuses a closed port", [&, this](auto& ls)
	{
		Socket client;
		if (!CreateSocket(client, ENetworkProtocol::Tcp, ENetworkAddressFamily::IPv4))
		{
			ls << "The socket was not created." << lferr;

			return;
		}

		if (client.Connect(NetworkEndpoint("127.0.0.1", 1)))
		{
			ls << "Port 1 on the loopback accepted a connection." << lferr;

			return;
		}

		if (client.IsConnected())
		{
			ls << "A refused socket reports itself connected." << lferr;

			return;
		}

		client.Close();
	});

	AddTest("Host resolution answers the loopback", [&, this](auto& ls)
	{
		NetworkEndpoint endpoint;

		if (!ResolveHost("localhost", endpoint))
		{
			ls << "localhost did not resolve." << lferr;

			return;
		}

		if (endpoint.address != "127.0.0.1")
		{
			ls << "localhost resolved to " << endpoint.ToString().c_str() << '.' << lferr;

			return;
		}

		if (!endpoint.IsValid())
		{
			ls << "The resolved endpoint is not valid." << lferr;

			return;
		}
	});

	AddTest("Endpoints format and move", [&, this](auto& ls)
	{
		NetworkEndpoint endpoint("10.0.0.7", 8080);

		if (endpoint.ToString() != "10.0.0.7:8080")
		{
			ls << "The endpoint formats as " << endpoint.ToString().c_str() << '.' << lferr;

			return;
		}

		Socket moved;
		if (!CreateSocket(moved, ENetworkProtocol::Udp, ENetworkAddressFamily::IPv4))
		{
			ls << "The socket was not created." << lferr;

			return;
		}

		const uint64_t id = moved.GetId();
		Socket target(std::move(moved));

		if (moved.IsValid() || !target.IsValid() || target.GetId() != id)
		{
			ls << "The move did not transfer the socket." << lferr;

			return;
		}

		target.Close();

		if (target.IsValid())
		{
			ls << "A closed socket still reports itself open." << lferr;

			return;
		}
	});
}
} // namespace hbe
#endif // TEST_ENABLED
