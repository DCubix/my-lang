#include "test_harness.hpp"

#include "koda/engine.hpp"
#include "koda/json.hpp"
#include "koda/utils.hpp"

#include <chrono>
#include <cstdlib>
#include <fmt/format.h>
#include <thread>
#include <unordered_map>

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

    struct ParsedRequest
    {
        Str method{};
        Str path{};
        std::unordered_map<Str, Str> headers{};
        Str body{};
    };

    static ParsedRequest ReadRequest(TestSock client)
    {
        ParsedRequest req{};
        Str raw{};
        Arr<char, 1024> buf{};
        usize headerEnd = Str::npos;
        while ((headerEnd = raw.find("\r\n\r\n")) == Str::npos &&
               raw.size() < 16384)
        {
            auto n = ::recv(client, buf.data(), static_cast<int>(buf.size()), 0);
            if (n <= 0)
                break;
            raw.append(buf.data(), static_cast<usize>(n));
        }

        if (headerEnd == Str::npos)
            return req;

        Str headerBlock = raw.substr(0, headerEnd);
        req.body = raw.substr(headerEnd + 4);

        usize lineEnd = headerBlock.find("\r\n");
        Str reqLine = headerBlock.substr(0, lineEnd);
        usize sp1 = reqLine.find(' ');
        if (sp1 != Str::npos)
        {
            req.method = reqLine.substr(0, sp1);
            usize sp2 = reqLine.find(' ', sp1 + 1);
            if (sp2 != Str::npos)
                req.path = reqLine.substr(sp1 + 1, sp2 - sp1 - 1);
        }

        usize pos = (lineEnd == Str::npos) ? headerBlock.size() : lineEnd + 2;
        while (pos < headerBlock.size())
        {
            usize next = headerBlock.find("\r\n", pos);
            Str line = headerBlock.substr(
                pos, (next == Str::npos) ? Str::npos : next - pos
            );
            usize colon = line.find(':');
            if (colon != Str::npos)
            {
                Str key = utils::ToLower(utils::Trim(line.substr(0, colon)));
                Str val = utils::Trim(line.substr(colon + 1));
                req.headers[std::move(key)] = std::move(val);
            }
            if (next == Str::npos)
                break;
            pos = next + 2;
        }

        if (auto it = req.headers.find("content-length");
            it != req.headers.end())
        {
            auto cl = static_cast<usize>(std::strtoull(
                it->second.c_str(), nullptr, 10
            ));
            while (req.body.size() < cl)
            {
                auto n = ::recv(
                    client, buf.data(), static_cast<int>(buf.size()), 0
                );
                if (n <= 0)
                    break;
                req.body.append(buf.data(), static_cast<usize>(n));
            }
            if (req.body.size() > cl)
                req.body.resize(cl);
        }

        return req;
    }

    static Str GetHeader(
        const std::unordered_map<Str, Str>& headers, const Str& key
    )
    {
        auto it = headers.find(key);
        return (it != headers.end()) ? it->second : Str{};
    }

    void Serve()
    {
        for (int i = 0; i < m_expected; ++i)
        {
            TestSock client = ::accept(m_listenFd, nullptr, nullptr);
            if (client == kInvalidTestSock)
                break;

            auto req = ReadRequest(client);
            Str response{};
            if (req.path == "/hello")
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
                    body.size(), (req.method == "HEAD") ? StrView{} : body
                );
            }
            else if (req.path.starts_with("/echo"))
            {
                json::JSON::ObjectType obj{};
                obj["method"] = json::JSON::String(req.method);
                obj["path"] = json::JSON::String(req.path);
                obj["content_type"] = json::JSON::String(
                    GetHeader(req.headers, "content-type")
                );
                obj["content_length"] = json::JSON::String(
                    GetHeader(req.headers, "content-length")
                );
                obj["x_test"] = json::JSON::String(
                    GetHeader(req.headers, "x-test")
                );
                obj["user_agent"] = json::JSON::String(
                    GetHeader(req.headers, "user-agent")
                );
                obj["body_len"] = json::JSON::Number(
                    static_cast<f64>(req.body.size())
                );
                obj["body"] = json::JSON::String(req.body);
                Str body = json::JSON::Object(std::move(obj)).Stringify();
                response = fmt::format(
                    "HTTP/1.1 200 OK\r\n"
                    "Content-Type: application/json\r\n"
                    "Content-Length: {}\r\n"
                    "Connection: close\r\n"
                    "\r\n{}",
                    body.size(), (req.method == "HEAD") ? Str{} : body
                );
            }
            else if (req.path == "/bin")
            {
                const Arr<char, 7> rawBytes{ 0, 1, 2, '\xFF', 65, 0, 66 };
                response = fmt::format(
                    "HTTP/1.1 200 OK\r\n"
                    "Content-Type: application/octet-stream\r\n"
                    "Content-Length: {}\r\n"
                    "Connection: close\r\n"
                    "\r\n",
                    rawBytes.size()
                );
                response.append(rawBytes.data(), rawBytes.size());
            }
            else if (req.path == "/slow")
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(250));
                StrView body = "slow";
                response = fmt::format(
                    "HTTP/1.1 200 OK\r\n"
                    "Content-Length: {}\r\n"
                    "Connection: close\r\n"
                    "\r\n{}",
                    body.size(), body
                );
            }
            else if (req.path == "/redirect")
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

