#pragma once

#include "function.hpp"

namespace koda
{
namespace builtin
{
FunctionResult Print(NativeContext& ctx);
FunctionResult Input(NativeContext& ctx);
FunctionResult Clock(NativeContext& ctx);
FunctionResult Len(NativeContext& ctx);
FunctionResult Type(NativeContext& ctx);

// lists
FunctionResult ListAsMap(NativeContext& ctx);
FunctionResult ListPush(NativeContext& ctx);
FunctionResult ListPop(NativeContext& ctx);
FunctionResult ListInsert(NativeContext& ctx);
FunctionResult ListRemove(NativeContext& ctx);
FunctionResult ListFind(NativeContext& ctx);
FunctionResult ListSort(NativeContext& ctx);
FunctionResult ListReverse(NativeContext& ctx);
FunctionResult ListFlatten(NativeContext& ctx);
FunctionResult ListMap(NativeContext& ctx);
FunctionResult ListWhere(NativeContext& ctx);
FunctionResult ListReduce(NativeContext& ctx);
FunctionResult ListAny(NativeContext& ctx);
FunctionResult ListAll(NativeContext& ctx);
FunctionResult ListUnique(NativeContext& ctx);
FunctionResult ListZip(NativeContext& ctx);

// maps
FunctionResult MapAsList(NativeContext& ctx);
FunctionResult MapHas(NativeContext& ctx);
FunctionResult MapRemove(NativeContext& ctx);
FunctionResult MapKeys(NativeContext& ctx);
FunctionResult MapValues(NativeContext& ctx);

// strings
FunctionResult StrContains(NativeContext& ctx);
FunctionResult StrFind(NativeContext& ctx);
FunctionResult StrSplit(NativeContext& ctx);
FunctionResult StrJoin(NativeContext& ctx);
FunctionResult StrTrim(NativeContext& ctx);
FunctionResult StrReplace(NativeContext& ctx);
FunctionResult StrLower(NativeContext& ctx);
FunctionResult StrUpper(NativeContext& ctx);
FunctionResult StrBytes(NativeContext& ctx);
FunctionResult StrChars(NativeContext& ctx);

// with overloads
FunctionResult Find(NativeContext& ctx);
FunctionResult Remove(NativeContext& ctx);
FunctionResult Slice(NativeContext& ctx);

} // namespace builtin
namespace utils
{
Opt<f64> StringToNumber(StrView sv);
}
} // namespace koda
