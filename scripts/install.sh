#!/usr/bin/env bash
set -euo pipefail

KODA_REPO="${KODA_REPO:-DCubix/koda-lang}"
INSTALL_PREFIX="${KODA_INSTALL_DIR:-$HOME/.local}"
REQUESTED_VERSION=""
INSTALL_SDK=0
MODE="install" # install | update | check | uninstall
FORCE=0

usage()
{
    cat <<EOF
Koda Installer & Updater

Usage: scripts/install.sh [options]

Options:
  --prefix <dir>     Install prefix (default: \$KODA_INSTALL_DIR or ~/.local)
  --version <tag>    Install a specific GitHub release tag (e.g. v0.1.0)
  --sdk              Also download and install the koda_core embedding SDK
  -u, --update       Check GitHub for the latest release and update if newer
  --check            Check whether an update is available (no changes made)
                     Exit codes: 0 = up to date, 2 = update available, 1 = error
  -f, --force        Reinstall even if already at the requested/latest version
  --uninstall        Remove installed Koda binary, metadata, and SDK files
  -h, --help         Show this help message

Environment:
  KODA_REPO          GitHub repository slug (default: DCubix/koda-lang)
  KODA_INSTALL_DIR   Default install prefix (default: ~/.local)
  GITHUB_TOKEN       Optional GitHub token for higher API rate limits
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --prefix)
            INSTALL_PREFIX="$2"
            shift 2
            ;;
        --version)
            REQUESTED_VERSION="$2"
            shift 2
            ;;
        --sdk)
            INSTALL_SDK=1
            shift
            ;;
        -u|--update)
            MODE="update"
            shift
            ;;
        --check)
            MODE="check"
            shift
            ;;
        -f|--force)
            FORCE=1
            shift
            ;;
        --uninstall)
            MODE="uninstall"
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            echo "Error: Unknown option '$1'" >&2
            usage >&2
            exit 1
            ;;
    esac
done

normalize_version()
{
    local v="$1"
    v="${v#v}"
    printf '%s' "$v"
}

detect_os()
{
    local uname_s
    uname_s="$(uname -s)"
    case "$uname_s" in
        Linux*)  echo "linux" ;;
        Darwin*) echo "macos" ;;
        *)
            echo "Error: Unsupported OS '$uname_s'. On Windows, download the .zip from GitHub Releases." >&2
            exit 1
            ;;
    esac
}

detect_arch()
{
    local uname_m
    uname_m="$(uname -m)"
    case "$uname_m" in
        x86_64|amd64)  echo "x86_64" ;;
        arm64|aarch64) echo "arm64" ;;
        *)
            echo "Error: Unsupported architecture '$uname_m'." >&2
            exit 1
            ;;
    esac
}

http_get()
{
    local url="$1"
    if command -v curl >/dev/null 2>&1; then
        if [[ -n "${GITHUB_TOKEN:-}" ]]; then
            curl -fsSL \
                -H "Authorization: Bearer ${GITHUB_TOKEN}" \
                -H "Accept: application/vnd.github+json" \
                "$url"
        else
            curl -fsSL -H "Accept: application/vnd.github+json" "$url"
        fi
    elif command -v wget >/dev/null 2>&1; then
        if [[ -n "${GITHUB_TOKEN:-}" ]]; then
            wget -qO- \
                --header="Authorization: Bearer ${GITHUB_TOKEN}" \
                --header="Accept: application/vnd.github+json" \
                "$url"
        else
            wget -qO- --header="Accept: application/vnd.github+json" "$url"
        fi
    else
        echo "Error: Neither 'curl' nor 'wget' is installed." >&2
        exit 1
    fi
}

http_download()
{
    local url="$1"
    local dest="$2"
    if command -v curl >/dev/null 2>&1; then
        if [[ -n "${GITHUB_TOKEN:-}" ]]; then
            curl -fsSL -H "Authorization: Bearer ${GITHUB_TOKEN}" "$url" -o "$dest"
        else
            curl -fsSL "$url" -o "$dest"
        fi
    elif command -v wget >/dev/null 2>&1; then
        if [[ -n "${GITHUB_TOKEN:-}" ]]; then
            wget -q --header="Authorization: Bearer ${GITHUB_TOKEN}" "$url" -O "$dest"
        else
            wget -q "$url" -O "$dest"
        fi
    else
        echo "Error: Neither 'curl' nor 'wget' is installed." >&2
        exit 1
    fi
}

