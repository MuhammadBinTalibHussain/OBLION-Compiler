// ============================================================================
//  OBLION Compiler - Grammar toolkit (Phase 1 & Phase 3 theory, executable)
//   * BNF loader, Chomsky classification
//   * left-recursion elimination (immediate + indirect), left factoring
//   * nullable / FIRST / FOLLOW sets
//   * LL(1) parsing table + table-driven predictive parser
//   * LR(0), SLR(1), CLR(1) and LALR(1) automata, tables and shift-reduce parser
//   * operator-precedence relations (LEADING / TRAILING) and parser
//   * ambiguity resolution: dangling-else (prefer shift / ELSE), operator
//     precedence & associativity for an ambiguous expression grammar
// ============================================================================
#pragma once
#include "common.h"
using namespace std;

struct Production {
    string lhs;
    vector<string> rhs;     // empty = epsilon
};

class Grammar {
public:
    string start;
    vector<Production> prods;
    vector<string> nonterms;    // in order of first definition
    set<string> terms;

    static Grammar parse(const string& text, string& err);
    void finalize();
    bool isNT(const string& s) const { return ntSet.count(s) > 0; }
    vector<int> prodsOf(const string& a) const;
    string prodStr(int i) const;
    void print(ostream& os) const;

    // analysis
    set<string> nullable;
    map<string, set<string>> first, follow;
    void computeFirstFollow();
    set<string> firstOfSeq(const vector<string>& seq, size_t from, bool& seqNullable) const;
    void printFirstFollow(ostream& os) const;

    // transformations
    Grammar eliminateLeftRecursion(vector<string>& log) const;
    Grammar leftFactor(vector<string>& log) const;
    vector<string> leftRecursiveNTs() const;
    string chomsky(vector<string>& justification) const;

private:
    set<string> ntSet;
    string freshName(const string& base) const;
};

// ---------------------------------------------------------------------------
//  LL(1)
// ---------------------------------------------------------------------------
class LL1Table {
public:
    void build(const Grammar& g);
    void print(ostream& os, size_t maxCols = 0) const;
    // input: terminal names (without $); trace lines appended to 'trace' (up to maxTrace)
    bool parse(const vector<string>& input, vector<string>& trace, size_t maxTrace,
               string& error, int& steps) const;
    vector<string> conflicts;
    bool isLL1() const { return unresolved == 0; }
    int unresolved = 0;
    const Grammar* g = nullptr;
    map<string, map<string, int>> table;   // [A][a] -> production
};

// ---------------------------------------------------------------------------
//  LR family
// ---------------------------------------------------------------------------
enum class LRKind { LR0, SLR1, CLR1, LALR1 };
string lrKindName(LRKind k);

struct LRAction {
    char type = 'e';   // s = shift, r = reduce, a = accept, e = error
    int target = 0;
    string str() const {
        if (type == 's') return "s" + to_string(target);
        if (type == 'r') return "r" + to_string(target);
        if (type == 'a') return "acc";
        return "";
    }
};

struct PrecInfo { int level; char assoc; };   // assoc: 'L', 'R', 'N'

class LRParser {
public:
    // builds the automaton for 'g' (augmented internally with S' -> S)
    void build(const Grammar& g, LRKind kind, const map<string, PrecInfo>* prec = nullptr);
    void printItems(ostream& os) const;
    void printTable(ostream& os) const;
    // semantic action callback for S-attributed translation (may be null)
    using SemFn = function<string(int prod, const vector<string>& rhs)>;
    bool parse(const vector<pair<string, string>>& input, vector<string>& trace,
               size_t maxTrace, string& error, int& steps, SemFn sem = nullptr, string* result = nullptr) const;

    LRKind kind = LRKind::LR0;
    Grammar aug;                       // augmented grammar, production 0 = S' -> S
    vector<string> termList; // terminals incl. $
    vector<vector<string>> stateItems;  // printable items per state
    vector<map<string, LRAction>> action;
    vector<map<string, int>> gotoTab;
    vector<string> conflicts;   // description of every conflict (and how it was resolved)
    int srConflicts = 0, rrConflicts = 0, resolved = 0;
    int states() const { return (int)action.size(); }

private:
    void setAction(int state, const string& t, LRAction a, const map<string, PrecInfo>* prec);
    int prodPrec(int p, const map<string, PrecInfo>* prec) const;
};

// ---------------------------------------------------------------------------
//  Operator precedence parsing
// ---------------------------------------------------------------------------
class OperatorPrecedence {
public:
    bool build(const Grammar& g, string& err);
    void print(ostream& os) const;
    bool parse(const vector<string>& input, vector<string>& trace, string& error) const;
    map<string, set<string>> leading, trailing;
    vector<string> termOrder;
    map<string, map<string, char>> rel;   // rel[a][b] in { '<', '=', '>' }
    vector<string> conflicts;
private:
    const Grammar* g = nullptr;
};
