const fs = require("fs");
const path = require("path");
const vscode = require("vscode");

const KEYWORDS = [
    "let",
    "const",
    "fn",
    "struct",
    "if",
    "else",
    "for",
    "in",
    "break",
    "continue",
    "return",
    "match",
    "true",
    "false",
    "nil",
    "import",
    "catch",
    "self",
];

const KEYWORD_SET = new Set(KEYWORDS);

const STDLIB_MODULES = new Set([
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
]);

const BUILTINS = [
    // Core & error handling
    {
        name: "Result",
        params: ["ok", "value", "error"],
        doc: "Built-in struct returned by `catch <expr>`, `ok()`, and `err()`.",
    },
    {
        name: "ok",
        params: ["value"],
        doc: "Construct a successful `Result { ok: true, value, error: nil }`.",
    },
    {
        name: "err",
        params: ["message"],
        doc: "Construct a failed `Result { ok: false, value: nil, error: message }`.",
    },
    {
        name: "print",
        params: ["...values"],
        doc: "Print one or more values separated by spaces.",
    },
    {
        name: "input",
        params: ["...prompt"],
        doc: "Read a line of text from stdin, optionally printing a prompt first.",
    },
    {
        name: "clock",
        params: [],
        doc: "Return elapsed time in seconds.",
    },
    {
        name: "len",
        params: ["value"],
        doc: "Return the length of a string, list, map, or buffer.",
    },
    {
        name: "type",
        params: ["value"],
        doc: "Return the runtime type name of a value as a string.",
    },
    {
        name: "str",
        params: ["value"],
        doc: "Convert a value to its string representation.",
    },
    {
        name: "bool",
        params: ["value"],
        doc: "Convert a value to a boolean using Koda truthiness.",
    },
    {
        name: "num",
        params: ["value"],
        doc: "Parse or convert a value to a number (or nil on failure).",
    },
    {
        name: "int",
        params: ["value"],
        doc: "Parse a value as a number and truncate toward zero.",
    },
    {
        name: "assert",
        params: ["cond", "message"],
        doc: "Raise a runtime error if cond is falsy.",
    },

    // Lists
    {
        name: "as_map",
        params: ["pairs"],
        doc: "Convert a list of [key, value] pairs into a map.",
    },
    {
        name: "push",
        params: ["list", "...values"],
        doc: "Append one or more values to the end of a list.",
    },
    {
        name: "pop",
        params: ["list"],
        doc: "Remove and return the last element of a list.",
    },
    {
        name: "insert",
        params: ["list", "index", "value"],
        doc: "Insert a value into a list at the given index.",
    },
    {
        name: "sort",
        params: ["list"],
        doc: "Sort a list in place.",
    },
    {
        name: "reverse",
        params: ["list"],
        doc: "Reverse a list in place.",
    },
    {
        name: "flatten",
        params: ["list"],
        doc: "Recursively flatten nested lists into a new list.",
    },
    {
        name: "map",
        params: ["list", "fn"],
        doc: "Return a new list with fn applied to each element.",
    },
    {
        name: "where",
        params: ["list", "predicate"],
        doc: "Return a new list containing elements for which predicate is truthy.",
    },
    {
        name: "reduce",
        params: ["list", "initial", "fn"],
        doc: "Fold a list into a single value using fn(acc, item).",
    },
    {
        name: "any",
        params: ["list", "predicate"],
        doc: "Return true if predicate is truthy for at least one element.",
    },
    {
        name: "all",
        params: ["list", "predicate"],
        doc: "Return true if predicate is truthy for every element.",
    },
    {
        name: "unique",
        params: ["list"],
        doc: "Remove duplicate elements from a list in place.",
    },
    {
        name: "zip",
        params: ["listA", "listB"],
        doc: "Combine two lists into a list of [a, b] pairs.",
    },

    // Maps
    {
        name: "as_list",
        params: ["map"],
        doc: "Convert a map into a list of [key, value] pairs.",
    },
    {
        name: "has",
        params: ["map", "key"],
        doc: "Return true if the map contains key.",
    },
    {
        name: "keys",
        params: ["map"],
        doc: "Return a list of all keys in a map.",
    },
    {
        name: "values",
        params: ["map"],
        doc: "Return a list of all values in a map.",
    },

    // Strings
    {
        name: "trim",
        params: ["str"],
        doc: "Return a copy of str with leading and trailing whitespace removed.",
    },
    {
        name: "join",
        params: ["list", "sep"],
        doc: "Join elements of a list into a string separated by sep.",
    },
    {
        name: "split",
        params: ["str", "sep"],
        doc: "Split str by sep into a list of substrings.",
    },
    {
        name: "contains",
        params: ["str", "sub"],
        doc: "Return true if str contains the substring sub.",
    },
    {
        name: "replace",
        params: ["str", "from", "to"],
        doc: "Return a new string with occurrences of from replaced by to.",
    },
    {
        name: "lower",
        params: ["str"],
        doc: "Return a lowercase copy of str.",
    },
    {
        name: "upper",
        params: ["str"],
        doc: "Return an uppercase copy of str.",
    },
    {
        name: "bytes",
        params: ["str"],
        doc: "Return a list of raw byte values (0–255) for str.",
    },
    {
        name: "chars",
        params: ["str"],
        doc: "Return a list of UTF-8 character strings for str.",
    },

    // Overloaded
    {
        name: "find",
        params: ["target", "needle"],
        doc: "Find the index of needle in a list or string (or nil if not found).",
    },
    {
        name: "remove",
        params: ["target", "indexOrKey"],
        doc: "Remove an element by index from a list or by key from a map.",
    },
    {
        name: "slice",
        params: ["target", "start", "end"],
        doc: "Return a sub-slice of a list or string from start (inclusive) to end (exclusive).",
    },
];

