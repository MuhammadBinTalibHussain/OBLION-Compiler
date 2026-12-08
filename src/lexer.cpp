// ============================================================================
//  OBLION Compiler - Phase 2: Lexical Analysis (implementation)
// ============================================================================
#include "lexer.h"
using namespace std;

// ---------------------------------------------------------------------------
//  Table-driven DFA for identifiers and numeric literals
//      classes:  L(letter) D(digit) _ . E(e/E) S(+/-) O(other)
// ---------------------------------------------------------------------------
const int DFA_TABLE[8][CC_COUNT] = {
    //  L   D   _   .   E   S   O
    {   1,  2,  1, -1,  1, -1, -1 },  // 0 start
    {   1,  1,  1, -1,  1, -1, -1 },  // 1 identifier       (accept: ID / keyword)
    {  -1,  2, -1,  3,  5, -1, -1 },  // 2 integer part     (accept: NUM_LIT)
    {  -1,  4, -1, -1, -1, -1, -1 },  // 3 '.' seen
    {  -1,  4, -1, -1,  5, -1, -1 },  // 4 fraction         (accept: REAL_LIT)
    {  -1,  7, -1, -1, -1,  6, -1 },  // 5 'e' seen
    {  -1,  7, -1, -1, -1, -1, -1 },  // 6 exponent sign
    {  -1,  7, -1, -1, -1, -1, -1 },  // 7 exponent digits  (accept: REAL_LIT)
};
const bool DFA_ACCEPT[8] = {false, true, true, false, true, false, false, true};
const char* DFA_STATE_NAME[8] = {"q0 start", "q1 ident", "q2 int", "q3 dot",
                                 "q4 frac", "q5 exp", "q6 expsign", "q7 expdig"};

// ---------------------------------------------------------------------------
//  InputBuffer  (buffer pair with sentinels)
//     half 0 : buf[0 .. N-1],      sentinel buf[N]
//     half 1 : buf[N+1 .. 2N],     sentinel buf[2N+1]
// ---------------------------------------------------------------------------
static const int H0_END = InputBuffer::N;            // sentinel index of half 0
static const int H1_END = 2 * InputBuffer::N + 1;    // sentinel index of half 1

InputBuffer::InputBuffer(const string& source) : src(source) {
    for (char& c : src) if (c == '\0') c = '\x01';   // NUL is reserved as the sentinel
    newest = -1;
    loadHalf(0);
    fp = 0;
}

void InputBuffer::loadHalf(int h) {
    int base = (h == 0) ? 0 : N + 1;
    int k = 0;
    while (k < N && srcPos < src.size()) buf[base + k++] = src[srcPos++];
    buf[base + k] = '\0';            // sentinel: end of half, or real EOF if k < N
    if (k < N) eofIndex = base + k; // remember where the real end of input is
    newest = h;
    reloadCount++;
}

char InputBuffer::next() {
    if (eofOver > 0) { eofOver++; return '\0'; }
    char c = buf[fp];
    if (c == '\0') {                               // only ONE test in the common case
        if (fp == H0_END && fp != eofIndex) {      // end of first half
            if (newest == 0) loadHalf(1);          // reload unless already loaded (after retract)
            fp = N + 1;
        } else if (fp == H1_END && fp != eofIndex) {  // end of second half
            if (newest == 1) loadHalf(0);
            fp = 0;
        } else {                                   // sentinel inside a half: real end of input
            eofOver = 1;
            return '\0';
        }
        c = buf[fp];
        if (c == '\0' && fp == eofIndex) { eofOver = 1; return '\0'; }
    }
    fp++;
    return c;
}

char InputBuffer::peek() {
    char c = next();
    retract(1);
    return c;
}

void InputBuffer::retract(int n) {
    while (n-- > 0) {
        if (eofOver > 0) { eofOver--; continue; }
        if (fp == 0) fp = 2 * N;              // back from start of half 0 to end of half 1
        else if (fp == N + 1) fp = N - 1;     // back from start of half 1 to end of half 0
        else fp--;
    }
}

// ---------------------------------------------------------------------------
//  Lexer
// ---------------------------------------------------------------------------
Lexer::Lexer(const string& source, Diagnostics& d) : in(source), diag(d) {}

CharClass Lexer::classOf(char c) {
    if (c == 'e' || c == 'E') return CC_EXP;
    if (isalpha((unsigned char)c)) return CC_LETTER;
    if (isdigit((unsigned char)c)) return CC_DIGIT;
    if (c == '_') return CC_UNDERSCORE;
    if (c == '.') return CC_DOT;
    if (c == '+' || c == '-') return CC_SIGN;
    return CC_OTHER;
}

char Lexer::get() {
    char c = in.next();
    history.push_back({line, col});
    if (c == '\n') { line++; col = 1; }
    else if (c != '\0') col++;
    return c;
}

