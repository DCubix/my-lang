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

struct BoundFunction
{
    void* address{ nullptr };
    Str name{};
    SP<SharedLib> lib;

    CType retType{ CType::Void };
    Vec<CType> argTypes{};
    Vec<ffi_type*> argFFITypes{};
    ffi_cif cif{};
};

static const std::unordered_map<Str, CType> kCTypeMap = {
    { "void", CType::Void },   { "bool", CType::Bool },
    { "i8", CType::I8 },       { "u8", CType::U8 },
    { "i16", CType::I16 },     { "u16", CType::U16 },
    { "i32", CType::I32 },     { "u32", CType::U32 },
    { "i64", CType::I64 },     { "u64", CType::U64 },
    { "f32", CType::F32 },     { "f64", CType::F64 },
    { "string", CType::CStr }, { "char*", CType::CStr },
    { "cstr", CType::CStr },   { "ptr", CType::Ptr },
};

static const std::unordered_map<CType, ffi_type*> kFFITypeMap = {
    { CType::Void, &ffi_type_void },    { CType::Bool, &ffi_type_uint8 },
    { CType::I8, &ffi_type_sint8 },     { CType::U8, &ffi_type_uint8 },
    { CType::I16, &ffi_type_sint16 },   { CType::U16, &ffi_type_uint16 },
    { CType::I32, &ffi_type_sint32 },   { CType::U32, &ffi_type_uint32 },
    { CType::I64, &ffi_type_sint64 },   { CType::U64, &ffi_type_uint64 },
    { CType::F32, &ffi_type_float },    { CType::F64, &ffi_type_double },
    { CType::CStr, &ffi_type_pointer }, { CType::Ptr, &ffi_type_pointer },
};

static std::expected<CType, Str> ParseCType(StrView name)
{
    auto it = kCTypeMap.find(Str{ name });
    if (it == kCTypeMap.end())
        return std::unexpected{ fmt::format("Unknown CType '{}'", name) };
    return it->second;
}

static ffi_type* ToFFIType(CType ctype)
{
    auto it = kFFITypeMap.find(ctype);
    if (it == kFFITypeMap.end())
        return nullptr;
    return it->second;
}

