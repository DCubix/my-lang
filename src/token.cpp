#include "lang/token.hpp"

const std::unordered_map<char, char> kEscapeSequences = {
    { '\\', '\\' }, { '\'', '\'' }, { '"', '"' },  { '0', '\0' },
    { 'n', '\n' },  { 'r', '\r' },  { 't', '\t' }, { 'b', '\b' },
    { 'f', '\f' },  { 'v', '\v' },  { '{', '{' },  { '}', '}' },
};

StrView TokenTypeName(TokenType type)
{
    switch (type)
    {
        // Structure
        case TokenType::Eof:
            return "Eof";
        case TokenType::Newline:
            return "Newline";

        // Literals and identifiers
        case TokenType::Identifier:
            return "Identifier";
        case TokenType::Number:
            return "Number";
        case TokenType::String:
            return "String";

        // String interpolation
        case TokenType::StringPart:
            return "StringPart";
        case TokenType::InterpStart:
            return "InterpStart";
        case TokenType::InterpEnd:
            return "InterpEnd";

        // Keywords
        case TokenType::KwLet:
            return "KwLet";
        case TokenType::KwConst:
            return "KwConst";
        case TokenType::KwFn:
            return "KwFn";
        case TokenType::KwClass:
            return "KwClass";
        case TokenType::KwInit:
            return "KwInit";
        case TokenType::KwThis:
            return "KwThis";
        case TokenType::KwSuper:
            return "KwSuper";
        case TokenType::KwIf:
            return "KwIf";
        case TokenType::KwElse:
            return "KwElse";
        case TokenType::KwFor:
            return "KwFor";
        case TokenType::KwIn:
            return "KwIn";
        case TokenType::KwBreak:
            return "KwBreak";
        case TokenType::KwContinue:
            return "KwContinue";
        case TokenType::KwReturn:
            return "KwReturn";
        case TokenType::KwMatch:
            return "KwMatch";
        case TokenType::KwTrue:
            return "KwTrue";
        case TokenType::KwFalse:
            return "KwFalse";
        case TokenType::KwNil:
            return "KwNil";
        case TokenType::KwImport:
            return "KwImport";

        // Operators
        case TokenType::Plus:
            return "Plus";
        case TokenType::Minus:
            return "Minus";
        case TokenType::Star:
            return "Star";
        case TokenType::Slash:
            return "Slash";
        case TokenType::Percent:
            return "Percent";
        case TokenType::Equal:
            return "Equal";
        case TokenType::PlusEqual:
            return "PlusEqual";
        case TokenType::MinusEqual:
            return "MinusEqual";
        case TokenType::StarEqual:
            return "StarEqual";
        case TokenType::SlashEqual:
            return "SlashEqual";
        case TokenType::EqualEqual:
            return "EqualEqual";
        case TokenType::BangEqual:
            return "BangEqual";
        case TokenType::PercentEqual:
            return "PercentEqual";
        case TokenType::Less:
            return "Less";
        case TokenType::Greater:
            return "Greater";
        case TokenType::LessEqual:
            return "LessEqual";
        case TokenType::GreaterEqual:
            return "GreaterEqual";
        case TokenType::Bang:
            return "Bang";
        case TokenType::AmpAmp:
            return "AmpAmp";
        case TokenType::PipePipe:
            return "PipePipe";
        case TokenType::QuestionQuestion:
            return "QuestionQuestion";
        case TokenType::BitAnd:
            return "BitAnd";
        case TokenType::BitOr:
            return "BitOr";
        case TokenType::BitXor:
            return "BitXor";
        case TokenType::BitNot:
            return "BitNot";
        case TokenType::BitAndEqual:
            return "BitAndEqual";
        case TokenType::BitOrEqual:
            return "BitOrEqual";
        case TokenType::BitXorEqual:
            return "BitXorEqual";
        case TokenType::LShift:
            return "LShift";
        case TokenType::RShift:
            return "RShift";
        case TokenType::LShiftEqual:
            return "LShiftEqual";
        case TokenType::RShiftEqual:
            return "RShiftEqual";
        case TokenType::Colon:
            return "Colon";
        case TokenType::Question:
            return "Question";
        case TokenType::LParen:
            return "LParen";
        case TokenType::RParen:
            return "RParen";
        case TokenType::LBrace:
            return "LBrace";
        case TokenType::RBrace:
            return "RBrace";
        case TokenType::LBracket:
            return "LBracket";
        case TokenType::RBracket:
            return "RBracket";
        case TokenType::Comma:
            return "Comma";
        case TokenType::Dot:
            return "Dot";
        case TokenType::Semicolon:
            return "Semicolon";
        case TokenType::Underscore:
            return "Underscore";
        case TokenType::Arrow:
            return "Arrow";
        case TokenType::DotDot:
            return "DotDot";
    }
    return "Unknown";
}
