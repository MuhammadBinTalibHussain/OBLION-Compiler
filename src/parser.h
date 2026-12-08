// ============================================================================
//  OBLION Compiler - Phase 3: Syntax Analysis (recursive-descent parser)
//  Each grammar non-terminal of grammar/oblion.bnf (after left-recursion removal
//  and left factoring) is implemented by one parsing function.  Builds the AST.
//  Error handling: panic-mode recovery with synchronising tokens.
// ============================================================================
#pragma once
#include "ast.h"
#include "token.h"
using namespace std;

class Parser {
public:
    Parser(const vector<Token>& tokens, Diagnostics& diag, bool trace);
    NodePtr parseProgram();
    const vector<string>& trace() const { return traceLines; }
    // L-attributed evaluation log of declarations  (D -> T L ; L.inh = T.type)
    const vector<string>& lattrLog() const { return lattr; }

private:
    struct SyntaxError {};
    struct TraceGuard {
        Parser& p;
        TraceGuard(Parser& pp, const char* name);
        ~TraceGuard();
    };

    // token helpers
    const Token& cur() const { return toks[pos]; }
    const Token& peekTok(int k = 1) const { return toks[min(pos + k, toks.size() - 1)]; }
    bool check(TT t) const { return cur().type == t; }
    bool accept(TT t);
    Token expect(TT t, const string& context);
    [[noreturn]] void fail(const string& msg);
    void syncStatement();
    void syncGlobal();
    bool isTypeToken(TT t) const;
    bool isStmtStart(TT t) const;
    BaseType tokenToType(TT t) const;

    // grammar
    NodePtr globalItem();
    NodePtr funcDecl();
    NodePtr varDecl(bool requireSemi = true);
    NodePtr declarator(BaseType inh);
    NodePtr block();
    NodePtr statement();
    NodePtr idStatement();
    NodePtr assignmentTail(NodePtr target);
    NodePtr ifStmt();
    NodePtr switchStmt();
    NodePtr whileStmt();
    NodePtr doStmt();
    NodePtr forStmt();
    NodePtr forInit();
    NodePtr forUpdate();
    NodePtr returnStmt();
    NodePtr showStmt();
    NodePtr askStmt();
    NodePtr lvalue();
    NodePtr expr();
    NodePtr orExpr();
    NodePtr andExpr();
    NodePtr eqExpr();
    NodePtr relExpr();
    NodePtr addExpr();
    NodePtr mulExpr();
    NodePtr unary();
    NodePtr primary();
    vector<NodePtr> argList(TT closer);

    const vector<Token>& toks;
    size_t pos = 0;
    Diagnostics& diag;
    bool tracing;
    int depth = 0;
    int errorCount = 0;
    vector<string> traceLines;
    vector<string> lattr;
};
