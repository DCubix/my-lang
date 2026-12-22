#include "koda/ffi.hpp"
#include "koda/native_binder.hpp"

#if defined(KODA_OS_LINUX) || defined(KODA_OS_MACOS)
#include <dlfcn.h>
#elif defined(KODA_OS_WINDOWS)
#include <Windows.h>
#endif

#include "ffi.h"
#include "fmt/format.h"

namespace koda::ffi
{
SharedLib::SharedLib(Handle handle, Str path)
    : handle(handle), path(std::move(path))
{
}

SharedLib::~SharedLib() noexcept { Close(); }

std::expected<SP<SharedLib>, Str> SharedLib::Open(Str path)
{
#if defined(KODA_OS_LINUX) || defined(KODA_OS_MACOS)
    auto handle = dlopen(path.c_str(), RTLD_LAZY | RTLD_LOCAL);
    if (!handle)
    {
        auto err = dlerror();
        return std::unexpected{ Str(err ? err : "Unknown error") };
    }
#elif defined(KODA_OS_WINDOWS)
    auto handle = LoadLibraryA(path.c_str());
    if (!handle)
    {
        auto err = GetLastError();
        return std::unexpected{ fmt::format("{}", err) };
    }
#endif
    return std::make_shared<SharedLib>(handle, std::move(path));
}

void SharedLib::Close()
{
    if (!handle)
        return;

#if defined(KODA_OS_LINUX) || defined(KODA_OS_MACOS)
    dlclose(handle);
#elif defined(KODA_OS_WINDOWS)
    FreeLibrary(static_cast<HMODULE>(handle));
#endif

    handle = nullptr;
}

std::expected<void*, Str> SharedLib::Lookup(Str name) const
{
    if (!handle)
        return std::unexpected{ "Library is not open" };

#if defined(KODA_OS_LINUX) || defined(KODA_OS_MACOS)
    dlerror();
    auto sym = dlsym(handle, name.c_str());
    const char* err = dlerror();
    if (err)
        return std::unexpected{ Str(err) };
    return sym;
#elif defined(KODA_OS_WINDOWS)
    auto sym = GetProcAddress(static_cast<HMODULE>(handle), name.c_str());
    if (!sym)
    {
        auto err = GetLastError();
        return std::unexpected{ fmt::format("{}", err) };
    }
    return reinterpret_cast<void*>(sym);
#endif
}

void RegisterModule(VM& vm)
{
    vm.RegisterModule("ffi")
        .Fn("open",
            [](Str path) -> std::expected<SP<UserData>, Str>
            {
                auto val = SharedLib::Open(std::move(path));
                if (!val)
                    return std::unexpected{ val.error() };
                return UserData::Make<LibraryHandle>(
                    "FfiLibrary", std::move(*val)
                );
            })
        .Fn("close",
            [](LibraryHandle* lh) -> std::expected<void, Str>
            {
                if (lh->lib.use_count() > 1)
                    return std::unexpected{ fmt::format(
                        "Cannot close library '{}' while its symbols are still "
                        "in use",
                        lh->lib->path
                    ) };
                lh->lib->Close();
                return {};
            })
        .Fn("lookup",
            [](LibraryHandle* lh, Str name) -> std::expected<SP<UserData>, Str>
            {
                auto sym = lh->lib->Lookup(name);
                if (!sym)
                    return std::unexpected{ sym.error() };
                return UserData::Make<SymbolHandle>(
                    "FfiSymbol", *sym, std::move(name), lh->lib
                );
            });
}
} // namespace koda::ffi
