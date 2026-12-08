// ============================================================================
//  OBLION Compiler - token definitions
// ============================================================================
#pragma once
#include "common.h"
using namespace std;

enum class TT {
    // ---- keywords / reserved words ----
    KW_OBLION, KW_MAIN, KW_FUNC, KW_GIVE,
    KW_NUM, KW_REAL, KW_LETTER, KW_TEXT, KW_FLAG, KW_VOID,
    KW_TRUE, KW_FALSE,
    KW_IF, KW_ELSE,
    KW_CHOOSE, KW_OPTION, KW_OTHERWISE, KW_STOP, KW_SKIP,
    KW_FOR, KW_WHILE, KW_DO,
    KW_AND, KW_OR, KW_NOT,
    KW_SHOW, KW_ASK,
    // ---- identifiers and literals ----
    ID, NUM_LIT, REAL_LIT, CHAR_LIT, STR_LIT,
    // ---- arithmetic operators ----
    PLUS, MINUS, STAR, SLASH, PERCENT, INC, DEC,
    // ---- assignment operators ----
    ASSIGN, PLUS_ASSIGN, MINUS_ASSIGN, STAR_ASSIGN, SLASH_ASSIGN, PERCENT_ASSIGN,
    // ---- relational operators ----
    EQ, NE, LT, LE, GT, GE,
    // ---- delimiters ----
    LPAREN, RPAREN, LBRACE, RBRACE, LBRACKET, RBRACKET, SEMI, COMMA, COLON,
    END_OF_FILE, ERROR
};

struct Token {
    TT type = TT::ERROR;
    string lexeme;
    int line = 0, col = 0;
    Value value;              // literal value (for literals only)
};

// keyword table: reserved words are recognised by lookup after an identifier is scanned
inline const map<string, TT>& keywordTable() {
    static const map<string, TT> kw = {
        {"OBLION", TT::KW_OBLION}, {"MAIN", TT::KW_MAIN}, {"FUNC", TT::KW_FUNC},
        {"GIVE", TT::KW_GIVE}, {"NUM", TT::KW_NUM}, {"REAL", TT::KW_REAL},
        {"LETTER", TT::KW_LETTER}, {"TEXT", TT::KW_TEXT}, {"FLAG", TT::KW_FLAG},
        {"VOID", TT::KW_VOID}, {"TRUE", TT::KW_TRUE}, {"FALSE", TT::KW_FALSE},
        {"IF", TT::KW_IF}, {"ELSE", TT::KW_ELSE}, {"CHOOSE", TT::KW_CHOOSE},
        {"OPTION", TT::KW_OPTION}, {"OTHERWISE", TT::KW_OTHERWISE},
        {"STOP", TT::KW_STOP}, {"SKIP", TT::KW_SKIP}, {"FOR", TT::KW_FOR},
        {"WHILE", TT::KW_WHILE}, {"DO", TT::KW_DO}, {"AND", TT::KW_AND},
        {"OR", TT::KW_OR}, {"NOT", TT::KW_NOT}, {"SHOW", TT::KW_SHOW},
        {"ASK", TT::KW_ASK},
    };
    return kw;
}

// Name of the token class (shown in the token table)
inline string tokenClass(TT t) {
    if (t <= TT::KW_ASK) {
        if (t == TT::KW_TRUE || t == TT::KW_FALSE) return "BOOL_LITERAL";
        if (t == TT::KW_AND || t == TT::KW_OR || t == TT::KW_NOT) return "LOGICAL_OP";
        return "KEYWORD";
    }
    switch (t) {
        case TT::ID: return "IDENTIFIER";
        case TT::NUM_LIT: return "NUM_LITERAL";
        case TT::REAL_LIT: return "REAL_LITERAL";
        case TT::CHAR_LIT: return "LETTER_LITERAL";
        case TT::STR_LIT: return "TEXT_LITERAL";
        case TT::PLUS: case TT::MINUS: case TT::STAR: case TT::SLASH: case TT::PERCENT:
        case TT::INC: case TT::DEC: return "ARITH_OP";
        case TT::ASSIGN: case TT::PLUS_ASSIGN: case TT::MINUS_ASSIGN: case TT::STAR_ASSIGN:
        case TT::SLASH_ASSIGN: case TT::PERCENT_ASSIGN: return "ASSIGN_OP";
        case TT::EQ: case TT::NE: case TT::LT: case TT::LE: case TT::GT: case TT::GE: return "RELATIONAL_OP";
        case TT::END_OF_FILE: return "EOF";
        case TT::ERROR: return "ERROR";
        default: return "DELIMITER";
    }
}

// Terminal symbol name used by the grammar (oblion.bnf) and the table-driven parsers
inline string terminalName(TT t) {
    for (auto& kv : keywordTable()) if (kv.second == t) return kv.first;
    switch (t) {
        case TT::ID: return "id";
        case TT::NUM_LIT: return "num_lit";
        case TT::REAL_LIT: return "real_lit";
        case TT::CHAR_LIT: return "char_lit";
        case TT::STR_LIT: return "str_lit";
        case TT::PLUS: return "+"; case TT::MINUS: return "-"; case TT::STAR: return "*";
        case TT::SLASH: return "/"; case TT::PERCENT: return "%";
        case TT::INC: return "++"; case TT::DEC: return "--";
        case TT::ASSIGN: return "="; case TT::PLUS_ASSIGN: return "+=";
        case TT::MINUS_ASSIGN: return "-="; case TT::STAR_ASSIGN: return "*=";
        case TT::SLASH_ASSIGN: return "/="; case TT::PERCENT_ASSIGN: return "%=";
        case TT::EQ: return "=="; case TT::NE: return "!="; case TT::LT: return "<";
        case TT::LE: return "<="; case TT::GT: return ">"; case TT::GE: return ">=";
        case TT::LPAREN: return "("; case TT::RPAREN: return ")";
        case TT::LBRACE: return "{"; case TT::RBRACE: return "}";
        case TT::LBRACKET: return "["; case TT::RBRACKET: return "]";
        case TT::SEMI: return ";"; case TT::COMMA: return ","; case TT::COLON: return ":";
        case TT::END_OF_FILE: return "$";
        default: return "<error>";
    }
}

// readable description used in syntax error messages
inline string tokenDesc(TT t) {
    switch (t) {
        case TT::ID: return "identifier";
        case TT::NUM_LIT: return "NUM literal";
        case TT::REAL_LIT: return "REAL literal";
        case TT::CHAR_LIT: return "LETTER literal";
        case TT::STR_LIT: return "TEXT literal";
        case TT::END_OF_FILE: return "end of file";
        default: return "'" + terminalName(t) + "'";
    }
}
