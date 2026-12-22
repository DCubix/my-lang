#!/usr/bin/env -S uv run --script
# /// script
# requires-python = ">=3.11"
# dependencies = ["libclang"]
# ///
"""Generate a Koda FFI binding module (.koda) from a C header (.h) using libclang."""

from __future__ import annotations

import argparse
import os
import re
import shutil
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Optional

from clang import cindex

KODA_KEYWORDS = frozenset(
    {
        "let",
        "const",
        "fn",
        "return",
        "if",
        "else",
        "for",
        "in",
        "break",
        "continue",
        "struct",
        "import",
        "true",
        "false",
        "nil",
        "catch",
    }
)

INT_LITERAL_RE = re.compile(
    r"^(?:0[xX][0-9a-fA-F]+|0[bB][01]+|0[0-7]*|[1-9][0-9]*)[uUlL]*$"
)
FLOAT_LITERAL_RE = re.compile(
    r"^(?:[0-9]+\.[0-9]*|\.[0-9]+|[0-9]+(?:[eE][+-]?[0-9]+))(?:[eE][+-]?[0-9]+)?[fFlL]*$"
)


@dataclass
class BoundStruct:
    usr: str
    c_name: str
    koda_name: str
    fields: list[tuple[str, str, bool]]  # (field_name, type_expr, is_struct_ref)


@dataclass
class BoundFunc:
    c_name: str
    koda_name: str
    ret_expr: str  # Koda expression: '"f64"' or 'Vector2'
    arg_exprs: list[str]


@dataclass
class BoundConst:
    c_name: str
    koda_name: str
    koda_expr: str


@dataclass
class SkippedItem:
    name: str
    reason: str


def sanitize_koda_ident(name: str) -> str:
    if name in KODA_KEYWORDS:
        return f"{name}_"
    return name


def koda_string_literal(value: str) -> str:
    escaped = (
        value.replace("\\", "\\\\")
        .replace('"', '\\"')
        .replace("\n", "\\n")
        .replace("\r", "\\r")
        .replace("\t", "\\t")
    )
    return f'"{escaped}"'


def map_type(
    clang_type: cindex.Type,
    *,
    is_return: bool = False,
    struct_koda_names: Optional[dict[str, str]] = None,
) -> Optional[tuple[str, bool]]:
    """Map a libclang Type to (koda_type_or_ident, is_struct_ref).

    When is_struct_ref is False, the first element is a primitive FFI type name
    (e.g. 'f64', 'cstr', 'ptr') that should be emitted as a string literal.
    When is_struct_ref is True, the first element is the Koda identifier of an
    emitted ffi.struct_type(...) binding (e.g. 'Vector2').
    """
    t = clang_type.get_canonical()
    kind = t.kind

    if kind == cindex.TypeKind.VOID:
        return ("void", False) if is_return else None
    if kind == cindex.TypeKind.BOOL:
        return ("bool", False)
    if kind in (cindex.TypeKind.CHAR_S, cindex.TypeKind.SCHAR):
        return ("i8", False)
    if kind in (cindex.TypeKind.CHAR_U, cindex.TypeKind.UCHAR):
        return ("u8", False)
    if kind == cindex.TypeKind.SHORT:
        return ("i16", False)
    if kind == cindex.TypeKind.USHORT:
        return ("u16", False)
    if kind == cindex.TypeKind.INT:
        return ("i32", False)
    if kind == cindex.TypeKind.UINT:
        return ("u32", False)
    if kind in (cindex.TypeKind.LONG, cindex.TypeKind.LONGLONG):
        size = t.get_size()
        if size == 4:
            return ("i32", False)
        if size == 8:
            return ("i64", False)
        return None
    if kind in (cindex.TypeKind.ULONG, cindex.TypeKind.ULONGLONG):
        size = t.get_size()
        if size == 4:
            return ("u32", False)
        if size == 8:
            return ("u64", False)
        return None
    if kind == cindex.TypeKind.FLOAT:
        return ("f32", False)
    if kind == cindex.TypeKind.DOUBLE:
        return ("f64", False)
    if kind == cindex.TypeKind.ENUM:
        size = t.get_size()
        if size == 1:
            return ("i8", False)
        if size == 2:
            return ("i16", False)
        if size == 8:
            return ("i64", False)
        return ("i32", False)
    if kind == cindex.TypeKind.POINTER:
        pointee = t.get_pointee()
        canon_pointee = pointee.get_canonical()
        if (
            canon_pointee.kind in (cindex.TypeKind.CHAR_S, cindex.TypeKind.CHAR_U)
            and pointee.is_const_qualified()
        ):
            return ("cstr", False)
        return ("ptr", False)
    if kind in (cindex.TypeKind.CONSTANTARRAY, cindex.TypeKind.INCOMPLETEARRAY):
        if is_return:
            return None
        elem = t.element_type
        canon_elem = elem.get_canonical()
        if (
            canon_elem.kind in (cindex.TypeKind.CHAR_S, cindex.TypeKind.CHAR_U)
            and elem.is_const_qualified()
        ):
            return ("cstr", False)
        return ("ptr", False)
    if kind == cindex.TypeKind.RECORD and struct_koda_names is not None:
        decl = t.get_declaration()
        usr = decl.get_usr()
        if usr in struct_koda_names:
            return (struct_koda_names[usr], True)

    return None