void Lexer::unget() {
    in.retract(1);
    if (!history.empty()) {
        line = history.back().first;
        col = history.back().second;
        history.pop_back();
    }
}

bool Lexer::skipWhitespaceAndComments() {
    for (;;) {
        char c = get();
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
        if (c == '/') {
            char d = get();
            if (d == '/') {                                 // single-line comment
                char e;
                do { e = get(); } while (e != '\n' && e != '\0');
                continue;
            }
            if (d == '*') {                                 // multi-line comment
                int sl = line, sc = col - 2;
                char prev = 0, e;
                for (;;) {
                    e = get();
                    if (e == '\0') {
                        diag.error("lexical", sl, sc, "unterminated multi-line comment '/*'");
                        return false;
                    }
                    if (prev == '*' && e == '/') break;
                    prev = e;
                }
                continue;
            }
            unget();
        }
        unget();
        return true;
    }
}

Token Lexer::scanToken() {
    Token t;
    if (!skipWhitespaceAndComments()) { t.type = TT::END_OF_FILE; t.line = line; t.col = col; return t; }
    tokLine = line; tokCol = col;
    char c = get();
    t.line = tokLine; t.col = tokCol;
    if (c == '\0') { t.type = TT::END_OF_FILE; t.lexeme = "$"; return t; }

    CharClass cc = classOf(c);
    if (cc == CC_LETTER || cc == CC_EXP || cc == CC_UNDERSCORE || cc == CC_DIGIT)
        return scanIdentOrNumber(c);
    if (c == '"') return scanString();
    if (c == '\'') return scanChar();

    auto make = [&](TT type, const string& lx) { t.type = type; t.lexeme = lx; return t; };
    auto two = [&](char expect, TT yes, const string& lxYes, TT no, const string& lxNo) {
        char d = get();
        if (d == expect) return make(yes, lxYes);
        unget();                                       // retract: lookahead char not part of token
        return make(no, lxNo);
    };
    switch (c) {
        case '+': {
            char d = get();
            if (d == '+') return make(TT::INC, "++");
            if (d == '=') return make(TT::PLUS_ASSIGN, "+=");
            unget(); return make(TT::PLUS, "+");
        }
        case '-': {
            char d = get();
            if (d == '-') return make(TT::DEC, "--");
            if (d == '=') return make(TT::MINUS_ASSIGN, "-=");
            unget(); return make(TT::MINUS, "-");
        }
        case '*': return two('=', TT::STAR_ASSIGN, "*=", TT::STAR, "*");
        case '/': return two('=', TT::SLASH_ASSIGN, "/=", TT::SLASH, "/");
        case '%': return two('=', TT::PERCENT_ASSIGN, "%=", TT::PERCENT, "%");
        case '=': return two('=', TT::EQ, "==", TT::ASSIGN, "=");
        case '!': return two('=', TT::NE, "!=", TT::KW_NOT, "!");
        case '<': return two('=', TT::LE, "<=", TT::LT, "<");
        case '>': return two('=', TT::GE, ">=", TT::GT, ">");
        case '&': {
            char d = get();
            if (d == '&') return make(TT::KW_AND, "&&");
            unget();
            diag.error("lexical", tokLine, tokCol, "illegal character '&' (did you mean '&&' or AND?)");
            return make(TT::ERROR, "&");
        }
        case '|': {
            char d = get();
            if (d == '|') return make(TT::KW_OR, "||");
            unget();
            diag.error("lexical", tokLine, tokCol, "illegal character '|' (did you mean '||' or OR?)");
            return make(TT::ERROR, "|");
        }
        case '(': return make(TT::LPAREN, "(");
        case ')': return make(TT::RPAREN, ")");
        case '{': return make(TT::LBRACE, "{");
        case '}': return make(TT::RBRACE, "}");
        case '[': return make(TT::LBRACKET, "[");
        case ']': return make(TT::RBRACKET, "]");
        case ';': return make(TT::SEMI, ";");
        case ',': return make(TT::COMMA, ",");
        case ':': return make(TT::COLON, ":");
        default: break;
    }
    // panic mode: report and skip the offending character
    string shown = (c >= 32 && c < 127) ? string(1, c) : "\\x" + to_string((unsigned char)c);
    diag.error("lexical", tokLine, tokCol, "illegal character '" + shown + "'");
    return make(TT::ERROR, shown);
}

