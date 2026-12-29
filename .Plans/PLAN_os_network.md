# PLAN — OS::Network (TCP and UDP across the three platforms)

Status: **Implemented** — OS::Network landed 2026-12-28 (JOURNAL.md): the move-only `Socket` with
the planned surface, WSAETIMEDOUT joining the WouldBlock set on 12-28, and seven loopback testlets.
This draft predates the build and stands as the design record.

## 1. Goal

The engine gains a networking OSAL module: common TCP and UDP APIs over one source tree for
Linux, macOS and Windows, following the established OSAL patterns (`FileHandle`'s handle
discipline, `Process`'s ownership model, per-stream caller-created resources).

## 2. Confirmed decisions

| # | Decision | Choice |
| --- | --- | --- |
| D1 | API shape | A move-only `Socket` class (mirrors `OS::Process`: owns the native handle, closes on destruction, move-only, copy deleted) + free functions in `OS::` for creation, exactly like `OS::CreatePipe`. |
| D2 | Scope | TCP client + server (connect, bind/listen/accept, send, receive) and UDP (bind, send-to, receive-from). No TLS, no DNS beyond host resolution, no IPv6 in phase 1 (address family is a parameter, but only IPv4 is tested). |
| D3 | Blocking model | Blocking by default; a non-blocking switch per socket (`SetBlocking(bool)`), mirroring what the runner needed for pipes. |
| D4 | Errors | Follow the OSAL convention: failures answer `false`/an error enum and log a warning through the engine logger; no exceptions. |
| D5 | Platforms | Linux + macOS (BSD sockets) and Windows (WinSock2 with `WSAStartup`/`WSACleanup` reference-counted at first/last socket). Windows verification stays with the owner on the Windows PC, as handed over. |
| D6 | Buffer types | The engine's own containers (`hbe::HVector<std::byte>`) for send/receive buffers — no std containers in the public surface. |

## 3. API surface (proposal — signatures fixed at implementation)

| Entry | Contract |
| --- | --- |
| `EAddressFamily` | `IPv4`, `IPv6` — the family a socket is created for. |
| `EProtocol` | `Tcp`, `Udp` — what the socket carries. |
| `NetworkEndpoint` | `address` (dotted quad as `hbe::String`), `port` (`uint16_t`); parse and format helpers. |
| `Socket` | Move-only handle class: `IsValid`, `Close`, `Detach`, `GetId`; destructor closes a still-owned socket. |
| `bool Socket::Bind(const NetworkEndpoint&)` | Local binding; UDP and listening TCP. |
| `bool Socket::Listen(uint32_t backlog)` | TCP only; moves the socket into the listening state. |
| `bool Socket::Connect(const NetworkEndpoint&)` | TCP client connect; blocks until connected or refused. |
| `[[nodiscard]] bool Socket::Accept(Socket& outSocket, NetworkEndpoint& outPeer)` | Accepts one pending connection; the accepted socket inherits the blocking mode. |
| `std::size_t Socket::Send(const void* data, std::size_t bytes)` | TCP send / UDP send to the connected peer; answers bytes actually sent. |
| `std::size_t Socket::SendTo(const void* data, std::size_t bytes, const NetworkEndpoint& peer)` | UDP datagram send. |
| `std::size_t Socket::Receive(void* buffer, std::size_t bytes)` | TCP receive / UDP receive from any peer; on non-blocking sockets, `0` means "nothing now" and the caller distinguishes closed by `IsClosed()`. |
| `std::size_t Socket::ReceiveFrom(void* buffer, std::size_t bytes, NetworkEndpoint& outPeer)` | UDP datagram receive with the sender's endpoint. |
| `bool Socket::SetBlocking(bool blocking)` | Switches the socket's blocking mode. |
| `bool Socket::Shutdown()` | Graceful TCP half-close. |
| `bool CreateSocket(Socket& outSocket, EProtocol protocol, EAddressFamily family)` | The `CreatePipe`-style factory. |
| `[[nodiscard]] bool ResolveHost(const char* host, NetworkEndpoint& outEndpoint)` | Host name to the first address; the loopback and dotted-quad forms need no resolution. |

## 4. Work items

1. `Engine/OSAL/OSNetwork.h` — the surface above; the `OSNetworkTest` collection declared in the header (the OSAL test pattern).
2. `Engine/OSAL/LinuxNetwork.cpp` + `OSXNetwork.cpp` — the BSD socket story twice (same pattern as the file-input pair).
3. `Engine/OSAL/WindowsNetwork.cpp` — WinSock2; `WSAStartup` on first socket creation, `WSACleanup` at process teardown; `closesocket`, `WSAGetLastError` mapped to the same failure reporting.
4. `Engine/OSAL/OSNetwork.cpp` — the test collection: loopback TCP round trip (server thread + client), UDP datagram round trip, non-blocking "nothing now" behaviour, endpoint parse/format, accept failure on a refused connect.
5. CMake: `OSAL` target gains the three sources; EngineTest links `WS2_32` on Windows.
6. Docs: one page per entry (`docs/OSAL/Socket/...`, `docs/OSAL/NetworkEndpoint/...`, the free functions), the module index rows, a short design document (blocking semantics, error mapping, WinSock lifecycle).
7. Standards gates: comment-free, layout-clean, include-clean from the start; three-configuration build (macOS + Linux verified here; Windows syntax-gated and owner-run).

## 5. Out of scope

- TLS, proxies, IPv6 testing, name resolution beyond the first address, an engine-level RPC or replication layer (hsedit's NetworkSyncDesign is a separate future conversation).
- An async event loop — the engine's task system can wrap blocking sockets later.