const BUILTIN_MAP = new Map(BUILTINS.map((b) => [b.name, b]));

const SEMANTIC_TYPES = [
    "namespace",
    "struct",
    "function",
    "variable",
    "parameter",
    "property",
];
const SEMANTIC_MODIFIERS = ["declaration", "readonly", "defaultLibrary"];
const SEMANTIC_LEGEND = new vscode.SemanticTokensLegend(
    SEMANTIC_TYPES,
    SEMANTIC_MODIFIERS
);

const STMT_START_KEYWORDS = new Set([
    "let",
    "const",
    "fn",
    "struct",
    "if",
    "for",
    "return",
    "break",
    "continue",
    "import",
]);

function isIdentStart(ch) {
    return (
        (ch >= "a" && ch <= "z") ||
        (ch >= "A" && ch <= "Z") ||
        ch === "_"
    );
}

function isIdentPart(ch) {
    return isIdentStart(ch) || (ch >= "0" && ch <= "9");
}

function isDigit(ch) {
    return ch >= "0" && ch <= "9";
}

function isPascalCase(name) {
    return name.length > 0 && name[0] >= "A" && name[0] <= "Z";
}

function isScreamingCaps(name) {
    return /^[A-Z][A-Z0-9_]+$/.test(name);
}

function moduleBindingFromSpecifier(specifier) {
    if (!specifier) {
        return "";
    }
    return path.basename(specifier, path.extname(specifier));
}

/**
 * Lightweight Koda lexer for semantic highlighting.
 * Tracks lines/columns accurately and descends into `{expr}` string interpolation.
 */
