"""Pygments lexer for the Koda programming language."""

from pathlib import Path
import re

from pygments.lexer import RegexLexer, bygroups, include, words
from pygments.token import (
    Comment,
    Keyword,
    Name,
    Number,
    Operator,
    Punctuation,
    String,
    Whitespace,
)

__all__ = ["KodaLexer"]

_STDLIB_MODULES = (
    "math",
    "random",
    "sys",
    "io",
    "fs",
    "path",
    "os",
    "ffi",
    "buffer",
    "json",
    "socket",
)

_BUILTINS = (
    "print",
    "input",
    "clock",
    "len",
    "type",
    "ok",
    "err",
    "str",
    "bool",
    "num",
    "int",
    "assert",
    "as_map",
    "push",
    "pop",
    "insert",
    "sort",
    "reverse",
    "flatten",
    "map",
    "where",
    "reduce",
    "any",
    "all",
    "unique",
    "zip",
    "as_list",
    "has",
    "keys",
    "values",
    "trim",
    "join",
    "split",
    "contains",
    "replace",
    "lower",
    "upper",
    "bytes",
    "chars",
    "find",
    "remove",
    "slice",
)

_COMMENT_RE = re.compile(r"/\*[\s\S]*?\*/|//[^\n]*")
_IMPORT_RE = re.compile(
    r"""\bimport\s+(?:"([^"]*)"|'([^']*)')(?:\s+as\s+([a-zA-Z_][a-zA-Z0-9_]*))?"""
)


