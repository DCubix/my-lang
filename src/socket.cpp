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
#endif

#include "fmt/format.h"

#include "koda/native_binder.hpp"

#include <utility>
#include <limits>
#include <algorithm>
#include <span>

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

inline Str FormatError(int code)
{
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
};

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
                auto res = detail::EnsureInit();
                if (!res)
                    return std::unexpected{ res.error() };

                if (port < 1 || port > 65535)
                    return std::unexpected{
                        fmt::format("Invalid port: {}", port)
                    };

                auto hostStr = host.c_str();
                auto portStr = fmt::format("{}", port);

                addrinfo hints{};
                hints.ai_family = AF_UNSPEC;
                hints.ai_socktype = SOCK_STREAM;
                hints.ai_protocol = 0;

                addrinfo* addrInfo;
                if (auto err = ::getaddrinfo(
                        hostStr, portStr.c_str(), &hints, &addrInfo
                    );
                    err != 0)
                    return std::unexpected{ fmt::format(
                        "Failed to resolve host {}:{}: {}", host, port,
                        ::gai_strerror(err)
                    ) };

                detail::AddrInfo aig{ addrInfo };

                int lastErr = -1;
                for (auto p = addrInfo; p; p = p->ai_next)
                {
                    auto sock =
                        ::socket(p->ai_family, p->ai_socktype, p->ai_protocol);
                    if (sock == kInvalidSocket)
                    {
                        lastErr = detail::GetLastError();
                        continue;
                    }
                    if (::connect(sock, p->ai_addr, p->ai_addrlen) == 0)
                    {
#ifdef KODA_OS_MACOS
                        int opt = 1;
                        ::setsockopt(
                            sock, SOL_SOCKET, SO_NOSIGPIPE, &opt, sizeof(opt)
                        );
#endif
                        return UserData::Make<SocketHandle>("Socket", sock);
                    }
                    lastErr = detail::GetLastError();
                    detail::Close(sock);
                }

                return std::unexpected{ fmt::format(
                    "Failed to connect to {}:{}: {}", host, port,
                    detail::FormatError(lastErr)
                ) };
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
        .RawFn(
            "recv", std::nullopt,
            [](NativeContext& ctx) -> FunctionResult
            {
                if (ctx.GetArgCount() < 1 || ctx.GetArgCount() > 2)
                    return std::unexpected{ "recv expects 1 or 2 arguments" };

                auto shVal = ctx.CheckUserdata(0);
                if (!shVal)
                    return std::unexpected{ shVal.error() };

                auto sh = (*shVal)->As<SocketHandle>();
                if (!sh)
                    return std::unexpected{ "Invalid socket" };

                i64 maxBytes = 4096;
                if (ctx.GetArgCount() >= 2)
                {
                    auto mb = ctx.CheckInteger(1);
                    if (!mb)
                        return std::unexpected{ mb.error() };
                    maxBytes = *mb;
                }

                if (maxBytes <= 0)
                    return std::unexpected{ "max_bytes must be positive" };

                if (maxBytes >= 64 * 1024 * 1024)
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
            }
        );
}

} // namespace koda::net
