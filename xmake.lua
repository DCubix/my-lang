add_rules("mode.debug", "mode.release")
add_rules("plugin.compile_commands.autoupdate", {outputdir = "build"})

set_languages("c++23")
set_warnings("all", "extra")

add_requires("fmt", "argparse")

-- Core language library (lexer, parser, AST, VM/interpreter, etc.)
target("lang_core")
    set_kind("static")
    add_includedirs("include", {public = true})
    add_packages("fmt", "argparse", {public = true})
    add_files("src/**.cpp")
    remove_files("src/main.cpp")

-- CLI / REPL executable
target("lang")
    set_kind("binary")
    add_deps("lang_core")
    add_files("src/main.cpp")

-- Automated test suite (`xmake test`)
target("lang_tests")
    set_kind("binary")
    set_default(false)
    add_deps("lang_core")
    add_files("tests/**.cpp")
    add_tests("default")
