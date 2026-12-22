add_rules("mode.debug", "mode.release")
add_rules("plugin.compile_commands.autoupdate", {outputdir = "build"})

set_languages("c++23")
set_warnings("all", "extra")

add_requires("fmt", "argparse", "libffi")

-- Core language library (lexer, parser, AST, VM/interpreter, etc.)
target("koda_core")
    set_kind("static")
    add_includedirs("include", {public = true})
    add_packages("fmt", "argparse", "libffi", {public = true})
    if is_plat("linux") then
        add_syslinks("dl")
    end
    add_files("src/**.cpp")
    remove_files("src/main.cpp")

-- CLI / REPL executable
target("koda")
    set_kind("binary")
    add_deps("koda_core")
    add_files("src/main.cpp")

-- Automated test suite (`xmake test`)
target("koda_tests")
    set_kind("binary")
    set_default(false)
    add_deps("koda_core")
    add_files("tests/**.cpp")
    add_tests("default")

-- Phase 10 C++ embedding host example (`xmake run koda_embed_example`)
target("koda_embed_example")
    set_kind("binary")
    set_default(false)
    add_deps("koda_core")
    add_files("examples/12_embedding_host.cpp")