class KodaLexer(RegexLexer):
    """Syntax highlighter for Koda (*.koda)."""

    name = "Koda"
    aliases = ["koda"]
    filenames = ["*.koda"]
    mimetypes = ["text/x-koda"]

    tokens = {
        "root": [
            (r"\A#!.*?$", Comment.Hashbang),
            include("expr"),
        ],
        "expr": [
            (r"\s+", Whitespace),
            # Comments
            (r"//[^\n]*", Comment.Single),
            (r"/\*", Comment.Multiline, "block-comment"),
            # Strings with {expr} interpolation
            (r'"', String.Double, "string-double"),
            (r"'", String.Single, "string-single"),
            # Declarations & imports
            (
                r"\b(import)(\s+)(\"[^\"]*\"|'[^']*')(?:(\s+)(as)(\s+)([a-zA-Z_][a-zA-Z0-9_]*))?",
                bygroups(
                    Keyword.Namespace,
                    Whitespace,
                    String,
                    Whitespace,
                    Keyword.Namespace,
                    Whitespace,
                    Name.Namespace,
                ),
            ),
            (
                r"\b(fn)(\s+)([a-zA-Z_][a-zA-Z0-9_]*)",
                bygroups(Keyword.Declaration, Whitespace, Name.Function),
            ),
            (
                r"\b(struct)(\s+)([a-zA-Z_][a-zA-Z0-9_]*)(\s*)(\{)",
                bygroups(
                    Keyword.Declaration,
                    Whitespace,
                    Name.Class,
                    Whitespace,
                    Punctuation,
                ),
                "struct-body",
            ),
            (
                r"\b(struct)(\s+)([a-zA-Z_][a-zA-Z0-9_]*)",
                bygroups(Keyword.Declaration, Whitespace, Name.Class),
            ),
            (
                r"\b(const)(\s+)([A-Z][A-Z0-9_]+)\b",
                bygroups(Keyword.Declaration, Whitespace, Name.Constant),
            ),
            (
                r"\b(let|const)(\s+)([a-zA-Z_][a-zA-Z0-9_]*)",
                bygroups(Keyword.Declaration, Whitespace, Name.Variable),
            ),
            # Keywords
            (
                words(
                    (
                        "if",
                        "else",
                        "for",
                        "in",
                        "break",
                        "continue",
                        "return",
                        "match",
                        "import",
                        "as",
                        "catch",
                    ),
                    prefix=r"\b",
                    suffix=r"\b",
                ),
                Keyword,
            ),
            (
                words(("let", "const", "fn", "struct"), prefix=r"\b", suffix=r"\b"),
                Keyword.Declaration,
            ),
            (
                words(("true", "false", "nil"), prefix=r"\b", suffix=r"\b"),
                Keyword.Constant,
            ),
            (
                words(("self", "_"), prefix=r"\b", suffix=r"\b"),
                Name.Builtin.Pseudo,
            ),
            # Numbers
            (r"\b0[xX][0-9a-fA-F]+\b", Number.Hex),
            (r"\b0[bB][01]+\b", Number.Bin),
            (r"\b0[oO][0-7]+\b", Number.Oct),
            (r"\b\d+\.\d+(?:[eE][+-]?\d+)?\b", Number.Float),
            (r"\b\d+[eE][+-]?\d+\b", Number.Float),
            (r"(?<![\w.])\.\d+(?:[eE][+-]?\d+)?\b", Number.Float),
            (r"\b\d+\b", Number.Integer),
            # Named struct literal
            (
                r"\b([A-Z][a-zA-Z0-9_]*)(\s*)(\{)",
                bygroups(Name.Class, Whitespace, Punctuation),
                "struct-literal",
            ),
            # Property / module member access (must precede builtins)
            (
                r"(?<!\.)(\.)(?!\.)([A-Z][a-zA-Z0-9_]*)(?=\s*\()",
                bygroups(Punctuation, Name.Class),
            ),
            (
                r"(?<!\.)(\.)(?!\.)([a-z_][a-zA-Z0-9_]*)(?=\s*\()",
                bygroups(Punctuation, Name.Function),
            ),
            (
                r"(?<!\.)(\.)(?!\.)([A-Z][A-Z0-9_]+)\b",
                bygroups(Punctuation, Name.Constant),
            ),
            (
                r"(?<!\.)(\.)(?!\.)([a-zA-Z_][a-zA-Z0-9_]*)",
                bygroups(Punctuation, Name.Attribute),
            ),
            # Built-in global functions
            (
                words(_BUILTINS, prefix=r"(?<!\.)\b", suffix=r"\b"),
                Name.Builtin,
            ),
            # Built-in stdlib module names before `.`
            (
                words(_STDLIB_MODULES, prefix=r"\b", suffix=r"\b(?=\.(?!\.))"),
                Name.Namespace,
            ),
            # Constants, calls & PascalCase type names
            (r"\b[A-Z][A-Z0-9_]+\b", Name.Constant),
            (r"\b[A-Z][a-zA-Z0-9_]*\b", Name.Class),
            (r"\b([a-z_][a-zA-Z0-9_]*)(?=\s*\()", Name.Function),
            # Operators
            (r"=>|\.\.|\?\?|<<=|>>=|[+\-*/%&|^]=", Operator),
            (r"==|!=|<=|>=|&&|\|\||<<|>>", Operator),
            (r"[+\-*/%<>=!&|^~?]", Operator),
            # Punctuation
            (r"[()\[\]{},:;.]", Punctuation),
            # Identifiers
            (r"[a-zA-Z_][a-zA-Z0-9_]*", Name.Variable),
        ],
        "struct-body": [
            (r"\s+", Whitespace),
            (r"//[^\n]*", Comment.Single),
            (r"/\*", Comment.Multiline, "block-comment"),
            (r"\}", Punctuation, "#pop"),
            (r"[,;]", Punctuation),
            (r"\b[a-zA-Z_][a-zA-Z0-9_]*\b", Name.Attribute),
        ],
        "struct-literal": [
            (r"\s+", Whitespace),
            (r"//[^\n]*", Comment.Single),
            (r"/\*", Comment.Multiline, "block-comment"),
            (r"\}", Punctuation, "#pop"),
            (r",", Punctuation),
            (
                r"([a-zA-Z_][a-zA-Z0-9_]*)(\s*)(:)",
                bygroups(Name.Attribute, Whitespace, Punctuation),
                "struct-field-value",
            ),
            include("expr"),
        ],
        "struct-field-value": [
            (r"(?=[,}])", Punctuation, "#pop"),
            (r"\(", Punctuation, "nested-paren"),
            (r"\[", Punctuation, "nested-bracket"),
            (r"\{", Punctuation, "nested-brace"),
            include("expr"),
        ],
        "nested-paren": [
            (r"\)", Punctuation, "#pop"),
            (r"\(", Punctuation, "nested-paren"),
            (r"\[", Punctuation, "nested-bracket"),
            (r"\{", Punctuation, "nested-brace"),
            include("expr"),
        ],
        "nested-bracket": [
            (r"\]", Punctuation, "#pop"),
            (r"\(", Punctuation, "nested-paren"),
            (r"\[", Punctuation, "nested-bracket"),
            (r"\{", Punctuation, "nested-brace"),
            include("expr"),
        ],
        "nested-brace": [
            (r"\}", Punctuation, "#pop"),
            (r"\(", Punctuation, "nested-paren"),
            (r"\[", Punctuation, "nested-bracket"),
            (r"\{", Punctuation, "nested-brace"),
            include("expr"),
        ],
        "block-comment": [
            (r"[^*/]+", Comment.Multiline),
            (r"\*/", Comment.Multiline, "#pop"),
            (r"[*/]", Comment.Multiline),
        ],
        "string-escapes": [
            (
                r"\\(?:[\\'\"0nrtbfv{}]|x[0-9a-fA-F]{2}|u[0-9a-fA-F]{4}|U[0-9a-fA-F]{8})",
                String.Escape,
            ),
        ],
        "string-double": [
            include("string-escapes"),
            (r"\{", String.Interpol, "interp"),
            (r'"', String.Double, "#pop"),
            (r'[^"\\{]+', String.Double),
            (r"\\", String.Double),
        ],
        "string-single": [
            include("string-escapes"),
            (r"\{", String.Interpol, "interp"),
            (r"'", String.Single, "#pop"),
            (r"[^'\\{]+", String.Single),
            (r"\\", String.Single),
        ],
        "interp": [
            (r"\}", String.Interpol, "#pop"),
            (r"\{", Punctuation, "interp-braces"),
            include("expr"),
        ],
        "interp-braces": [
            (r"\}", Punctuation, "#pop"),
            (r"\{", Punctuation, "interp-braces"),
            include("expr"),
        ],
    }

    def get_tokens_unprocessed(self, text):
        cleaned = _COMMENT_RE.sub(" ", text)
        imported_modules = set()
        for match in _IMPORT_RE.finditer(cleaned):
            specifier = match.group(1) if match.group(1) is not None else match.group(2)
            alias = match.group(3) or Path(specifier).stem
            if alias:
                imported_modules.add(alias)

        for index, token, value in super().get_tokens_unprocessed(text):
            if token in (Name, Name.Variable) and value in imported_modules:
                yield index, Name.Namespace, value
            else:
                yield index, token, value
