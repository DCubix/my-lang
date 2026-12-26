#include "koda/socket.hpp"

#if defined(KODA_OS_WINDOWS)
#include <winsock2.h>
#include <ws2tcpip.h>
#elif defined(KODA_OS_POSIX)
#include <sys/types.h>
#include <sys/socket.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cerrno>
#include <cstring>
#include <netinet/tcp.h>
#endif

#include "fmt/format.h"

#include "koda/native_binder.hpp"

#include <utility>
#include <limits>
#include <algorithm>
#include <span>
#include <cmath>
#include <cctype>

namespace koda::net
{
#if defined(KODA_OS_WINDOWS)
using NativeSock = SOCKET;
inline constexpr NativeSock kInvalidSocket = INVALID_SOCKET;
#elif defined(KODA_OS_POSIX)
using NativeSock = int;
inline constexpr NativeSock kInvalidSocket = -1;
#endif

namespace detail
{
inline void Close(NativeSock fd)
{
#if defined(KODA_OS_WINDOWS)
    ::closesocket(fd);
#elif defined(KODA_OS_POSIX)
    ::close(fd);
#endif
}

inline int GetLastError()
{
#if defined(KODA_OS_WINDOWS)
    return ::WSAGetLastError();
#elif defined(KODA_OS_POSIX)
    return errno;
#endif
}

inline bool IsTimeoutError(int code)
{
#ifdef KODA_OS_WINDOWS
    return code == WSAETIMEDOUT;
#else
    return code == EAGAIN || code == ETIMEDOUT || code == EWOULDBLOCK;
#endif
}

inline Str FormatError(int code)
{
    if (IsTimeoutError(code))
        return "Socket operation timed out";
#if defined(KODA_OS_WINDOWS)
    return fmt::format("Winsock error {}", code);
#elif defined(KODA_OS_POSIX)
    return std::strerror(code);
#endif
}

inline std::expected<void, Str> EnsureInit()
{
#if defined(KODA_OS_WINDOWS)
    static struct Guard
    {
        int ret;
        Guard()
        {
            WSADATA wsa;
            ret = WSAStartup(MAKEWORD(2, 2), &wsa);
        }
        ~Guard()
        {
            if (ret == 0)
                WSACleanup();
        }
    } guard{};

    if (guard.ret != 0)
        return std::unexpected{
            fmt::format("WSAStartup failed: {}", guard.ret)
        };
#endif
    return {};
}

inline int GetSendFlags()
{
#ifdef KODA_OS_LINUX
    return MSG_NOSIGNAL;
#else
    return 0;
#endif
}

inline std::expected<std::span<const u8>, Str> AsBytes(const Value& v)
{
    if (IsString(v))
    {
        const auto& str = AsString(v);
        return std::span<const u8>{ reinterpret_cast<const u8*>(str.c_str()),
                                    str.size() };
    }
    else if (IsBuffer(v))
    {
        const auto& b = AsBuffer(v);
        return std::span<const u8>{ b.GetData(), b.GetSize() };
    }
    else
        return std::unexpected{ "Value must be a string or a buffer" };
}

struct AddrInfo
{
    addrinfo* info;

    explicit AddrInfo(addrinfo* info) : info{ info } {}
    ~AddrInfo()
    {
        if (info)
            freeaddrinfo(info);
    }

    AddrInfo(const AddrInfo&) = delete;
    AddrInfo& operator=(const AddrInfo&) = delete;
    AddrInfo(AddrInfo&& other) noexcept
    {
        info = std::exchange(other.info, nullptr);
    }
    AddrInfo& operator=(AddrInfo&& other) noexcept
    {
        if (this == &other)
            return *this;
        if (info)
            freeaddrinfo(info);
        info = std::exchange(other.info, nullptr);
        return *this;
    }