get_latest_tag()
{
    local api_url="https://api.github.com/repos/${KODA_REPO}/releases/latest"
    local json
    if ! json="$(http_get "$api_url" 2>/dev/null)"; then
        echo "Error: Could not fetch latest release from https://github.com/${KODA_REPO}/releases" >&2
        exit 1
    fi
    local tag
    tag="$(printf '%s' "$json" \
        | grep -o '"tag_name"[[:space:]]*:[[:space:]]*"[^"]*"' \
        | head -n 1 \
        | sed 's/.*"tag_name"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/')"
    if [[ -z "$tag" ]]; then
        echo "Error: Failed to parse latest release tag from GitHub API response." >&2
        exit 1
    fi
    printf '%s' "$tag"
}

get_installed_version()
{
    local bin="${INSTALL_PREFIX}/bin/koda"
    local meta="${INSTALL_PREFIX}/share/koda/version"
    if [[ -x "$bin" ]]; then
        local out
        if out="$("$bin" --version 2>/dev/null)"; then
            out="$(printf '%s' "$out" | head -n 1 | tr -d '[:space:]')"
            if [[ -n "$out" ]]; then
                printf '%s' "$out"
                return 0
            fi
        fi
    fi
    if [[ -f "$meta" ]]; then
        head -n 1 "$meta" | tr -d '[:space:]'
        return 0
    fi
    return 1
}

verify_checksum()
{
    local archive_path="$1"
    local archive_name="$2"
    local sums_file="$3"

    local expected
    expected="$(grep -E "[[:space:]]${archive_name}\$" "$sums_file" | awk '{print $1}' | head -n 1 || true)"
    if [[ -z "$expected" ]]; then
        echo "Warning: No checksum entry found for ${archive_name}; skipping verification." >&2
        return 0
    fi

    local actual=""
    if command -v sha256sum >/dev/null 2>&1; then
        actual="$(sha256sum "$archive_path" | awk '{print $1}')"
    elif command -v shasum >/dev/null 2>&1; then
        actual="$(shasum -a 256 "$archive_path" | awk '{print $1}')"
    else
        echo "Warning: Neither 'sha256sum' nor 'shasum' found; skipping checksum verification." >&2
        return 0
    fi

    if [[ "$actual" != "$expected" ]]; then
        echo "Error: Checksum mismatch for ${archive_name}!" >&2
        echo "  expected: ${expected}" >&2
        echo "  actual:   ${actual}" >&2
        exit 1
    fi
    echo "Verified SHA-256 checksum for ${archive_name}."
}

print_path_hint()
{
    case ":${PATH}:" in
        *":${INSTALL_PREFIX}/bin:"*) ;;
        *)
            echo ""
            echo "Note: ${INSTALL_PREFIX}/bin is not in your PATH."
            echo "Add it by appending this line to your shell profile (~/.bashrc, ~/.zshrc, etc.):"
            echo "  export PATH=\"${INSTALL_PREFIX}/bin:\$PATH\""
            ;;
    esac
}

uninstall_koda()
{
    echo "Uninstalling Koda from ${INSTALL_PREFIX}..."
    rm -f "${INSTALL_PREFIX}/bin/koda"
    rm -rf "${INSTALL_PREFIX}/share/koda"
    rm -rf "${INSTALL_PREFIX}/include/koda"
    rm -rf "${INSTALL_PREFIX}/lib/cmake/Koda"
    rm -f "${INSTALL_PREFIX}/lib/libkoda_core.a"
    rm -f "${INSTALL_PREFIX}/lib/pkgconfig/koda_core.pc"
    echo "Done. (If you want to remove REPL history too: rm -f ~/.koda_history)"
}

if [[ "$MODE" == "uninstall" ]]; then
    uninstall_koda
    exit 0
fi

OS="$(detect_os)"
ARCH="$(detect_arch)"

TARGET_TAG="$REQUESTED_VERSION"
if [[ -z "$TARGET_TAG" ]]; then
    TARGET_TAG="$(get_latest_tag)"