TEST_CASE("http: post, put, patch, delete, head, options, and request")
{
    LoopbackHttpServer server{ 12 };
    CHECK(server.IsReady());

    auto code = fmt::format(
        R"(
        import "http"
        import "json"
        import "buffer"

        let base = "http://127.0.0.1:{}"

        // 1. POST with Map body + custom header -> auto JSON + Content-Type
        let r1 = http.post(base + "/echo", {{
            "headers": {{"X-Test": "koda"}},
            "body": {{"a": 1, "b": "hi"}},
        }})
        assert(r1.ok)
        let j1 = json.parse(r1.body)
        assert(j1["method"] == "POST")
        assert(j1["x_test"] == "koda")
        assert(j1["content_type"] == "application/json")
        let b1 = json.parse(j1["body"])
        assert(b1["a"] == 1 && b1["b"] == "hi")

        // 2. POST with StructInstance body -> auto JSON
        struct Item {{ name, count }}
        let r2 = http.post(base + "/echo", {{"body": Item("pen", 3)}})
        let j2 = json.parse(r2.body)
        assert(j2["content_type"] == "application/json")
        let b2 = json.parse(j2["body"])
        assert(b2["name"] == "pen" && b2["count"] == 3)

        // 3. Explicit Content-Type is preserved when body is a Map
        let r3 = http.post(base + "/echo", {{
            "headers": {{"Content-Type": "text/plain"}},
            "body": {{"k": "v"}},
        }})
        let j3 = json.parse(r3.body)
        assert(j3["content_type"] == "text/plain")

        // 4. POST with Buffer body containing embedded NUL byte
        let buf = buffer.alloc(3)
        buf[0] = 65
        buf[1] = 0
        buf[2] = 66
        let r4 = http.post(base + "/echo", {{"body": buf}})
        let j4 = json.parse(r4.body)
        assert(j4["body_len"] == 3)
        assert(j4["content_length"] == "3")

        // 5. POST without body sends Content-Length: 0
        let r5 = http.post(base + "/echo")
        let j5 = json.parse(r5.body)
        assert(j5["method"] == "POST")
        assert(j5["content_length"] == "0")

        // 6. HEAD returns 200 with empty body
        let rh = http.head(base + "/echo")
        assert(rh.ok && rh.status == 200 && rh.body == "")

        // 7-10. PUT, PATCH, DELETE, OPTIONS
        assert(json.parse(http.put(base + "/echo").body)["method"] == "PUT")
        assert(json.parse(http.patch(base + "/echo").body)["method"] == "PATCH")
        assert(json.parse(http.delete(base + "/echo").body)["method"] == "DELETE")
        assert(json.parse(http.options(base + "/echo").body)["method"] == "OPTIONS")

        // 11. Generic request() with lowercase method, user_agent, timeout 0
        let rr = http.request(base + "/echo", {{
            "method": "put",
            "user_agent": "custom-ua/1",
            "timeout": 0,
        }})
        let jr = json.parse(rr.body)
        assert(jr["method"] == "PUT" && jr["user_agent"] == "custom-ua/1")

        // 12. timeout: nil succeeds
        let rn = http.get(base + "/echo", {{"timeout": nil}})
        assert(rn.ok)

        print("ok")
        )",
        server.Port()
    );

    auto run = RunCode(code);
    CHECK(run.result == InterpretResult::Ok);
    CHECK_EQ(run.output, Str{ "ok\n" });
}

TEST_CASE("http: follow_redirects false and request timeout")
{
    LoopbackHttpServer server{ 3 };
    CHECK(server.IsReady());

    auto code = fmt::format(
        R"(
        import "http"

        let base = "http://127.0.0.1:{}"

        let r_no_redir = http.get(base + "/redirect", {{
            "follow_redirects": false,
        }})
        assert(!r_no_redir.ok)
        assert(r_no_redir.status == 302)
        assert(r_no_redir.headers["location"] == "/hello")

        let r_max0 = catch http.get(base + "/redirect", {{"max_redirects": 0}})
        assert(!r_max0.ok)

        let r_timeout = catch http.get(base + "/slow", {{"timeout": 0.05}})
        assert(!r_timeout.ok)

        print("ok")
        )",
        server.Port()
    );

    auto run = RunCode(code);
    CHECK(run.result == InterpretResult::Ok);
    CHECK_EQ(run.output, Str{ "ok\n" });
}

