// ============================================================================
//  OBLION Compiler - Symbol table with nested scopes
//  A stack of hash tables (one per open scope).  Every symbol ever created is
//  also kept in 'all' so the complete table can be printed after analysis.
// ============================================================================
#pragma once
#include "ast.h"
using namespace std;

enum class SymKind { Variable, Array, Parameter, Function };

inline string symKindName(SymKind k) {
    switch (k) {
        case SymKind::Variable: return "variable";
        case SymKind::Array: return "array";
        case SymKind::Parameter: return "parameter";
        default: return "function";
    }
}

struct Symbol {
    string name;
    SymKind kind = SymKind::Variable;
    Type type;                       // variable type, or return type for functions
    int scopeLevel = 0;
    string scopeName;           // "global", function name, "block@line"
    string ownerFunc;           // function that owns the storage ("" = global)
    int line = 0, col = 0;
    int offset = 0;                  // storage offset in the activation record / global area
    bool isGlobal = false;
    bool byRef = false;              // array parameter passed by reference
    vector<Type> params;        // functions: parameter types
    string irName;              // unique name used in three-address code
    bool used = false;
    Node* decl = nullptr;
    string signature() const {
        string s = name + "(";
        for (size_t i = 0; i < params.size(); i++) s += (i ? ", " : "") + params[i].str();
        return s + ")";
    }
};

class SymbolTable {
public:
    struct Scope {
        string name;
        int level;
        unordered_map<string, Symbol*> table;
    };

    void enterScope(const string& name, int line) {
        stack.push_back({name, (int)stack.size(), {}});
        log.push_back(string(stack.size() * 2 - 2, ' ') + "enter scope " + to_string(stack.size() - 1) +
                      " (" + name + ")" + (line ? "  at line " + to_string(line) : ""));
    }
    void exitScope() {
        auto& s = stack.back();
        string names;
        for (auto& kv : s.table) names += (names.empty() ? "" : ", ") + kv.first;
        log.push_back(string(stack.size() * 2 - 2, ' ') + "exit  scope " + to_string(stack.size() - 1) +
                      " (" + s.name + ")  removes { " + names + " }");
        stack.pop_back();
    }
    int level() const { return (int)stack.size() - 1; }
    const string& scopeName() const { return stack.back().name; }

    // returns nullptr if the name is already declared in the CURRENT scope
    Symbol* declare(const string& name, SymKind kind, const Type& t, int line, int col) {
        auto& cur = stack.back().table;
        if (cur.count(name)) return nullptr;
        auto s = make_unique<Symbol>();
        s->name = name; s->kind = kind; s->type = t; s->line = line; s->col = col;
        s->scopeLevel = level(); s->scopeName = scopeName();
        Symbol* raw = s.get();
        all.push_back(move(s));
        cur[name] = raw;
        return raw;
    }
    Symbol* lookupCurrent(const string& name) {
        auto it = stack.back().table.find(name);
        return it == stack.back().table.end() ? nullptr : it->second;
    }
    Symbol* lookup(const string& name) {
        for (int i = (int)stack.size() - 1; i >= 0; i--) {
            auto it = stack[i].table.find(name);
            if (it != stack[i].table.end()) return it->second;
        }
        return nullptr;
    }

    // functions live in their own name space and may be overloaded
    Symbol* declareFunction(const string& name, const Type& ret, const vector<Type>& params,
                            int line, int col) {
        auto s = make_unique<Symbol>();
        s->name = name; s->kind = SymKind::Function; s->type = ret; s->params = params;
        s->line = line; s->col = col; s->scopeLevel = 0; s->scopeName = "global"; s->isGlobal = true;
        Symbol* raw = s.get();
        all.push_back(move(s));
        functions[name].push_back(raw);
        return raw;
    }
    vector<Symbol*>& overloads(const string& name) { return functions[name]; }
    bool hasFunction(const string& name) const {
        auto it = functions.find(name);
        return it != functions.end() && !it->second.empty();
    }

    void print(ostream& os) const {
        TextTable t({"#", "name", "kind", "type", "scope", "level", "line", "offset", "width", "IR name"});
        int i = 0;
        for (auto& s : all) {
            string ty = s->kind == SymKind::Function ? s->type.str() + " " + s->signature() : s->type.str();
            if (s->byRef) ty += " (ref)";
            t.add({to_string(++i), s->name, symKindName(s->kind), ty, s->scopeName,
                   to_string(s->scopeLevel), to_string(s->line),
                   s->kind == SymKind::Function ? "-" : to_string(s->offset),
                   s->kind == SymKind::Function ? "-" : to_string(s->byRef ? 8 : s->type.width()),
                   s->irName.empty() ? s->name : s->irName});
        }
        t.print(os);
    }

    vector<unique_ptr<Symbol>> all;
    vector<string> log;     // scope enter/exit trace

private:
    vector<Scope> stack;
    map<string, vector<Symbol*>> functions;
};