function tokenizeKoda(text) {
    const tokens = [];
    const interpStack = [];
    let i = 0;
    let line = 0;
    let col = 0;

    function peek(offset = 0) {
        return text[i + offset] ?? "";
    }

    function advance() {
        const ch = text[i++];
        if (ch === "\n") {
            line++;
            col = 0;
        } else {
            col++;
        }
        return ch;
    }

    function scanString(quote) {
        const startLine = line;
        const startCol = col;
        let value = "";
        while (i < text.length) {
            const ch = peek();
            if (ch === "\\") {
                advance();
                if (i < text.length) {
                    value += advance();
                }
                continue;
            }
            if (ch === "{") {
                if (value.length > 0) {
                    tokens.push({
                        type: "stringPart",
                        value,
                        line: startLine,
                        col: startCol,
                        length: 0,
                    });
                }
                const bLine = line;
                const bCol = col;
                advance();
                interpStack.push({ quote, braceDepth: 0 });
                tokens.push({
                    type: "punct",
                    value: "{",
                    line: bLine,
                    col: bCol,
                    length: 1,
                    isInterp: true,
                });
                return;
            }
            if (ch === quote) {
                advance();
                tokens.push({
                    type: "string",
                    value,
                    line: startLine,
                    col: startCol,
                    length: 0,
                });
                return;
            }
            value += advance();
        }
    }

    // Optional shebang on line 0
    if (peek(0) === "#" && peek(1) === "!") {
        while (i < text.length && peek() !== "\n") {
            advance();
        }
    }

    while (i < text.length) {
        const ch = peek();

        // Whitespace
        if (ch === " " || ch === "\t" || ch === "\r" || ch === "\n") {
            advance();
            continue;
        }

        // Line comment
        if (ch === "/" && peek(1) === "/") {
            while (i < text.length && peek() !== "\n") {
                advance();
            }
            continue;
        }

        // Block comment
        if (ch === "/" && peek(1) === "*") {
            advance();
            advance();
            while (i < text.length && !(peek() === "*" && peek(1) === "/")) {
                advance();
            }
            if (i < text.length) {
                advance();
                advance();
            }
            continue;
        }

        // String literal
        if (ch === '"' || ch === "'") {
            advance();
            scanString(ch);
            continue;
        }

        // Closing brace (may resume an interpolated string)
        if (ch === "}") {
            const tLine = line;
            const tCol = col;
            if (interpStack.length > 0) {
                const top = interpStack[interpStack.length - 1];
                if (top.braceDepth === 0) {
                    interpStack.pop();
                    advance();
                    tokens.push({
                        type: "punct",
                        value: "}",
                        line: tLine,
                        col: tCol,
                        length: 1,
                        isInterp: true,
                    });
                    scanString(top.quote);
                    continue;
                }
                top.braceDepth--;
            }
            advance();
            tokens.push({
                type: "punct",
                value: "}",
                line: tLine,
                col: tCol,
                length: 1,
            });
            continue;
        }

        // Opening brace
        if (ch === "{") {
            const tLine = line;
            const tCol = col;
            if (interpStack.length > 0) {
                interpStack[interpStack.length - 1].braceDepth++;
            }
            advance();
            tokens.push({
                type: "punct",
                value: "{",
                line: tLine,
                col: tCol,
                length: 1,
            });
            continue;
        }

        // Identifier / keyword
        if (isIdentStart(ch)) {
            const tLine = line;
            const tCol = col;
            const start = i;
            while (i < text.length && isIdentPart(peek())) {
                advance();
            }
            const value = text.slice(start, i);
            tokens.push({
                type: "ident",
                value,
                line: tLine,
                col: tCol,
                length: value.length,
            });
            continue;
        }

        // Number literal (including leading-dot floats like .5)
        if (isDigit(ch) || (ch === "." && isDigit(peek(1)))) {
            const tLine = line;
            const tCol = col;
            const start = i;
            if (ch === "0" && (peek(1) === "x" || peek(1) === "X")) {
                advance();
                advance();
                while (i < text.length && /[0-9a-fA-F]/.test(peek())) {
                    advance();
                }
            } else if (ch === "0" && (peek(1) === "b" || peek(1) === "B")) {
                advance();
                advance();
                while (i < text.length && (peek() === "0" || peek() === "1")) {
                    advance();
                }
            } else if (ch === "0" && (peek(1) === "o" || peek(1) === "O")) {
                advance();
                advance();
                while (i < text.length && /[0-7]/.test(peek())) {
                    advance();
                }
            } else {
                while (i < text.length && isDigit(peek())) {
                    advance();
                }
                if (peek() === "." && isDigit(peek(1))) {
                    advance();
                    while (i < text.length && isDigit(peek())) {
                        advance();
                    }
                }
                if (peek() === "e" || peek() === "E") {
                    advance();
                    if (peek() === "+" || peek() === "-") {
                        advance();
                    }
                    while (i < text.length && isDigit(peek())) {
                        advance();
                    }
                }
            }
            const value = text.slice(start, i);
            tokens.push({
                type: "number",
                value,
                line: tLine,
                col: tCol,
                length: value.length,
            });
            continue;
        }

        // Multi-char punctuation / operators
        const tLine = line;
        const tCol = col;
        const three = text.slice(i, i + 3);
        if (three === "<<=" || three === ">>=") {
            advance();
            advance();
            advance();
            tokens.push({
                type: "punct",
                value: three,
                line: tLine,
                col: tCol,
                length: 3,
            });
            continue;
        }
        const two = text.slice(i, i + 2);
        if (
            two === ".." ||
            two === "=>" ||
            two === "??" ||
            two === "==" ||
            two === "!=" ||
            two === "<=" ||
            two === ">=" ||
            two === "&&" ||
            two === "||" ||
            two === "<<" ||
            two === ">>" ||
            two === "+=" ||
            two === "-=" ||
            two === "*=" ||
            two === "/=" ||
            two === "%=" ||
            two === "&=" ||
            two === "|=" ||
            two === "^="
        ) {
            advance();
            advance();
            tokens.push({
                type: "punct",
                value: two,
                line: tLine,
                col: tCol,
                length: 2,
            });
            continue;
        }

        // Single-char punctuation / operator
        const single = advance();
        tokens.push({
            type: "punct",
            value: single,
            line: tLine,
            col: tCol,
            length: 1,
        });
    }

    return tokens;
}

function lookupBinding(scopes, name) {
    for (let idx = scopes.length - 1; idx >= 0; idx--) {
        if (scopes[idx].has(name)) {
            return scopes[idx].get(name);
        }
    }
    return null;
}

