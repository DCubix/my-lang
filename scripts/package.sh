#!/usr/bin/env bash
set -euo pipefail

OS=""
ARCH=""
VERSION="0.1.0"
OUT_DIR="dist"

usage()
{
    cat <<'EOF'
Usage: scripts/package.sh --os <linux|macos> --arch <x86_64|arm64> [options]

Options:
  --os <os>          Target OS (linux or macos)
  --arch <arch>      Target architecture (x86_64 or arm64)
  --version <ver>    Version string to stamp into archives (default: 0.1.0)
  --out <dir>        Output directory for archives (default: dist)
  -h, --help         Show this help message
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --os)
            OS="$2"
            shift 2
            ;;
        --arch)
            ARCH="$2"
            shift 2
            ;;
        --version)
            VERSION="$2"
            shift 2
            ;;
        --out)
            OUT_DIR="$2"
            shift 2
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            echo "Error: Unknown argument '$1'" >&2
            usage >&2
            exit 1
            ;;
    esac
done

if [[ -z "$OS" || -z "$ARCH" ]]; then
    echo "Error: --os and --arch are required." >&2
    usage >&2
    exit 1
fi

extract_targetfile()
{
    local target="$1"
    xmake show -t "$target" 2>/dev/null \
        | sed -n 's/^[[:space:]]*targetfile:[[:space:]]*//p' \
        | head -n 1 \
        | sed $'s/\033\\[[0-9;]*m//g'
}

extract_section_paths()
{
    local target="$1"
    local section="$2"
    xmake show -t "$target" 2>/dev/null \
        | sed $'s/\033\\[[0-9;]*m//g' \
        | awk -v sec="${section}:" '
            $1 == sec { in_sec = 1; next }
            in_sec && $0 ~ /^[[:space:]]+-> / {
                line = $0
                sub(/^[[:space:]]+-> /, "", line)
                sub(/ -> .*/, "", line)
                print line
                next
            }
            in_sec { in_sec = 0 }
        '
}

KODA_BIN="$(extract_targetfile koda || true)"
KODA_LIB="$(extract_targetfile koda_core || true)"

if [[ -z "$KODA_BIN" || ! -f "$KODA_BIN" ]]; then
    KODA_BIN="$(find build -type f -name 'koda' -path '*/release/*' 2>/dev/null | head -n 1 || true)"
fi
if [[ -z "$KODA_LIB" || ! -f "$KODA_LIB" ]]; then
    KODA_LIB="$(find build -type f -name 'libkoda_core.a' -path '*/release/*' 2>/dev/null | head -n 1 || true)"
fi

if [[ -z "$KODA_BIN" || ! -f "$KODA_BIN" ]]; then
    echo "Error: Could not locate built 'koda' binary. Run 'xmake build' first." >&2
    exit 1
fi
if [[ -z "$KODA_LIB" || ! -f "$KODA_LIB" ]]; then
    echo "Error: Could not locate built 'libkoda_core.a'. Run 'xmake build koda_core' first." >&2
    exit 1
fi

mkdir -p "$OUT_DIR"
STAGE_ROOT="$(mktemp -d)"
trap 'rm -rf "$STAGE_ROOT"' EXIT

# -----------------------------------------------------------------------------
# 1. CLI Binary Archive: koda-<os>-<arch>.tar.gz
# -----------------------------------------------------------------------------
CLI_NAME="koda-${OS}-${ARCH}"
CLI_STAGE="${STAGE_ROOT}/${CLI_NAME}"
mkdir -p "${CLI_STAGE}/bin"
cp "$KODA_BIN" "${CLI_STAGE}/bin/koda"
chmod +x "${CLI_STAGE}/bin/koda"
cp README.md "${CLI_STAGE}/README.md"
printf '%s\n' "$VERSION" > "${CLI_STAGE}/VERSION"

tar -C "$STAGE_ROOT" -czf "${OUT_DIR}/${CLI_NAME}.tar.gz" "$CLI_NAME"
echo "Created ${OUT_DIR}/${CLI_NAME}.tar.gz"

# -----------------------------------------------------------------------------
# 2. Embedding SDK Archive: koda-sdk-<os>-<arch>.tar.gz
# -----------------------------------------------------------------------------
SDK_NAME="koda-sdk-${OS}-${ARCH}"
SDK_STAGE="${STAGE_ROOT}/${SDK_NAME}"
mkdir -p \
    "${SDK_STAGE}/include/koda" \
    "${SDK_STAGE}/lib/pkgconfig" \
    "${SDK_STAGE}/cmake" \
    "${SDK_STAGE}/examples"

