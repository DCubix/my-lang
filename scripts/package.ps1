param(
    [Parameter(Mandatory = $false)]
    [string]$Arch = "x86_64",

    [Parameter(Mandatory = $false)]
    [string]$Version = "0.1.0",

    [Parameter(Mandatory = $false)]
    [string]$OutDir = "dist"
)

$ErrorActionPreference = "Stop"

function Strip-Ansi([string]$Text) {
    return $Text -replace "\x1b\[[0-9;]*m", ""
}

function Get-TargetFile([string]$Target) {
    $output = xmake show -t $Target 2>$null
    foreach ($line in $output) {
        $clean = Strip-Ansi $line
        if ($clean -match "^\s*targetfile:\s*(.+)$") {
            return $Matches[1].Trim()
        }
    }
    return ""
}

function Get-SectionPaths([string]$Target, [string]$Section) {
    $output = xmake show -t $Target 2>$null
    $inSection = $false
    $paths = @()
    foreach ($line in $output) {
        $clean = Strip-Ansi $line
        if ($clean -match "^\s*${Section}:\s*$") {
            $inSection = $true
            continue
        }
        if ($inSection) {
            if ($clean -match "^\s*->\s*(.+?)\s*(->.*)?$") {
                $paths += $Matches[1].Trim()
            } else {
                $inSection = $false
            }
        }
    }
    return $paths
}

$KodaBin = Get-TargetFile "koda"
$KodaLib = Get-TargetFile "koda_core"

if (-not $KodaBin -or -not (Test-Path $KodaBin)) {
    $found = Get-ChildItem -Path build -Recurse -Filter "koda.exe" | Where-Object { $_.FullName -match "release" } | Select-Object -First 1
    if ($found) { $KodaBin = $found.FullName }
}
if (-not $KodaLib -or -not (Test-Path $KodaLib)) {
    $found = Get-ChildItem -Path build -Recurse -Filter "koda_core.lib" | Where-Object { $_.FullName -match "release" } | Select-Object -First 1
    if ($found) { $KodaLib = $found.FullName }
}

if (-not $KodaBin -or -not (Test-Path $KodaBin)) {
    throw "Could not locate built koda.exe binary. Run 'xmake build' first."
}
if (-not $KodaLib -or -not (Test-Path $KodaLib)) {
    throw "Could not locate built koda_core.lib library. Run 'xmake build koda_core' first."
}

