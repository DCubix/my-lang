#include "koda/ffi.hpp"
#include "koda/buffer.hpp"
#include "koda/native_binder.hpp"

#include <algorithm>
#include <cstring>
#include <deque>
#include <limits>
#include <span>

#if defined(KODA_OS_LINUX) || defined(KODA_OS_MACOS)
#include <dlfcn.h>
#elif defined(KODA_OS_WINDOWS)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>
#endif

#include "ffi.h"
#include "fmt/format.h"

namespace koda::ffi
{
constexpr usize kMaxArraySize = 10'000'000;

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

struct CStructLayout;
struct TypeDesc
{
    CType kind{ CType::Void };
    SP<CStructLayout> layout{ nullptr }; // non-null iff kind == CType::Struct
    ffi_type* GetFFIType() const;
};

struct CStructLayout
{
    Vec<TypeDesc> fieldTypes; // keeps nested layouts alive via SP!
    Vec<ffi_type*> elements;  // null-terminated array for libffi
    Vec<usize> offsets;       // ABI byte offsets from ffi_get_struct_offsets
    ffi_type ffiType{};       // type = FFI_TYPE_STRUCT
};

struct StructTypeHandle
{
    SP<CStructLayout> layout;
};

struct BoundFunction
{
    void* address{ nullptr };
    Str name{};
    SP<SharedLib> lib;

    TypeDesc retType;
    Vec<TypeDesc> argTypes{};

    Vec<ffi_type*> argFFITypes{};
    ffi_cif cif{};
};

struct CallbackHandle
{
    VM* vm{ nullptr };
    Value callable{};
    TypeDesc retType{};
    Vec<TypeDesc> argTypes{};
    Vec<ffi_type*> argFFITypes{};
    ffi_cif cif{};
    ffi_closure* closure{ nullptr };
    void* codePtr{ nullptr };

    CallbackHandle() = default;
    ~CallbackHandle() noexcept
    {
        if (closure)
            ffi_closure_free(closure);
    }

