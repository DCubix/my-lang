#pragma once

#include "object.hpp"
#include <typeindex>

namespace koda
{
class UserData : public Object
{
public:
    explicit UserData(
        Str typeName, std::shared_ptr<void> ptr, std::type_index typeId
    );

    StrView GetTypeName() const { return m_typeName; }
    std::type_index GetTypeIndex() const { return m_typeId; }
    SP<void> GetRawPtr() const { return m_rawPtr; }

    template <typename T, typename... Args>
    static SP<UserData> Make(Str typeName, Args&&... args)
    {
        return std::make_shared<UserData>(
            std::move(typeName),
            std::make_shared<T>(std::forward<Args>(args)...),
            std::type_index(typeid(T))
        );
    }

    template <typename T>
    T* As() const
    {
        if (m_typeId == std::type_index(typeid(T)))
        {
            return static_cast<T*>(m_rawPtr.get());
        }
        return nullptr;
    }

private:
    Str m_typeName;
    SP<void> m_rawPtr;
    std::type_index m_typeId;
};
} // namespace koda