cp include/koda/*.hpp "${SDK_STAGE}/include/koda/"
cp "$KODA_LIB" "${SDK_STAGE}/lib/libkoda_core.a"
cp examples/12_embedding_host.cpp "${SDK_STAGE}/examples/12_embedding_host.cpp"
printf '%s\n' "$VERSION" > "${SDK_STAGE}/VERSION"

# Bundle fmt headers from xmake package sysincludedirs
FMT_HEADERS_COPIED=0
while IFS= read -r incdir; do
    [[ -z "$incdir" ]] && continue
    if [[ -d "${incdir}/fmt" ]]; then
        mkdir -p "${SDK_STAGE}/include/fmt"
        cp -R "${incdir}/fmt/." "${SDK_STAGE}/include/fmt/"
        FMT_HEADERS_COPIED=1
        break
    fi
done < <(extract_section_paths koda_core sysincludedirs)

if [[ "$FMT_HEADERS_COPIED" -eq 0 ]]; then
    echo "Warning: Bundled fmt headers were not found in sysincludedirs." >&2
fi

# Bundle static fmt and libffi libraries if present in linkdirs
BUNDLED_FMT=0
BUNDLED_FFI=0
while IFS= read -r libdir; do
    [[ -z "$libdir" ]] && continue
    if [[ "$BUNDLED_FMT" -eq 0 && -f "${libdir}/libfmt.a" ]]; then
        cp "${libdir}/libfmt.a" "${SDK_STAGE}/lib/libfmt.a"
        BUNDLED_FMT=1
    fi
    if [[ "$BUNDLED_FFI" -eq 0 && -f "${libdir}/libffi.a" ]]; then
        cp "${libdir}/libffi.a" "${SDK_STAGE}/lib/libffi.a"
        BUNDLED_FFI=1
    fi
done < <(extract_section_paths koda_core linkdirs)

# Generate pkg-config metadata
PC_LIBS="-L\${libdir} -lkoda_core -lfmt -lffi"
if [[ "$OS" == "linux" ]]; then
    PC_LIBS="${PC_LIBS} -ldl"
fi

cat > "${SDK_STAGE}/lib/pkgconfig/koda_core.pc" <<EOF
prefix=\${pcfiledir}/../..
includedir=\${prefix}/include
libdir=\${prefix}/lib

Name: koda_core
Description: Koda scripting language embedding library
Version: ${VERSION}
Cflags: -I\${includedir} -DKODA_VERSION="${VERSION}"
Libs: ${PC_LIBS}
EOF

# Generate CMake package config
cat > "${SDK_STAGE}/cmake/KodaConfig.cmake" <<'EOF'
if(NOT TARGET Koda::koda_core)
    get_filename_component(_KODA_SDK_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

    add_library(Koda::koda_core STATIC IMPORTED)
    set_target_properties(Koda::koda_core PROPERTIES
        IMPORTED_LOCATION "${_KODA_SDK_ROOT}/lib/libkoda_core.a"
        INTERFACE_INCLUDE_DIRECTORIES "${_KODA_SDK_ROOT}/include"
        INTERFACE_COMPILE_FEATURES "cxx_std_23"
    )

    set(_KODA_LINK_LIBS "")

    if(EXISTS "${_KODA_SDK_ROOT}/lib/libfmt.a")
        add_library(Koda::fmt STATIC IMPORTED)
        set_target_properties(Koda::fmt PROPERTIES
            IMPORTED_LOCATION "${_KODA_SDK_ROOT}/lib/libfmt.a"
        )
        list(APPEND _KODA_LINK_LIBS Koda::fmt)
    else()
        list(APPEND _KODA_LINK_LIBS fmt)
    endif()

    if(EXISTS "${_KODA_SDK_ROOT}/lib/libffi.a")
        add_library(Koda::ffi STATIC IMPORTED)
        set_target_properties(Koda::ffi PROPERTIES
            IMPORTED_LOCATION "${_KODA_SDK_ROOT}/lib/libffi.a"
        )
        list(APPEND _KODA_LINK_LIBS Koda::ffi)
    else()
        list(APPEND _KODA_LINK_LIBS ffi)
    endif()

    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        list(APPEND _KODA_LINK_LIBS dl)
    endif()

    set_property(TARGET Koda::koda_core PROPERTY
        INTERFACE_LINK_LIBRARIES "${_KODA_LINK_LIBS}"
    )

    unset(_KODA_LINK_LIBS)
    unset(_KODA_SDK_ROOT)
endif()
EOF

DL_FLAG=""
if [[ "$OS" == "linux" ]]; then
    DL_FLAG=" -ldl"
fi

cat > "${SDK_STAGE}/README.md" <<EOF
# Koda Embedding SDK v${VERSION} (${OS}/${ARCH})

Prebuilt static library (\`libkoda_core.a\`) and C++23 headers for embedding Koda in native host applications.

## Contents

- \`include/koda/\` — Public Koda C++23 headers
- \`include/fmt/\` — Bundled \`fmt\` headers (when available at build time)
- \`lib/libkoda_core.a\` — Koda VM & compiler static library
- \`lib/libfmt.a\`, \`lib/libffi.a\` — Bundled static dependencies (when built with \`--static_deps=y\`)
- \`lib/pkgconfig/koda_core.pc\` — pkg-config definition
- \`cmake/KodaConfig.cmake\` — CMake imported target (\`Koda::koda_core\`)
- \`examples/12_embedding_host.cpp\` — Complete embedding host example

## Quick Compile (\`g++\` / \`clang++\`)

\`\`\`bash
g++ -std=c++23 -I./include examples/12_embedding_host.cpp \\
    -L./lib -lkoda_core -lfmt -lffi${DL_FLAG} -o host
./host
\`\`\`

## \`pkg-config\`

\`\`\`bash
export PKG_CONFIG_PATH="\$PWD/lib/pkgconfig:\${PKG_CONFIG_PATH:-}"
g++ -std=c++23 examples/12_embedding_host.cpp \\
    \$(pkg-config --cflags --libs koda_core) -o host
\`\`\`

## CMake

\`\`\`cmake
list(APPEND CMAKE_PREFIX_PATH "/path/to/koda-sdk/cmake")
find_package(Koda REQUIRED)
add_executable(host main.cpp)
target_link_libraries(host PRIVATE Koda::koda_core)
\`\`\`
EOF

tar -C "$STAGE_ROOT" -czf "${OUT_DIR}/${SDK_NAME}.tar.gz" "$SDK_NAME"
echo "Created ${OUT_DIR}/${SDK_NAME}.tar.gz"