function buildSemanticTokens(text, builder) {
    const tokens = tokenizeKoda(text);
    const rootScope = new Map();

    // Pass 1: hoist top-level import, fn, and struct declarations
    let depth = 0;
    for (let i = 0; i < tokens.length; i++) {
        const tok = tokens[i];
        if (tok.type === "punct") {
            if (tok.value === "{") {
                depth++;
            } else if (tok.value === "}" && depth > 0) {
                depth--;
            }
            continue;
        }
        if (depth !== 0 || tok.type !== "ident") {
            continue;
        }
        if (tok.value === "import" && tokens[i + 1]?.type === "string") {
            let alias = moduleBindingFromSpecifier(tokens[i + 1].value);
            if (
                tokens[i + 2]?.type === "ident" &&
                tokens[i + 2].value === "as" &&
                tokens[i + 3]?.type === "ident"
            ) {
                alias = tokens[i + 3].value;
            }
            if (alias) {
                rootScope.set(alias, "namespace");
            }
        } else if (tok.value === "fn" && tokens[i + 1]?.type === "ident") {
            rootScope.set(tokens[i + 1].value, "function");
        } else if (tok.value === "struct" && tokens[i + 1]?.type === "ident") {
            rootScope.set(tokens[i + 1].value, "struct");
        }
    }

    const scopes = [rootScope];
    const braceStack = []; // { kind: "block"|"struct-decl"|"struct-lit"|"interp", hasScope, expectField? }
    const arrowScopes = []; // { braceDepth, parenDepth, bracketDepth, startLine }
    let parenDepth = 0;
    let bracketDepth = 0;
    let braceDepth = 0;
    let pendingBlockScope = null;
    let pendingStructDecl = false;
    let pendingStructLit = false;

    // Function parameter list state (supports default parameter expressions)
    let paramState = null; // { expectParam, parenBase, bracketBase, braceBase, scope }

    function currentScope() {
        return scopes[scopes.length - 1];
    }

    function emit(tok, type, modifiers = []) {
        if (tok.length > 0) {
            builder.push(tok.line, tok.col, tok.length, type, modifiers);
        }
    }

    function emitByBinding(tok, kind) {
        switch (kind) {
            case "namespace":
                emit(tok, "namespace");
                break;
            case "parameter":
                emit(tok, "parameter");
                break;
            case "struct":
                emit(tok, "struct");
                break;
            case "function":
                emit(tok, "function");
                break;
            case "const":
                emit(tok, "variable", ["readonly"]);
                break;
            default:
                emit(tok, "variable");
                break;
        }
    }

    function closeFinishedArrowScopes(tok, isBoundaryPunct) {
        while (arrowScopes.length > 0) {
            const top = arrowScopes[arrowScopes.length - 1];
            const atOrBelow =
                braceDepth <= top.braceDepth &&
                parenDepth <= top.parenDepth &&
                bracketDepth <= top.bracketDepth;
            const crossedLine =
                tok.line > top.startLine &&
                tok.type === "ident" &&
                STMT_START_KEYWORDS.has(tok.value) &&
                atOrBelow;
            const closedContainer =
                braceDepth < top.braceDepth ||
                parenDepth < top.parenDepth ||
                bracketDepth < top.bracketDepth;
            const hitSeparator =
                isBoundaryPunct &&
                braceDepth === top.braceDepth &&
                parenDepth === top.parenDepth &&
                bracketDepth === top.bracketDepth;
            if (closedContainer || hitSeparator || crossedLine) {
                arrowScopes.pop();
                if (scopes.length > 1) {
                    scopes.pop();
                }
            } else {
                break;
            }
        }
    }

    for (let i = 0; i < tokens.length; i++) {
        const tok = tokens[i];
        const prev = tokens[i - 1];
        const next = tokens[i + 1];

        // Check whether an arrow function scope ended before this token
        const isSepPunct =
            tok.type === "punct" && (tok.value === "," || tok.value === ";");
        if (!paramState) {
            closeFinishedArrowScopes(tok, isSepPunct);
        }

        if (tok.type === "punct") {
            if (tok.value === "(") {
                parenDepth++;
            } else if (tok.value === ")") {
                parenDepth = Math.max(0, parenDepth - 1);
                if (
                    paramState &&
                    parenDepth === paramState.parenBase &&
                    bracketDepth === paramState.bracketBase &&
                    braceDepth === paramState.braceBase
                ) {
                    const fnScope = paramState.scope;
                    paramState = null;
                    if (next?.type === "punct" && next.value === "{") {
                        pendingBlockScope = fnScope;
                    } else if (next?.type === "punct" && next.value === "=>") {
                        scopes.push(fnScope);
                        arrowScopes.push({
                            braceDepth,
                            parenDepth,
                            bracketDepth,
                            startLine: next.line,
                        });
                    }
                }
                closeFinishedArrowScopes(tok, false);
            } else if (tok.value === "[") {
                bracketDepth++;
            } else if (tok.value === "]") {
                bracketDepth = Math.max(0, bracketDepth - 1);
                closeFinishedArrowScopes(tok, false);
            } else if (tok.value === "{") {
                braceDepth++;
                if (tok.isInterp) {
                    braceStack.push({ kind: "interp", hasScope: false });
                } else if (pendingStructDecl) {
                    pendingStructDecl = false;
                    braceStack.push({ kind: "struct-decl", hasScope: false });
                } else if (pendingStructLit) {
                    pendingStructLit = false;
                    braceStack.push({
                        kind: "struct-lit",
                        hasScope: false,
                        expectField: true,
                        parenBase: parenDepth,
                        bracketBase: bracketDepth,
                    });
                } else {
                    const scope = pendingBlockScope || new Map();
                    pendingBlockScope = null;
                    scopes.push(scope);
                    braceStack.push({ kind: "block", hasScope: true });
                }
            } else if (tok.value === "}") {
                braceDepth = Math.max(0, braceDepth - 1);
                const ctx = braceStack.pop();
                if (ctx?.hasScope && scopes.length > 1) {
                    scopes.pop();
                }
                closeFinishedArrowScopes(tok, false);
            } else if (tok.value === ",") {
                if (
                    paramState &&
                    parenDepth === paramState.parenBase + 1 &&
                    bracketDepth === paramState.bracketBase &&
                    braceDepth === paramState.braceBase
                ) {
                    paramState.expectParam = true;
                }
                const topBrace = braceStack[braceStack.length - 1];
                if (
                    topBrace?.kind === "struct-lit" &&
                    parenDepth === topBrace.parenBase &&
                    bracketDepth === topBrace.bracketBase
                ) {
                    topBrace.expectField = true;
                }
            }
            continue;
        }

        if (tok.type !== "ident") {
            continue;
        }

        const topBrace = braceStack[braceStack.length - 1];

        // Member access: `.ident` (single dot, not `..`)
        if (prev?.type === "punct" && prev.value === ".") {
            if (next?.type === "punct" && next.value === "(") {
                emit(tok, isPascalCase(tok.value) ? "struct" : "function");
            } else if (isScreamingCaps(tok.value)) {
                emit(tok, "variable", ["readonly"]);
            } else {
                emit(tok, "property");
            }
            continue;
        }

        // Struct declaration body field name
        if (topBrace?.kind === "struct-decl") {
            if (!KEYWORD_SET.has(tok.value)) {
                emit(tok, "property", ["declaration"]);
            }
            continue;
        }

        // Function parameter declaration name
        if (
            paramState &&
            paramState.expectParam &&
            parenDepth === paramState.parenBase + 1 &&
            bracketDepth === paramState.bracketBase &&
            braceDepth === paramState.braceBase
        ) {
            if (!KEYWORD_SET.has(tok.value)) {
                paramState.scope.set(tok.value, "parameter");
                emit(tok, "parameter", ["declaration"]);
                paramState.expectParam = false;
                continue;
            }
        }

        // Named struct literal field key: `Point { x: 1, y: 2 }`
        if (
            topBrace?.kind === "struct-lit" &&
            topBrace.expectField &&
            parenDepth === topBrace.parenBase &&
            bracketDepth === topBrace.bracketBase &&
            next?.type === "punct" &&
            next.value === ":"
        ) {
            emit(tok, "property");
            topBrace.expectField = false;
            continue;
        }

        // `import "spec" [as alias]`
        if (tok.value === "import" && next?.type === "string") {
            let alias = moduleBindingFromSpecifier(next.value);
            if (
                tokens[i + 2]?.type === "ident" &&
                tokens[i + 2].value === "as" &&
                tokens[i + 3]?.type === "ident"
            ) {
                const aliasTok = tokens[i + 3];
                alias = aliasTok.value;
                currentScope().set(alias, "namespace");
                emit(aliasTok, "namespace", ["declaration"]);
                i += 3;
            } else {
                if (alias) {
                    currentScope().set(alias, "namespace");
                }
                i += 1;
            }
            continue;
        }

        // `for` loop header scope (so `for (let i in ...)` scopes `i` to the loop)
        if (tok.value === "for") {
            pendingBlockScope = new Map();
            continue;
        }

        // `fn [name](params...)`
        if (tok.value === "fn") {
            if (next?.type === "ident" && !KEYWORD_SET.has(next.value)) {
                currentScope().set(next.value, "function");
                emit(next, "function", ["declaration"]);
                if (
                    tokens[i + 2]?.type === "punct" &&
                    tokens[i + 2].value === "("
                ) {
                    paramState = {
                        expectParam: true,
                        parenBase: parenDepth,
                        bracketBase: bracketDepth,
                        braceBase: braceDepth,
                        scope: new Map(),
                    };
                }
                i += 1;
            } else if (next?.type === "punct" && next.value === "(") {
                paramState = {
                    expectParam: true,
                    parenBase: parenDepth,
                    bracketBase: bracketDepth,
                    braceBase: braceDepth,
                    scope: new Map(),
                };
            }
            continue;
        }

        // `struct Name { ... }`
        if (tok.value === "struct") {
            if (next?.type === "ident" && !KEYWORD_SET.has(next.value)) {
                currentScope().set(next.value, "struct");
                emit(next, "struct", ["declaration"]);
                if (
                    tokens[i + 2]?.type === "punct" &&
                    tokens[i + 2].value === "{"
                ) {
                    pendingStructDecl = true;
                }
                i += 1;
            }
            continue;
        }

        // `const name` / `let name`
        if (tok.value === "const" || tok.value === "let") {
            if (next?.type === "ident" && !KEYWORD_SET.has(next.value)) {
                const isConst = tok.value === "const";
                const targetScope = pendingBlockScope || currentScope();
                targetScope.set(next.value, isConst ? "const" : "let");
                emit(
                    next,
                    "variable",
                    isConst ? ["declaration", "readonly"] : ["declaration"]
                );
                i += 1;
            }
            continue;
        }

        // Skip language keywords so TextMate keyword colors remain untouched
        if (KEYWORD_SET.has(tok.value)) {
            continue;
        }

        // Named struct literal opening: `Player { ... }`
        if (
            isPascalCase(tok.value) &&
            next?.type === "punct" &&
            next.value === "{"
        ) {
            pendingStructLit = true;
        }

        // Lexical scope lookup
        const binding = lookupBinding(scopes, tok.value);
        if (binding) {
            emitByBinding(tok, binding);
            continue;
        }

        // Fallback for unbound identifiers
        if (tok.value === "Result") {
            emit(tok, "struct", ["defaultLibrary"]);
        } else if (BUILTIN_MAP.has(tok.value)) {
            emit(tok, "function", ["defaultLibrary"]);
        } else if (
            STDLIB_MODULES.has(tok.value) &&
            next?.type === "punct" &&
            next.value === "."
        ) {
            emit(tok, "namespace");
        } else if (next?.type === "punct" && next.value === "(") {
            emit(tok, isPascalCase(tok.value) ? "struct" : "function");
        } else if (isScreamingCaps(tok.value)) {
            emit(tok, "variable", ["readonly"]);
        } else if (isPascalCase(tok.value)) {
            emit(tok, "struct");
        } else {
            emit(tok, "variable");
        }
    }
}

