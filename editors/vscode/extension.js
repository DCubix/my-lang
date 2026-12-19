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
];

const BUILTINS = [
    // Core
    {
        name: "print",
        params: ["...values"],
        doc: "Print one or more values separated by spaces.",
    },
    {
        name: "clock",
        params: [],
        doc: "Return elapsed time in seconds.",
    },
    {
        name: "len",
        params: ["value"],
        doc: "Return the length of a string, list, or map.",
    },
    {
        name: "type",
        params: ["value"],
        doc: "Return the runtime type name of a value as a string.",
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

    // Overloaded
    {
        name: "find",
        params: ["target", "needle"],
        doc: "Find the index of needle in a list or string (or -1 if not found).",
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
        const alias = match[3] || path.basename(specifier, path.extname(specifier));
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
            .map((p) => p.trim())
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
    const selector = { language: "koda", scheme: "file" };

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

                // 4. Built-in functions
                for (const builtin of BUILTINS) {
                    if (added.has(builtin.name)) {
                        continue;
                    }
                    const item = new vscode.CompletionItem(
                        builtin.name,
                        vscode.CompletionItemKind.Function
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

                // 5. Keywords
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
                    `builtin fn ${builtin.name}(${builtin.params.join(", ")})`,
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

    context.subscriptions.push(completionProvider, hoverProvider);
}

function deactivate() {}

module.exports = {
    activate,
    deactivate,
};