TEST_CASE("http: request option validation and security errors")
{
    auto run = RunCode(R"(
        import "http"
        import "math"

        let url = "http://127.0.0.1:1/"

        // Unknown / non-string option keys
        assert(!(catch http.get(url, {"headders": {}})).ok)
        assert(!(catch http.get(url, {1: "a"})).ok)

        // Invalid method & HEAD with body
        assert(!(catch http.request(url, {"method": "BOGUS"})).ok)
        assert(!(catch http.request(url, {"method": 123})).ok)
        assert(!(catch http.head(url, {"body": "nope"})).ok)
        assert(!(catch http.request(url, {"method": "HEAD", "body": "x"})).ok)

        // Invalid timeout, redirects, user_agent
        assert(!(catch http.get(url, {"timeout": -1})).ok)
        assert(!(catch http.get(url, {"timeout": math.nan})).ok)
        assert(!(catch http.get(url, {"timeout": math.inf})).ok)
        assert(!(catch http.get(url, {"timeout": "1"})).ok)
        assert(!(catch http.get(url, {"follow_redirects": "yes"})).ok)
        assert(!(catch http.get(url, {"max_redirects": -1})).ok)
        assert(!(catch http.get(url, {"max_redirects": 1.5})).ok)
        assert(!(catch http.get(url, {"user_agent": 123})).ok)
        assert(!(catch http.get(url, {"user_agent": "bad\r\nua"})).ok)

        // Invalid headers & CRLF injection
        assert(!(catch http.get(url, {"headers": 123})).ok)
        assert(!(catch http.get(url, {"headers": {1: "a"}})).ok)
        assert(!(catch http.get(url, {"headers": {"X-Bad\r\nKey": "1"}})).ok)
        assert(!(catch http.get(url, {"headers": {"X-Ok": "val\nline"}})).ok)

        // Invalid body types
        assert(!(catch http.post(url, {"body": 123})).ok)
        assert(!(catch http.post(url, {"body": true})).ok)

        print("ok")
    )");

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

TEST_CASE("http: encode_uri, decode_uri, and encode_query")
{
    auto run = RunCode(R"(
        import "http"

        assert(http.encode_uri("") == "")
        assert(http.decode_uri("") == "")

        let orig = "a b&c=1/é"
        let enc = http.encode_uri(orig)
        assert(enc == "a%20b%26c%3D1%2F%C3%A9")
        assert(http.decode_uri(enc) == orig)

        assert(http.encode_query({}) == "")
        let q = http.encode_query({"a b": "1&2", "page": 3})
        assert(contains(q, "a%20b=1%262"))
        assert(contains(q, "page=3"))
        assert(contains(q, "&"))

        assert(!(catch http.encode_query({1: "a"})).ok)
        assert(!(catch http.encode_uri(123)).ok)
        assert(!(catch http.decode_uri(123)).ok)

        print("ok")
    )");

    CHECK(run.result == InterpretResult::Ok);
    CHECK_EQ(run.output, Str{ "ok\n" });
}

TEST_CASE("http: query option and binary buffer response")
{
    LoopbackHttpServer server{ 5 };
    CHECK(server.IsReady());

    auto code = fmt::format(
        R"(
        import "http"
        import "json"

        let base = "http://127.0.0.1:{}"

        let r1 = http.get(base + "/echo", {{"query": {{"q": "hello world"}}}})
        assert(json.parse(r1.body)["path"] == "/echo?q=hello%20world")

        let r2 = http.get(base + "/echo?a=1", {{"query": {{"b": "2"}}}})
        assert(json.parse(r2.body)["path"] == "/echo?a=1&b=2")

        let r3 = http.get(base + "/echo#top", {{"query": {{"x": "1"}}}})
        assert(json.parse(r3.body)["path"] == "/echo?x=1")

        let r4 = http.get(base + "/echo", {{"query": {{}}}})
        assert(json.parse(r4.body)["path"] == "/echo")

        let rb = http.get(base + "/bin", {{"binary": true}})
        assert(type(rb.body) == "buffer")
        assert(len(rb.body) == 7)
        assert(rb.body[0] == 0)
        assert(rb.body[1] == 1)
        assert(rb.body[2] == 2)
        assert(rb.body[3] == 255)
        assert(rb.body[4] == 65)
        assert(rb.body[5] == 0)
        assert(rb.body[6] == 66)

        assert(!(catch http.get(base + "/echo", {{"query": nil}})).ok)
        assert(!(catch http.get(base + "/echo", {{"query": "bad"}})).ok)
        assert(!(catch http.get(base + "/echo", {{"query": {{1: "a"}}}})).ok)
        assert(!(catch http.get(base + "/echo", {{"binary": "yes"}})).ok)

        print("ok")
        )",
        server.Port()
    );

    auto run = RunCode(code);
    CHECK(run.result == InterpretResult::Ok);
    CHECK_EQ(run.output, Str{ "ok\n" });
}
