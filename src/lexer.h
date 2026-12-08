// ============================================================================
//  OBLION Compiler - Phase 2: Lexical Analysis
//  * two-buffer input scheme with sentinels (input buffering)
//  * table-driven DFA for identifiers / keywords and numeric literals
//  * hand-coded DFA paths for operators, strings, characters and comments
//  * panic-mode lexical error recovery
// ============================================================================
#pragma once
#include "token.h"
using namespace std;

// ---------------------------------------------------------------------------
//  Input buffering: buffer pair with sentinels (Aho/Lam/Sethi/Ullman 3.2)
//    [ half 0 (N chars) | EOF ][ half 1 (N chars) | EOF ]
//  A '\0' sentinel marks the end of each half, so the common path needs only
//  one test per character.  Positions are tracked as absolute offsets so that
//  retract() can safely move back across the boundary between the halves.
// ---------------------------------------------------------------------------
class InputBuffer {
public:
    static const int N = 64;             // half size (small on purpose: shows reloads)
    explicit InputBuffer(const string& source);
    char next();                         // return current char, advance forward
    char peek();                         // current char without advancing
    void retract(int n = 1);             // move forward pointer back n chars
    int reloads() const { return reloadCount; }
private:
    void loadHalf(int h);
    string src;                     // the "file" being read
    size_t srcPos = 0;                   // how much of the file has been loaded
    char buf[2 * (N + 1)];
    int fp = 0;                          // forward pointer (index into buf)
    int newest = -1;                     // half that holds the most recently loaded data
    int eofIndex = -1;                   // index of the sentinel that marks the real end of input
    int eofOver = 0;                     // reads past EOF (so retract stays consistent)
    int reloadCount = 0;
};

// Character classes of the table-driven DFA
enum CharClass { CC_LETTER, CC_DIGIT, CC_UNDERSCORE, CC_DOT, CC_EXP, CC_SIGN, CC_OTHER, CC_COUNT };

class Lexer {
public:
    Lexer(const string& source, Diagnostics& diag);
    vector<Token> tokenize();

    // DFA description for the report
    static void printDFA(ostream& os);
    static void printRegularDefinitions(ostream& os);
    int bufferReloads() const { return in.reloads(); }

private:
    Token scanToken();
    Token scanIdentOrNumber(char first);
    Token scanString();
    Token scanChar();
    bool skipWhitespaceAndComments();
    char readEscape(int line, int col, bool& ok);
    char get();                // next char with line/col bookkeeping
    void unget();
    static CharClass classOf(char c);

    InputBuffer in;
    Diagnostics& diag;
    int line = 1, col = 1;
    vector<pair<int, int>> history;  // (line,col) before each get(), for retract
    int tokLine = 1, tokCol = 1;
};

// The transition table of the identifier/number DFA (state x char-class -> state)
// States:  0 start, 1 ident, 2 int, 3 dot-seen, 4 fraction, 5 exp-seen, 6 exp-sign, 7 exponent
//         -1 = no transition (dead)
extern const int DFA_TABLE[8][CC_COUNT];
extern const bool DFA_ACCEPT[8];
extern const char* DFA_STATE_NAME[8];