def format_type_expr(mapped: tuple[str, bool]) -> str:
    name, is_struct = mapped
    return name if is_struct else koda_string_literal(name)


def parse_macro_constant(cursor: cindex.Cursor) -> Optional[str]:
    """Try to parse an object-like #define into a Koda literal expression."""
    tokens = list(cursor.get_tokens())
    if len(tokens) < 2:
        return None  # Include guard or empty #define

    name_tok = tokens[0]
    rest = tokens[1:]

    # Detect function-like macro: '(' immediately adjacent to macro name
    if (
        rest[0].spelling == "("
        and rest[0].location.line == name_tok.location.line
        and rest[0].location.column
        == name_tok.location.column + len(name_tok.spelling)
    ):
        return None

    # Strip matching outer parentheses: e.g., (-1), (0xFF), ("abc")
    while len(rest) >= 2 and rest[0].spelling == "(" and rest[-1].spelling == ")":
        depth = 0
        wraps_all = True
        for idx, tok in enumerate(rest):
            if tok.spelling == "(":
                depth += 1
            elif tok.spelling == ")":
                depth -= 1
                if depth == 0 and idx < len(rest) - 1:
                    wraps_all = False
                    break
        if wraps_all and depth == 0:
            rest = rest[1:-1]
        else:
            break

    if not rest:
        return None

    # Single string literal: "hello"
    if len(rest) == 1 and rest[0].kind == cindex.TokenKind.LITERAL:
        lit = rest[0].spelling
        if len(lit) >= 2 and lit[0] == '"' and lit[-1] == '"':
            return lit

    # Optional unary sign + single numeric literal
    sign = ""
    if len(rest) == 2 and rest[0].spelling in ("+", "-"):
        sign = "-" if rest[0].spelling == "-" else ""
        num_tok = rest[1]
    elif len(rest) == 1:
        num_tok = rest[0]
    else:
        return None

    if num_tok.kind != cindex.TokenKind.LITERAL:
        return None

    raw = num_tok.spelling
    if INT_LITERAL_RE.match(raw):
        cleaned = raw.rstrip("uUlL")
        try:
            val = int(cleaned, 0)
        except ValueError:
            return None
        return f"{sign}{val}"

    if FLOAT_LITERAL_RE.match(raw):
        cleaned = raw.rstrip("fFlL")
        try:
            val = float(cleaned)
        except ValueError:
            return None
        return f"{sign}{repr(val)}"

    return None


