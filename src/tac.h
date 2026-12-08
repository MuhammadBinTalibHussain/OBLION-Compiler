// ============================================================================
//  OBLION Compiler - Phase 5: Intermediate representation (Three-Address Code)
//  Stored as quadruples  (op, arg1, arg2, result).
// ============================================================================
#pragma once
#include "ast.h"
#include "symtab.h"
using namespace std;

struct Operand {
    enum Kind { None, Var, Temp, Const, Label, Func } kind = None;
    string name;
    Value c;
    BaseType type = BaseType::Void;

    static Operand var(const string& n, BaseType t) { Operand o; o.kind = Var; o.name = n; o.type = t; return o; }
    static Operand temp(const string& n, BaseType t) { Operand o; o.kind = Temp; o.name = n; o.type = t; return o; }
    static Operand cnst(const Value& v) { Operand o; o.kind = Const; o.c = v; o.type = v.t; return o; }
    static Operand label(const string& n) { Operand o; o.kind = Label; o.name = n; return o; }
    static Operand func(const string& n) { Operand o; o.kind = Func; o.name = n; return o; }

    bool none() const { return kind == None; }
    bool isConst() const { return kind == Const; }
    bool isName() const { return kind == Var || kind == Temp; }
    string str() const {
        switch (kind) {
            case Const: return c.literal();
            case None: return "";
            default: return name;
        }
    }
    bool operator==(const Operand& o) const {
        if (kind != o.kind) return false;
        if (kind == Const) return c.sameAs(o.c);
        return name == o.name;
    }
    bool operator!=(const Operand& o) const { return !(*this == o); }
    bool operator<(const Operand& o) const { return key() < o.key(); }
    string key() const {
        if (kind == Const) return "#" + typeName(c.t) + ":" + c.literal();
        return to_string((int)kind) + ":" + name;
    }
};

enum class Op {
    Add, Sub, Mul, Div, Mod, Concat,     // res = a1 op a2
    Neg, Not, Conv,                      // res = op a1   (Conv converts a1 to res.type)
    Lt, Le, Gt, Ge, Eq, Ne,              // res = a1 relop a2   (FLAG result)
    Copy,                                // res = a1
    LoadIdx,                             // res = a1[a2]          (a2 = byte offset)
    StoreIdx,                            // res[a1] = a2
    Label,                               // res:
    Goto,                                // goto res
    IfRel,                               // if a1 rel a2 goto res
    IfTrue, IfFalse,                     // if a1 goto res  / ifFalse a1 goto res
    Param, ParamRef,                     // param a1 / param &a1 (array by reference)
    Call,                                // res = call a1, a2   (a2 = number of args)
    Return,                              // return [a1]
    Read,                                // read res
    Print, PrintLn,                      // print a1 / println
    Nop
};

struct Quad {
    Op op = Op::Nop;
    Operand res, a1, a2;
    Op rel = Op::Lt;                    // relation for IfRel
    BaseType type = BaseType::Void;     // operation type (selects ADD vs FADD, ...)
    int line = 0;                       // source line (for reports)
    string str() const;
};

string opName(Op op);
string relSymbol(Op rel);
Op negateRel(Op rel);
bool isRelOp(Op op);
bool isArithOp(Op op);
bool isBinaryOp(Op op);     // res = a1 op a2 (pure)
bool isUnaryOp(Op op);      // res = op a1 (pure)
bool isJump(Op op);
bool isCondJump(Op op);
bool hasSideEffect(const Quad& q);
// names defined / used by a quad (Var and Temp only)
vector<Operand> usesOf(const Quad& q);
Operand defOf(const Quad& q);

struct VarInfo {
    string name;
    BaseType type = BaseType::Num;
    bool isArray = false, isParam = false, byRef = false, isGlobal = false, isTemp = false;
    int size = 0;           // array elements
    int offset = 0;         // byte offset in the frame / global area
    int width = 0;          // bytes
};

struct IRFunction {
    string name;                     // IR (possibly mangled) name, main for MAIN
    string srcName;
    BaseType ret = BaseType::Void;
    vector<string> params;      // in order
    map<string, VarInfo> vars;  // params, locals and temporaries
    vector<Quad> code;
    int frameSize = 0;
    int tempCount = 0;
};

struct IRProgram {
    map<string, VarInfo> globals;
    vector<IRFunction> funcs;
    int globalSize = 0;
    int labelCount = 0;
    int instrCount() const {
        int n = 0;
        for (auto& f : funcs) for (auto& q : f.code) if (q.op != Op::Label) n++;
        return n;
    }
    void print(ostream& os, bool numbered = true) const;
    void printQuadruples(ostream& os) const;
    void printTriples(ostream& os, const string& func) const;
    const VarInfo* lookup(const IRFunction& f, const string& n) const {
        auto it = f.vars.find(n);
        if (it != f.vars.end()) return &it->second;
        auto g = globals.find(n);
        return g == globals.end() ? nullptr : &g->second;
    }
};

// ---------------------------------------------------------------------------
//  Syntax-directed translation of the decorated AST into TAC
// ---------------------------------------------------------------------------
class TACGenerator {
public:
    IRProgram generate(const NodePtr& program, SymbolTable& syms, const map<string, int>& frames);
    vector<string> sdtLog;      // translation scheme actions applied (for the report)

private:
    void genFunction(const NodePtr& fn, const vector<NodePtr>& globalDecls);
    void genStmt(const NodePtr& s);
    void genDecl(const NodePtr& ds);
    Operand genExpr(const NodePtr& e, const Operand* target = nullptr);
    void genCond(const NodePtr& e, const string& t, const string& f);
    Operand genOffset(const NodePtr& index, BaseType elem);
    Operand genCall(const NodePtr& call, bool wantValue, const Operand* target);
    Operand varOf(Symbol* s);
    Operand newTemp(BaseType t);
    string newLabel();
    void emit(Op op, Operand res = {}, Operand a1 = {}, Operand a2 = {}, BaseType type = BaseType::Void);
    void emitLabel(const string& l);

    IRProgram prog;
    IRFunction* fn = nullptr;
    int curLine = 0;
    vector<string> breakStack, continueStack;
};
