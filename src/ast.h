// ============================================================================
//  OBLION Compiler - Abstract Syntax Tree
// ============================================================================
#pragma once
#include "common.h"
using namespace std;

enum class NK {
    // declarations / structure
    Program, FuncDecl, Param, DeclStmt, VarDecl,
    // statements
    Block, Assign, CallStmt, If, Switch, Case, While, DoWhile, For,
    Return, Break, Continue, Show, Ask,
    // expressions
    IntLit, RealLit, CharLit, StrLit, BoolLit, VarRef, ArrayRef, Call, Binary, Unary, Cast
};

struct Symbol;
struct Node;
using NodePtr = shared_ptr<Node>;

// One node type with generic children keeps tree printing and traversal simple.
//   Program  : name = program name, kids = global decls + functions (MAIN is a FuncDecl named MAIN)
//   FuncDecl : name, type = return type, kids = Params, a = body Block
//   Param    : name, type (isArray => passed by reference)
//   DeclStmt : type = declared base type, kids = VarDecl list   (NUM a = 1, b[3];)
//   VarDecl  : name, type (with array size), kids = initializer(s); isArrayInit for {..}
//   Block    : kids = statements
//   Assign   : op ("=", "+=", ...), a = target (VarRef/ArrayRef), b = value
//   CallStmt : a = Call expression
//   If       : a = condition, b = then-stmt, c = else-stmt (may be null)
//   Switch   : a = selector, kids = Case nodes ;  Case: value (label) / isDefault, kids = stmts
//   While    : a = cond, b = body        DoWhile: a = body, b = cond
//   For      : a = init (may be null), b = cond (may be null), c = update (may be null), d = body
//   Return   : a = value (may be null)
//   Show     : kids = expressions        Ask: kids = lvalues
//   Binary   : op, a, b      Unary: op, a      Cast: type = target, a = expr (implicit flag)
//   Call     : name, kids = arguments
//   VarRef   : name          ArrayRef: name, a = index
struct Node {
    NK kind;
    int line = 0, col = 0;
    string name;     // identifier / function / program name
    string op;       // operator lexeme
    Type type;            // declared type (decls) or computed type (expressions)
    Value value;          // literal value / case label
    bool isDefault = false;
    bool isArrayInit = false;
    bool implicit = false;            // compiler-inserted conversion
    NodePtr a, b, c, d;
    vector<NodePtr> kids;
    Symbol* sym = nullptr;            // resolved by semantic analysis
    string callTarget;           // resolved (possibly mangled) function name

    Node(NK k, int l, int cl) : kind(k), line(l), col(cl) {}
    bool isExpr() const { return kind >= NK::IntLit; }
    bool isLiteral() const { return kind >= NK::IntLit && kind <= NK::BoolLit; }
};

inline NodePtr makeNode(NK k, int line, int col) { return make_shared<Node>(k, line, col); }

inline string nodeKindName(NK k) {
    static const char* names[] = {
        "Program", "FuncDecl", "Param", "DeclStmt", "VarDecl", "Block", "Assign", "CallStmt",
        "If", "Switch", "Case", "While", "DoWhile", "For", "Return(GIVE)", "Break(STOP)",
        "Continue(SKIP)", "Show", "Ask", "NumLit", "RealLit", "LetterLit", "TextLit", "FlagLit",
        "Var", "ArrayElem", "Call", "BinOp", "UnaryOp", "Cast"};
    return names[(int)k];
}

