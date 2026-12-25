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

class LoopbackEchoServer
{
public:
    LoopbackEchoServer()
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

        if (::listen(m_listenFd, 1) != 0)
        {
            CloseListen();
            return;
        }

        m_thread = std::thread([this]() { ServeOne(); });
    }

    ~LoopbackEchoServer()
    {
        CloseListen();
        if (m_thread.joinable())
            m_thread.join();
    }

    LoopbackEchoServer(const LoopbackEchoServer&) = delete;
    LoopbackEchoServer& operator=(const LoopbackEchoServer&) = delete;

    bool IsReady() const { return m_port != 0 && m_thread.joinable(); }
    int Port() const { return m_port; }

private:
    TestSock m_listenFd{ kInvalidTestSock };
    int m_port{ 0 };
    std::thread m_thread{};

    void CloseListen()
    {
        if (m_listenFd != kInvalidTestSock)
        {
            CloseTestSock(m_listenFd);
            m_listenFd = kInvalidTestSock;
        }
    }

    void ServeOne()
    {
        TestSock client = ::accept(m_listenFd, nullptr, nullptr);
        CloseListen();
        if (client == kInvalidTestSock)
            return;

        Str received{};
        Arr<char, 256> buf{};
        while (received.find('\n') == Str::npos)
        {
            auto n = ::recv(
                client, buf.data(), static_cast<int>(buf.size()), 0
            );
            if (n <= 0)
                break;
            received.append(buf.data(), static_cast<usize>(n));
        }

        Str reply = "echo:" + received;
        usize sent = 0;
        while (sent < reply.size())
        {
            auto n = ::send(
                client, reply.data() + sent,
                static_cast<int>(reply.size() - sent), 0
            );
            if (n <= 0)
                break;
            sent += static_cast<usize>(n);
        }

        CloseTestSock(client);
    }
};
} // namespace

TEST_CASE("socket: tcp creation, type, is_open, and idempotent close")
{
    auto run = RunCode(R"(
        import "socket"
        let s = socket.tcp()
        print(type(s))
        print(socket.is_open(s))
        print(socket.close(s))
        print(socket.is_open(s))
        print(socket.close(s))
        print(socket.is_open(s))
    )");

    CHECK(run.result == InterpretResult::Ok);
    CHECK_EQ(run.output, Str{ "Socket\ntrue\nnil\nfalse\nnil\nfalse\n" });
}

TEST_CASE("socket: RAII cleanup across many scopes")
{
    auto run = RunCode(R"(
        import "socket"
        for (let i in 0..64) {
            let s = socket.tcp()
            assert(socket.is_open(s))
        }
        print("ok")
    )");

    CHECK(run.result == InterpretResult::Ok);
    CHECK_EQ(run.output, Str{ "ok\n" });
}

TEST_CASE("socket: argument validation and wrong userdata type")
{
    auto run = RunCode(R"(
        import "socket"
        import "io"

        let r1 = catch socket.tcp(1)
        assert(!r1.ok)

        let r2 = catch socket.is_open(123)
        assert(!r2.ok)

        let r3 = catch socket.close("nope")
        assert(!r3.ok)

        let r4 = catch socket.is_open(io.stdin)
        assert(!r4.ok)

        let r5 = catch socket.close(io.stdin)
        assert(!r5.ok)

        print("ok")
    )");

    CHECK(run.result == InterpretResult::Ok);
    CHECK_EQ(run.output, Str{ "ok\n" });
}

TEST_CASE("socket: sandbox DisableModule blocks import")
{
    Engine engine{};
    Str diagnostics{};
    engine.SetDiagnosticSink([&](StrView s) { diagnostics.append(s); });
    engine.DisableModule("socket");

    auto result = engine.Eval(R"(import "socket")");
    CHECK(result == InterpretResult::RuntimeError);
    CHECK(diagnostics.find("disabled") != Str::npos);
}

