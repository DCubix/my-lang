#include "koda/ffi.hpp"
#include "koda/native_binder.hpp"
#include "koda/struct.hpp"

#include <algorithm>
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

struct CFieldDesc
{
    Str name;
    TypeDesc type;
    usize offset{ 0 };
};

struct CStructLayout
{
    Str name;
    Vec<CFieldDesc> fields;
    Vec<ffi_type*> elements; // null-terminated array for libffi!
    ffi_type ffiType{};      // size=0, alignment=0, type=FFI_TYPE_STRUCT
    SP<StructType> kodaType; // for returning real StructInstances in Step 2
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

static Opt<Value> LookupField(const Value& obj, StrView fieldName)
{
    if (IsMap(obj))
    {
        const auto& entries = AsMap(obj);
        Value key{ MakeObject<String>(Str{ fieldName }) };
        auto it = entries.find(key);
        if (it != entries.end())
            return it->second;
        return std::nullopt;
    }

    if (IsStructInstance(obj))
    {
        const auto& inst = AsObject(obj)->As<StructInstance>();
        auto idx = inst.GetStructType()->FindField(fieldName);
        if (idx && *idx < inst.GetFields().size())
            return inst.GetFields()[*idx];
        return std::nullopt;
    }

    return std::nullopt;
}

static std::expected<void, Str> WriteValueToBuffer(
    const TypeDesc& td, const Value& v, u8* dst, std::deque<Str>& ownedStrings
)
{
    auto writeScalar = [dst](auto val)
    { std::memcpy(dst, &val, sizeof(val)); };

    switch (td.kind)
    {
        case CType::Bool:
            if (!IsBool(v))
                return std::unexpected{ fmt::format(
                    "Expected bool, got '{}'", ValueTypeName(v)
                ) };
            writeScalar(static_cast<u8>(AsBool(v) ? 1 : 0));
            return {};
        case CType::I8:
            if (!IsInteger(v))
                return std::unexpected{ fmt::format(
                    "Expected integer, got '{}'", ValueTypeName(v)
                ) };
            writeScalar(static_cast<i8>(AsNumber(v)));
            return {};
        case CType::U8:
            if (!IsInteger(v))
                return std::unexpected{ fmt::format(
                    "Expected integer, got '{}'", ValueTypeName(v)
                ) };
            writeScalar(static_cast<u8>(AsNumber(v)));
            return {};
        case CType::I16:
            if (!IsInteger(v))
                return std::unexpected{ fmt::format(
                    "Expected integer, got '{}'", ValueTypeName(v)
                ) };
            writeScalar(static_cast<i16>(AsNumber(v)));
            return {};
        case CType::U16:
            if (!IsInteger(v))
                return std::unexpected{ fmt::format(
                    "Expected integer, got '{}'", ValueTypeName(v)
                ) };
            writeScalar(static_cast<u16>(AsNumber(v)));
            return {};
        case CType::I32:
            if (!IsInteger(v))
                return std::unexpected{ fmt::format(
                    "Expected integer, got '{}'", ValueTypeName(v)
                ) };
            writeScalar(static_cast<i32>(AsNumber(v)));
            return {};
        case CType::U32:
            if (!IsInteger(v))
                return std::unexpected{ fmt::format(
                    "Expected integer, got '{}'", ValueTypeName(v)
                ) };
            writeScalar(static_cast<u32>(AsNumber(v)));
            return {};
        case CType::I64:
            if (!IsInteger(v))
                return std::unexpected{ fmt::format(
                    "Expected integer, got '{}'", ValueTypeName(v)
                ) };
            writeScalar(static_cast<i64>(AsNumber(v)));
            return {};
        case CType::U64:
            if (!IsInteger(v))
                return std::unexpected{ fmt::format(
                    "Expected integer, got '{}'", ValueTypeName(v)
                ) };
            writeScalar(static_cast<u64>(AsNumber(v)));
            return {};
        case CType::F32:
            if (!IsNumber(v))
                return std::unexpected{ fmt::format(
                    "Expected number, got '{}'", ValueTypeName(v)
                ) };
            writeScalar(static_cast<f32>(AsNumber(v)));
            return {};
        case CType::F64:
            if (!IsNumber(v))
                return std::unexpected{ fmt::format(
                    "Expected number, got '{}'", ValueTypeName(v)
                ) };
            writeScalar(AsNumber(v));
            return {};
        case CType::CStr:
        {
            const char* ptr = nullptr;
            if (IsString(v))
            {
                ownedStrings.push_back(AsString(v));
                ptr = ownedStrings.back().c_str();
            }
            else if (!IsNil(v))
            {
                return std::unexpected{ fmt::format(
                    "Expected string or nil, got '{}'", ValueTypeName(v)
                ) };
            }
            writeScalar(ptr);
            return {};
        }
        case CType::Ptr:
        {
            void* ptr = nullptr;
            if (IsUserData(v))
            {
                auto* ph = AsObject(v)->As<UserData>().As<PointerHandle>();
                if (!ph)
                    return std::unexpected{
                        "Expected FfiPointer or nil"
                    };
                ptr = ph->ptr;
            }
            else if (!IsNil(v))
            {
                return std::unexpected{ fmt::format(
                    "Expected FfiPointer or nil, got '{}'", ValueTypeName(v)
                ) };
            }
            writeScalar(ptr);
            return {};
        }
        case CType::Struct:
        {
            if (!IsMap(v) && !IsStructInstance(v))
                return std::unexpected{ fmt::format(
                    "Expected map or struct for '{}', got '{}'",
                    td.layout->name, ValueTypeName(v)
                ) };

            for (const auto& field : td.layout->fields)
            {
                auto fieldVal = LookupField(v, field.name);
                if (!fieldVal || IsNil(*fieldVal))
                    continue; // leave zero-initialized
                auto res = WriteValueToBuffer(
                    field.type, *fieldVal, dst + field.offset, ownedStrings
                );
                if (!res)
                    return std::unexpected{ fmt::format(
                        "Field '{}.{}': {}", td.layout->name, field.name,
                        res.error()
                    ) };
            }
            return {};
        }
        default:
            return std::unexpected{ "Unsupported FFI argument type" };
    }
}

static FunctionResult ReadValueFromBuffer(const TypeDesc& td, const u8* src)
{
    auto readScalar = [src]<typename T>()
    {
        T val{};
        std::memcpy(&val, src, sizeof(T));
        return val;
    };

    switch (td.kind)
    {
        case CType::Void:
            return Value{};
        case CType::Bool:
            return Value{ readScalar.template operator()<u8>() != 0 };
        case CType::I8:
            return Value{
                static_cast<f64>(readScalar.template operator()<i8>())
            };
        case CType::U8:
            return Value{
                static_cast<f64>(readScalar.template operator()<u8>())
            };
        case CType::I16:
            return Value{
                static_cast<f64>(readScalar.template operator()<i16>())
            };
        case CType::U16:
            return Value{
                static_cast<f64>(readScalar.template operator()<u16>())
            };
        case CType::I32:
            return Value{
                static_cast<f64>(readScalar.template operator()<i32>())
            };
        case CType::U32:
            return Value{
                static_cast<f64>(readScalar.template operator()<u32>())
            };
        case CType::I64:
            return Value{
                static_cast<f64>(readScalar.template operator()<i64>())
            };
        case CType::U64:
            return Value{
                static_cast<f64>(readScalar.template operator()<u64>())
            };
        case CType::F32:
            return Value{
                static_cast<f64>(readScalar.template operator()<f32>())
            };
        case CType::F64:
            return Value{ readScalar.template operator()<f64>() };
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
        {
            auto inst = std::make_shared<StructInstance>(td.layout->kodaType);
            for (usize i = 0; i < td.layout->fields.size(); ++i)
            {
                const auto& field = td.layout->fields[i];
                auto val = ReadValueFromBuffer(field.type, src + field.offset);
                if (!val)
                    return std::unexpected{ val.error() };
                inst->GetFields()[i] = std::move(*val);
            }
            return Value{ inst };
        }
        default:
            return std::unexpected{ "Unsupported FFI return type" };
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
    std::deque<Vec<u8>> structBuffers;

    for (usize i = 0; i < n; ++i)
    {
        const auto& argType = bound.argTypes[i];
        const Value& argVal = ctx.GetArg(i);

        if (argType.kind == CType::Struct)
        {
            auto& buf = structBuffers.emplace_back(
                argType.layout->ffiType.size, u8{ 0 }
            );
            auto res = WriteValueToBuffer(
                argType, argVal, buf.data(), ownedStrings
            );
            if (!res)
                return std::unexpected{ fmt::format(
                    "Argument {}: {}", i, res.error()
                ) };
            argPtrs[i] = buf.data();
        }
        else
        {
            auto res = WriteValueToBuffer(
                argType, argVal, reinterpret_cast<u8*>(&argSlots[i]),
                ownedStrings
            );
            if (!res)
                return std::unexpected{ fmt::format(
                    "Argument {}: {}", i, res.error()
                ) };
            argPtrs[i] = &argSlots[i];
        }
    }

    void** argsPtr = argPtrs.empty() ? nullptr : argPtrs.data();

    if (bound.retType.kind == CType::Struct)
    {
        Vec<u8> retBuf(
            std::max<usize>(
                bound.retType.layout->ffiType.size, sizeof(ffi_arg)
            ),
            u8{ 0 }
        );
        ffi_call(&bound.cif, FFI_FN(bound.address), retBuf.data(), argsPtr);
        return ReadValueFromBuffer(bound.retType, retBuf.data());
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
        .Fn("struct_type",
            [](Str name, SP<List> fieldsDef) -> std::expected<SP<UserData>, Str>
            {
                if (fieldsDef->GetElements().empty())
                    return std::unexpected{
                        "Struct must have at least one field"
                    };

                const auto& fields = fieldsDef->GetElements();
                Vec<Str> fieldNames{};

                auto layout = std::make_shared<CStructLayout>();
                layout->name = name;

                for (const auto& e : fields)
                {
                    if (!IsList(e) || AsList(e).size() != 2)
                        return std::unexpected{
                            "Each element must be a [String, Type] pair"
                        };

                    const auto& pair = AsList(e);
                    auto fieldNameVal = pair[0];
                    auto fieldTypeVal = pair[1];

                    if (!IsString(fieldNameVal))
                        return std::unexpected{ "Field name must be strings" };
                    if (!IsString(fieldTypeVal) && !IsUserData(fieldTypeVal))
                        return std::unexpected{
                            "Field type must be a string or a struct type"
                        };

                    auto fieldName = AsString(fieldNameVal);
                    if (std::find(
                            fieldNames.begin(), fieldNames.end(), fieldName
                        ) != fieldNames.end())
                        return std::unexpected{
                            fmt::format("Duplicate field '{}'", fieldName)
                        };
                    fieldNames.push_back(fieldName);

                    auto fieldType = ParseTypeDesc(fieldTypeVal);
                    if (!fieldType)
                        return std::unexpected{ fieldType.error() };
                    if (fieldType->kind == CType::Void)
                        return std::unexpected{
                            "Void is not a valid field type"
                        };

                    layout->fields.push_back(CFieldDesc{
                        .name = fieldName,
                        .type = *fieldType,
                        .offset = 0, // TODO
                    });
                    layout->elements.push_back(fieldType->GetFFIType());
                }
                layout->elements.push_back(nullptr);

                layout->ffiType.size = 0;
                layout->ffiType.alignment = 0;
                layout->ffiType.type = FFI_TYPE_STRUCT;
                layout->ffiType.elements = layout->elements.data();

                Vec<usize> offsets(layout->fields.size());
                ffi_status status = ffi_get_struct_offsets(
                    FFI_DEFAULT_ABI, &layout->ffiType, offsets.data()
                );
                if (status != FFI_OK)
                    return std::unexpected{
                        fmt::format("Failed to compose layout for '{}'", name)
                    };

                for (usize i = 0; i < layout->fields.size(); i++)
                    layout->fields[i].offset = offsets[i];

                layout->kodaType = std::make_shared<StructType>(
                    name, Vec<Str>(fieldNames.begin(), fieldNames.end())
                );

                return UserData::Make<StructTypeHandle>("FfiStruct", layout);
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
            });
}
} // namespace koda::ffi
