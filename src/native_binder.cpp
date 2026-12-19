#include "koda/native_binder.hpp"

ModuleBuilder& ModuleBuilder::RawFn(Str name, Opt<u8> arity, NativeCallback cb)
{
    m_target[name] = MakeObject<NativeFunction>(name, std::move(cb), arity);
    return *this;
}
