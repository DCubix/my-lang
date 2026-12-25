#include "koda/http.hpp"

#include "koda/collection.hpp"
#include "koda/utils.hpp"
#include "koda/native_binder.hpp"

#include <curl/curl.h>
#include <fmt/format.h>

namespace koda::http
{

// 64MB limit to prevent DoS attacks
constexpr usize kMaxResponseBytes = 64 << 20;
constexpr usize kMaxHeaderLines = 1024;

namespace detail
{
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
        if constexpr (std::integral<T>)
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

inline usize WriteBody(char* ptr, usize size, usize nmemb, void* ud)
{
    usize bytes = size * nmemb;
    auto* body = static_cast<Str*>(ud);
    if (bytes > kMaxResponseBytes - body->size())
        return 0;
    body->append(ptr, bytes);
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

inline SP<StructInstance> MakeResponse(long status, Str body, SP<Map> headers)
{
    auto inst = std::make_shared<StructInstance>(ResponseType());
    inst->Set("ok", status >= 200 && status < 300);
    inst->Set("status", static_cast<f64>(status));
    inst->Set("body", MakeObject<String>(std::move(body)));
    inst->Set("headers", Value{ std::move(headers) });
    return inst;
}

inline std::expected<SP<StructInstance>, Str> PerformGet(const Str& url)
{
    if (url.empty())
        return std::unexpected{ "Invalid URL" };

    auto initRes = EnsureInit();
    if (!initRes)
        return std::unexpected{ initRes.error() };

    CurlHandle curl{};
    if (!curl)
        return std::unexpected{ "Failed to create curl handle" };

    Str body{};
    Vec<Str> rawHeaders{};
    Arr<char, CURL_ERROR_SIZE> errBuf{};

    curl.SetOption(CURLOPT_URL, url.c_str());
    curl.SetOption(CURLOPT_WRITEFUNCTION, &WriteBody);
    curl.SetOption(CURLOPT_WRITEDATA, &body);
    curl.SetOption(CURLOPT_HEADERFUNCTION, &HeaderFunction);
    curl.SetOption(CURLOPT_HEADERDATA, &rawHeaders);
    curl.SetOption(CURLOPT_ERRORBUFFER, errBuf.data());
    curl.SetOption(CURLOPT_FOLLOWLOCATION, 1L);
    curl.SetOption(CURLOPT_MAXREDIRS, 10L);
    curl.SetOption(CURLOPT_ACCEPT_ENCODING, "");
    curl.SetOption(CURLOPT_USERAGENT, "koda/" KODA_VERSION);
    curl.SetOption(CURLOPT_NOSIGNAL, 1L);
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
        curl.GetResponseCode(), std::move(body), ParseHeaders(rawHeaders)
    );
}

} // namespace detail
void RegisterModule(VM& vm)
{
    vm.RegisterModule("http")
        .Const("Response", detail::ResponseType())
        .Fn("get", [](Str url) -> std::expected<SP<StructInstance>, Str>
            { return detail::PerformGet(url); });
}
} // namespace koda::http