def make_koda_name(c_name: str, prefix: str, strip_prefix: bool) -> str:
    name = c_name
    if strip_prefix and prefix and name.startswith(prefix):
        stripped = name[len(prefix) :]
        if stripped and (stripped[0].isalpha() or stripped[0] == "_"):
            name = stripped
    return sanitize_koda_ident(name)


def is_in_target_header(cursor: cindex.Cursor, target_real: str) -> bool:
    if not cursor.location.file:
        return False
    return os.path.realpath(cursor.location.file.name) == target_real


def detect_compiler_args() -> list[str]:
    """Locate host C compiler builtin/SDK headers across Linux, macOS, and Windows."""
    args: list[str] = []

    if shutil.which("clang"):
        res = subprocess.run(
            ["clang", "-print-resource-dir"],
            capture_output=True,
            text=True,
            check=False,
        )
        resource_dir = res.stdout.strip()
        if res.returncode == 0 and resource_dir and os.path.isdir(resource_dir):
            args.append(f"-resource-dir={resource_dir}")
    elif shutil.which("gcc"):
        res = subprocess.run(
            ["gcc", "-print-file-name=include"],
            capture_output=True,
            text=True,
            check=False,
        )
        inc_dir = res.stdout.strip()
        if res.returncode == 0 and inc_dir and os.path.isdir(inc_dir):
            args.extend(["-isystem", inc_dir])

    # macOS: attach the active Xcode/CLT SDK sysroot so standard C headers resolve
    if sys.platform == "darwin" and shutil.which("xcrun"):
        res = subprocess.run(
            ["xcrun", "--show-sdk-path"],
            capture_output=True,
            text=True,
            check=False,
        )
        sdk_path = res.stdout.strip()
        if res.returncode == 0 and sdk_path and os.path.isdir(sdk_path):
            args.extend(["-isysroot", sdk_path])

    # Windows (MSVC Developer Prompt): forward INCLUDE directories if present
    if sys.platform == "win32":
        msvc_inc = os.environ.get("INCLUDE", "")
        for inc_dir in msvc_inc.split(";"):
            inc_dir = inc_dir.strip()
            if inc_dir and os.path.isdir(inc_dir):
                args.extend(["-isystem", inc_dir])

    return args


def resolve_platform_libs(
    lib: str,
    lib_linux: Optional[str],
    lib_macos: Optional[str],
    lib_windows: Optional[str],
) -> tuple[str, Optional[tuple[str, str, str]]]:
    """Return (single_path, None) for explicit paths or ('', (linux, macos, windows)) for cross-platform libs."""
    has_override = any(x is not None for x in (lib_linux, lib_macos, lib_windows))
    is_path = "/" in lib or "\\" in lib
    has_ext = lib.endswith((".so", ".dylib", ".dll")) or ".so." in lib

    if is_path and not has_override:
        return (lib, None)

    # Derive bare library stem (e.g. 'libraylib.so' -> 'raylib', 'raylib' -> 'raylib')
    stem = lib
    if has_ext:
        if ".so." in stem:
            stem = stem.split(".so.", 1)[0]
        elif stem.endswith(".so"):
            stem = stem[:-3]
        elif stem.endswith(".dylib"):
            stem = stem[:-6]
        elif stem.endswith(".dll"):
            stem = stem[:-4]
        if stem.startswith("lib"):
            stem = stem[3:]

    linux_name = lib_linux or (lib if (has_ext and (".so" in lib)) else f"lib{stem}.so")
    macos_name = lib_macos or (lib if (has_ext and lib.endswith(".dylib")) else f"lib{stem}.dylib")
    windows_name = lib_windows or (lib if (has_ext and lib.endswith(".dll")) else f"{stem}.dll")

    return ("", (linux_name, macos_name, windows_name))