/**
 * Strip comments and string literal contents while keeping line structure
 * so regex symbol scanning does not match inside comments or strings.
 */
function stripCommentsAndStrings(text) {
    return text
        .replace(/\/\*[\s\S]*?\*\//g, (m) => m.replace(/[^\n]/g, " "))
        .replace(/\/\/[^\n]*/g, "")
        .replace(/"(?:\\.|[^"\\])*"/g, '""')
        .replace(/'(?:\\.|[^'\\])*'/g, "''");
}

function scanImports(text) {
    // Strip comments only so string specifiers stay intact
    const noComments = text
        .replace(/\/\*[\s\S]*?\*\//g, (m) => m.replace(/[^\n]/g, " "))
        .replace(/\/\/[^\n]*/g, "");
    const imports = new Map(); // bindingName -> specifier
    const importRegex =
        /\bimport\s+(?:"([^"]*)"|'([^']*)')(?:\s+as\s+([a-zA-Z_][a-zA-Z0-9_]*))?/g;
    let match;
    while ((match = importRegex.exec(noComments)) !== null) {
        const specifier = match[1] ?? match[2] ?? "";
        const alias = match[3] || moduleBindingFromSpecifier(specifier);
        if (alias) {
            imports.set(alias, specifier);
        }
    }
    return imports;
}

