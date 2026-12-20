#include "koda/module.hpp"

namespace koda
{
Module::Module(Str name, Str path)
    : Object(ObjectType::Module), m_name(std::move(name)),
      m_path(std::move(path))
{
}
} // namespace koda