New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$StageRoot = Join-Path ([System.IO.Path]::GetTempPath()) ("koda-pkg-" + [System.Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Force -Path $StageRoot | Out-Null

try {
    # 1. CLI Binary Archive
    $CliName = "koda-windows-$Arch"
    $CliStage = Join-Path $StageRoot $CliName
    New-Item -ItemType Directory -Force -Path (Join-Path $CliStage "bin") | Out-Null
    Copy-Item $KodaBin (Join-Path $CliStage "bin\koda.exe")
    Copy-Item "README.md" (Join-Path $CliStage "README.md")
    Set-Content -Path (Join-Path $CliStage "VERSION") -Value $Version

    $CliZip = Join-Path $OutDir "$CliName.zip"
    if (Test-Path $CliZip) { Remove-Item -Force $CliZip }
    Compress-Archive -Path $CliStage -DestinationPath $CliZip
    Write-Host "Created $CliZip"

    # 2. Embedding SDK Archive
    $SdkName = "koda-sdk-windows-$Arch"
    $SdkStage = Join-Path $StageRoot $SdkName
    New-Item -ItemType Directory -Force -Path (Join-Path $SdkStage "include\koda") | Out-Null
    New-Item -ItemType Directory -Force -Path (Join-Path $SdkStage "lib") | Out-Null
    New-Item -ItemType Directory -Force -Path (Join-Path $SdkStage "cmake") | Out-Null
    New-Item -ItemType Directory -Force -Path (Join-Path $SdkStage "examples") | Out-Null

    Copy-Item "include\koda\*.hpp" (Join-Path $SdkStage "include\koda\")
    Copy-Item $KodaLib (Join-Path $SdkStage "lib\koda_core.lib")
    Copy-Item "examples\12_embedding_host.cpp" (Join-Path $SdkStage "examples\12_embedding_host.cpp")
    Set-Content -Path (Join-Path $SdkStage "VERSION") -Value $Version

    $SysIncludes = Get-SectionPaths "koda_core" "sysincludedirs"
    foreach ($inc in $SysIncludes) {
        $fmtDir = Join-Path $inc "fmt"
        if (Test-Path $fmtDir) {
            Copy-Item -Recurse $fmtDir (Join-Path $SdkStage "include\fmt")
            break
        }
    }

    $LinkDirs = Get-SectionPaths "koda_core" "linkdirs"
    $bundledFmt = $false
    $bundledFfi = $false
    foreach ($ld in $LinkDirs) {
        if (-not $bundledFmt) {
            $fmtLib = Join-Path $ld "fmt.lib"
            if (Test-Path $fmtLib) {
                Copy-Item $fmtLib (Join-Path $SdkStage "lib\fmt.lib")
                $bundledFmt = $true
            }
        }
        if (-not $bundledFfi) {
            foreach ($cand in @("ffi.lib", "libffi.lib")) {
                $ffiLib = Join-Path $ld $cand
                if (Test-Path $ffiLib) {
                    Copy-Item $ffiLib (Join-Path $SdkStage "lib\ffi.lib")
                    $bundledFfi = $true
                    break
                }
            }
        }
    }

    @'
if(NOT TARGET Koda::koda_core)
    get_filename_component(_KODA_SDK_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

    add_library(Koda::koda_core STATIC IMPORTED)
    set_target_properties(Koda::koda_core PROPERTIES
        IMPORTED_LOCATION "${_KODA_SDK_ROOT}/lib/koda_core.lib"
        INTERFACE_INCLUDE_DIRECTORIES "${_KODA_SDK_ROOT}/include"
        INTERFACE_COMPILE_FEATURES "cxx_std_23"
        INTERFACE_COMPILE_OPTIONS "$<$<CXX_COMPILER_ID:MSVC>:/utf-8>"
    )

    set(_KODA_LINK_LIBS "")
    if(EXISTS "${_KODA_SDK_ROOT}/lib/fmt.lib")
        add_library(Koda::fmt STATIC IMPORTED)
        set_target_properties(Koda::fmt PROPERTIES
            IMPORTED_LOCATION "${_KODA_SDK_ROOT}/lib/fmt.lib"
        )
        list(APPEND _KODA_LINK_LIBS Koda::fmt)
    else()
        list(APPEND _KODA_LINK_LIBS fmt)
    endif()

    if(EXISTS "${_KODA_SDK_ROOT}/lib/ffi.lib")
        add_library(Koda::ffi STATIC IMPORTED)
        set_target_properties(Koda::ffi PROPERTIES
            IMPORTED_LOCATION "${_KODA_SDK_ROOT}/lib/ffi.lib"
        )
        list(APPEND _KODA_LINK_LIBS Koda::ffi)
    else()
        list(APPEND _KODA_LINK_LIBS ffi)
    endif()

    set_property(TARGET Koda::koda_core PROPERTY
        INTERFACE_LINK_LIBRARIES "${_KODA_LINK_LIBS}"
    )

    unset(_KODA_LINK_LIBS)
    unset(_KODA_SDK_ROOT)
endif()
'@ | Set-Content -Path (Join-Path $SdkStage "cmake\KodaConfig.cmake")

    @"
# Koda Embedding SDK v$Version (windows/$Arch)

Prebuilt static library (``koda_core.lib``) and C++23 headers for embedding Koda in Windows host applications.

## CMake

``````cmake
list(APPEND CMAKE_PREFIX_PATH "C:/path/to/koda-sdk/cmake")
find_package(Koda REQUIRED)
add_executable(host main.cpp)
target_link_libraries(host PRIVATE Koda::koda_core)
``````
"@ | Set-Content -Path (Join-Path $SdkStage "README.md")

    $SdkZip = Join-Path $OutDir "$SdkName.zip"
    if (Test-Path $SdkZip) { Remove-Item -Force $SdkZip }
    Compress-Archive -Path $SdkStage -DestinationPath $SdkZip
    Write-Host "Created $SdkZip"
} finally {
    Remove-Item -Recurse -Force $StageRoot -ErrorAction SilentlyContinue
}