Token Lexer::scanIdentOrNumber(char first) {
    Token t; t.line = tokLine; t.col = tokCol;
    string lex(1, first);
    int state = DFA_TABLE[0][classOf(first)];
    for (;;) {
        char c = get();
        int ns = (c == '\0') ? -1 : DFA_TABLE[state][classOf(c)];
        if (ns < 0) { unget(); break; }
        state = ns;
        lex += c;
    }
    t.lexeme = lex;

    if (state == 1) {                                         // identifier or keyword
        auto it = keywordTable().find(lex);
        if (it != keywordTable().end()) {
            t.type = it->second;
            if (t.type == TT::KW_TRUE) t.value = Value::flag(true);
            if (t.type == TT::KW_FALSE) t.value = Value::flag(false);
            return t;
        }
        t.type = TT::ID;
        if (lex.size() > 31) {
            diag.error("lexical", t.line, t.col, "identifier '" + lex + "' exceeds 31 characters");
            t.lexeme = lex.substr(0, 31);
        }
        string up = lex;
        for (auto& ch : up) ch = (char)toupper((unsigned char)ch);
        if (up != lex && keywordTable().count(up))
            diag.warn("lexical", t.line, t.col, "identifier '" + lex + "' looks like keyword '" + up +
                                                    "' (keywords are case-sensitive)");
        return t;
    }

    // numeric literal: digits glued to letters is an invalid identifier like 9abc
    char c = get();
    if (isalpha((unsigned char)c) || c == '_') {
        string bad = lex;
        while (isalnum((unsigned char)c) || c == '_') { bad += c; c = get(); }
        unget();
        diag.error("lexical", t.line, t.col, "invalid identifier '" + bad + "' (identifiers cannot start with a digit)");
        t.type = TT::ERROR; t.lexeme = bad;
        return t;
    }
    unget();

    if (!DFA_ACCEPT[state]) {
        string why = state == 3 ? "digit expected after '.'" : "digit expected in exponent";
        diag.error("lexical", t.line, t.col, "malformed numeric literal '" + lex + "': " + why);
        t.type = TT::ERROR;
        return t;
    }
    if (state == 2) {
        t.type = TT::NUM_LIT;
        if (lex.size() > 10 || stoll(lex) > 2147483647LL) {
            diag.error("lexical", t.line, t.col, "NUM literal '" + lex + "' out of range (max 2147483647)");
            t.value = Value::num(0);
        } else t.value = Value::num(stoll(lex));
    } else {
        t.type = TT::REAL_LIT;
        t.value = Value::real(stod(lex));
    }
    return t;
}

char Lexer::readEscape(int l, int c, bool& ok) {
    char e = get();
    ok = true;
    switch (e) {
        case 'n': return '\n';
        case 't': return '\t';
        case '0': return '\0';
        case '\\': return '\\';
        case '"': return '"';
        case '\'': return '\'';
        default:
            ok = false;
            diag.error("lexical", l, c, string("invalid escape sequence '\\") + (e ? string(1, e) : "") + "'");
            if (e == '\0' || e == '\n') unget();
            return e;
    }
}

Token Lexer::scanString() {
    Token t; t.line = tokLine; t.col = tokCol;
    string val, lex = "\"";
    for (;;) {
        char c = get();
        if (c == '\0' || c == '\n') {
            if (c == '\n') unget();
            diag.error("lexical", t.line, t.col, "unterminated TEXT literal (missing closing '\"')");
            t.type = TT::ERROR; t.lexeme = lex;
            return t;
        }
        lex += c;
        if (c == '"') break;
        if (c == '\\') {
            bool ok; int l = line, cl = col - 1;
            char raw = in.peek();
            char e = readEscape(l, cl, ok);
            if (raw != '\n' && raw != '\0') lex += raw;
            if (ok) val += e;
            continue;
        }
        val += c;
    }
    t.type = TT::STR_LIT; t.lexeme = lex; t.value = Value::text(val);
    return t;
}

Token Lexer::scanChar() {
    Token t; t.line = tokLine; t.col = tokCol;
    string lex = "'";
    string chars;
    for (;;) {
        char c = get();
        if (c == '\0' || c == '\n') {
            if (c == '\n') unget();
            diag.error("lexical", t.line, t.col, "unterminated LETTER literal (missing closing ')");
            t.type = TT::ERROR; t.lexeme = lex;
            return t;
        }
        lex += c;
        if (c == '\'') break;
        if (c == '\\') {
            bool ok;
            char raw = in.peek();
            char e = readEscape(line, col - 1, ok);
            if (raw != '\n' && raw != '\0') lex += raw;
            chars += e;
            continue;
        }
        chars += c;
    }
    t.lexeme = lex;
    if (chars.size() != 1) {
        diag.error("lexical", t.line, t.col, chars.empty() ? "empty LETTER literal ''"
                   : "LETTER literal " + lex + " must contain exactly one character");
        t.type = TT::ERROR;
        return t;
    }
    t.type = TT::CHAR_LIT;
    t.value = Value::letter(chars[0]);
    return t;
}

