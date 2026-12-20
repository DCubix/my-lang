#include "koda/userdata.hpp"

namespace koda
{
UserData::UserData(
    Str typeName, std::shared_ptr<void> ptr, std::type_index typeId
)
    : Object(ObjectType::UserData), m_typeName(std::move(typeName)),
      m_rawPtr(std::move(ptr)), m_typeId(std::move(typeId))
{
}
} // namespace koda