    addrinfo* operator*() const { return info; }
    addrinfo* operator->() const { return info; }
};

inline isize Send(NativeSock fd, const u8* data, usize length)
{
#ifdef KODA_OS_WINDOWS
    int len = static_cast<int>(std::min<usize>(
        length, static_cast<usize>(std::numeric_limits<int>::max())
    ));
#else
    usize len = length;
#endif

    isize ret = 0;
do_send:
    ret = ::send(
        fd, reinterpret_cast<const char*>(data), len, detail::GetSendFlags()
    );

#ifdef KODA_OS_POSIX
    if (ret < 0 && GetLastError() == EINTR)
        goto do_send;
#endif

    return ret;
}

inline std::expected<isize, Str> Receive(NativeSock fd, u8* data, usize length)
{
#ifdef KODA_OS_WINDOWS
    int len = static_cast<int>(std::min<usize>(
        length, static_cast<usize>(std::numeric_limits<int>::max())
    ));
#else
    usize len = length;
#endif

    isize ret = 0;
do_recv:
    ret = ::recv(fd, reinterpret_cast<char*>(data), len, 0);

#ifdef KODA_OS_POSIX
    if (ret < 0 && GetLastError() == EINTR)
        goto do_recv;
#endif

    if (ret < 0)
        return std::unexpected{ detail::FormatError(detail::GetLastError()) };
    return ret;
}

inline std::expected<AddrInfo, Str> ResolveHost(
    const Str& host, i64 port, int minPort = 1, int family = AF_UNSPEC,
    int socktype = SOCK_STREAM, int protocol = 0, int flags = 0
)
{
    if (port < minPort || port > 65535)
        return std::unexpected{
            fmt::format("Invalid port: {} ({}-65535)", port, minPort)
        };

    auto res = detail::EnsureInit();
    if (!res)
        return std::unexpected{ res.error() };

    auto hostStr = (flags & AI_PASSIVE) != 0
                       ? (host.empty() ? nullptr : host.c_str())
                       : host.c_str();
    auto portStr = fmt::format("{}", port);

    addrinfo hints{};
    hints.ai_family = family;
    hints.ai_socktype = socktype;
    hints.ai_protocol = protocol;
    hints.ai_flags = flags;

    addrinfo* addrInfo;
    if (auto err = ::getaddrinfo(hostStr, portStr.c_str(), &hints, &addrInfo);
        err != 0)
        return std::unexpected{ fmt::format(
            "Failed to resolve host {}:{}: {}", host, port, ::gai_strerror(err)
        ) };

    return AddrInfo{ addrInfo };
}

template <typename T>
inline std::expected<void, Str> SetOpt(NativeSock fd, int opt, T value)
{
    auto res = ::setsockopt(
        fd, SOL_SOCKET, opt, reinterpret_cast<const char*>(&value),
        sizeof(value)
    );
    if (res != 0)
        return std::unexpected{ detail::FormatError(detail::GetLastError()) };
    return {};
}

inline std::expected<NativeSock, Str> Connect(
    const Str& host, i64 port, int family = AF_UNSPEC,
    int socktype = SOCK_STREAM, int protocol = 0, int flags = 0
)
{
    auto aig = ResolveHost(host, port, 1, family, socktype, protocol, flags);
    if (!aig)
        return std::unexpected{ aig.error() };

    int lastErr = -1;
    for (auto p = aig->info; p; p = p->ai_next)
    {
        auto sock = ::socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (sock == kInvalidSocket)
        {
            lastErr = detail::GetLastError();
            continue;
        }
        if (::connect(
                sock, p->ai_addr, static_cast<socklen_t>(p->ai_addrlen)
            ) == 0)
        {
#ifdef KODA_OS_MACOS
            if (auto res = SetOpt(sock, SO_NOSIGPIPE, 1); !res)
            {
                detail::Close(sock);
                return std::unexpected{ res.error() };
            }
#endif
            return sock;
        }
        lastErr = detail::GetLastError();
        detail::Close(sock);
    }

    return std::unexpected{ fmt::format(
        "Failed to connect to {}:{}: {}", host, port,
        detail::FormatError(lastErr)
    ) };
}

inline std::expected<NativeSock, Str> Listen(
    const Str& host, i64 port = 0, i64 backlog = 128, int family = AF_UNSPEC,
    int socktype = SOCK_STREAM, int protocol = 0, int flags = AI_PASSIVE
)
{
    if (backlog < 1 || backlog >= std::numeric_limits<int>::max())
        return std::unexpected{ "Invalid backlog value" };

    auto aig = ResolveHost(host, port, 0, family, socktype, protocol, flags);
    if (!aig)
        return std::unexpected{ aig.error() };

    int lastErr = -1;
    for (auto p = aig->info; p; p = p->ai_next)
    {
        auto sock = ::socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (sock == kInvalidSocket)
        {
            lastErr = detail::GetLastError();
            continue;
        }

        if (auto res = SetOpt(sock, SO_REUSEADDR, 1); !res)
        {
            detail::Close(sock);
            return std::unexpected{ res.error() };
        }

        if (::bind(sock, p->ai_addr, static_cast<socklen_t>(p->ai_addrlen)) ==
                0 &&
            ::listen(sock, static_cast<int>(backlog)) == 0)
            return sock;

        lastErr = detail::GetLastError();
        detail::Close(sock);
    }
    return std::unexpected{ fmt::format(
        "Failed to listen on {}:{}: {}", host, port,
        detail::FormatError(lastErr)
    ) };
}

inline std::expected<NativeSock, Str> Accept(NativeSock serverFd)
{
    NativeSock clientFd = kInvalidSocket;
    do
    {
        clientFd = ::accept(serverFd, nullptr, nullptr);
    }
#ifdef KODA_OS_POSIX
    while (clientFd == kInvalidSocket && GetLastError() == EINTR);
#else
    while (false);
#endif

    if (clientFd == kInvalidSocket)
        return std::unexpected{ FormatError(GetLastError()) };

#ifdef KODA_OS_MACOS
    if (auto res = SetOpt(clientFd, SO_NOSIGPIPE, 1); !res)
    {
        detail::Close(clientFd);
        return std::unexpected{ res.error() };
    }
#endif

    return clientFd;
}

inline std::expected<MapTable, Str> FormatSockAddr(const sockaddr_storage& addr)
{
    Arr<char, INET6_ADDRSTRLEN> ipBuf{};
    u16 port = 0;

    if (addr.ss_family == AF_INET)
    {
        const auto* in = reinterpret_cast<const sockaddr_in*>(&addr);
        if (!::inet_ntop(AF_INET, &in->sin_addr, ipBuf.data(), ipBuf.size()))
            return std::unexpected{ FormatError(GetLastError()) };
        port = ntohs(in->sin_port);
    }
    else if (addr.ss_family == AF_INET6)
    {
        const auto* in = reinterpret_cast<const sockaddr_in6*>(&addr);
        if (!::inet_ntop(AF_INET6, &in->sin6_addr, ipBuf.data(), ipBuf.size()))
            return std::unexpected{ FormatError(GetLastError()) };
        port = ntohs(in->sin6_port);
    }
    else
    {
        return std::unexpected{ "Unsupported address family" };
    }

    MapTable mt{};
    mt.emplace(
        MakeObject<String>(Str{ "host" }),
        MakeObject<String>(Str{ ipBuf.data() })
    );
    mt.emplace(
        MakeObject<String>(Str{ "port" }), Value{ static_cast<f64>(port) }
    );

    return mt;
}

inline std::expected<void, Str> SetTimeout(NativeSock fd, Opt<f64> seconds)
{
    f64 to = seconds.value_or(0.0);
    if (std::isinf(to) || std::isnan(to) || to < 0.0)
        return std::unexpected{ "Invalid timeout value" };

    to = std::min(to, 24.0 * 60.0 * 60.0);

#ifdef KODA_OS_WINDOWS
    DWORD ms = 0;
    if (to > 0.0)
        ms = std::max<DWORD>(1, static_cast<DWORD>(to * 1000.0));

    if (auto res = SetOpt(fd, SO_RCVTIMEO, ms); !res)
        return std::unexpected{ res.error() };
    if (auto res = SetOpt(fd, SO_SNDTIMEO, ms); !res)
        return std::unexpected{ res.error() };
#else
    timeval tv{ 0, 0 };
    if (to > 0.0)
    {
        tv.tv_sec = static_cast<time_t>(to);
        tv.tv_usec = static_cast<suseconds_t>((to - tv.tv_sec) * 1e6);

        // clamp to 1 usec if both = 0
        if (tv.tv_sec == 0 && tv.tv_usec == 0)
            tv.tv_usec = 1;
    }

    if (auto res = SetOpt(fd, SO_RCVTIMEO, tv); !res)
        return std::unexpected{ res.error() };
    if (auto res = SetOpt(fd, SO_SNDTIMEO, tv); !res)
        return std::unexpected{ res.error() };
#endif
    return {};
}

} // namespace detail

struct SocketHandle
{
    NativeSock fd{ kInvalidSocket };