def collect_structs(
    tu: cindex.TranslationUnit,
    target_real: str,
    prefix: str,
    strip_prefix: bool,
) -> tuple[list[BoundStruct], dict[str, str], list[SkippedItem]]:
    """Collect C struct definitions in topological order."""
    # Map struct USR -> preferred typedef name (e.g. 'Vector2' for 'typedef struct Vector2 { ... } Vector2;')
    typedef_names: dict[str, str] = {}
    raw_structs: dict[str, cindex.Cursor] = {}

    for cursor in tu.cursor.get_children():
        if not is_in_target_header(cursor, target_real):
            continue
        if cursor.kind == cindex.CursorKind.TYPEDEF_DECL:
            underlying = cursor.underlying_typedef_type.get_canonical()
            if underlying.kind == cindex.TypeKind.RECORD:
                decl = underlying.get_declaration()
                if decl.kind == cindex.CursorKind.STRUCT_DECL and decl.is_definition():
                    usr = decl.get_usr()
                    if usr and usr not in typedef_names and cursor.spelling:
                        typedef_names[usr] = cursor.spelling
        elif cursor.kind == cindex.CursorKind.STRUCT_DECL and cursor.is_definition():
            usr = cursor.get_usr()
            if usr:
                raw_structs[usr] = cursor

    # Fixed-point resolution: resolve structs whose fields are all primitives or already-resolved structs
    resolved_order: list[BoundStruct] = []
    struct_koda_names: dict[str, str] = {}
    used_koda_names: set[str] = set()
    unresolved: dict[str, cindex.Cursor] = dict(raw_structs)

    changed = True
    while changed:
        changed = False
        for usr in list(unresolved.keys()):
            cursor = unresolved[usr]
            c_name = typedef_names.get(usr) or cursor.spelling
            if not c_name:
                del unresolved[usr]
                continue

            field_cursors = [
                c
                for c in cursor.get_children()
                if c.kind == cindex.CursorKind.FIELD_DECL
            ]
            if not field_cursors:
                del unresolved[usr]
                continue

            fields: list[tuple[str, str, bool]] = []
            can_resolve = True
            has_bitfield_or_array = False
            for fc in field_cursors:
                if fc.is_bitfield():
                    has_bitfield_or_array = True
                    can_resolve = False
                    break
                fc_canon = fc.type.get_canonical()
                if fc_canon.kind in (
                    cindex.TypeKind.CONSTANTARRAY,
                    cindex.TypeKind.INCOMPLETEARRAY,
                ):
                    has_bitfield_or_array = True
                    can_resolve = False
                    break
                mapped = map_type(
                    fc.type, is_return=False, struct_koda_names=struct_koda_names
                )
                if mapped is None:
                    can_resolve = False
                    break
                fields.append((fc.spelling, mapped[0], mapped[1]))

            if can_resolve:
                koda_name = make_koda_name(c_name, prefix, strip_prefix)
                if koda_name in used_koda_names:
                    koda_name = f"{koda_name}_t"
                used_koda_names.add(koda_name)
                struct_koda_names[usr] = koda_name
                resolved_order.append(
                    BoundStruct(
                        usr=usr,
                        c_name=c_name,
                        koda_name=koda_name,
                        fields=fields,
                    )
                )
                del unresolved[usr]
                changed = True
            elif has_bitfield_or_array:
                del unresolved[usr]

    return resolved_order, struct_koda_names, []


