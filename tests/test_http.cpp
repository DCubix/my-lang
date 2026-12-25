#include "test_harness.hpp"

#include "koda/engine.hpp"

#include <fmt/format.h>
#include <thread>

#if defined(KODA_OS_WINDOWS)
#include <winsock2.h>
#include <ws2tcpip.h>
#elif defined(KODA_OS_POSIX)
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace
{
#if defined(KODA_OS_WINDOWS)
using TestSock = SOCKET;
inline constexpr TestSock kInvalidTestSock = INVALID_SOCKET;
inline void CloseTestSock(TestSock fd) { ::closesocket(fd); }
#elif defined(KODA_OS_POSIX)
using TestSock = int;
inline constexpr TestSock kInvalidTestSock = -1;
inline void CloseTestSock(TestSock fd) { ::close(fd); }
#endif

struct EngineRun
{
    InterpretResult result{ InterpretResult::Ok };
    Str output{};
    Str diagnostics{};
};

EngineRun RunCode(StrView code)
{
    Engine engine{};
    EngineRun out{};
    engine.SetOutputSink([&](StrView s) { out.output.append(s); });
    engine.SetDiagnosticSink([&](StrView s) { out.diagnostics.append(s); });
    out.result = engine.Eval(code);
    return out;
}

class LoopbackHttpServer
{
public:
    explicit LoopbackHttpServer(int expectedRequests)
        : m_expected(expectedRequests)
    {
#if defined(KODA_OS_WINDOWS)
        static struct WsaGuard
        {
            int ret{};
            WsaGuard()
            {
                WSADATA wsa{};
                ret = ::WSAStartup(MAKEWORD(2, 2), &wsa);
            }
            ~WsaGuard()
            {
                if (ret == 0)
                    ::WSACleanup();
            }
        } guard{};
        if (guard.ret != 0)
            return;
#endif
        m_listenFd = ::socket(AF_INET, SOCK_STREAM, 0);
        if (m_listenFd == kInvalidTestSock)
            return;

        int opt = 1;
        ::setsockopt(
            m_listenFd, SOL_SOCKET, SO_REUSEADDR,
            reinterpret_cast<const char*>(&opt), sizeof(opt)
        );

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = 0;

        if (::bind(
                m_listenFd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)
            ) != 0)
        {
            CloseListen();
            return;
        }

        socklen_t addrLen = sizeof(addr);
        if (::getsockname(
                m_listenFd, reinterpret_cast<sockaddr*>(&addr), &addrLen
            ) != 0)
        {
            CloseListen();
            return;
        }
        m_port = ntohs(addr.sin_port);

        if (::listen(m_listenFd, 8) != 0)
        {
            CloseListen();
            return;
        }

        m_thread = std::thread([this]() { Serve(); });
    }

    ~LoopbackHttpServer()
    {
        CloseListen();
        if (m_thread.joinable())
            m_thread.join();
    }

    LoopbackHttpServer(const LoopbackHttpServer&) = delete;
    LoopbackHttpServer& operator=(const LoopbackHttpServer&) = delete;

    bool IsReady() const { return m_port != 0 && m_thread.joinable(); }
    int Port() const { return m_port; }

private:
    TestSock m_listenFd{ kInvalidTestSock };
    int m_port{ 0 };
    int m_expected{ 0 };
    std::thread m_thread{};

    void CloseListen()
    {
        if (m_listenFd != kInvalidTestSock)
        {
            CloseTestSock(m_listenFd);
            m_listenFd = kInvalidTestSock;
        }
    }

    static void SendAll(TestSock fd, StrView data)
    {
        usize sent = 0;
        while (sent < data.size())
        {
            auto n = ::send(
                fd, data.data() + sent, static_cast<int>(data.size() - sent), 0
            );
            if (n <= 0)
                break;
            sent += static_cast<usize>(n);
        }
    }

    static Str ExtractPath(StrView request)
    {
        auto firstSpace = request.find(' ');
        if (firstSpace == StrView::npos)
            return "";
        auto secondSpace = request.find(' ', firstSpace + 1);
        if (secondSpace == StrView::npos)
            return "";
        return Str{ request.substr(
            firstSpace + 1, secondSpace - firstSpace - 1
        ) };
    }

    void Serve()
    {
        for (int i = 0; i < m_expected; ++i)
        {
            TestSock client = ::accept(m_listenFd, nullptr, nullptr);
            if (client == kInvalidTestSock)
                break;

            Str request{};
            Arr<char, 1024> buf{};
            while (request.find("\r\n\r\n") == Str::npos &&
                   request.size() < 16384)
            {
                auto n = ::recv(
                    client, buf.data(), static_cast<int>(buf.size()), 0
                );
                if (n <= 0)
                    break;
                request.append(buf.data(), static_cast<usize>(n));
            }

            Str path = ExtractPath(request);
            Str response{};
            if (path == "/hello")
            {
                StrView body = "hello from koda";
                response = fmt::format(
                    "HTTP/1.1 200 OK\r\n"
                    "Content-Type: text/plain; charset=utf-8\r\n"
                    "X-Custom: one\r\n"
                    "X-Custom: two\r\n"
                    "Content-Length: {}\r\n"
                    "Connection: close\r\n"
                    "\r\n{}",
                    body.size(), body
                );
            }
            else if (path == "/redirect")
            {
                response = "HTTP/1.1 302 Found\r\n"
                           "X-Hop: old\r\n"
                           "Location: /hello\r\n"
                           "Content-Length: 0\r\n"
                           "Connection: close\r\n"
                           "\r\n";
            }
            else
            {
                StrView body = "nope";
                response = fmt::format(
                    "HTTP/1.1 404 Not Found\r\n"
                    "Content-Length: {}\r\n"
                    "Connection: close\r\n"
                    "\r\n{}",
                    body.size(), body
                );
            }

            SendAll(client, response);
            CloseTestSock(client);
        }
        CloseListen();
    }
};
} // namespace

