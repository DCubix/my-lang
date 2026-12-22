#pragma once

#include "aliasing.hpp"
#include "vm.hpp"
#include <expected>

namespace koda::ffi
{
using Handle = void*;

/** Non-copyable RAII wrapper around the OS handle, closes it in the destructor
 */
struct SharedLib
{
    Handle handle{ nullptr };
    Str path{};

    SharedLib(Handle handle, Str path);
    ~SharedLib() noexcept;

    static std::expected<SP<SharedLib>, Str> Open(Str path);
    void Close();

    std::expected<void*, Str> Lookup(Str name) const;

    // delete copy+move
    SharedLib(SharedLib const&) = delete;
    SharedLib& operator=(SharedLib const&) = delete;
    SharedLib(SharedLib&&) noexcept = delete;
    SharedLib& operator=(SharedLib&&) noexcept = delete;
};

struct LibraryHandle
{
    SP<SharedLib> lib;
};

struct SymbolHandle
{
    void* address{ nullptr };
    Str name{};
    SP<SharedLib> lib;
};

void RegisterModule(VM& vm);

} // namespace koda::ffi