fi
TARGET_VER="$(normalize_version "$TARGET_TAG")"
INSTALLED_VER="$(get_installed_version || true)"

if [[ "$MODE" == "check" ]]; then
    if [[ -z "$INSTALLED_VER" ]]; then
        echo "Koda is not installed in ${INSTALL_PREFIX} (latest release: ${TARGET_TAG})."
        exit 1
    fi
    if [[ "$(normalize_version "$INSTALLED_VER")" == "$TARGET_VER" ]]; then
        echo "Koda is up to date (v${TARGET_VER})."
        exit 0
    fi
    echo "Update available: v$(normalize_version "$INSTALLED_VER") -> ${TARGET_TAG}"
    exit 2
fi

# Preserve SDK installation during updates if already installed
if [[ "$MODE" == "update" && "$INSTALL_SDK" -eq 0 ]]; then
    if [[ -f "${INSTALL_PREFIX}/share/koda/sdk_installed" || -f "${INSTALL_PREFIX}/lib/libkoda_core.a" ]]; then
        INSTALL_SDK=1
    fi
fi

if [[ "$FORCE" -eq 0 && -n "$INSTALLED_VER" && "$(normalize_version "$INSTALLED_VER")" == "$TARGET_VER" ]]; then
    if [[ "$MODE" == "update" || -z "$REQUESTED_VERSION" ]]; then
        if [[ "$INSTALL_SDK" -eq 0 || -f "${INSTALL_PREFIX}/lib/libkoda_core.a" ]]; then
            echo "Koda v${TARGET_VER} is already installed in ${INSTALL_PREFIX}."
            exit 0
        fi
    fi
fi

BASE_URL="https://github.com/${KODA_REPO}/releases/download/${TARGET_TAG}"
CLI_ARCHIVE="koda-${OS}-${ARCH}.tar.gz"
SDK_ARCHIVE="koda-sdk-${OS}-${ARCH}.tar.gz"

TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT

SUMS_FILE="${TMP_DIR}/SHA256SUMS.txt"
HAS_SUMS=0
if http_download "${BASE_URL}/SHA256SUMS.txt" "$SUMS_FILE" 2>/dev/null; then
    HAS_SUMS=1
fi

echo "Downloading ${CLI_ARCHIVE} (${TARGET_TAG})..."
http_download "${BASE_URL}/${CLI_ARCHIVE}" "${TMP_DIR}/${CLI_ARCHIVE}"
if [[ "$HAS_SUMS" -eq 1 ]]; then
    verify_checksum "${TMP_DIR}/${CLI_ARCHIVE}" "$CLI_ARCHIVE" "$SUMS_FILE"
fi

if [[ "$INSTALL_SDK" -eq 1 ]]; then
    echo "Downloading ${SDK_ARCHIVE} (${TARGET_TAG})..."
    http_download "${BASE_URL}/${SDK_ARCHIVE}" "${TMP_DIR}/${SDK_ARCHIVE}"
    if [[ "$HAS_SUMS" -eq 1 ]]; then
        verify_checksum "${TMP_DIR}/${SDK_ARCHIVE}" "$SDK_ARCHIVE" "$SUMS_FILE"
    fi
fi

# Extract and install CLI atomically
tar -xzf "${TMP_DIR}/${CLI_ARCHIVE}" -C "$TMP_DIR"
CLI_ROOT="${TMP_DIR}/koda-${OS}-${ARCH}"
if [[ ! -f "${CLI_ROOT}/bin/koda" ]]; then
    echo "Error: Archive ${CLI_ARCHIVE} is missing bin/koda." >&2
    exit 1
fi

mkdir -p "${INSTALL_PREFIX}/bin" "${INSTALL_PREFIX}/share/koda"
cp "${CLI_ROOT}/bin/koda" "${INSTALL_PREFIX}/bin/koda.new"
chmod +x "${INSTALL_PREFIX}/bin/koda.new"
mv -f "${INSTALL_PREFIX}/bin/koda.new" "${INSTALL_PREFIX}/bin/koda"
printf '%s\n' "$TARGET_VER" > "${INSTALL_PREFIX}/share/koda/version"

