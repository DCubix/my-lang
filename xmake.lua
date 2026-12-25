add_rules("mode.debug", "mode.release")
add_rules("plugin.compile_commands.autoupdate", {outputdir = "build"})

set_languages("c++23")
set_warnings("all", "extra")
set_encodings("utf-8")

option("static_deps")
    set_default(false)
    set_showmenu(true)
    set_description("Build fmt and libffi statically for portable releases")
option_end()

option("koda_version")
    set_default("0.1.0")
    set_showmenu(true)
    set_description("Version string baked into koda_core and koda CLI")
option_end()

if has_config("static_deps") then
    add_requires("fmt", {system = false, configs = {shared = false}})
    add_requires("libffi", {system = false, configs = {shared = false}})
    add_requires("argparse")
    add_requires("libcurl", {system = false, configs = {shared = false}})
else
    add_requires("fmt", "argparse", "libffi", "libcurl")
end

-- Core language library (lexer, parser, AST, VM/interpreter, etc.)
target("koda_core")
    set_kind("static")
    add_includedirs("include", {public = true})
    add_headerfiles("include/(koda/*.hpp)")
    add_packages("fmt", "libffi", "libcurl", {public = true})
    if is_plat("linux") then
        add_syslinks("dl")
    end
    if is_plat("windows") then
        add_defines("NOMINMAX", "WIN32_LEAN_AND_MEAN", "_CRT_SECURE_NO_WARNINGS", {public = true})
        add_syslinks("ws2_32")
    end
    on_load(function (target)
        local ver = get_config("koda_version") or "0.1.0"
        target:add("defines", 'KODA_VERSION="' .. ver .. '"', {public = true})
    end)
    add_files("src/**.cpp")
    remove_files("src/main.cpp", "src/repl.cpp")

-- CLI / REPL executable
target("koda")
    set_kind("binary")
    add_deps("koda_core")
    add_packages("argparse")
    add_files("src/main.cpp", "src/repl.cpp")

-- Automated test suite (`xmake test`)
target("koda_tests")
    set_kind("binary")
    set_default(false)
    add_deps("koda_core")
    add_includedirs("src")
    add_files("tests/**.cpp", "src/repl.cpp")
    add_tests("default")

-- Phase 10 C++ embedding host example (`xmake run koda_embed_example`)
target("koda_embed_example")
    set_kind("binary")
    set_default(false)
    add_deps("koda_core")
    add_files("examples/12_embedding_host.cpp")
