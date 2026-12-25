#include "koda/http.hpp"

#include "koda/collection.hpp"
#include "koda/utils.hpp"
#include "koda/native_binder.hpp"
#include "koda/json.hpp"

#include <curl/curl.h>
#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace koda::http
{

// 64MB limit to prevent DoS attacks
constexpr usize kMaxResponseBytes = 64 << 20;
constexpr usize kMaxHeaderLines = 1024;
constexpr f64 kMaxTimeoutSeconds = 24.0 * 60.0 * 60.0;

namespace detail
{
inline bool ContainsCrlf(StrView s)
{
    return s.find('\r') != StrView::npos || s.find('\n') != StrView::npos;
}

inline std::expected<void, Str> EnsureInit()
{
    static struct Guard
    {
        CURLcode ret;
        Guard() { ret = curl_global_init(CURL_GLOBAL_DEFAULT); }
        ~Guard()
        {
            if (ret == CURLE_OK)
                curl_global_cleanup();
        }
    } g{};
    if (g.ret == CURLE_OK)
        return {};
    return std::unexpected{ Str{ curl_easy_strerror(g.ret) } };
}

struct CurlHandle
{
    CURL* handle;
    CurlHandle() { handle = curl_easy_init(); }
    ~CurlHandle()
    {
        if (handle)
            curl_easy_cleanup(handle);
    }

    // non-copyable
    CurlHandle(const CurlHandle&) = delete;
    CurlHandle& operator=(const CurlHandle&) = delete;

    explicit operator bool() const { return handle != nullptr; }

    template <typename T>
    CURLcode SetOption(CURLoption option, T value)
    {
        if constexpr (std::is_same_v<T, curl_off_t>)
            return curl_easy_setopt(handle, option, value);
        else if constexpr (std::integral<T>)
            return curl_easy_setopt(handle, option, static_cast<long>(value));
        else
            return curl_easy_setopt(handle, option, value);
    }

    long GetResponseCode() const
    {
        long code = 0;
        curl_easy_getinfo(handle, CURLINFO_RESPONSE_CODE, &code);
        return code;
    }

    CURLcode Perform() { return curl_easy_perform(handle); }
};

struct CurlSlist
{
    curl_slist* list{ nullptr };

    CurlSlist() = default;
    explicit CurlSlist(curl_slist* list) : list(list) {}
    ~CurlSlist()
    {
        if (list)
            curl_slist_free_all(list);
    }

    // non-copyable
    CurlSlist(const CurlSlist&) = delete;
    CurlSlist& operator=(const CurlSlist&) = delete;

    explicit operator bool() const { return list != nullptr; }

    void Append(const Str& line)
    {
        auto* next = curl_slist_append(list, line.c_str());
        if (next)
            list = next;
    }
};

struct CurlString
{
    char* ptr{ nullptr };
    explicit CurlString(char* ptr) : ptr(ptr) {}
    ~CurlString()
    {
        if (ptr)
            curl_free(ptr);
    }

    // non-copyable
    CurlString(const CurlString&) = delete;
    CurlString& operator=(const CurlString&) = delete;

    explicit operator bool() const { return ptr != nullptr; }
};

inline std::expected<Str, Str> EncodeUri(Str uri)
{
    auto init = EnsureInit();
    if (!init)
        return std::unexpected{ init.error() };

    CurlHandle curl{};
    if (!curl)
        return std::unexpected{ "Failed to create curl handle" };

    if (uri.size() > static_cast<usize>(std::numeric_limits<int>::max()))
        return std::unexpected{ "URI too long" };

    CurlString str{
        curl_easy_escape(curl.handle, uri.data(), static_cast<int>(uri.size()))
    };
    if (!str)
        return std::unexpected{ "Failed to escape URI" };
    return Str{ str.ptr };
}

inline std::expected<Str, Str> DecodeUri(Str uri)
{
    auto init = EnsureInit();
    if (!init)
        return std::unexpected{ init.error() };

    CurlHandle curl{};
    if (!curl)
        return std::unexpected{ "Failed to create curl handle" };

    if (uri.size() > static_cast<usize>(std::numeric_limits<int>::max()))
        return std::unexpected{ "URI too long" };

    int outLen{ 0 };
    CurlString str{ curl_easy_unescape(
        curl.handle, uri.data(), static_cast<int>(uri.size()), &outLen
    ) };
    if (!str)
        return std::unexpected{ "Failed to decode URI" };
    return Str{ str.ptr, static_cast<usize>(outLen) };
}

inline std::expected<Str, Str> EncodeQuery(const MapTable& params)
{
    Str res{};
    for (const auto& [key, value] : params)
    {
        if (!IsString(key))
            return std::unexpected{ "All keys must be strings" };
        if (!res.empty())
            res += "&";
        auto ekey = EncodeUri(AsString(key));
        if (!ekey)
            return std::unexpected{ ekey.error() };

        res += *ekey;
        res += "=";

        auto val = EncodeUri(FormatValue(value));
        if (!val)
            return std::unexpected{ val.error() };

        res += *val;
    }
    return res;
}

enum class Method : u8
{
    Get,
    Post,
    Put,
    Delete,
    Head,
    Options,
    Patch,
};

static const std::unordered_map<Str, Method> kStrToMethod{
    { "GET", Method::Get },     { "POST", Method::Post },
    { "PUT", Method::Put },     { "DELETE", Method::Delete },
    { "HEAD", Method::Head },   { "OPTIONS", Method::Options },
    { "PATCH", Method::Patch },
};

static const std::unordered_map<Method, Str> kMethodToStr{
    { Method::Get, "GET" },     { Method::Post, "POST" },
    { Method::Put, "PUT" },     { Method::Delete, "DELETE" },
    { Method::Head, "HEAD" },   { Method::Options, "OPTIONS" },
    { Method::Patch, "PATCH" },
};

struct RequestOptions
{
    Str url;
    Method method{ Method::Get };
    Vec<Str> headers{};
    Opt<Vec<u8>> body{};
    Opt<f64> timeout{};
    bool followRedirects{ true };
    bool binary{ false };
    i64 maxRedirects{ 10 };
    Str userAgent{ "koda/" KODA_VERSION };

    static std::expected<RequestOptions, Str> FromKodaMap(
        Str url, Opt<SP<Map>> mapOpt = std::nullopt
    )
    {
        RequestOptions opts{};
        opts.url = std::move(url);

        if (opts.url.empty())
            return std::unexpected{ "Empty url is not allowed" };

        if (!mapOpt)
            return opts;

        auto& map = mapOpt.value();

        static const std::unordered_set<Str> kAllowedKeys{ "method",
                                                           "headers",
                                                           "body",
                                                           "timeout",
                                                           "follow_redirects",
                                                           "max_redirects",
                                                           "user_agent",
                                                           "query",
                                                           "binary" };
        for (const auto& [key, value] : map->GetEntries())
        {
            if (!IsString(key))
                return std::unexpected{ "Option keys must be strings" };
            const Str& keyStr = AsString(key);
            if (!kAllowedKeys.contains(keyStr))
                return std::unexpected{
                    fmt::format("Unknown option: '{}'", keyStr)
                };
        }

        if (auto val = map->Get("binary"))
        {
            if (!IsBool(*val))
                return std::unexpected{ "Binary must be a boolean" };
            opts.binary = AsBool(*val);
        }

        if (auto queryVal = map->Get("query"))
        {
            if (!IsMap(*queryVal))
                return std::unexpected{ "Query must be a map" };
            auto q = AsMap(*queryVal);
            auto encoded = EncodeQuery(q);

            if (!encoded)
                return std::unexpected{ encoded.error() };

            if (!encoded->empty())
            {
                // check #
                Str leftPart = opts.url;
                Str rightPart{};
                auto fragPos = opts.url.find('#');
                if (fragPos != Str::npos)
                {
                    leftPart.resize(fragPos);
                    rightPart = opts.url.substr(fragPos);
                }

                // does url already have a ?
                auto qPos = leftPart.find('?');
                if (qPos == Str::npos)
                    leftPart += "?" + *encoded;
                else
                    leftPart += "&" + *encoded;

                opts.url = leftPart + rightPart;
            }
        }

        if (auto val = map->Get("timeout"))
        {
            if (IsNil(*val))
            {
                opts.timeout = std::nullopt;
            }
            else if (!IsNumber(*val))
            {
                return std::unexpected{ "Timeout must be a number" };
            }
            else
            {
                f64 t = AsNumber(*val);
                if (!std::isfinite(t) || t < 0.0)
                    return std::unexpected{
                        "Timeout must be a non-negative finite number"
                    };
                if (t == 0.0)
                    opts.timeout = std::nullopt;
                else
                    opts.timeout = std::min(t, kMaxTimeoutSeconds);
            }
        }

        if (auto val = map->Get("follow_redirects"))
        {
            if (!IsBool(*val))
                return std::unexpected{ "Follow redirects must be a boolean" };
            opts.followRedirects = AsBool(*val);
        }

        if (auto val = map->Get("max_redirects"))
        {
            if (!IsInteger(*val))
                return std::unexpected{ "Max redirects must be an integer" };
            opts.maxRedirects = AsInteger(*val);
            if (opts.maxRedirects < 0)
                return std::unexpected{ "Max redirects must be non-negative" };
        }

        if (auto val = map->Get("user_agent"))
        {
            if (!IsString(*val))
                return std::unexpected{ "User agent must be a string" };
            const Str& ua = AsString(*val);
            if (ContainsCrlf(ua))
                return std::unexpected{
                    "User agent must not contain CR or LF characters"
                };
            opts.userAgent = ua;
        }

        if (auto val = map->Get("method"))
        {
            if (!IsString(*val))
                return std::unexpected{ "Method must be a string" };

            const Str& methodStr = utils::ToUpper(AsString(*val));
            const auto it = kStrToMethod.find(methodStr);
            if (it != kStrToMethod.end())
                opts.method = it->second;
            else
            {
                return std::unexpected{
                    fmt::format("Invalid method: {}", methodStr)
                };
            }
        }

        bool hasContentType{ false };
        if (auto val = map->Get("headers"))
        {
            if (!IsMap(*val))
                return std::unexpected{ "Headers must be a map" };
            const auto& m = AsMap(*val);
            for (const auto& [key, value] : m)
            {
                if (!IsString(key))
                    return std::unexpected{ "Header keys must be strings" };
                const Str& keyStr = AsString(key);
                Str valStr = FormatValue(value);
                if (ContainsCrlf(keyStr) || ContainsCrlf(valStr))
                    return std::unexpected{
                        "Headers must not contain CR or LF characters"
                    };
                if (utils::ToUpper(keyStr) == "CONTENT-TYPE")
                    hasContentType = true;
                opts.headers.emplace_back(fmt::format("{}: {}", keyStr, valStr)
                );
            }
        }

        if (auto val = map->Get("body"))
        {
            if (IsString(*val))
            {
                const auto& str = AsString(*val);
                opts.body = Vec<u8>(str.begin(), str.end());
            }
            else if (IsBuffer(*val))
            {
                const auto& buf = AsBuffer(*val);
                opts.body =
                    Vec<u8>(buf.GetData(), buf.GetData() + buf.GetSize());
            }
            else if (IsMap(*val) || IsList(*val) || IsStructInstance(*val))
            {
                auto ob = json::JSON::FromValue(*val);
                if (!ob)
                    return std::unexpected{ ob.error() };
                auto str = ob->Stringify();
                opts.body = Vec<u8>(str.begin(), str.end());
                if (!hasContentType)
                    opts.headers.emplace_back("Content-Type: application/json");
            }
            else
            {
                return std::unexpected{ "Invalid body type" };
            }
        }

        return opts;
    }
};

inline usize WriteBody(char* ptr, usize size, usize nmemb, void* ud)
{
    usize bytes = size * nmemb;
    auto* body = static_cast<Vec<u8>*>(ud);
    if (bytes > kMaxResponseBytes - body->size())
        return 0;
    body->insert(body->end(), ptr, ptr + bytes);
    return bytes;
}

inline usize HeaderFunction(char* ptr, usize size, usize nmemb, void* ud)
{
    usize bytes = size * nmemb;
    auto* headers = static_cast<Vec<Str>*>(ud);
    if (headers->size() >= kMaxHeaderLines)
        return 0;
    headers->emplace_back(ptr, bytes);
    return bytes;
}

inline SP<Map> ParseHeaders(const Vec<Str>& rawLines)
{
    std::unordered_map<Str, Str> parsed{};
    for (const auto& line : rawLines)
    {
        if (line.starts_with("HTTP/"))
        {
            // reset on redirect hops
            parsed.clear();
            continue;
        }

        // find first colon
        auto colon = line.find(':');
        if (colon == Str::npos)
            continue;

        auto key = utils::ToLower(utils::Trim(line.substr(0, colon)));
        auto value = utils::Trim(line.substr(colon + 1));

        if (const auto& it = parsed.find(key); it != parsed.end())
        {
            it->second = fmt::format("{}, {}", it->second, value);
        }
        else
        {
            parsed.insert({ key, value });
        }
    }

    MapTable mt;
    mt.reserve(parsed.size());
    for (auto& [key, value] : parsed)
    {
        mt.emplace(MakeObject<String>(key), MakeObject<String>(value));
    }
    return std::make_shared<Map>(std::move(mt));
}

inline const SP<StructType>& ResponseType()
{
    static const auto type = std::make_shared<StructType>(
        "Response", Vec<Str>{ "ok", "status", "body", "headers" }
    );
    return type;
}

inline SP<StructInstance> MakeResponse(
    long status, Vec<u8> body, SP<Map> headers, bool binary
)
{
    auto inst = std::make_shared<StructInstance>(ResponseType());
    inst->Set("ok", status >= 200 && status < 300);
    inst->Set("status", static_cast<f64>(status));
    if (!binary)
        inst->Set("body", MakeObject<String>(Str{ body.begin(), body.end() }));
    else
        inst->Set("body", Buffer::FromBytes(std::move(body)));
    inst->Set("headers", Value{ std::move(headers) });
    return inst;
}

inline std::expected<SP<StructInstance>, Str> PerformRequest(
    const RequestOptions& opts
)
{
    if (opts.url.empty())
        return std::unexpected{ "Invalid URL" };

    if (opts.method == Method::Head && opts.body.has_value())
        return std::unexpected{ "HEAD requests cannot include a body" };

    auto initRes = EnsureInit();
    if (!initRes)
        return std::unexpected{ initRes.error() };

    CurlHandle curl{};
    if (!curl)
        return std::unexpected{ "Failed to create curl handle" };

    Vec<u8> body{};
    Vec<Str> rawHeaders{};
    Arr<char, CURL_ERROR_SIZE> errBuf{};
    CurlSlist headerList{};

    curl.SetOption(CURLOPT_URL, opts.url.c_str());
    curl.SetOption(CURLOPT_WRITEFUNCTION, &WriteBody);
    curl.SetOption(CURLOPT_WRITEDATA, &body);
    curl.SetOption(CURLOPT_HEADERFUNCTION, &HeaderFunction);
    curl.SetOption(CURLOPT_HEADERDATA, &rawHeaders);
    curl.SetOption(CURLOPT_ERRORBUFFER, errBuf.data());
    curl.SetOption(CURLOPT_FOLLOWLOCATION, opts.followRedirects ? 1L : 0L);
    curl.SetOption(CURLOPT_MAXREDIRS, opts.maxRedirects);
    curl.SetOption(CURLOPT_ACCEPT_ENCODING, "");
    curl.SetOption(CURLOPT_USERAGENT, opts.userAgent.c_str());
    curl.SetOption(CURLOPT_NOSIGNAL, 1L);

    if (opts.timeout && *opts.timeout > 0.0)
    {
        // Clamp tiny positive values to >= 1 ms and cap at 24 h
        f64 clamped = std::min(*opts.timeout, kMaxTimeoutSeconds);
        long ms = static_cast<long>(std::max(1.0, clamped * 1000.0));
        curl.SetOption(CURLOPT_TIMEOUT_MS, ms);
    }

    for (const auto& h : opts.headers)
        headerList.Append(h);
    if (headerList)
        curl.SetOption(CURLOPT_HTTPHEADER, headerList.list);

    if (opts.body)
    {
        const char* data =
            opts.body->empty()
                ? ""
                : reinterpret_cast<const char*>(opts.body->data());
        curl.SetOption(CURLOPT_POSTFIELDS, data);
        curl.SetOption(
            CURLOPT_POSTFIELDSIZE_LARGE,
            static_cast<curl_off_t>(opts.body->size())
        );
    }
    else if (opts.method == Method::Post || opts.method == Method::Put ||
             opts.method == Method::Patch)
    {
        // Ensure Content-Length: 0 is sent for bodyless write requests
        curl.SetOption(CURLOPT_POSTFIELDS, "");
        curl.SetOption(CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(0));
    }

    if (opts.method == Method::Head)
    {
        curl.SetOption(
            CURLOPT_NOBODY, 1L
        ); // uses HEAD and won't wait for a body
    }
    else if (opts.method != Method::Get || opts.body.has_value())
    {
        // Also forces "GET" back if someone ever passes a body with GET
        curl.SetOption(
            CURLOPT_CUSTOMREQUEST, kMethodToStr.at(opts.method).c_str()
        );
    }

#if LIBCURL_VERSION_NUM >= 0x075500
    curl.SetOption(CURLOPT_PROTOCOLS_STR, "http,https");
    curl.SetOption(CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
#else
    curl.SetOption(CURLOPT_PROTOCOLS, CURLPROTO_HTTP | CURLPROTO_HTTPS);
    curl.SetOption(CURLOPT_REDIR_PROTOCOLS, CURLPROTO_HTTP | CURLPROTO_HTTPS);
#endif

    CURLcode rc = curl.Perform();
    if (rc != CURLE_OK)
        return std::unexpected{ Str{
            errBuf[0] != '\0' ? errBuf.data() : curl_easy_strerror(rc) } };

    return MakeResponse(
        curl.GetResponseCode(), std::move(body), ParseHeaders(rawHeaders),
        opts.binary
    );
}

inline std::expected<SP<StructInstance>, Str> PerformMethod(
    const Str& url, Method method, Opt<SP<Map>> mapOpt
)
{
    auto optsRes = RequestOptions::FromKodaMap(url, std::move(mapOpt));
    if (!optsRes)
        return std::unexpected{ optsRes.error() };
    optsRes->method = method;
    return PerformRequest(*optsRes);
}

} // namespace detail

void RegisterModule(VM& vm)
{
    vm.RegisterModule("http")
        .Const("Response", detail::ResponseType())
        .Fn("request",
            [](Str url, Opt<SP<Map>> options = std::nullopt
            ) -> std::expected<SP<StructInstance>, Str>
            {
                auto optsRes = detail::RequestOptions::FromKodaMap(
                    std::move(url), std::move(options)
                );
                if (!optsRes)
                    return std::unexpected{ optsRes.error() };
                return detail::PerformRequest(*optsRes);
            })
        .Fn("get",
            [](Str url, Opt<SP<Map>> options = std::nullopt
            ) -> std::expected<SP<StructInstance>, Str>
            {
                return detail::PerformMethod(
                    url, detail::Method::Get, std::move(options)
                );
            })
        .Fn("post",
            [](Str url, Opt<SP<Map>> options = std::nullopt
            ) -> std::expected<SP<StructInstance>, Str>
            {
                return detail::PerformMethod(
                    url, detail::Method::Post, std::move(options)
                );
            })
        .Fn("head",
            [](Str url, Opt<SP<Map>> options = std::nullopt
            ) -> std::expected<SP<StructInstance>, Str>
            {
                return detail::PerformMethod(
                    url, detail::Method::Head, std::move(options)
                );
            })
        .Fn("put",
            [](Str url, Opt<SP<Map>> options = std::nullopt
            ) -> std::expected<SP<StructInstance>, Str>
            {
                return detail::PerformMethod(
                    url, detail::Method::Put, std::move(options)
                );
            })
        .Fn("delete",
            [](Str url, Opt<SP<Map>> options = std::nullopt
            ) -> std::expected<SP<StructInstance>, Str>
            {
                return detail::PerformMethod(
                    url, detail::Method::Delete, std::move(options)
                );
            })
        .Fn("patch",
            [](Str url, Opt<SP<Map>> options = std::nullopt
            ) -> std::expected<SP<StructInstance>, Str>
            {
                return detail::PerformMethod(
                    url, detail::Method::Patch, std::move(options)
                );
            })
        .Fn("options",
            [](Str url, Opt<SP<Map>> options = std::nullopt
            ) -> std::expected<SP<StructInstance>, Str>
            {
                return detail::PerformMethod(
                    url, detail::Method::Options, std::move(options)
                );
            })
        .Fn("encode_uri",
            [](Str uri) -> std::expected<Str, Str>
            {
                auto res = detail::EncodeUri(std::move(uri));
                if (!res)
                    return std::unexpected{ res.error() };
                return *res;
            })
        .Fn("decode_uri",
            [](Str uri) -> std::expected<Str, Str>
            {
                auto res = detail::DecodeUri(std::move(uri));
                if (!res)
                    return std::unexpected{ res.error() };
                return *res;
            })
        .Fn("encode_query",
            [](SP<Map> params) -> std::expected<Str, Str>
            {
                auto res = detail::EncodeQuery(params->GetEntries());
                if (!res)
                    return std::unexpected{ res.error() };
                return *res;
            });
}
} // namespace koda::http