    explicit SocketHandle(NativeSock fd) : fd{ fd } {}
    ~SocketHandle() { Close(); }

    SocketHandle(const SocketHandle&) = delete;
    SocketHandle& operator=(const SocketHandle&) = delete;
    SocketHandle(SocketHandle&& other) noexcept
    {
        fd = std::exchange(other.fd, kInvalidSocket);
    }
    SocketHandle& operator=(SocketHandle&& other) noexcept
    {
        if (this == &other)
            return *this;
        Close();
        fd = std::exchange(other.fd, kInvalidSocket);
        return *this;
    }

    bool IsOpen() const { return fd != kInvalidSocket; }
    void Close()
    {
        if (!IsOpen())
            return;
        detail::Close(fd);
        fd = kInvalidSocket;
    }
};

void RegisterModule(VM& vm)
{
    vm.RegisterModule("socket")
        .Fn("tcp",
            []() -> std::expected<SP<UserData>, Str>
            {
                auto res = detail::EnsureInit();
                if (!res)
                    return std::unexpected{ res.error() };
                auto sock = ::socket(AF_INET, SOCK_STREAM, 0);
                if (sock == kInvalidSocket)
                    return std::unexpected{
                        detail::FormatError(detail::GetLastError())
                    };
                return UserData::Make<SocketHandle>("Socket", sock);
            })
        .Fn("is_open", [](SocketHandle* sh) { return sh->IsOpen(); })
        .Fn("close", [](SocketHandle* sh) { sh->Close(); })
        .Fn("connect",
            [](Str host, i64 port) -> std::expected<SP<UserData>, Str>
            {
                auto sock = detail::Connect(host, port);
                if (!sock)
                    return std::unexpected{ sock.error() };
                return UserData::Make<SocketHandle>("Socket", *sock);
            })
        .Fn("send",
            [](SocketHandle* sh, const Value& data) -> std::expected<f64, Str>
            {
                if (!sh->IsOpen())
                    return std::unexpected{ "Socket is closed" };

                auto buf = detail::AsBytes(data);
                if (!buf)
                    return std::unexpected{ buf.error() };

                if (buf->empty())
                    return 0.0;

                auto ret = detail::Send(sh->fd, buf->data(), buf->size());
                if (ret < 0)
                    return std::unexpected{
                        detail::FormatError(detail::GetLastError())
                    };

                return static_cast<f64>(ret);
            })
        .Fn("send_all",
            [](SocketHandle* sh, const Value& data) -> std::expected<f64, Str>
            {
                if (!sh->IsOpen())
                    return std::unexpected{ "Socket is closed" };

                auto buf = detail::AsBytes(data);
                if (!buf)
                    return std::unexpected{ buf.error() };

                usize sent = 0;
                while (sent < buf->size())
                {
                    auto ret = detail::Send(
                        sh->fd, buf->data() + sent, buf->size() - sent
                    );
                    if (ret < 0)
                        return std::unexpected{
                            detail::FormatError(detail::GetLastError())
                        };
                    if (ret == 0)
                        return std::unexpected{
                            "Connection closed while sending"
                        };
                    sent += static_cast<usize>(ret);
                }
                return static_cast<f64>(sent);
            })
        .Fn("recv",
            [](SocketHandle* sh,
               i64 maxBytes = 4096) -> std::expected<SP<Buffer>, Str>
            {
                if (maxBytes <= 0)
                    return std::unexpected{ "max_bytes must be positive" };

                if (static_cast<usize>(maxBytes) > kMaxBufferAllocSize)
                    return std::unexpected{ "max_bytes too big" };

                if (!sh->IsOpen())
                    return std::unexpected{ "Socket is closed" };

                Vec<u8> buf(static_cast<usize>(maxBytes));
                auto ret = detail::Receive(sh->fd, buf.data(), buf.size());
                if (!ret)
                    return std::unexpected{ ret.error() };
                else if (*ret == 0)
                    return Buffer::Alloc(0);

                buf.resize(static_cast<usize>(*ret));

                return Buffer::FromBytes(std::move(buf));
            })
        .Fn("listen",
            [](Str host, i64 port = 0,
               i64 backlog = 128) -> std::expected<SP<UserData>, Str>
            {
                auto sock = detail::Listen(host, port, backlog);
                if (!sock)
                    return std::unexpected{ sock.error() };
                return UserData::Make<SocketHandle>("Socket", *sock);
            })
        .Fn("accept",
            [](SocketHandle* sh) -> std::expected<SP<UserData>, Str>
            {
                if (!sh->IsOpen())
                    return std::unexpected{ "Socket is closed" };

                auto sock = detail::Accept(sh->fd);
                if (!sock)
                    return std::unexpected{ sock.error() };

                return UserData::Make<SocketHandle>("Socket", *sock);
            })
        .Fn("local_addr",
            [](SocketHandle* sh) -> std::expected<SP<Map>, Str>
            {
                if (!sh->IsOpen())
                    return std::unexpected{ "Socket is closed" };

                sockaddr_storage addr{};
                socklen_t len = sizeof(addr);
                if (::getsockname(
                        sh->fd, reinterpret_cast<sockaddr*>(&addr), &len
                    ) != 0)
                    return std::unexpected{
                        detail::FormatError(detail::GetLastError())
                    };

                auto mt = detail::FormatSockAddr(addr);
                if (!mt)
                    return std::unexpected{ mt.error() };
                return std::make_shared<Map>(std::move(*mt));
            })
        .Fn("peer_addr",
            [](SocketHandle* sh) -> std::expected<SP<Map>, Str>
            {
                if (!sh->IsOpen())
                    return std::unexpected{ "Socket is closed" };

                sockaddr_storage addr{};
                socklen_t len = sizeof(addr);
                if (::getpeername(
                        sh->fd, reinterpret_cast<sockaddr*>(&addr), &len
                    ) != 0)
                    return std::unexpected{
                        detail::FormatError(detail::GetLastError())
                    };

                auto mt = detail::FormatSockAddr(addr);
                if (!mt)
                    return std::unexpected{ mt.error() };
                return std::make_shared<Map>(std::move(*mt));
            })
        .Fn("set_timeout",
            [](SocketHandle* sh, Opt<f64> seconds) -> std::expected<void, Str>
            {
                if (!sh->IsOpen())
                    return std::unexpected{ "Socket is closed" };
                return detail::SetTimeout(sh->fd, seconds);
            })
        .Fn("shutdown",
            [](SocketHandle* sh, Str mode = "rw") -> std::expected<void, Str>
            {
                if (!sh->IsOpen())
                    return std::unexpected{ "Socket is closed" };

                std::transform(
                    mode.begin(), mode.end(), mode.begin(),
                    [](uchar c) { return std::tolower(c); }
                );

                static const std::unordered_map<Str, int> kHowMap = {
#ifdef KODA_OS_POSIX
                    { "r", SHUT_RD },     { "w", SHUT_WR },
                    { "rw", SHUT_RDWR },  { "read", SHUT_RD },
                    { "write", SHUT_WR }, { "both", SHUT_RDWR },
#else
                    { "r", SD_RECEIVE },
                    { "w", SD_SEND },
                    { "rw", SD_BOTH },
                    { "read", SD_RECEIVE },
                    { "write", SD_SEND },
                    { "both", SD_BOTH },
#endif
                };

                auto it = kHowMap.find(mode);
                if (it == kHowMap.end())
                    return std::unexpected{ "Invalid shutdown mode" };

                if (::shutdown(sh->fd, it->second) != 0)
                    return std::unexpected{
                        detail::FormatError(detail::GetLastError())
                    };

                return {};
            })
        .Fn("set_nodelay",
            [](SocketHandle* sh, bool enabled) -> std::expected<void, Str>
            {
                if (!sh->IsOpen())
                    return std::unexpected{ "Socket is closed" };

                int val = enabled ? 1 : 0;
                if (::setsockopt(
                        sh->fd, IPPROTO_TCP, TCP_NODELAY,
                        reinterpret_cast<const char*>(&val), sizeof(val)
                    ) != 0)
                    return std::unexpected{
                        detail::FormatError(detail::GetLastError())
                    };
                return {};
            });
}

} // namespace koda::net
