#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#if defined(_WIN32) || defined(__CYGWIN__) || defined(__MINGW32__)
#define KODA_OS_WINDOWS
#elif defined(__linux__)
#define KODA_OS_LINUX
#elif defined(__APPLE__)
#define KODA_OS_MACOS
#else
#error "Unsupported OS"
#endif

#if !defined(KODA_OS_WINDOWS) && (defined(__unix__) || defined(__posix) ||     \
                                  defined(__linux__) || defined(__APPLE__))
#define KODA_OS_POSIX
#endif

namespace koda
{
using i8 = int8_t;
using i16 = int16_t;
using i32 = int32_t;
using i64 = int64_t;

using u8 = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
using u64 = uint64_t;

using f32 = float;
using f64 = double;

using uchar = unsigned char;

using usize = std::size_t;
using isize = std::ptrdiff_t;

template <typename T>
using Vec = std::vector<T>;

template <typename T, usize N>
using Arr = std::array<T, N>;

template <typename T>
using Opt = std::optional<T>;

using Str = std::string;
using StrView = std::string_view;
} // namespace koda
