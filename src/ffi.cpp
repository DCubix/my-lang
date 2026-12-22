#include "koda/ffi.hpp"
#include "koda/buffer.hpp"
#include "koda/native_binder.hpp"

#include <cstring>
#include <deque>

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
    std::deque<Str> ownedStrings;

    for (usize i = 0; i < n; ++i)
    {
        const auto& argType = bound.argTypes[i];
        const Value& argVal = ctx.GetArg(i);

        if (argType.kind == CType::Struct)
        {
            if (!IsBuffer(argVal))
                return std::unexpected{ fmt::format(
                    "Argument {}: expected buffer for struct, got '{}'", i,
                    ValueTypeName(argVal)
                ) };

            auto& buf = AsObject(argVal)->As<Buffer>();
            const usize required = argType.layout->ffiType.size;
            if (buf.GetSize() < required)
                return std::unexpected{ fmt::format(
                    "Argument {}: buffer too small for struct (need {} bytes, "
                    "got {})",
                    i, required, buf.GetSize()
                ) };

            argPtrs[i] = buf.GetData();
            continue;
        }

        switch (argType.kind)
        {
            case CType::Bool:
                if (!IsBool(argVal))
                    return std::unexpected{ fmt::format(
                        "Argument {}: expected bool, got '{}'", i,
                        ValueTypeName(argVal)
                    ) };
                argSlots[i].u8v = AsBool(argVal) ? 1 : 0;
                break;
            case CType::I8:
            case CType::U8:
            case CType::I16:
            case CType::U16:
            case CType::I32:
            case CType::U32:
            case CType::I64:
            case CType::U64:
                if (!IsInteger(argVal))
                    return std::unexpected{ fmt::format(
                        "Argument {}: expected integer, got '{}'", i,
                        ValueTypeName(argVal)
                    ) };
                switch (argType.kind)
                {
                    case CType::I8:
                        argSlots[i].i8v = static_cast<i8>(AsNumber(argVal));
                        break;
                    case CType::U8:
                        argSlots[i].u8v = static_cast<u8>(AsNumber(argVal));
                        break;
                    case CType::I16:
                        argSlots[i].i16v = static_cast<i16>(AsNumber(argVal));
                        break;
                    case CType::U16:
                        argSlots[i].u16v = static_cast<u16>(AsNumber(argVal));
                        break;
                    case CType::I32:
                        argSlots[i].i32v = static_cast<i32>(AsNumber(argVal));
                        break;
                    case CType::U32:
                        argSlots[i].u32v = static_cast<u32>(AsNumber(argVal));
                        break;
                    case CType::I64:
                        argSlots[i].i64v = static_cast<i64>(AsNumber(argVal));
                        break;
                    case CType::U64:
                        argSlots[i].u64v = static_cast<u64>(AsNumber(argVal));
                        break;
                    default:
                        break;
                }
                break;
            case CType::F32:
                if (!IsNumber(argVal))
                    return std::unexpected{ fmt::format(
                        "Argument {}: expected number, got '{}'", i,
                        ValueTypeName(argVal)
                    ) };
                argSlots[i].f32v = static_cast<f32>(AsNumber(argVal));
                break;
            case CType::F64:
                if (!IsNumber(argVal))
                    return std::unexpected{ fmt::format(
                        "Argument {}: expected number, got '{}'", i,
                        ValueTypeName(argVal)
                    ) };
                argSlots[i].f64v = AsNumber(argVal);
                break;
            case CType::CStr:
                if (IsString(argVal))
                {
                    ownedStrings.push_back(AsString(argVal));
                    argSlots[i].cstr = ownedStrings.back().c_str();
                }
                else if (IsNil(argVal))
                {
                    argSlots[i].cstr = nullptr;
                }
                else
                {
                    return std::unexpected{ fmt::format(
                        "Argument {}: expected string or nil, got '{}'", i,
                        ValueTypeName(argVal)
                    ) };
                }
                break;
            case CType::Ptr:
                if (IsBuffer(argVal))
                {
                    argSlots[i].ptr = AsObject(argVal)->As<Buffer>().GetData();
                }
                else if (IsUserData(argVal))
                {
                    auto* ph =
                        AsObject(argVal)->As<UserData>().As<PointerHandle>();
                    if (!ph)
                        return std::unexpected{ fmt::format(
                            "Argument {}: expected buffer, FfiPointer, or nil",
                            i
                        ) };
                    argSlots[i].ptr = ph->ptr;
                }
                else if (IsNil(argVal))
                {
                    argSlots[i].ptr = nullptr;
                }
                else
                {
                    return std::unexpected{ fmt::format(
                        "Argument {}: expected buffer, FfiPointer, or nil, got "
                        "'{}'",
                        i, ValueTypeName(argVal)
                    ) };
                }
                break;
            default:
                return std::unexpected{
                    fmt::format("Argument {}: unsupported FFI argument type", i)
                };
        }
        argPtrs[i] = &argSlots[i];
    }

    void** argsPtr = argPtrs.empty() ? nullptr : argPtrs.data();

    if (bound.retType.kind == CType::Struct)
    {
        const usize size = bound.retType.layout->ffiType.size;
        auto retBuf = Buffer::Alloc(size);
        if (size < sizeof(ffi_arg))
        {
            ffi_arg tmp{ 0 };
            ffi_call(&bound.cif, FFI_FN(bound.address), &tmp, argsPtr);
            if (size > 0)
                std::memcpy(retBuf->GetData(), &tmp, size);
        }
        else
        {
            ffi_call(
                &bound.cif, FFI_FN(bound.address), retBuf->GetData(), argsPtr
            );
        }
        return Value{ retBuf };
    }

    Slot retSlot{};
    void* retPtr = (bound.retType.kind == CType::Void) ? nullptr : &retSlot;

    ffi_call(&bound.cif, FFI_FN(bound.address), retPtr, argsPtr);

    switch (bound.retType.kind)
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
                void* ptr = nullptr;
                if (IsBuffer(ptrVal))
                {
                    ptr = AsObject(ptrVal)->As<Buffer>().GetData();
                }
                else if (IsUserData(ptrVal))
                {
                    auto* ph =
                        AsObject(ptrVal)->As<UserData>().As<PointerHandle>();
                    if (!ph)
                        return std::unexpected{
                            "Expected buffer, FfiPointer, or nil"
                        };
                    ptr = ph->ptr;
                }
                else if (!IsNil(ptrVal))
                {
                    return std::unexpected{ fmt::format(
                        "Expected buffer, FfiPointer, or nil, got '{}'",
                        ValueTypeName(ptrVal)
                    ) };
                }
                return buf->WriteTyped<void*>(offset, ptr);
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
                        return std::unexpected{
                            "Expected FfiPointer or nil"
                        };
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
                return buf->GetData()
                           ? Value{ UserData::Make<PointerHandle>(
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
                void* ptr = nullptr;
                if (IsBuffer(ptrVal))
                {
                    ptr = AsObject(ptrVal)->As<Buffer>().GetData();
                }
                else if (IsUserData(ptrVal))
                {
                    auto* ph =
                        AsObject(ptrVal)->As<UserData>().As<PointerHandle>();
                    if (!ph)
                        return std::unexpected{
                            "Expected buffer, FfiPointer, or nil"
                        };
                    ptr = ph->ptr;
                }
                else if (!IsNil(ptrVal))
                {
                    return std::unexpected{ fmt::format(
                        "Expected buffer, FfiPointer, or nil, got '{}'",
                        ValueTypeName(ptrVal)
                    ) };
                }
                return buf->WriteTyped<void*>(offset, ptr);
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
                auto* ph =
                    AsObject(ptrVal)->As<UserData>().As<PointerHandle>();
                if (!ph)
                    return std::unexpected{ "Expected FfiPointer or nil" };
                return ph->ptr
                           ? Value{ MakeObject<String>(
                                 Str{ static_cast<const char*>(ph->ptr) }
                             ) }
                           : Value{};
            });
}
} // namespace koda::ffi