vector<Token> Lexer::tokenize() {
    vector<Token> out;
    for (;;) {
        Token t = scanToken();
        if (t.type == TT::ERROR) continue;            // error already reported; skip (panic mode)
        out.push_back(t);
        if (t.type == TT::END_OF_FILE) break;
    }
    return out;
}

// ---------------------------------------------------------------------------
//  Report helpers
// ---------------------------------------------------------------------------
void Lexer::printRegularDefinitions(ostream& os) {
    os << "  letter      -> [A-Za-z]\n"
          "  digit       -> [0-9]\n"
          "  id          -> (letter | _)(letter | digit | _)*          (max 31 chars, not a keyword)\n"
          "  keyword     -> OBLION|MAIN|FUNC|GIVE|NUM|REAL|LETTER|TEXT|FLAG|VOID|TRUE|FALSE|IF|ELSE\n"
          "                 |CHOOSE|OPTION|OTHERWISE|STOP|SKIP|FOR|WHILE|DO|AND|OR|NOT|SHOW|ASK\n"
          "  num_lit     -> digit+\n"
          "  real_lit    -> digit+ . digit+ ( (e|E) (+|-)? digit+ )?  |  digit+ (e|E) (+|-)? digit+\n"
          "  char_lit    -> ' ( [^'\\\\\\n] | escape ) '\n"
          "  str_lit     -> \" ( [^\"\\\\\\n] | escape )* \"\n"
          "  escape      -> \\\\ (n | t | 0 | \\\\ | \" | ')\n"
          "  arith_op    -> + | - | * | / | % | ++ | --\n"
          "  assign_op   -> = | += | -= | *= | /= | %=\n"
          "  relop       -> == | != | < | <= | > | >=\n"
          "  logical_op  -> AND | OR | NOT | && | || | !\n"
          "  delimiter   -> ( | ) | { | } | [ | ] | ; | , | :\n"
          "  comment     -> // [^\\n]*   |   /* ( [^*] | *+[^*/] )* *+ /\n"
          "  whitespace  -> ( blank | \\t | \\r | \\n )+\n";
}

void Lexer::printDFA(ostream& os) {
    os << "  DFA 1: identifiers, keywords and numeric literals (table-driven, src/lexer.cpp)\n";
    os << "  classes: L=letter D=digit _=underscore .=dot E=e/E S=+/- O=other\n\n";
    TextTable tt({"state", "L", "D", "_", ".", "E", "S", "O", "accepting"});
    const char* acc[8] = {"", "ID / keyword", "NUM_LIT", "", "REAL_LIT", "", "", "REAL_LIT"};
    for (int s = 0; s < 8; s++) {
        vector<string> row{DFA_STATE_NAME[s]};
        for (int c = 0; c < CC_COUNT; c++)
            row.push_back(DFA_TABLE[s][c] < 0 ? "-" : "q" + to_string(DFA_TABLE[s][c]));
        row.push_back(DFA_ACCEPT[s] ? string("yes: ") + acc[s] : "no");
        tt.add(row);
    }
    tt.print(os);
    os << "\n  DFA 2: operators (hand-coded, one-character lookahead + retract)\n"
          "    q0 --'+'--> q1 --'+'--> [++]   q1 --'='--> [+=]   q1 --other/retract--> [+]\n"
          "    q0 --'-'--> q2 --'-'--> [--]   q2 --'='--> [-=]   q2 --other/retract--> [-]\n"
          "    q0 --'*'|'/'|'%'--> q3 --'='--> [op=]             q3 --other/retract--> [op]\n"
          "    q0 --'='--> q4 --'='--> [==]   q4 --other/retract--> [=]\n"
          "    q0 --'!'--> q5 --'='--> [!=]   q5 --other/retract--> [! = NOT]\n"
          "    q0 --'<'--> q6 --'='--> [<=]   q6 --other/retract--> [<]\n"
          "    q0 --'>'--> q7 --'='--> [>=]   q7 --other/retract--> [>]\n"
          "    q0 --'&'--> q8 --'&'--> [&& = AND]   q8 --other--> LEXICAL ERROR\n"
          "    q0 --'|'--> q9 --'|'--> [|| = OR]    q9 --other--> LEXICAL ERROR\n"
          "\n  DFA 3: literals and comments\n"
          "    q0 --'\"'--> s1 --[^\"\\\\\\n]--> s1 --'\\\\'--> s2 --esc--> s1 --'\"'--> [str_lit]   s1 --\\n|EOF--> ERROR\n"
          "    q0 --'\\''--> c1 --char|esc--> c2 --'\\''--> [char_lit]                       otherwise ERROR\n"
          "    q0 --'/'--> m1 --'/'--> m2 --[^\\n]--> m2 --\\n--> (skip comment)\n"
          "                 m1 --'*'--> m3 --'*'--> m4 --'/'--> (skip comment)   m3/m4 --EOF--> ERROR\n";
}