def parse_header(
    header_path: str,
    includes: list[str],
    defines: list[str],
    prefix: str,
    strip_prefix: bool,
) -> tuple[list[BoundConst], list[BoundStruct], list[BoundFunc], list[SkippedItem]]:
    target_real = os.path.realpath(header_path)

    clang_args = ["-x", "c", *detect_compiler_args()]
    for inc in includes:
        clang_args.append(f"-I{inc}")
    for d in defines:
        clang_args.append(f"-D{d}")

    index = cindex.Index.create()
    tu = index.parse(
        header_path,
        args=clang_args,
        options=cindex.TranslationUnit.PARSE_DETAILED_PROCESSING_RECORD,
    )

    for diag in tu.diagnostics:
        if diag.severity >= cindex.Diagnostic.Error:
            print(f"[clang error] {diag}", file=sys.stderr)

    structs, struct_koda_names, struct_skipped = collect_structs(
        tu, target_real, prefix, strip_prefix
    )

    consts: list[BoundConst] = []
    funcs: list[BoundFunc] = []
    skipped: list[SkippedItem] = list(struct_skipped)

    seen_consts: set[str] = set()
    seen_funcs: set[str] = set()

    for cursor in tu.cursor.get_children():
        if not is_in_target_header(cursor, target_real):
            continue

        kind = cursor.kind

        if kind == cindex.CursorKind.MACRO_DEFINITION:
            name = cursor.spelling
            if not name or name.startswith("_"):
                continue
            if prefix and not name.startswith(prefix):
                continue
            if name in seen_consts:
                continue
            expr = parse_macro_constant(cursor)
            if expr is not None:
                seen_consts.add(name)
                consts.append(
                    BoundConst(
                        c_name=name,
                        koda_name=make_koda_name(name, prefix, strip_prefix),
                        koda_expr=expr,
                    )
                )

        elif kind == cindex.CursorKind.ENUM_DECL:
            for child in cursor.get_children():
                if child.kind != cindex.CursorKind.ENUM_CONSTANT_DECL:
                    continue
                name = child.spelling
                if not name or (prefix and not name.startswith(prefix)):
                    continue
                if name in seen_consts:
                    continue
                seen_consts.add(name)
                consts.append(
                    BoundConst(
                        c_name=name,
                        koda_name=make_koda_name(name, prefix, strip_prefix),
                        koda_expr=str(child.enum_value),
                    )
                )

        elif kind == cindex.CursorKind.FUNCTION_DECL:
            name = cursor.spelling
            if not name or (prefix and not name.startswith(prefix)):
                continue
            if name in seen_funcs:
                continue
            seen_funcs.add(name)

            if cursor.type.is_function_variadic():
                skipped.append(SkippedItem(name, "variadic function"))
                continue

            ret_mapped = map_type(
                cursor.result_type,
                is_return=True,
                struct_koda_names=struct_koda_names,
            )
            if ret_mapped is None:
                skipped.append(
                    SkippedItem(
                        name, f"unsupported return type '{cursor.result_type.spelling}'"
                    )
                )
                continue

            arg_exprs: list[str] = []
            unsupported_arg: Optional[str] = None
            for arg in cursor.get_arguments():
                arg_mapped = map_type(
                    arg.type,
                    is_return=False,
                    struct_koda_names=struct_koda_names,
                )
                if arg_mapped is None:
                    unsupported_arg = arg.type.spelling
                    break
                arg_exprs.append(format_type_expr(arg_mapped))

            if unsupported_arg is not None:
                skipped.append(
                    SkippedItem(name, f"unsupported parameter type '{unsupported_arg}'")
                )
                continue

            funcs.append(
                BoundFunc(
                    c_name=name,
                    koda_name=make_koda_name(name, prefix, strip_prefix),
                    ret_expr=format_type_expr(ret_mapped),
                    arg_exprs=arg_exprs,
                )
            )

    return consts, structs, funcs, skipped


