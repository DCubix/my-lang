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
        .Fn("close", [](SocketHandle* sh) { sh->Close(); });
}

} // namespace koda::net
