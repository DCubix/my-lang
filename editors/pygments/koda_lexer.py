"""Pygments lexer for the Koda programming language."""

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
                r"\b(struct)(\s+)([a-zA-Z_][a-zA-Z0-9_]*)",
                bygroups(Keyword.Declaration, Whitespace, Name.Class),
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
            # Built-in global functions
            (
                words(
                    (
                        "print",
                        "input",
                        "clock",
                        "len",
                        "type",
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
                    ),
                    prefix=r"\b",
                    suffix=r"\b",
                ),
                Name.Builtin,
            ),
            # Numbers
            (r"\b0[xX][0-9a-fA-F]+\b", Number.Hex),
            (r"\b0[bB][01]+\b", Number.Bin),
            (r"\b0[oO][0-7]+\b", Number.Oct),
            (r"\b\d+\.\d+(?:[eE][+-]?\d+)?\b", Number.Float),
            (r"\b\d+[eE][+-]?\d+\b", Number.Float),
            (r"\b\d+\b", Number.Integer),
            # Property / module member access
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
            # Calls & PascalCase type names
            (r"\b([A-Z][a-zA-Z0-9_]*)(?=\s*\()", Name.Class),
            (r"\b([a-z_][a-zA-Z0-9_]*)(?=\s*\()", Name.Function),
            (r"\b[A-Z][a-zA-Z0-9_]*\b", Name.Class),
            # Operators
            (r"=>|\.\.|\?\?|<<=|>>=|[+\-*/%&|^]=", Operator),
            (r"==|!=|<=|>=|&&|\|\||<<|>>", Operator),
            (r"[+\-*/%<>=!&|^~?]", Operator),
            # Punctuation
            (r"[()\[\]{},:;.]", Punctuation),
            # Identifiers
            (r"\b_\b", Name.Builtin.Pseudo),
            (r"[a-zA-Z_][a-zA-Z0-9_]*", Name),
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