// One-line label of a node (used by the tree printer and DOT export)
inline string nodeLabel(const Node& n, bool withTypes) {
    string s = nodeKindName(n.kind);
    switch (n.kind) {
        case NK::Program: s += " " + n.name; break;
        case NK::FuncDecl: s += " " + n.type.str() + " " + n.name; break;
        case NK::Param: s += " " + n.type.str() + " " + n.name + (n.type.isArray ? " (by ref)" : ""); break;
        case NK::DeclStmt: s += " " + n.type.str(); break;
        case NK::VarDecl: s += " " + n.name + " : " + n.type.str(); break;
        case NK::Assign: s += " '" + n.op + "'"; break;
        case NK::Case: s += n.isDefault ? " OTHERWISE" : " " + n.value.literal(); break;
        case NK::IntLit: case NK::RealLit: case NK::CharLit: case NK::StrLit: case NK::BoolLit:
            s += " " + n.value.literal(); break;
        case NK::VarRef: case NK::ArrayRef: s += " " + n.name; break;
        case NK::Call: s += " " + n.name + (n.callTarget.size() && n.callTarget != n.name ? " -> " + n.callTarget : ""); break;
        case NK::Binary: case NK::Unary: s += " '" + n.op + "'"; break;
        case NK::Cast: s += string(n.implicit ? " (implicit) " : " ") + "to " + n.type.str(); break;
        default: break;
    }
    if (withTypes && n.isExpr() && n.kind != NK::Cast) s += "  <" + n.type.str() + ">";
    return s;
}

// Children in display order with an optional role label
inline vector<pair<string, NodePtr>> nodeChildren(const Node& n) {
    vector<pair<string, NodePtr>> v;
    auto add = [&](const string& role, const NodePtr& p) { if (p) v.push_back({role, p}); };
    switch (n.kind) {
        case NK::FuncDecl: for (auto& k : n.kids) add("param", k); add("body", n.a); break;
        case NK::Assign: add("target", n.a); add("value", n.b); break;
        case NK::CallStmt: add("", n.a); break;
        case NK::If: add("cond", n.a); add("then", n.b); add("else", n.c); break;
        case NK::Switch: add("selector", n.a); for (auto& k : n.kids) add("", k); break;
        case NK::While: add("cond", n.a); add("body", n.b); break;
        case NK::DoWhile: add("body", n.a); add("cond", n.b); break;
        case NK::For: add("init", n.a); add("cond", n.b); add("update", n.c); add("body", n.d); break;
        case NK::Return: add("value", n.a); break;
        case NK::Binary: add("", n.a); add("", n.b); break;
        case NK::Unary: case NK::Cast: add("", n.a); break;
        case NK::ArrayRef: add("index", n.a); break;
        default: for (auto& k : n.kids) add("", k); break;
    }
    return v;
}

inline void printTree(ostream& os, const NodePtr& n, bool withTypes,
                      const string& prefix = "", bool last = true, const string& role = "") {
    if (!n) return;
    os << prefix << (prefix.empty() && role.empty() ? "" : (last ? "`-- " : "|-- "))
       << (role.empty() ? "" : role + ": ") << nodeLabel(*n, withTypes) << "\n";
    auto ch = nodeChildren(*n);
    string np = prefix + ((prefix.empty() && role.empty()) ? "" : (last ? "    " : "|   "));
    for (size_t i = 0; i < ch.size(); i++)
        printTree(os, ch[i].second, withTypes, np, i + 1 == ch.size(), ch[i].first);
}

// Graphviz export of the AST
inline void printDot(ostream& os, const NodePtr& root) {
    os << "digraph AST {\n  node [shape=box, fontname=\"Consolas\"];\n";
    int counter = 0;
    function<int(const NodePtr&)> rec = [&](const NodePtr& n) -> int {
        int id = counter++;
        string lbl = nodeLabel(*n, true);
        string esc;
        for (char c : lbl) { if (c == '"' || c == '\\') esc += '\\'; esc += c; }
        os << "  n" << id << " [label=\"" << esc << "\"];\n";
        for (auto& ch : nodeChildren(*n)) {
            int cid = rec(ch.second);
            os << "  n" << id << " -> n" << cid;
            if (!ch.first.empty()) os << " [label=\"" << ch.first << "\"]";
            os << ";\n";
        }
        return id;
    };
    if (root) rec(root);
    os << "}\n";
}
