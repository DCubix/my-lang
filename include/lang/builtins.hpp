#pragma once

#include "function.hpp"

namespace builtin
{
NativeResult Print(NativeArgs args);
NativeResult Clock(NativeArgs args);
NativeResult Len(NativeArgs args);
NativeResult Type(NativeArgs args);

// lists
NativeResult ListAsMap(NativeArgs args);
NativeResult ListPush(NativeArgs args);
NativeResult ListPop(NativeArgs args);
NativeResult ListInsert(NativeArgs args);
NativeResult ListRemove(NativeArgs args);
NativeResult ListFind(NativeArgs args);
NativeResult ListSort(NativeArgs args);
NativeResult ListReverse(NativeArgs args);
NativeResult ListFlatten(NativeArgs args);
// functional programming (requires re-entrant VM calls)
// NativeResult ListMap(NativeArgs args);
// NativeResult ListWhere(NativeArgs args);
// NativeResult ListReduce(NativeArgs args);
// NativeResult ListAny(NativeArgs args);
// NativeResult ListAll(NativeArgs args);
NativeResult ListUnique(NativeArgs args);
NativeResult ListZip(NativeArgs args);

// maps
NativeResult MapAsList(NativeArgs args);
NativeResult MapHas(NativeArgs args);
NativeResult MapRemove(NativeArgs args);
NativeResult MapKeys(NativeArgs args);
NativeResult MapValues(NativeArgs args);

// strings
NativeResult StrContains(NativeArgs args);
NativeResult StrFind(NativeArgs args);
NativeResult StrSplit(NativeArgs args);
NativeResult StrJoin(NativeArgs args);
NativeResult StrTrim(NativeArgs args);
NativeResult StrReplace(NativeArgs args);
NativeResult StrLower(NativeArgs args);
NativeResult StrUpper(NativeArgs args);

// with overloads
NativeResult Find(NativeArgs args);
NativeResult Remove(NativeArgs args);
NativeResult Slice(NativeArgs args);

} // namespace builtin