# Extract and install embedding SDK if requested
if [[ "$INSTALL_SDK" -eq 1 ]]; then
    tar -xzf "${TMP_DIR}/${SDK_ARCHIVE}" -C "$TMP_DIR"
    SDK_ROOT="${TMP_DIR}/koda-sdk-${OS}-${ARCH}"
    mkdir -p \
        "${INSTALL_PREFIX}/include" \
        "${INSTALL_PREFIX}/lib/pkgconfig" \
        "${INSTALL_PREFIX}/lib/cmake/Koda"

    rm -rf "${INSTALL_PREFIX}/include/koda"
    cp -R "${SDK_ROOT}/include/koda" "${INSTALL_PREFIX}/include/koda"
    if [[ -d "${SDK_ROOT}/include/fmt" && ! -d "${INSTALL_PREFIX}/include/fmt" ]]; then
        cp -R "${SDK_ROOT}/include/fmt" "${INSTALL_PREFIX}/include/fmt"
    fi

    cp "${SDK_ROOT}/lib/libkoda_core.a" "${INSTALL_PREFIX}/lib/libkoda_core.a"
    if [[ -f "${SDK_ROOT}/lib/libfmt.a" ]]; then
        cp "${SDK_ROOT}/lib/libfmt.a" "${INSTALL_PREFIX}/lib/libfmt.a"
    fi
    if [[ -f "${SDK_ROOT}/lib/libffi.a" ]]; then
        cp "${SDK_ROOT}/lib/libffi.a" "${INSTALL_PREFIX}/lib/libffi.a"
    fi

    # Rewrite pkg-config prefix to match install prefix
    cat > "${INSTALL_PREFIX}/lib/pkgconfig/koda_core.pc" <<EOF
prefix=${INSTALL_PREFIX}
includedir=\${prefix}/include
libdir=\${prefix}/lib

Name: koda_core
Description: Koda scripting language embedding library
Version: ${TARGET_VER}
Cflags: -I\${includedir} -DKODA_VERSION="${TARGET_VER}"
Libs: -L\${libdir} -lkoda_core -lfmt -lffi$([[ "$OS" == "linux" ]] && printf ' -ldl')
EOF

    cat > "${INSTALL_PREFIX}/lib/cmake/Koda/KodaConfig.cmake" <<'EOF'
if(NOT TARGET Koda::koda_core)
    get_filename_component(_KODA_PREFIX "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)

    add_library(Koda::koda_core STATIC IMPORTED)
    set_target_properties(Koda::koda_core PROPERTIES
        IMPORTED_LOCATION "${_KODA_PREFIX}/lib/libkoda_core.a"
        INTERFACE_INCLUDE_DIRECTORIES "${_KODA_PREFIX}/include"
        INTERFACE_COMPILE_FEATURES "cxx_std_23"
    )

    set(_KODA_LINK_LIBS "")
    if(EXISTS "${_KODA_PREFIX}/lib/libfmt.a")
        add_library(Koda::fmt STATIC IMPORTED)
        set_target_properties(Koda::fmt PROPERTIES
            IMPORTED_LOCATION "${_KODA_PREFIX}/lib/libfmt.a"
        )
        list(APPEND _KODA_LINK_LIBS Koda::fmt)
    else()
        list(APPEND _KODA_LINK_LIBS fmt)
    endif()

    if(EXISTS "${_KODA_PREFIX}/lib/libffi.a")
        add_library(Koda::ffi STATIC IMPORTED)
        set_target_properties(Koda::ffi PROPERTIES
            IMPORTED_LOCATION "${_KODA_PREFIX}/lib/libffi.a"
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
    unset(_KODA_PREFIX)
endif()
EOF

    touch "${INSTALL_PREFIX}/share/koda/sdk_installed"
fi

if [[ -n "$INSTALLED_VER" && "$(normalize_version "$INSTALLED_VER")" != "$TARGET_VER" ]]; then
    echo "Updated Koda from v$(normalize_version "$INSTALLED_VER") to v${TARGET_VER} in ${INSTALL_PREFIX}."
else
    echo "Installed Koda v${TARGET_VER} to ${INSTALL_PREFIX}/bin/koda."
fi

if [[ "$INSTALL_SDK" -eq 1 ]]; then
    echo "Installed Koda embedding SDK to ${INSTALL_PREFIX}/{include,lib}."
fi

print_path_hint