static FunctionResult InvokeBound(BoundFunction& bound, NativeContext& ctx)
{
    union Slot
    {
        ffi_arg rawU;  // unsigned return slot for small integer/bool returns
        ffi_sarg rawS; // signed return slot for small integer returns
        i8 i8v;
        u8 u8v;
        i16 i16v;
        u16 u16v;
        i32 i32v;
        u32 u32v;
        i64 i64v;
        u64 u64v;
        f32 f32v;
        f64 f64v;
        void* ptr;
        const char* cstr;
    };

    const usize n = bound.argTypes.size();
    Vec<Slot> argSlots(n);
    Vec<void*> argPtrs(n);
    Vec<Str> ownedStrings;
    ownedStrings.reserve(n);

#define CK(Check, i, field, Cnv)                                               \
    {                                                                          \
        auto val = Check(i);                                                   \
        if (!val)                                                              \
            return std::unexpected{ val.error() };                             \
        argSlots[i].field = Cnv(*val);                                         \
        argPtrs[i] = &argSlots[i].field;                                       \
    }

    for (usize i = 0; i < n; ++i)
    {
        switch (bound.argTypes[i])
        {
            case CType::Bool:
                CK(ctx.CheckBool, i, u8v, [](bool b) { return b ? 1 : 0; });
                break;
            case CType::U8:
                CK(ctx.CheckInteger, i, u8v,
                   [](i64 v) { return static_cast<u8>(v); });
                break;
            case CType::I8:
                CK(ctx.CheckInteger, i, i8v,
                   [](i64 v) { return static_cast<i8>(v); });
                break;
            case CType::U16:
                CK(ctx.CheckInteger, i, u16v,
                   [](i64 v) { return static_cast<u16>(v); });
                break;
            case CType::I16:
                CK(ctx.CheckInteger, i, i16v,
                   [](i64 v) { return static_cast<i16>(v); });
                break;
            case CType::U32:
                CK(ctx.CheckInteger, i, u32v,
                   [](i64 v) { return static_cast<u32>(v); });
                break;
            case CType::I32:
                CK(ctx.CheckInteger, i, i32v,
                   [](i64 v) { return static_cast<i32>(v); });
                break;
            case CType::U64:
                CK(ctx.CheckInteger, i, u64v,
                   [](i64 v) { return static_cast<u64>(v); });
                break;
            case CType::I64:
                CK(ctx.CheckInteger, i, i64v,
                   [](i64 v) { return static_cast<i64>(v); });
                break;
            case CType::F32:
                CK(ctx.CheckNumber, i, f32v,
                   [](f64 v) { return static_cast<f32>(v); });
                break;
            case CType::F64:
                CK(ctx.CheckNumber, i, f64v, [](f64 v) { return v; });
                break;
            case CType::CStr:
            {
                const Value& v = ctx.GetArg(i);
                if (IsNil(v))
                {
                    argSlots[i].cstr = nullptr;
                }
                else if (IsString(v))
                {
                    ownedStrings.push_back(AsString(v));
                    argSlots[i].cstr = ownedStrings.back().c_str();
                }
                else
                {
                    return std::unexpected{
                        fmt::format("Argument {} must be a string or nil", i)
                    };
                }
                argPtrs[i] = &argSlots[i].cstr;
            }
            break;
            case CType::Ptr:
            {
                const Value& v = ctx.GetArg(i);
                if (IsNil(v))
                {
                    argSlots[i].ptr = nullptr;
                }
                else if (IsUserData(v))
                {
                    auto* ph = AsObject(v)->As<UserData>().As<PointerHandle>();
                    if (!ph)
                        return std::unexpected{ fmt::format(
                            "Argument {} must be an FfiPointer or nil", i
                        ) };
                    argSlots[i].ptr = ph->ptr;
                }
                else
                {
                    return std::unexpected{
                        fmt::format("Argument {} must be a pointer or nil", i)
                    };
                }
                argPtrs[i] = &argSlots[i].ptr;
            }
            break;
            default:
                break;
        }
    }

    Slot retSlot{};
    void** argsPtr = argPtrs.empty() ? nullptr : argPtrs.data();
    void* retPtr = (bound.retType == CType::Void) ? nullptr : &retSlot;

    ffi_call(&bound.cif, FFI_FN(bound.address), retPtr, argsPtr);

    switch (bound.retType)
    {
        case CType::Void:
            return std::monostate{};
        case CType::Bool:
            return Value{ retSlot.rawU != 0 };
        case CType::I8:
            return Value{ static_cast<f64>(static_cast<i8>(retSlot.rawS)) };
        case CType::I16:
            return Value{ static_cast<f64>(static_cast<i16>(retSlot.rawS)) };
        case CType::I32:
            return Value{ static_cast<f64>(static_cast<i32>(retSlot.rawS)) };
        case CType::U8:
            return Value{ static_cast<f64>(static_cast<u8>(retSlot.rawU)) };
        case CType::U16:
            return Value{ static_cast<f64>(static_cast<u16>(retSlot.rawU)) };
        case CType::U32:
            return Value{ static_cast<f64>(static_cast<u32>(retSlot.rawU)) };
        case CType::I64:
            return Value{ static_cast<f64>(retSlot.i64v) };
        case CType::U64:
            return Value{ static_cast<f64>(retSlot.u64v) };
        case CType::F32:
            return Value{ static_cast<f64>(retSlot.f32v) };
        case CType::F64:
            return Value{ retSlot.f64v };
        case CType::CStr:
            return retSlot.cstr
                       ? Value{ MakeObject<String>(Str{ retSlot.cstr }) }
                       : Value{};
        case CType::Ptr:
            return retSlot.ptr ? Value{ UserData::Make<PointerHandle>(
                                     "FfiPointer", retSlot.ptr
                                 ) }
                               : Value{};
        default:
            return std::unexpected{ "Unsupported return type" };
    }
#undef CK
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
            })
        .Fn("bind",
            [](SymbolHandle* sh, Str retTypeStr,
               Vec<Str> argTypeStrs) -> std::expected<Value, Str>
            {
                if (!sh->address)
                    return std::unexpected{ "Symbol has been closed" };

                if (argTypeStrs.size() > 255)
                    return std::unexpected{ "Too many arguments (max 255)" };

                auto retType = ParseCType(retTypeStr);
                if (!retType)
                    return std::unexpected{ retType.error() };

                Vec<CType> argTypes;
                Vec<ffi_type*> argFFITypes;
                for (const auto& argTypeStr : argTypeStrs)
                {
                    auto argType = ParseCType(argTypeStr);
                    if (!argType)
                        return std::unexpected{ argType.error() };
                    if (*argType == CType::Void)
                        return std::unexpected{
                            "Void is not a valid argument type"
                        };
                    argTypes.push_back(*argType);
                    argFFITypes.push_back(ToFFIType(*argType));
                }

                auto bound = std::make_shared<BoundFunction>();
                bound->address = sh->address;
                bound->name = sh->name;
                bound->lib = sh->lib;
                bound->retType = *retType;
                bound->argTypes = std::move(argTypes);
                bound->argFFITypes = std::move(argFFITypes);

                auto retFFIType = ToFFIType(*retType);
                if (!retFFIType)
                    return std::unexpected{
                        fmt::format("Invalid return type '{}'", retTypeStr)
                    };

                ffi_type** argFFIPtr = bound->argFFITypes.empty()
                                           ? nullptr
                                           : bound->argFFITypes.data();
                ffi_status status = ffi_prep_cif(
                    &bound->cif, FFI_DEFAULT_ABI,
                    static_cast<unsigned int>(bound->argFFITypes.size()),
                    retFFIType, argFFIPtr
                );
                if (status != FFI_OK)
                    return std::unexpected{ fmt::format(
                        "Failed to prepare CIF for '{}'", bound->name
                    ) };

                return MakeObject<NativeFunction>(
                    bound->name, [bound](NativeContext& ctx) -> FunctionResult
                    { return InvokeBound(*bound, ctx); },
                    static_cast<u8>(bound->argTypes.size())
                );
            });
}
} // namespace koda::ffi