function resolveImportedSymbols(docPath, specifier) {
    if (!docPath || !specifier) {
        return null;
    }
    let resolved = path.resolve(path.dirname(docPath), specifier);
    if (!path.extname(resolved)) {
        resolved += ".koda";
    }
    try {
        const content = fs.readFileSync(resolved, "utf8");
        return scanDocument(content);
    } catch {
        return null;
    }
}

/**
 * Scan a document for local functions, structs (with fields), variables,
 * constants, parameters, imports, and simple variable -> struct type bindings.
 */
function scanDocument(text) {
    const clean = stripCommentsAndStrings(text);
    const functions = new Map(); // name -> param[]
    const structs = new Map(); // name -> field[]
    const variables = new Map(); // name -> "let" | "const" | "param"
    const varStructTypes = new Map(); // varName -> structName
    const imports = scanImports(text); // alias -> specifier

    // fn name(a, b)
    const fnRegex = /\bfn\s+([a-zA-Z_][a-zA-Z0-9_]*)\s*\(([^)]*)\)/g;
    let match;
    while ((match = fnRegex.exec(clean)) !== null) {
        const name = match[1];
        const params = match[2]
            .split(",")
            .map((p) => p.split("=")[0].trim())
            .filter((p) => /^[a-zA-Z_][a-zA-Z0-9_]*$/.test(p));
        functions.set(name, params);
        for (const p of params) {
            if (!variables.has(p)) {
                variables.set(p, "param");
            }
        }
    }

    // struct Name { field1, field2 }
    const structRegex = /\bstruct\s+([a-zA-Z_][a-zA-Z0-9_]*)\s*\{([^}]*)\}/g;
    while ((match = structRegex.exec(clean)) !== null) {
        const name = match[1];
        const fields = match[2]
            .split(/[\n,;]+/)
            .map((f) => f.trim())
            .filter((f) => /^[a-zA-Z_][a-zA-Z0-9_]*$/.test(f));
        structs.set(name, fields);
    }

    // let/const name [= StructName(...)]
    const varRegex =
        /\b(let|const)\s+([a-zA-Z_][a-zA-Z0-9_]*)(?:\s*=\s*([A-Z][a-zA-Z0-9_]*)\s*\()?/g;
    while ((match = varRegex.exec(clean)) !== null) {
        const kind = match[1];
        const name = match[2];
        const ctor = match[3];
        variables.set(name, kind);
        if (ctor) {
            varStructTypes.set(name, ctor);
        }
    }

    return { functions, structs, variables, varStructTypes, imports };
}