TEST_CASE("socket: loopback connect, send, send_all, and recv")
{
    LoopbackEchoServer server{};
    CHECK(server.IsReady());

    auto code = fmt::format(
        R"(
        import "socket"
        import "buffer"

        let s = socket.connect("127.0.0.1", {})
        assert(socket.is_open(s))
        assert(socket.send(s, "") == 0)
        assert(socket.send_all(s, "") == 0)
        assert(socket.send_all(s, "hi ") == 3)
        assert(socket.send_all(s, buffer.from_string("koda\n")) == 5)
        assert(socket.send(s, "") == 0)

        let head = socket.recv(s, 5)
        assert(buffer.to_string(head) == "echo:")

        let tail = ""
        for {{
            let chunk = socket.recv(s)
            if (len(chunk) == 0) {{
                break
            }}
            tail = tail + buffer.to_string(chunk)
        }}
        assert(tail == "hi koda\n")

        socket.close(s)
        assert(!socket.is_open(s))
        print("ok")
        )",
        server.Port()
    );

    auto run = RunCode(code);
    CHECK(run.result == InterpretResult::Ok);
    CHECK_EQ(run.output, Str{ "ok\n" });
}

TEST_CASE("socket: connect, send, send_all, and recv error cases")
{
    auto run = RunCode(R"(
        import "socket"
        import "io"

        // Invalid ports
        let p0 = catch socket.connect("127.0.0.1", 0)
        let pn = catch socket.connect("127.0.0.1", -1)
        let ph = catch socket.connect("127.0.0.1", 65536)
        assert(!p0.ok && !pn.ok && !ph.ok)

        // Connection refused on unused loopback port
        let ref = catch socket.connect("127.0.0.1", 1)
        assert(!ref.ok)

        // Invalid data types for send / send_all
        let s = socket.tcp()
        let s1 = catch socket.send(s, 123)
        let s2 = catch socket.send(s, nil)
        let s3 = catch socket.send(s, [1, 2])
        let sa1 = catch socket.send_all(s, 123)
        let sa2 = catch socket.send_all(s, nil)
        let sa3 = catch socket.send_all(s, [1, 2])
        assert(!s1.ok && !s2.ok && !s3.ok)
        assert(!sa1.ok && !sa2.ok && !sa3.ok)

        // recv arity and argument validation
        let r0 = catch socket.recv()
        let r3 = catch socket.recv(s, 10, 20)
        let rz = catch socket.recv(s, 0)
        let rn = catch socket.recv(s, -4)
        let rb = catch socket.recv(s, 67108864)
        let rt = catch socket.recv(123)
        let rf = catch socket.recv(io.stdin)
        assert(!r0.ok && !r3.ok && !rz.ok && !rn.ok)
        assert(!rb.ok && !rt.ok && !rf.ok)

        // Closed-socket operations
        socket.close(s)
        let cs = catch socket.send(s, "x")
        let csa = catch socket.send_all(s, "x")
        let cr = catch socket.recv(s)
        assert(!cs.ok && !csa.ok && !cr.ok)

        print("ok")
    )");

    CHECK(run.result == InterpretResult::Ok);
    CHECK_EQ(run.output, Str{ "ok\n" });
}

TEST_CASE("socket: listen, accept, local_addr, peer_addr loopback")
{
    auto run = RunCode(R"(
        import "socket"
        import "buffer"

        // Default port (0) binds an ephemeral port
        let def_srv = socket.listen("127.0.0.1")
        assert(socket.is_open(def_srv))
        socket.close(def_srv)

        let srv = socket.listen("127.0.0.1", 0)
        let srv_addr = socket.local_addr(srv)
        assert(srv_addr["host"] == "127.0.0.1")
        assert(srv_addr["port"] > 0 && srv_addr["port"] <= 65535)

        let client = socket.connect("127.0.0.1", srv_addr["port"])
        let conn = socket.accept(srv)

        let c_local = socket.local_addr(client)
        let c_peer = socket.peer_addr(client)
        let s_peer = socket.peer_addr(conn)

        assert(s_peer["host"] == c_local["host"])
        assert(s_peer["port"] == c_local["port"])
        assert(c_peer["host"] == srv_addr["host"])
        assert(c_peer["port"] == srv_addr["port"])

        assert(socket.send_all(client, "ping") == 4)
        assert(buffer.to_string(socket.recv(conn)) == "ping")

        assert(socket.send_all(conn, buffer.from_string("pong")) == 4)
        assert(buffer.to_string(socket.recv(client)) == "pong")

        socket.close(conn)
        assert(len(socket.recv(client)) == 0)

        socket.close(client)
        socket.close(srv)
        assert(!socket.is_open(conn))
        assert(!socket.is_open(client))
        assert(!socket.is_open(srv))
        print("ok")
    )");

    CHECK(run.result == InterpretResult::Ok);
    CHECK_EQ(run.output, Str{ "ok\n" });
}

