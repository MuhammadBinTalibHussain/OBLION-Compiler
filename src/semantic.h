// ============================================================================
//  OBLION Compiler - Phase 4: Semantic Analysis
//   * symbol tables and scope management
//   * type checking, type equivalence and (implicit / explicit) type conversion
//   * function argument / return type validation, overload resolution
//   * undeclared / redeclared identifiers, misuse of STOP/SKIP, CHOOSE checks
//  The AST is decorated with types, resolved symbols and conversion nodes.
// ============================================================================
#pragma once
#include "symtab.h"
using namespace std;

class SemanticAnalyzer {
public:
    SemanticAnalyzer(Diagnostics& d, SymbolTable& st) : diag(d), syms(st) {}
    void analyze(const NodePtr& program);

    vector<string> conversions;   // implicit conversions inserted (type coercion)
    vector<string> overloadLog;   // overload resolution decisions
    vector<string> typeLog;       // type-checking rules applied to expressions
    map<string, int> frameSize;   // activation record size per function (bytes)
    int globalSize = 0;

    // conversion cost used for assignment compatibility and overload resolution
    static int convCost(BaseType from, BaseType to);

private:
    void declareFunctions(const NodePtr& prog);
    void visitFunction(const NodePtr& fn);
    void visitStmt(NodePtr& s);
    void visitBlock(const NodePtr& b, bool newScope);
    void visitDecl(const NodePtr& ds);
    Type visitExpr(NodePtr& e);
    Type visitScalar(NodePtr& e, const string& context);
    Type checkCall(NodePtr& call, bool asStatement);
    void checkCondition(NodePtr& e, const string& what);
    bool coerce(NodePtr& e, BaseType to, const string& context);
    void insertCast(NodePtr& e, BaseType to);
    Symbol* declareVar(const NodePtr& node, const string& name, SymKind kind, const Type& t);
    void exitScopeChecked();
    bool returnsOnAllPaths(const NodePtr& s);
    void error(const NodePtr& n, const string& m) { diag.error("semantic", n->line, n->col, m); }
    void warn(const NodePtr& n, const string& m) { diag.warn("semantic", n->line, n->col, m); }

    Diagnostics& diag;
    SymbolTable& syms;
    Symbol* curFunc = nullptr;
    int loopDepth = 0, switchDepth = 0;
    int frameOffset = 0;
    set<string> usedIrNames;      // per function, keeps TAC names unique
    set<string> globalNames;
    vector<Symbol*> scopeLocals;       // for unused-variable warnings
};
