#pragma once

#include "aliasing.hpp"

#ifndef KODA_VERSION
#define KODA_VERSION "0.1.0"
#endif

namespace koda
{
inline constexpr StrView kVersion = KODA_VERSION;
} // namespace koda