TEST_CASE("socket: listen, accept, local_addr, and peer_addr error cases")
{
    auto run = RunCode(R"(
        import "socket"
        import "io"

        let p_neg = catch socket.listen("127.0.0.1", -1)
        let p_hi = catch socket.listen("127.0.0.1", 65536)
        let bl_zero = catch socket.listen("127.0.0.1", 0, 0)
        let bl_neg = catch socket.listen("127.0.0.1", 0, -5)
        assert(!p_neg.ok && !p_hi.ok && !bl_zero.ok && !bl_neg.ok)

        let srv = socket.listen("127.0.0.1", 0)
        let p_unconn = catch socket.peer_addr(srv)
        assert(!p_unconn.ok)

        let a_bad = catch socket.accept(io.stdin)
        let l_bad = catch socket.local_addr(123)
        let p_bad = catch socket.peer_addr(123)
        assert(!a_bad.ok && !l_bad.ok && !p_bad.ok)

        socket.close(srv)
        let a_closed = catch socket.accept(srv)
        let l_closed = catch socket.local_addr(srv)
        let p_closed = catch socket.peer_addr(srv)
        assert(!a_closed.ok && !l_closed.ok && !p_closed.ok)

        print("ok")
    )");

    CHECK(run.result == InterpretResult::Ok);
    CHECK_EQ(run.output, Str{ "ok\n" });
}

TEST_CASE("socket: set_timeout, set_nodelay, and shutdown half-close")
{
    auto run = RunCode(R"(
        import "socket"
        import "buffer"

        let srv = socket.listen("127.0.0.1", 0)
        let port = socket.local_addr(srv)["port"]

        socket.set_timeout(srv, 0.05)
        let t_accept = catch socket.accept(srv)
        assert(!t_accept.ok)
        assert(contains(t_accept.error, "timed out"))

        socket.set_timeout(srv, nil)
        let client = socket.connect("127.0.0.1", port)
        let conn = socket.accept(srv)

        socket.set_nodelay(client, true)
        socket.set_nodelay(client, false)

        socket.set_timeout(conn, 0.05)
        let t_recv = catch socket.recv(conn)
        assert(!t_recv.ok)
        assert(contains(t_recv.error, "timed out"))

        socket.set_timeout(conn, 0)
        socket.set_timeout(conn, nil)

        socket.send_all(client, "hello")
        socket.shutdown(client, "WRITE")
        assert(buffer.to_string(socket.recv(conn)) == "hello")
        assert(len(socket.recv(conn)) == 0)

        socket.send_all(conn, "bye")
        assert(buffer.to_string(socket.recv(client)) == "bye")

        socket.shutdown(conn)

        socket.close(conn)
        socket.close(client)
        socket.close(srv)
        print("ok")
    )");

    CHECK(run.result == InterpretResult::Ok);
    CHECK_EQ(run.output, Str{ "ok\n" });
}

TEST_CASE("socket: set_timeout, shutdown, and set_nodelay error cases")
{
    auto run = RunCode(R"(
        import "socket"
        import "math"
        import "io"

        let srv = socket.listen("127.0.0.1", 0)

        let t1 = catch socket.set_timeout(srv, -1)
        let t2 = catch socket.set_timeout(srv, -0.001)
        let t3 = catch socket.set_timeout(srv, math.nan)
        let t4 = catch socket.set_timeout(srv, math.inf)
        let t5 = catch socket.set_timeout(srv, -math.inf)
        assert(!t1.ok && !t2.ok && !t3.ok && !t4.ok && !t5.ok)

        let s1 = catch socket.shutdown(srv, "")
        let s2 = catch socket.shutdown(srv, "invalid")
        let s3 = catch socket.shutdown(srv, "readwrite")
        assert(!s1.ok && !s2.ok && !s3.ok)

        let w1 = catch socket.set_timeout(123, 1)
        let w2 = catch socket.set_timeout(srv, "1")
        let w3 = catch socket.shutdown(io.stdin)
        let w4 = catch socket.set_nodelay(srv, 123)
        assert(!w1.ok && !w2.ok && !w3.ok && !w4.ok)

        socket.close(srv)
        let c1 = catch socket.set_timeout(srv, 1)
        let c2 = catch socket.shutdown(srv)
        let c3 = catch socket.set_nodelay(srv, true)
        assert(!c1.ok && !c2.ok && !c3.ok)

        print("ok")
    )");

    CHECK(run.result == InterpretResult::Ok);
    CHECK_EQ(run.output, Str{ "ok\n" });
}