function makeCallSnippet(name, params) {
    if (params.length === 0) {
        return new vscode.SnippetString(`${name}()`);
    }
    const args = params.map((p, i) => `\${${i + 1}:${p}}`).join(", ");
    return new vscode.SnippetString(`${name}(${args})`);
}

function activate(context) {
    const selector = [
        { language: "koda", scheme: "file" },
        { language: "koda", scheme: "untitled" },
    ];

    const semanticTokensProvider =
        vscode.languages.registerDocumentSemanticTokensProvider(
            selector,
            {
                provideDocumentSemanticTokens(document) {
                    const builder = new vscode.SemanticTokensBuilder(
                        SEMANTIC_LEGEND
                    );
                    buildSemanticTokens(document.getText(), builder);
                    return builder.build();
                },
            },
            SEMANTIC_LEGEND
        );

    const completionProvider = vscode.languages.registerCompletionItemProvider(
        selector,
        {
            provideCompletionItems(document, position) {
                const linePrefix = document
                    .lineAt(position)
                    .text.slice(0, position.character);
                const symbols = scanDocument(document.getText());

                // Field completion after `<ident>.` (avoiding `..` range operator)
                const dotMatch = /([a-zA-Z_][a-zA-Z0-9_]*)\.(?!\.)[a-zA-Z0-9_]*$/.exec(
                    linePrefix
                );
                if (dotMatch) {
                    const targetVar = dotMatch[1];
                    const items = [];

                    // Module member completion (`mod.`)
                    if (symbols.imports.has(targetVar)) {
                        const modSymbols = resolveImportedSymbols(
                            document.uri.fsPath,
                            symbols.imports.get(targetVar)
                        );
                        if (modSymbols) {
                            for (const [name, params] of modSymbols.functions) {
                                const item = new vscode.CompletionItem(
                                    name,
                                    vscode.CompletionItemKind.Function
                                );
                                item.detail = `${targetVar}.${name}(${params.join(", ")})`;
                                item.insertText = makeCallSnippet(name, params);
                                items.push(item);
                            }
                            for (const [name, fields] of modSymbols.structs) {
                                const item = new vscode.CompletionItem(
                                    name,
                                    vscode.CompletionItemKind.Struct
                                );
                                item.detail = `${targetVar}.${name} { ${fields.join(", ")} }`;
                                item.insertText = makeCallSnippet(name, fields);
                                items.push(item);
                            }
                            for (const [name, kind] of modSymbols.variables) {
                                if (kind === "param") {
                                    continue;
                                }
                                const item = new vscode.CompletionItem(
                                    name,
                                    kind === "const"
                                        ? vscode.CompletionItemKind.Constant
                                        : vscode.CompletionItemKind.Variable
                                );
                                item.detail = `${kind} ${targetVar}.${name}`;
                                items.push(item);
                            }
                            return items;
                        }
                    }

                    const knownStruct = symbols.varStructTypes.get(targetVar);

                    if (knownStruct && symbols.structs.has(knownStruct)) {
                        for (const field of symbols.structs.get(knownStruct)) {
                            const item = new vscode.CompletionItem(
                                field,
                                vscode.CompletionItemKind.Field
                            );
                            item.detail = `${knownStruct}.${field}`;
                            items.push(item);
                        }
                        return items;
                    }

                    // Fallback: offer fields from all structs declared in the file
                    const seen = new Set();
                    for (const [structName, fields] of symbols.structs) {
                        for (const field of fields) {
                            if (seen.has(field)) {
                                continue;
                            }
                            seen.add(field);
                            const item = new vscode.CompletionItem(
                                field,
                                vscode.CompletionItemKind.Field
                            );
                            item.detail = `${structName}.${field}`;
                            items.push(item);
                        }
                    }
                    return items;
                }

                const items = [];
                const added = new Set();

                // 1. Document-local functions
                for (const [name, params] of symbols.functions) {
                    const item = new vscode.CompletionItem(
                        name,
                        vscode.CompletionItemKind.Function
                    );
                    item.detail = `fn ${name}(${params.join(", ")})`;
                    item.insertText = makeCallSnippet(name, params);
                    items.push(item);
                    added.add(name);
                }

                // 2. Document-local structs
                for (const [name, fields] of symbols.structs) {
                    const item = new vscode.CompletionItem(
                        name,
                        vscode.CompletionItemKind.Struct
                    );
                    item.detail = `struct ${name} { ${fields.join(", ")} }`;
                    item.insertText = makeCallSnippet(name, fields);
                    items.push(item);
                    added.add(name);
                }

                // 3. Imported module bindings
                for (const [alias, specifier] of symbols.imports) {
                    if (added.has(alias)) {
                        continue;
                    }
                    const item = new vscode.CompletionItem(
                        alias,
                        vscode.CompletionItemKind.Module
                    );
                    item.detail = `module "${specifier}"`;
                    items.push(item);
                    added.add(alias);
                }

                // 4. Document-local variables & parameters
                for (const [name, kind] of symbols.variables) {
                    if (added.has(name)) {
                        continue;
                    }
                    const itemKind =
                        kind === "const"
                            ? vscode.CompletionItemKind.Constant
                            : vscode.CompletionItemKind.Variable;
                    const item = new vscode.CompletionItem(name, itemKind);
                    item.detail = kind;
                    items.push(item);
                    added.add(name);
                }

                // 5. Built-in functions & types
                for (const builtin of BUILTINS) {
                    if (added.has(builtin.name)) {
                        continue;
                    }
                    const item = new vscode.CompletionItem(
                        builtin.name,
                        builtin.name === "Result"
                            ? vscode.CompletionItemKind.Struct
                            : vscode.CompletionItemKind.Function
                    );
                    item.detail = `builtin ${builtin.name}(${builtin.params.join(", ")})`;
                    item.documentation = new vscode.MarkdownString(builtin.doc);
                    item.insertText = makeCallSnippet(
                        builtin.name,
                        builtin.params
                    );
                    items.push(item);
                    added.add(builtin.name);
                }

                // 6. Keywords
                for (const kw of KEYWORDS) {
                    if (added.has(kw)) {
                        continue;
                    }
                    items.push(
                        new vscode.CompletionItem(
                            kw,
                            vscode.CompletionItemKind.Keyword
                        )
                    );
                }

                return items;
            },
        },
        "."
    );

    const hoverProvider = vscode.languages.registerHoverProvider(selector, {
        provideHover(document, position) {
            const range = document.getWordRangeAtPosition(
                position,
                /[a-zA-Z_][a-zA-Z0-9_]*/
            );
            if (!range) {
                return undefined;
            }
            const word = document.getText(range);

            const builtin = BUILTIN_MAP.get(word);
            if (builtin) {
                const md = new vscode.MarkdownString();
                md.appendCodeblock(
                    builtin.name === "Result"
                        ? `builtin struct Result { ${builtin.params.join(", ")} }`
                        : `builtin fn ${builtin.name}(${builtin.params.join(", ")})`,
                    "koda"
                );
                md.appendMarkdown(builtin.doc);
                return new vscode.Hover(md, range);
            }

            const symbols = scanDocument(document.getText());
            if (symbols.imports.has(word)) {
                const specifier = symbols.imports.get(word);
                const md = new vscode.MarkdownString();
                md.appendCodeblock(`import "${specifier}" as ${word}`, "koda");
                return new vscode.Hover(md, range);
            }

            if (STDLIB_MODULES.has(word)) {
                const md = new vscode.MarkdownString();
                md.appendCodeblock(`stdlib module "${word}"`, "koda");
                return new vscode.Hover(md, range);
            }

            if (symbols.functions.has(word)) {
                const params = symbols.functions.get(word);
                const md = new vscode.MarkdownString();
                md.appendCodeblock(`fn ${word}(${params.join(", ")})`, "koda");
                return new vscode.Hover(md, range);
            }

            if (symbols.structs.has(word)) {
                const fields = symbols.structs.get(word);
                const md = new vscode.MarkdownString();
                md.appendCodeblock(
                    `struct ${word} { ${fields.join(", ")} }`,
                    "koda"
                );
                return new vscode.Hover(md, range);
            }

            return undefined;
        },
    });

    context.subscriptions.push(
        semanticTokensProvider,
        completionProvider,
        hoverProvider
    );
}

function deactivate() {}

module.exports = {
    activate,
    deactivate,
};