    CallbackHandle(const CallbackHandle&) = delete;
    CallbackHandle& operator=(const CallbackHandle&) = delete;
    CallbackHandle(CallbackHandle&&) noexcept = delete;
    CallbackHandle& operator=(CallbackHandle&&) noexcept = delete;
};

union CallSlot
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

static std::expected<TypeDesc, Str> ParseTypeDesc(const Value& v)
{
    if (IsString(v))
    {
        auto ct = ParseCType(AsString(v));
        if (!ct)
            return std::unexpected{ ct.error() };
        return TypeDesc{ *ct, nullptr };
    }
    else if (IsUserData(v))
    {
        auto* sh = AsObject(v)->As<UserData>().As<StructTypeHandle>();
        if (!sh)
            return std::unexpected{ "Invalid StructTypeHandle" };
        return TypeDesc{ CType::Struct, sh->layout };
    }
    else
    {
        return std::unexpected{ "Expected C type string or FfiStruct" };
    }
}

static std::expected<void*, Str> ExtractPointer(const Value& v)
{
    if (IsBuffer(v))
        return AsObject(v)->As<Buffer>().GetData();

    if (IsUserData(v))
    {
        auto& ud = AsObject(v)->As<UserData>();
        if (auto* ph = ud.As<PointerHandle>())
            return ph->ptr;
        if (auto* cb = ud.As<CallbackHandle>())
            return cb->codePtr;
        return std::unexpected{
            "expected buffer, FfiPointer, FfiCallback, or nil"
        };
    }

    if (IsNil(v))
        return nullptr;

    return std::unexpected{ fmt::format(
        "expected buffer, FfiPointer, FfiCallback, or nil, got '{}'",
        ValueTypeName(v)
    ) };
}

static std::expected<void*, Str> MarshalArg(
    const TypeDesc& argType, const Value& argVal, CallSlot& slot,
    std::deque<Str>& ownedStrings
)
{
    if (argType.kind == CType::Struct)
    {
        if (!IsBuffer(argVal))
            return std::unexpected{ fmt::format(
                "expected buffer for struct, got '{}'", ValueTypeName(argVal)
            ) };

        auto& buf = AsObject(argVal)->As<Buffer>();
        const usize required = argType.layout->ffiType.size;
        if (buf.GetSize() < required)
            return std::unexpected{ fmt::format(
                "buffer too small for struct (need {} bytes, got {})", required,
                buf.GetSize()
            ) };

        return buf.GetData();
    }

    switch (argType.kind)
    {
        case CType::Bool:
            if (!IsBool(argVal))
                return std::unexpected{ fmt::format(
                    "expected bool, got '{}'", ValueTypeName(argVal)
                ) };
            slot.u8v = AsBool(argVal) ? 1 : 0;
            return &slot;
        case CType::I8:
        case CType::U8:
        case CType::I16:
        case CType::U16:
        case CType::I32:
        case CType::U32:
        case CType::I64:
        case CType::U64:
            if (IsBool(argVal) && argType.kind == CType::I32)
            {
                slot.i32v = AsBool(argVal) ? 1 : 0;
                return &slot;
            }
            if (!IsInteger(argVal))
                return std::unexpected{ fmt::format(
                    "expected integer, got '{}'", ValueTypeName(argVal)
                ) };
            switch (argType.kind)
            {
                case CType::I8:
                    slot.i8v = static_cast<i8>(AsNumber(argVal));
                    break;
                case CType::U8:
                    slot.u8v = static_cast<u8>(AsNumber(argVal));
                    break;
                case CType::I16:
                    slot.i16v = static_cast<i16>(AsNumber(argVal));
                    break;
                case CType::U16:
                    slot.u16v = static_cast<u16>(AsNumber(argVal));
                    break;
                case CType::I32:
                    slot.i32v = static_cast<i32>(AsNumber(argVal));
                    break;
                case CType::U32:
                    slot.u32v = static_cast<u32>(AsNumber(argVal));
                    break;
                case CType::I64:
                    slot.i64v = static_cast<i64>(AsNumber(argVal));
                    break;
                case CType::U64:
                    slot.u64v = static_cast<u64>(AsNumber(argVal));
                    break;
                default:
                    break;
            }
            return &slot;
        case CType::F32:
            if (!IsNumber(argVal))
                return std::unexpected{ fmt::format(
                    "expected number, got '{}'", ValueTypeName(argVal)
                ) };
            slot.f32v = static_cast<f32>(AsNumber(argVal));
            return &slot;
        case CType::F64:
            if (!IsNumber(argVal))
                return std::unexpected{ fmt::format(
                    "expected number, got '{}'", ValueTypeName(argVal)
                ) };
            slot.f64v = AsNumber(argVal);
            return &slot;
        case CType::CStr:
            if (IsString(argVal))
            {
                ownedStrings.push_back(AsString(argVal));
                slot.cstr = ownedStrings.back().c_str();
                return &slot;
            }
            if (IsNil(argVal))
            {
                slot.cstr = nullptr;
                return &slot;
            }
            return std::unexpected{ fmt::format(
                "expected string or nil, got '{}'", ValueTypeName(argVal)
            ) };
        case CType::Ptr:
        {
            auto ptr = ExtractPointer(argVal);
            if (!ptr)
                return std::unexpected{ ptr.error() };
            slot.ptr = *ptr;
            return &slot;
        }
        default:
            return std::unexpected{ "unsupported FFI argument type" };
    }
}

static FunctionResult UnmarshalReturn(
    const TypeDesc& retType, const CallSlot& retSlot
)
{
    switch (retType.kind)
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
}

static FunctionResult InvokeWithCif(
    void* address, ffi_cif& cif, const TypeDesc& retType,
    std::span<const TypeDesc> argTypes, NativeContext& ctx
)
{
    const usize n = argTypes.size();
    Vec<CallSlot> argSlots(n);
    Vec<void*> argPtrs(n);
    std::deque<Str> ownedStrings;

    for (usize i = 0; i < n; ++i)
    {
        auto ptr =
            MarshalArg(argTypes[i], ctx.GetArg(i), argSlots[i], ownedStrings);
        if (!ptr)
            return std::unexpected{
                fmt::format("Argument {}: {}", i, ptr.error())
            };
        argPtrs[i] = *ptr;
    }

    void** argsPtr = argPtrs.empty() ? nullptr : argPtrs.data();

    if (retType.kind == CType::Struct)
    {
        const usize size = retType.layout->ffiType.size;
        auto retBuf = Buffer::Alloc(size);
        if (size < sizeof(ffi_arg))
        {
            ffi_arg tmp{ 0 };
            ffi_call(&cif, FFI_FN(address), &tmp, argsPtr);
            if (size > 0)
                std::memcpy(retBuf->GetData(), &tmp, size);
        }
        else
        {
            ffi_call(&cif, FFI_FN(address), retBuf->GetData(), argsPtr);
        }

        if (auto err = ctx.GetVM().TakeCallbackError())
            return std::unexpected(std::move(*err));

        return Value{ retBuf };
    }

    CallSlot retSlot{};
    void* retPtr = (retType.kind == CType::Void) ? nullptr : &retSlot;

    ffi_call(&cif, FFI_FN(address), retPtr, argsPtr);

    if (auto err = ctx.GetVM().TakeCallbackError())
        return std::unexpected(std::move(*err));

    return UnmarshalReturn(retType, retSlot);
}

static FunctionResult InvokeBound(BoundFunction& bound, NativeContext& ctx)
{
    return InvokeWithCif(
        bound.address, bound.cif, bound.retType, bound.argTypes, ctx
    );
}

static std::expected<TypeDesc, Str> InferVariadicType(const Value& v)
{
    if (IsBool(v))
        return TypeDesc{ CType::I32, nullptr };
    if (IsInteger(v))
    {
        f64 n = AsNumber(v);
        if (n >= static_cast<f64>(std::numeric_limits<i32>::min()) &&
            n <= static_cast<f64>(std::numeric_limits<i32>::max()))
            return TypeDesc{ CType::I32, nullptr };
        return TypeDesc{ CType::I64, nullptr };
    }
    if (IsNumber(v))
        return TypeDesc{ CType::F64, nullptr };
    if (IsString(v))
        return TypeDesc{ CType::CStr, nullptr };
    if (IsBuffer(v) || IsNil(v))
        return TypeDesc{ CType::Ptr, nullptr };
    if (IsUserData(v))
    {
        auto& ud = AsObject(v)->As<UserData>();
        if (ud.As<PointerHandle>() || ud.As<CallbackHandle>())
            return TypeDesc{ CType::Ptr, nullptr };
    }
    return std::unexpected{
        fmt::format("Unsupported variadic argument type '{}'", ValueTypeName(v))
    };
}

static FunctionResult InvokeVariadic(BoundFunction& bound, NativeContext& ctx)
{
    const usize fixedCount = bound.argTypes.size();
    const usize totalCount = ctx.GetArgCount();
    if (totalCount < fixedCount)
        return std::unexpected{ fmt::format(
            "{}() expects at least {} arguments, got {}", bound.name,
            fixedCount, totalCount
        ) };
    if (totalCount > 255)
        return std::unexpected{ "Too many arguments (max 255)" };

    Vec<TypeDesc> allArgTypes = bound.argTypes;
    Vec<ffi_type*> allFFITypes = bound.argFFITypes;
    allArgTypes.reserve(totalCount);
    allFFITypes.reserve(totalCount);

    for (usize i = fixedCount; i < totalCount; ++i)
    {
        auto td = InferVariadicType(ctx.GetArg(i));
        if (!td)
            return std::unexpected{
                fmt::format("Argument {}: {}", i, td.error())
            };
        allArgTypes.push_back(*td);
        allFFITypes.push_back(td->GetFFIType());
    }

    ffi_cif varCif{};
    ffi_type** argFFIPtr = allFFITypes.empty() ? nullptr : allFFITypes.data();
    ffi_status status = ffi_prep_cif_var(
        &varCif, FFI_DEFAULT_ABI, static_cast<unsigned int>(fixedCount),
        static_cast<unsigned int>(totalCount), bound.retType.GetFFIType(),
        argFFIPtr
    );
    if (status != FFI_OK)
        return std::unexpected{
            fmt::format("Failed to prepare variadic CIF for '{}'", bound.name)
        };

    return InvokeWithCif(
        bound.address, varCif, bound.retType, allArgTypes, ctx
    );
}

static Value UnmarshalCallbackArg(const TypeDesc& td, void* rawArg)
{
    auto readScalar = [rawArg]<typename T>()
    {
        T val{};
        std::memcpy(&val, rawArg, sizeof(T));
        return val;
    };

    switch (td.kind)
    {
        case CType::Bool:
            return Value { readScalar.template operator()<u8>() != 0 };
        case CType::I8:
            return Value {
                static_cast<f64>(readScalar.template operator()<i8>())
            };
        case CType::U8:
            return Value {
                static_cast<f64>(readScalar.template operator()<u8>())
            };
        case CType::I16:
            return Value {
                static_cast<f64>(readScalar.template operator()<i16>())
            };
        case CType::U16:
            return Value {
                static_cast<f64>(readScalar.template operator()<u16>())
            };
        case CType::I32:
            return Value {
                static_cast<f64>(readScalar.template operator()<i32>())
            };
        case CType::U32:
            return Value {
                static_cast<f64>(readScalar.template operator()<u32>())
            };
        case CType::I64:
            return Value {
                static_cast<f64>(readScalar.template operator()<i64>())
            };
        case CType::U64:
            return Value {
                static_cast<f64>(readScalar.template operator()<u64>())
            };
        case CType::F32:
            return Value {
                static_cast<f64>(readScalar.template operator()<f32>())
            };
        case CType::F64:
            return Value { readScalar.template operator()<f64>() };
        case CType::CStr:
        {
            const char* cstr = readScalar.template operator()<const char*>();
            return cstr ? Value{ MakeObject<String>(Str{ cstr }) } : Value{};
        }
        case CType::Ptr:
        {
            void* ptr = readScalar.template operator()<void*>();
            return ptr ? Value{ UserData::Make<PointerHandle>(
                             "FfiPointer", ptr
                         ) }
                       : Value{};
        }
        case CType::Struct:
            return Value{
                Buffer::View(static_cast<u8*>(rawArg), td.layout->ffiType.size)
            };
        default:
            return Value{};
    }
}

static void WriteCallbackReturn(
    const TypeDesc& retType, const Value& val, void* retPtr
)
{
    if (!retPtr || retType.kind == CType::Void)
        return;

    auto writeVal = [retPtr](auto v) { std::memcpy(retPtr, &v, sizeof(v)); };

    switch (retType.kind)
    {
        case CType::Bool:
            writeVal(static_cast<ffi_arg>(IsTruthy(val) ? 1 : 0));
            return;
        case CType::I8:
            writeVal(static_cast<ffi_sarg>(
                IsNumber(val) ? static_cast<i8>(AsNumber(val)) : 0
            ));
            return;
        case CType::I16:
            writeVal(static_cast<ffi_sarg>(
                IsNumber(val) ? static_cast<i16>(AsNumber(val)) : 0
            ));
            return;
        case CType::I32:
            writeVal(static_cast<ffi_sarg>(
                IsNumber(val) ? static_cast<i32>(AsNumber(val)) : 0
            ));
            return;
        case CType::U8:
            writeVal(static_cast<ffi_arg>(
                IsNumber(val) ? static_cast<u8>(AsNumber(val)) : 0
            ));
            return;
        case CType::U16:
            writeVal(static_cast<ffi_arg>(
                IsNumber(val) ? static_cast<u16>(AsNumber(val)) : 0
            ));
            return;
        case CType::U32:
            writeVal(static_cast<ffi_arg>(
                IsNumber(val) ? static_cast<u32>(AsNumber(val)) : 0
            ));
            return;
        case CType::I64:
            writeVal(
                IsNumber(val) ? static_cast<i64>(AsNumber(val)) : i64{ 0 }
            );
            return;
        case CType::U64:
            writeVal(
                IsNumber(val) ? static_cast<u64>(AsNumber(val)) : u64{ 0 }
            );
            return;
        case CType::F32:
            writeVal(IsNumber(val) ? static_cast<f32>(AsNumber(val)) : 0.0f);
            return;
        case CType::F64:
            writeVal(IsNumber(val) ? AsNumber(val) : 0.0);
            return;
        case CType::Ptr:
        {
            auto ptr = ExtractPointer(val);
            writeVal(ptr ? *ptr : nullptr);
            return;
        }
        case CType::Struct:
        {
            const usize size = retType.layout->ffiType.size;
            if (IsBuffer(val))
            {
                const auto& buf = AsBuffer(val);
                const usize toCopy = std::min(size, buf.GetSize());
                if (toCopy > 0)
                    std::memcpy(retPtr, buf.GetData(), toCopy);
                if (toCopy < size)
                    std::memset(
                        static_cast<u8*>(retPtr) + toCopy, 0, size - toCopy
                    );
            }
            else if (size > 0)
            {
                std::memset(retPtr, 0, size);
            }
            return;
        }
        default:
            return;
    }
}

static void CallbackTrampoline(
    [[maybe_unused]] ffi_cif* cif, void* ret, void** args, void* userData
)
{
    auto* cb = static_cast<CallbackHandle*>(userData);

    auto fnZeroRet = [&]()
    {
        if (!ret || cb->retType.kind == CType::Void)
            return;
        const usize sz =
            std::max<usize>(cb->retType.GetFFIType()->size, sizeof(ffi_arg));
        std::memset(ret, 0, sz);
    };

    if (cb->vm->HasCallbackError())
    {
        fnZeroRet();
        return;
    }

    Vec<Value> kodaArgs;
    kodaArgs.reserve(cb->argTypes.size());
    for (usize i = 0; i < cb->argTypes.size(); ++i)
        kodaArgs.push_back(UnmarshalCallbackArg(cb->argTypes[i], args[i]));

    auto res = cb->vm->CallValue(cb->callable, kodaArgs);
    if (!res)
    {
        cb->vm->SetCallbackError(res.error());
        fnZeroRet();
        return;
    }

    WriteCallbackReturn(cb->retType, *res, ret);
}

ffi_type* TypeDesc::GetFFIType() const
{
    return (kind == CType::Struct) ? &layout->ffiType : ToFFIType(kind);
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
            [](SymbolHandle* sh, Value retTypeVal,
               Vec<Value> argTypeVals) -> std::expected<Value, Str>
            {
                if (!sh->address)
                    return std::unexpected{ "Symbol has been closed" };

                if (argTypeVals.size() > 255)
                    return std::unexpected{ "Too many arguments (max 255)" };

                auto retType = ParseTypeDesc(retTypeVal);
                if (!retType)
                    return std::unexpected{ retType.error() };

                Vec<TypeDesc> argTypes;
                Vec<ffi_type*> argFFITypes;
                for (const auto& argTypeVal : argTypeVals)
                {
                    auto argType = ParseTypeDesc(argTypeVal);
                    if (!argType)
                        return std::unexpected{ argType.error() };
                    if (argType->kind == CType::Void)
                        return std::unexpected{
                            "Void is not a valid argument type"
                        };
                    argTypes.push_back(*argType);
                    argFFITypes.push_back(argType->GetFFIType());
                }

                auto bound = std::make_shared<BoundFunction>();
                bound->address = sh->address;
                bound->name = sh->name;
                bound->lib = sh->lib;
                bound->retType = *retType;
                bound->argTypes = std::move(argTypes);
                bound->argFFITypes = std::move(argFFITypes);

                auto retFFIType = retType->GetFFIType();
                if (!retFFIType)
                    return std::unexpected{ fmt::format(
                        "Invalid return type '{}'", FormatValue(retTypeVal)
                    ) };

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
            })
        .Fn("bind_variadic",
            [](SymbolHandle* sh, Value retTypeVal,
               Vec<Value> fixedArgTypeVals) -> std::expected<Value, Str>
            {
                if (!sh->address)
                    return std::unexpected{ "Symbol has been closed" };

                if (fixedArgTypeVals.size() > 255)
                    return std::unexpected{ "Too many arguments (max 255)" };

                auto retType = ParseTypeDesc(retTypeVal);
                if (!retType)
                    return std::unexpected{ retType.error() };

                Vec<TypeDesc> argTypes;
                Vec<ffi_type*> argFFITypes;
                for (const auto& argTypeVal : fixedArgTypeVals)
                {
                    auto argType = ParseTypeDesc(argTypeVal);
                    if (!argType)
                        return std::unexpected{ argType.error() };
                    if (argType->kind == CType::Void)
                        return std::unexpected{
                            "Void is not a valid argument type"
                        };
                    argTypes.push_back(*argType);
                    argFFITypes.push_back(argType->GetFFIType());
                }

                auto bound = std::make_shared<BoundFunction>();
                bound->address = sh->address;
                bound->name = sh->name;
                bound->lib = sh->lib;
                bound->retType = *retType;
                bound->argTypes = std::move(argTypes);
                bound->argFFITypes = std::move(argFFITypes);

                return MakeObject<NativeFunction>(
                    bound->name, [bound](NativeContext& ctx) -> FunctionResult
                    { return InvokeVariadic(*bound, ctx); }, std::nullopt
                );
            })
        .Fn("callback",
            [&vm](Value retTypeVal, Vec<Value> argTypeVals, Value callable)
                -> std::expected<SP<UserData>, Str>
            {
                if (!IsFunction(callable) && !IsClosure(callable) &&
                    !IsNative(callable))
                    return std::unexpected{ fmt::format(
                        "Expected callable function, got '{}'",
                        ValueTypeName(callable)
                    ) };

                if (argTypeVals.size() > 255)
                    return std::unexpected{
                        "Too many callback arguments (max 255)"
                    };

                auto retType = ParseTypeDesc(retTypeVal);
                if (!retType)
                    return std::unexpected{ retType.error() };

                if (retType->kind == CType::CStr)
                    return std::unexpected{
                        "Callback cannot return 'cstr' (use 'ptr' with a "
                        "long-lived buffer instead)"
                    };

                Vec<TypeDesc> argTypes;
                Vec<ffi_type*> argFFITypes;
                for (const auto& argTypeVal : argTypeVals)
                {
                    auto argType = ParseTypeDesc(argTypeVal);
                    if (!argType)
                        return std::unexpected{ argType.error() };
                    if (argType->kind == CType::Void)
                        return std::unexpected{
                            "Void is not a valid callback argument type"
                        };
                    argTypes.push_back(*argType);
                    argFFITypes.push_back(argType->GetFFIType());
                }

                auto ud = UserData::Make<CallbackHandle>("FfiCallback");
                auto* cb = ud->As<CallbackHandle>();
                cb->vm = &vm;
                cb->callable = std::move(callable);
                cb->retType = *retType;
                cb->argTypes = std::move(argTypes);
                cb->argFFITypes = std::move(argFFITypes);

                ffi_type** argFFIPtr =
                    cb->argFFITypes.empty() ? nullptr : cb->argFFITypes.data();
                ffi_status cifStatus = ffi_prep_cif(
                    &cb->cif, FFI_DEFAULT_ABI,
                    static_cast<unsigned int>(cb->argFFITypes.size()),
                    cb->retType.GetFFIType(), argFFIPtr
                );
                if (cifStatus != FFI_OK)
                    return std::unexpected{
                        "Failed to prepare CIF for callback"
                    };

                cb->closure = static_cast<ffi_closure*>(
                    ffi_closure_alloc(sizeof(ffi_closure), &cb->codePtr)
                );
                if (!cb->closure)
                    return std::unexpected{
                        "Failed to allocate libffi closure"
                    };

                ffi_status clStatus = ffi_prep_closure_loc(
                    cb->closure, &cb->cif, CallbackTrampoline, cb, cb->codePtr
                );
                if (clStatus != FFI_OK)
                    return std::unexpected{
                        "Failed to prepare libffi closure"
                    };

                return ud;
            })
        .Fn("struct_layout",
            [](Vec<Value> fieldTypeVals) -> std::expected<SP<UserData>, Str>
            {
                if (fieldTypeVals.empty())
                    return std::unexpected{
                        "Struct layout must have at least one field"
                    };

                auto layout = std::make_shared<CStructLayout>();
                layout->fieldTypes.reserve(fieldTypeVals.size());
                layout->elements.reserve(fieldTypeVals.size() + 1);

                for (const auto& fieldTypeVal : fieldTypeVals)
                {
                    auto fieldType = ParseTypeDesc(fieldTypeVal);
                    if (!fieldType)
                        return std::unexpected{ fieldType.error() };
                    if (fieldType->kind == CType::Void)
                        return std::unexpected{
                            "Void is not a valid struct field type"
                        };
                    layout->fieldTypes.push_back(*fieldType);
                    layout->elements.push_back(fieldType->GetFFIType());
                }
                layout->elements.push_back(nullptr);

                layout->ffiType.size = 0;
                layout->ffiType.alignment = 0;
                layout->ffiType.type = FFI_TYPE_STRUCT;
                layout->ffiType.elements = layout->elements.data();

                layout->offsets.resize(layout->fieldTypes.size());
                ffi_status status = ffi_get_struct_offsets(
                    FFI_DEFAULT_ABI, &layout->ffiType, layout->offsets.data()
                );
                if (status != FFI_OK)
                    return std::unexpected{
                        "Failed to compute struct layout offsets"
                    };

                return UserData::Make<StructTypeHandle>(
                    "FfiStruct", std::move(layout)
                );
            })
        .Fn("array_type",
            [](Value elemTypeVal, i64 count) -> std::expected<SP<UserData>, Str>
            {
                if (count <= 0)
                    return std::unexpected{
                        "Array element count must be positive"
                    };

                if (static_cast<usize>(count) >= kMaxArraySize)
                    return std::unexpected(fmt::format(
                        "Array element count must be less than {}",
                        kMaxArraySize
                    ));

                auto elemType = ParseTypeDesc(elemTypeVal);
                if (!elemType)
                    return std::unexpected{ elemType.error() };
                if (elemType->kind == CType::Void)
                    return std::unexpected{
                        "Void is not a valid array element type"
                    };

                const auto n = static_cast<usize>(count);
                auto layout = std::make_shared<CStructLayout>();
                layout->fieldTypes.push_back(*elemType);
                layout->elements.assign(n, elemType->GetFFIType());
                layout->elements.push_back(nullptr);

                layout->ffiType.size = 0;
                layout->ffiType.alignment = 0;
                layout->ffiType.type = FFI_TYPE_STRUCT;
                layout->ffiType.elements = layout->elements.data();

                layout->offsets.resize(n);
                ffi_status status = ffi_get_struct_offsets(
                    FFI_DEFAULT_ABI, &layout->ffiType, layout->offsets.data()
                );
                if (status != FFI_OK)
                    return std::unexpected{
                        "Failed to compute array type layout"
                    };

                if (layout->ffiType.size >= kMaxBufferAllocSize)
                    return std::unexpected(fmt::format(
                        "Total array size {} bytes exceeds {} bytes",
                        layout->ffiType.size, kMaxBufferAllocSize
                    ));

                return UserData::Make<StructTypeHandle>(
                    "FfiStruct", std::move(layout)
                );
            })
        .Fn("offsets",
            [](StructTypeHandle* sh) -> Vec<i64>
            {
                Vec<i64> out;
                out.reserve(sh->layout->offsets.size());
                for (usize off : sh->layout->offsets)
                    out.push_back(static_cast<i64>(off));
                return out;
            })
        .Fn("sizeof",
            [](Value typeVal) -> std::expected<f64, Str>
            {
                auto tdesc = ParseTypeDesc(typeVal);
                if (!tdesc)
                    return std::unexpected{ tdesc.error() };
                if (tdesc->kind == CType::Void)
                    return std::unexpected{ "Cannot take sizeof(void)" };
                return static_cast<double>(tdesc->GetFFIType()->size);
            })
        .Fn("view",
            [](Value ptrVal, i64 byteLen) -> std::expected<SP<Buffer>, Str>
            {
                if (byteLen < 0)
                    return std::unexpected{
                        "View byte length must be non-negative"
                    };

                void* ptr = nullptr;
                if (IsUserData(ptrVal))
                {
                    auto* ph =
                        AsObject(ptrVal)->As<UserData>().As<PointerHandle>();
                    if (!ph)
                        return std::unexpected{ "Expected FfiPointer or nil" };
                    ptr = ph->ptr;
                }
                else if (!IsNil(ptrVal))
                {
                    return std::unexpected{ fmt::format(
                        "Expected FfiPointer or nil, got '{}'",
                        ValueTypeName(ptrVal)
                    ) };
                }

                if (!ptr && byteLen > 0)
                    return std::unexpected{
                        "Cannot create non-empty view from null pointer"
                    };

                return Buffer::View(
                    static_cast<u8*>(ptr), static_cast<usize>(byteLen)
                );
            })
        .Fn("addr",
            [](SP<Buffer> buf) -> Value
            {
                return buf->GetData() ? Value{ UserData::Make<PointerHandle>(
                                            "FfiPointer", buf->GetData()
                                        ) }
                                      : Value{};
            })
        .Fn("read_ptr",
            [](SP<Buffer> buf, i64 offset) -> std::expected<Value, Str>
            {
                auto ptr = buf->ReadTyped<void*>(offset);
                if (!ptr)
                    return std::unexpected{ ptr.error() };
                return *ptr ? Value{ UserData::Make<PointerHandle>(
                                  "FfiPointer", *ptr
                              ) }
                            : Value{};
            })
        .Fn("write_ptr",
            [](SP<Buffer> buf, i64 offset,
               Value ptrVal) -> std::expected<void, Str>
            {
                auto ptr = ExtractPointer(ptrVal);
                if (!ptr)
                    return std::unexpected{ ptr.error() };
                return buf->WriteTyped<void*>(offset, *ptr);
            })
        .Fn("cstr",
            [](Value ptrVal) -> std::expected<Value, Str>
            {
                if (IsNil(ptrVal))
                    return Value{};
                if (!IsUserData(ptrVal))
                    return std::unexpected{ fmt::format(
                        "Expected FfiPointer or nil, got '{}'",
                        ValueTypeName(ptrVal)
                    ) };
                auto* ph = AsObject(ptrVal)->As<UserData>().As<PointerHandle>();
                if (!ph)
                    return std::unexpected{ "Expected FfiPointer or nil" };
                return ph->ptr ? Value{ MakeObject<String>(Str{
                                     static_cast<const char*>(ph->ptr) }) }
                               : Value{};
            });
}
} // namespace koda::ffi
