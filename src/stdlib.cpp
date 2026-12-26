#include "koda/stdlib.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <numbers>
#include <random>
#include <fstream>
#include <limits>
#include <filesystem>

#include <fmt/format.h>
#include <thread>

#include "koda/native_binder.hpp"

namespace fs = std::filesystem;

namespace koda
{
template <typename R, typename... Args>
auto Wrap(R (*fn)(Args...))
{
    return fn;
}

struct FileHandle
{
    std::fstream owned{};
    std::istream* externalIn{ nullptr };
    std::ostream* externalOut{ nullptr };
    Str path;
    bool isStdStream{ false };
    bool closed{ false };

    std::istream* In()
    {
        return externalIn ? externalIn : (isStdStream ? nullptr : &owned);
    }

    std::ostream* Out()
    {
        return externalOut ? externalOut : (isStdStream ? nullptr : &owned);
    }
};

static const std::unordered_map<Str, std::ios::openmode> kOpenModes{
    { "r", std::ios::in },
    { "w", std::ios::out },
    { "a", std::ios::app },
    { "r+", std::ios::in | std::ios::out },
    { "w+", std::ios::in | std::ios::out | std::ios::trunc },
    { "a+", std::ios::in | std::ios::out | std::ios::app },
    { "rb", std::ios::in | std::ios::binary },
    { "wb", std::ios::out | std::ios::binary },
    { "ab", std::ios::app | std::ios::binary },
    { "r+b", std::ios::in | std::ios::out | std::ios::binary },
    { "w+b",
      std::ios::in | std::ios::out | std::ios::trunc | std::ios::binary },
    { "a+b", std::ios::in | std::ios::out | std::ios::app | std::ios::binary },
};

static std::expected<SP<UserData>, Str> IOOpenFile(Str path, Str mode)
{
    std::transform(mode.begin(), mode.end(), mode.begin(), ::tolower);

    auto it = kOpenModes.find(mode);
    if (it == kOpenModes.end())
        return std::unexpected{ fmt::format("Invalid file mode '{}'", mode) };

    FileHandle fh;
    fh.path = path;
    fh.owned.open(path.c_str(), it->second);
    if (!fh.owned.is_open())
        return std::unexpected{ fmt::format("Failed to open file '{}'", path) };

    return UserData::Make<FileHandle>("File", std::move(fh));
}

static std::expected<Str, Str> IOReadToString(FileHandle* fh)
{
    if (fh->In() == nullptr)
        return std::unexpected{ "Stream is not readable" };

    if (fh->closed)
        return std::unexpected{ "File is closed" };

    Str content{ std::istreambuf_iterator<char>(*fh->In()),
                 std::istreambuf_iterator<char>() };

    return content;
}

static std::expected<SP<Buffer>, Str> IOReadBytes(FileHandle* fh, i64 size)
{
    if (fh->In() == nullptr)
        return std::unexpected{ "Stream is not readable" };

    if (fh->closed)
        return std::unexpected{ "File is closed" };

    if (size < 0)
        return std::unexpected{ "Size must be non-negative" };

    if (size == 0)
        return Buffer::Alloc(0);

    if (static_cast<usize>(size) > kMaxBufferAllocSize)
        return std::unexpected(fmt::format(
            "Buffer allocation failed: out of memory (max. {} bytes)",
            kMaxBufferAllocSize
        ));

    Vec<u8> buffer;
    buffer.resize(size);
    fh->In()->read(reinterpret_cast<char*>(buffer.data()), size);

    if (fh->In()->gcount() != size)
        return std::unexpected{ "Not enough bytes to read" };

    return Buffer::FromBytes(std::move(buffer));
}

static std::expected<Value, Str> IOReadLine(FileHandle* fh)
{
    if (fh->In() == nullptr)
        return std::unexpected{ "Stream is not readable" };

    if (fh->closed)
        return std::unexpected{ "File is closed" };

    auto in = fh->In();
    if (in->bad())
        return std::unexpected{ "Stream has an error" };

    Str line;
    if (!std::getline(*in, line))
        return std::monostate{};
    return MakeObject<String>(std::move(line));
}

static std::expected<void, Str> IOClose(FileHandle* fh)
{
    if (fh->isStdStream)
        return std::unexpected{ "Cannot close standard streams" };

    if (fh->closed)
        return std::unexpected{ "File is closed" };

    fh->owned.close();
    fh->closed = true;
    return {};
}

static std::expected<bool, Str> IOIsOpen(FileHandle* fh) { return !fh->closed; }

static std::expected<void, Str> IOWriteString(FileHandle* fh, Str data)
{
    if (fh->Out() == nullptr)
        return std::unexpected{ "Stream is not writable" };

    if (fh->closed)
        return std::unexpected{ "File is closed" };

    *fh->Out() << data;
    return {};
}

static std::expected<void, Str> IOWriteBytes(FileHandle* fh, SP<Buffer> buffer)
{
    if (fh->Out() == nullptr)
        return std::unexpected{ "Stream is not writable" };

    if (fh->closed)
        return std::unexpected{ "File is closed" };

    if (buffer->GetSize() > 0)
        fh->Out()->write(
            reinterpret_cast<const char*>(buffer->GetData()), buffer->GetSize()
        );
    return {};
}

void stdlib::RegisterAll(VM& vm)
{
    // Math module
    vm.RegisterModule("math")
        .Const("pi", f64(std::numbers::pi_v<f64>))
        .Const("e", f64(std::numbers::e_v<f64>))
        .Const("nan", f64(std::numeric_limits<f64>::quiet_NaN()))
        .Const("inf", f64(std::numeric_limits<f64>::infinity()))
        .Fn("sin", Wrap<f64, f64>(std::sin))
        .Fn("cos", Wrap<f64, f64>(std::cos))
        .Fn("tan", Wrap<f64, f64>(std::tan))
        .Fn("asin", Wrap<f64, f64>(std::asin))
        .Fn("acos", Wrap<f64, f64>(std::acos))
        .Fn("atan", Wrap<f64, f64>(std::atan))
        .Fn("atan2", Wrap<f64, f64, f64>(std::atan2))
        .Fn("sqrt", Wrap<f64, f64>(std::sqrt))
        .Fn("cbrt", Wrap<f64, f64>(std::cbrt))
        .Fn("pow", Wrap<f64, f64, f64>(std::pow))
        .Fn("exp", Wrap<f64, f64>(std::exp))
        .Fn("log", Wrap<f64, f64>(std::log))
        .Fn("log10", Wrap<f64, f64>(std::log10))
        .Fn("log2", Wrap<f64, f64>(std::log2))
        .Fn("abs", Wrap<f64, f64>(std::abs))
        .Fn("ceil", Wrap<f64, f64>(std::ceil))
        .Fn("floor", Wrap<f64, f64>(std::floor))
        .Fn("round", Wrap<f64, f64>(std::round))
        .Fn("trunc", Wrap<f64, f64>(std::trunc))
        .Fn("fmod", Wrap<f64, f64, f64>(std::fmod))
        .Fn("remainder", Wrap<f64, f64, f64>(std::remainder))
        .Fn("hypot", Wrap<f64, f64, f64>(std::hypot))
        .Fn("expm1", Wrap<f64, f64>(std::expm1))
        .Fn("log1p", Wrap<f64, f64>(std::log1p))
        .Fn("sinh", Wrap<f64, f64>(std::sinh))
        .Fn("cosh", Wrap<f64, f64>(std::cosh))
        .Fn("tanh", Wrap<f64, f64>(std::tanh))
        .Fn("asinh", Wrap<f64, f64>(std::asinh))
        .Fn("acosh", Wrap<f64, f64>(std::acosh))
        .Fn("atanh", Wrap<f64, f64>(std::atanh))
        .Fn("is_nan", Wrap<bool, f64>(std::isnan))
        .Fn("is_inf", Wrap<bool, f64>(std::isinf))
        .Fn("is_finite", Wrap<bool, f64>(std::isfinite))
        .Fn("min",
            [](Rest<f64> args) -> std::expected<f64, Str>
            {
                if (args.empty())
                {
                    return std::unexpected{
                        "min requires at least one argument"
                    };
                }
                f64 vmin = args[0];
                for (auto arg : args.values)
                {
                    if (std::isnan(arg))
                        return arg;
                    vmin = std::min(vmin, arg);
                }
                return vmin;
            })
        .Fn("max",
            [](Rest<f64> args) -> std::expected<f64, Str>
            {
                if (args.empty())
                {
                    return std::unexpected{
                        "max requires at least one argument"
                    };
                }
                f64 vmax = args[0];
                for (auto arg : args.values)
                {
                    if (std::isnan(arg))
                        return arg;
                    vmax = std::max(vmax, arg);
                }
                return vmax;
            })
        .Fn("clamp",
            [](f64 v, f64 lo, f64 hi) -> std::expected<f64, Str>
            {
                if (!(lo <= hi))
                    return std::unexpected{
                        "low must be less than or equal to high"
                    };
                if (std::isnan(v))
                    return v;
                return std::clamp(v, lo, hi);
            })
        .Fn("lerp",
            [](f64 a, f64 b, f64 t) -> std::expected<f64, Str>
            {
                if (!(t >= 0.0 && t <= 1.0))
                    return std::unexpected{ "t must be between 0.0 and 1.0" };
                return std::lerp(a, b, t);
            });

    // Random module (Python-inspired)
    vm.RegisterModule("random")
        .Fn("randint",
            [](i64 a, i64 b) -> std::expected<i64, Str>
            {
                if (a > b)
                    return std::unexpected{
                        "a must be less than or equal to b"
                    };
                std::random_device rd{};
                std::mt19937 gen{ rd() };
                return std::uniform_int_distribution<i64>(a, b)(gen);
            })
        .Fn("random",
            []()
            {
                std::random_device rd{};
                std::mt19937 gen{ rd() };
                return std::uniform_real_distribution<f64>(0.0, 1.0)(gen);
            })
        .Fn("uniform",
            [](f64 a, f64 b) -> std::expected<f64, Str>
            {
                if (a > b)
                    return std::unexpected{
                        "a must be less than or equal to b"
                    };
                std::random_device rd{};
                std::mt19937 gen{ rd() };
                return std::uniform_real_distribution<f64>(a, b)(gen);
            })
        .Fn("shuffle",
            [](SP<List> list)
            {
                std::random_device rd{};
                std::mt19937 gen{ rd() };
                auto& values = list->GetElements();
                std::shuffle(values.begin(), values.end(), gen);
            })
        .Fn("choice",
            [](SP<List> list) -> std::expected<Value, Str>
            {
                std::random_device rd{};
                std::mt19937 gen{ rd() };
                auto& values = list->GetElements();
                if (values.empty())
                    return std::unexpected{ "List is empty" };
                return values[std::uniform_int_distribution<
                    size_t>(0, values.size() - 1)(gen)];
            });

    // sys module
    vm.RegisterModule("sys")
        .Fn("args",
            [&vm]()
            {
                Vec<Value> args;
                args.reserve(vm.GetArgs().size());
                for (const auto& arg : vm.GetArgs())
                    args.push_back(MakeObject<String>(arg));
                return args;
            })
        .Fn("env",
            [](Str name) -> Value
            {
                auto val = std::getenv(name.c_str());
                if (!val)
                    return std::monostate{};
                return MakeObject<String>(Str{ val });
            })
        .Fn("exit", [](i64 code) { std::exit(code); });

    // io module
    vm.RegisterModule("io")
        .Const(
            "stdin", UserData::Make<FileHandle>(
                         "File", FileHandle{ .externalIn = &std::cin,
                                             .path = "stdin",
                                             .isStdStream = true }
                     )
        )
        .Const(
            "stdout", UserData::Make<FileHandle>(
                          "File", FileHandle{ .externalOut = &std::cout,
                                              .path = "stdout",
                                              .isStdStream = true }
                      )
        )
        .Const(
            "stderr", UserData::Make<FileHandle>(
                          "File", FileHandle{ .externalOut = &std::cerr,
                                              .path = "stderr",
                                              .isStdStream = true }
                      )
        )
        .Fn("open", [](Str path, Str mode) { return IOOpenFile(path, mode); })
        .Fn("read_string", [](FileHandle* fh) { return IOReadToString(fh); })
        .Fn("read_bytes",
            [](FileHandle* fh, i64 size) { return IOReadBytes(fh, size); })
        .Fn("read_line", [](FileHandle* fh) { return IOReadLine(fh); })
        .Fn("write_string",
            [](FileHandle* fh, Str data) { return IOWriteString(fh, data); })
        .Fn("write_bytes", [](FileHandle* fh, SP<Buffer> data)
            { return IOWriteBytes(fh, data); })
        .Fn("close", [](FileHandle* fh) { return IOClose(fh); })
        .Fn("is_open", [](FileHandle* fh) { return IOIsOpen(fh); });

    // fs module
    vm.RegisterModule("fs")
        .Fn("exists",
            [](Str path)
            {
                std::error_code ec;
                bool exists = fs::exists(path, ec);
                if (ec)
                    return false;
                return exists;
            })
        .Fn("is_file",
            [](Str path)
            {
                std::error_code ec;
                bool isFile = fs::is_regular_file(path, ec);
                if (ec)
                    return false;
                return isFile;
            })
        .Fn("is_dir",
            [](Str path)
            {
                std::error_code ec;
                bool isDir = fs::is_directory(path, ec);
                if (ec)
                    return false;
                return isDir;
            })
        .Fn("list_dir",
            [](Str path) -> std::expected<Vec<Str>, Str>
            {
                std::error_code ec;
                auto dir = fs::directory_iterator(path, ec);
                if (ec)
                    return std::unexpected{ ec.message() };

                Vec<Str> entries;
                for (auto end = fs::directory_iterator{}; dir != end;
                     dir.increment(ec))
                {
                    if (ec)
                        return std::unexpected{ ec.message() };
                    entries.push_back(dir->path().filename().string());
                }

                if (ec)
                    return std::unexpected{ ec.message() };

                std::sort(entries.begin(), entries.end());
                return entries;
            })
        .Fn("mkdir",
            [](Str path) -> std::expected<bool, Str>
            {
                std::error_code ec;
                bool created = fs::create_directories(path, ec);
                if (ec)
                    return std::unexpected{ ec.message() };
                return created;
            })
        .Fn("remove",
            [](Str path) -> std::expected<bool, Str>
            {
                std::error_code ec;
                bool removed = fs::remove(path, ec);
                if (ec)
                    return std::unexpected{ ec.message() };
                return removed;
            })
        .Fn("remove_all",
            [](Str path) -> std::expected<i64, Str>
            {
                std::error_code ec;
                i64 removed = static_cast<i64>(fs::remove_all(path, ec));
                if (ec)
                    return std::unexpected{ ec.message() };
                return removed;
            })
        .Fn("copy",
            [](Str from, Str to) -> std::expected<void, Str>
            {
                std::error_code ec;
                fs::copy(
                    from, to,
                    fs::copy_options::overwrite_existing |
                        fs::copy_options::recursive,
                    ec
                );
                if (ec)
                    return std::unexpected{ ec.message() };
                return {};
            })
        .Fn("rename",
            [](Str from, Str to) -> std::expected<void, Str>
            {
                std::error_code ec;
                fs::rename(from, to, ec);
                if (ec)
                    return std::unexpected{ ec.message() };
                return {};
            })
        .Fn("current_dir",
            []() -> std::expected<Str, Str>
            {
                std::error_code ec;
                auto path = fs::current_path(ec);
                if (ec)
                    return std::unexpected{ ec.message() };
                return path.string();
            })
        .Fn("read_file",
            [](Str path) -> std::expected<Str, Str>
            {
                std::error_code ec;
                auto fileSize = fs::file_size(path, ec);
                if (ec)
                    return std::unexpected{ ec.message() };

                std::ifstream file(path, std::ios::binary);
                if (!file.is_open())
                    return std::unexpected{ "Failed to open file" };

                std::string contents(fileSize, '\0');
                file.read(contents.data(), fileSize);
                if (!file)
                    return std::unexpected{ "Failed to read file" };
                file.close();

                return contents;
            })
        .Fn("write_file",
            [](Str path, Str data) -> std::expected<void, Str>
            {
                std::ofstream file(path, std::ios::binary);
                if (!file.is_open())
                    return std::unexpected{ "Failed to open file" };
                file.write(data.data(), data.size());
                if (!file)
                    return std::unexpected{ "Failed to write file" };
                file.close();
                return {};
            });

    // path module
    vm.RegisterModule("path")
        .Const("sep", MakeObject<String>(Str(1, fs::path::preferred_separator)))
        .Fn("join",
            [](Str first, Str second, Rest<Str> more) -> Str
            {
                fs::path path{ std::move(first) };
                path /= second;
                for (const auto& part : more)
                    path /= part;
                return path.string();
            })
        .Fn("dirname", [](Str path) -> Str
            { return fs::path(path).parent_path().string(); })
        .Fn("basename",
            [](Str path) -> Str { return fs::path(path).filename().string(); })
        .Fn("ext",
            [](Str path) -> Str { return fs::path(path).extension().string(); })
        .Fn("stem",
            [](Str path) -> Str { return fs::path(path).stem().string(); })
        .Fn("normalize", [](Str path) -> Str
            { return fs::path(path).lexically_normal().string(); })
        .Fn("abs",
            [](Str path) -> std::expected<Str, Str>
            {
                std::error_code ec;
                auto absolutePath = fs::absolute(path, ec);
                if (ec)
                    return std::unexpected{ ec.message() };
                return absolutePath.string();
            });

    // os module
    vm.RegisterModule("os")
#if defined(_WIN32)
        .Const("platform", MakeObject<String>(Str{ "windows" }))
#elif defined(__APPLE__)
        .Const("platform", MakeObject<String>(Str{ "macos" }))
#elif defined(__linux__)
        .Const("platform", MakeObject<String>(Str{ "linux" }))
#elif defined(__ANDROID__)
        .Const("platform", MakeObject<String>(Str{ "android" }))
#elif defined(__ios__)
        .Const("platform", MakeObject<String>(Str{ "ios" }))
#else
        .Const("platform", MakeObject<String>(Str{ "unknown" }))
#endif
        .Fn("cwd",
            []() -> std::expected<Str, Str>
            {
                std::error_code ec;
                auto path = fs::current_path(ec);
                if (ec)
                    return std::unexpected{ ec.message() };
                return path.string();
            })
        .Fn("chdir",
            [](Str dir) -> std::expected<void, Str>
            {
                std::error_code ec;
                fs::current_path(dir, ec);
                if (ec)
                    return std::unexpected{ ec.message() };
                return {};
            })
        .Fn("sleep",
            [](f64 sec) -> std::expected<void, Str>
            {
                if (!std::isfinite(sec) || sec <= 0.0)
                    return std::unexpected{
                        "Sleep duration must be positive finite number"
                    };
                std::this_thread::sleep_for(std::chrono::duration<f64>(sec));
                return {};
            })
        .Fn("time",
            []() -> f64
            {
                return std::chrono::duration<f64>(
                           std::chrono::system_clock::now().time_since_epoch()
                )
                    .count();
            });
}
} // namespace koda