def emit_koda(
    header_path: str,
    lib_name: str,
    platform_libs: Optional[tuple[str, str, str]],
    consts: list[BoundConst],
    structs: list[BoundStruct],
    funcs: list[BoundFunc],
    skipped: list[SkippedItem],
) -> str:
    lines: list[str] = [
        f"// Auto-generated by tools/bindgen.py from {Path(header_path).name}",
        "// Do not edit by hand unless you intend to maintain this file manually.",
        "",
        'import "ffi"',
    ]

    if platform_libs is not None:
        linux_lib, macos_lib, win_lib = platform_libs
        lines.append('import "os"')
        lines.append("")
        lines.append(
            f'const _lib_path = os.platform == "windows" ? {koda_string_literal(win_lib)} '
            f': (os.platform == "macos" ? {koda_string_literal(macos_lib)} '
            f": {koda_string_literal(linux_lib)})"
        )
        lines.append("const _lib = ffi.open(_lib_path)")
    else:
        lines.append("")
        lines.append(f"const _lib = ffi.open({koda_string_literal(lib_name)})")

    if consts:
        lines.append("")
        lines.append("// Constants")
        for c in consts:
            lines.append(f"const {c.koda_name} = {c.koda_expr}")

    if structs:
        lines.append("")
        lines.append("// Struct layouts")
        for s in structs:
            field_entries = ", ".join(
                f"[{koda_string_literal(fname)}, {format_type_expr((ftype, is_ref))}]"
                for fname, ftype, is_ref in s.fields
            )
            lines.append(
                f"const {s.koda_name} = ffi.struct_type("
                f"{koda_string_literal(s.c_name)}, [{field_entries}])"
            )

    if funcs:
        lines.append("")
        lines.append("// Functions")
        for f in funcs:
            args_list = ", ".join(f.arg_exprs)
            lines.append(
                f"const {f.koda_name} = ffi.bind("
                f"ffi.lookup(_lib, {koda_string_literal(f.c_name)}), "
                f"{f.ret_expr}, [{args_list}])"
            )

    if skipped:
        lines.append("")
        lines.append("// Skipped declarations:")
        for item in skipped:
            lines.append(f"// - {item.name}: {item.reason}")

    lines.append("")
    return "\n".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Generate Koda FFI bindings (.koda) from a C header (.h)."
    )
    parser.add_argument("header", help="Path to the C header file (.h)")
    parser.add_argument(
        "--lib",
        required=True,
        help="Library base name (e.g. raylib -> libraylib.so / libraylib.dylib / raylib.dll) or explicit library path",
    )
    parser.add_argument(
        "--lib-linux",
        help="Override Linux shared library name/path (e.g. libraylib.so.5)",
    )
    parser.add_argument(
        "--lib-macos",
        help="Override macOS dynamic library name/path (e.g. libraylib.dylib)",
    )
    parser.add_argument(
        "--lib-windows",
        help="Override Windows DLL name/path (e.g. raylib.dll)",
    )
    parser.add_argument(
        "-o", "--output", help="Output .koda file path (default: stdout)"
    )
    parser.add_argument(
        "-I",
        "--include",
        action="append",
        default=[],
        help="Additional include directory for Clang (repeatable)",
    )
    parser.add_argument(
        "-D",
        "--define",
        action="append",
        default=[],
        help="Additional preprocessor macro definition for Clang (repeatable)",
    )
    parser.add_argument(
        "--prefix",
        default="",
        help="Only emit symbols whose C name starts with this prefix",
    )
    parser.add_argument(
        "--strip-prefix",
        action="store_true",
        help="Strip --prefix from emitted Koda constant/function names",
    )

    args = parser.parse_args()

    if not os.path.isfile(args.header):
        print(f"error: header not found: {args.header}", file=sys.stderr)
        return 1

    consts, structs, funcs, skipped = parse_header(
        header_path=args.header,
        includes=args.include,
        defines=args.define,
        prefix=args.prefix,
        strip_prefix=args.strip_prefix,
    )

    single_lib, platform_libs = resolve_platform_libs(
        args.lib, args.lib_linux, args.lib_macos, args.lib_windows
    )

    output_code = emit_koda(
        header_path=args.header,
        lib_name=single_lib,
        platform_libs=platform_libs,
        consts=consts,
        structs=structs,
        funcs=funcs,
        skipped=skipped,
    )

    if args.output:
        Path(args.output).write_text(output_code, encoding="utf-8")
    else:
        sys.stdout.write(output_code)

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