TEST_CASE("http: get 200, headers, redirect, and 404")
{
    LoopbackHttpServer server{ 4 };
    CHECK(server.IsReady());

    auto code = fmt::format(
        R"(
        import "http"

        let r = http.get("http://127.0.0.1:{}/hello")
        assert(type(r) == "Response")
        assert(r.ok == true)
        assert(r.status == 200)
        assert(r.body == "hello from koda")
        assert(r.headers["content-type"] == "text/plain; charset=utf-8")
        assert(r.headers["x-custom"] == "one, two")

        let rr = http.get("http://127.0.0.1:{}/redirect")
        assert(rr.ok == true)
        assert(rr.status == 200)
        assert(rr.body == "hello from koda")
        assert(!has(rr.headers, "x-hop"))

        let r404 = http.get("http://127.0.0.1:{}/missing")
        assert(r404.ok == false)
        assert(r404.status == 404)
        assert(r404.body == "nope")

        print("ok")
        )",
        server.Port(), server.Port(), server.Port()
    );

    auto run = RunCode(code);
    CHECK(run.result == InterpretResult::Ok);
    CHECK_EQ(run.output, Str{ "ok\n" });
}

TEST_CASE("http: Response struct is exported and constructible")
{
    auto run = RunCode(R"(
        import "http"

        let r = http.Response(true, 200, "ok", {"x": "1"})
        assert(type(r) == "Response")
        assert(r.ok == true)
        assert(r.status == 200)
        assert(r.body == "ok")
        assert(r.headers["x"] == "1")
        print("ok")
    )");

    CHECK(run.result == InterpretResult::Ok);
    CHECK_EQ(run.output, Str{ "ok\n" });
}

TEST_CASE("http: get error cases and protocol restriction")
{
    auto run = RunCode(R"(
        import "http"

        let empty = catch http.get("")
        assert(!empty.ok)

        let proto = catch http.get("file:///etc/hosts")
        assert(!proto.ok)

        let refused = catch http.get("http://127.0.0.1:1/")
        assert(!refused.ok)

        let bad_type = catch http.get(123)
        assert(!bad_type.ok)

        let bad_arity = catch http.get()
        assert(!bad_arity.ok)

        print("ok")
    )");

    CHECK(run.result == InterpretResult::Ok);
    CHECK_EQ(run.output, Str{ "ok\n" });
}

TEST_CASE("http: sandbox DisableModule blocks import")
{
    Engine engine{};
    Str diagnostics{};
    engine.SetDiagnosticSink([&](StrView s) { diagnostics.append(s); });
    engine.DisableModule("http");

    auto result = engine.Eval(R"(import "http")");
    CHECK(result == InterpretResult::RuntimeError);
    CHECK(diagnostics.find("disabled") != Str::npos);
}
