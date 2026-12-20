#pragma once

#include "source.hpp"
#include <unordered_map>

namespace koda
{
enum class TokenType
{
    // Structure
    Eof,
    Newline,

    // Literals and identifiers
    Identifier,
    Number,
    String,

    // String interpolation
    StringPart,
    InterpStart,
    InterpEnd,

    // Keywords
    KwLet,
    KwConst,
    KwFn,
    KwStruct,
    KwSelf,
    KwIf,
    KwElse,
    KwFor,
    KwIn,
    KwBreak,
    KwContinue,
    KwReturn,
    KwMatch,
    KwTrue,
    KwFalse,
    KwNil,
    KwImport,
    KwCatch,

    // Operators
    Plus,
    Minus,
    Star,
    Slash,
    Percent,
    Equal,

    // Compound Assignment Operators
    PlusEqual,
    MinusEqual,
    StarEqual,
    SlashEqual,
    EqualEqual,
    BangEqual,
    PercentEqual,

    Less,
    Greater,
    LessEqual,
    GreaterEqual,
    Bang,
    AmpAmp,
    PipePipe,
    QuestionQuestion,
    BitAnd,
    BitOr,
    BitXor,
    BitNot,
    BitAndEqual,
    BitOrEqual,
    BitXorEqual,
    LShift,
    RShift,
    LShiftEqual,
    RShiftEqual,
    Colon,
    Question,
    LParen,
    RParen,
    LBrace,
    RBrace,
    LBracket,
    RBracket,
    Comma,
    Dot,
    Semicolon,
    Underscore,
    Arrow, // =>
    DotDot,
};

struct Token
{
    TokenType type{ TokenType::Eof };
    SourceSpan span{};
    StrView lexeme{};
};

StrView TokenTypeName(TokenType type);
extern const std::unordered_map<char, char> kEscapeSequences;
} // namespace koda
