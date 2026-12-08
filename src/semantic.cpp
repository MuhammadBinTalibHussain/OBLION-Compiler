// ============================================================================
//  OBLION Compiler - Phase 4: Semantic Analysis (implementation)
// ============================================================================
#include "semantic.h"
using namespace std;

// ---------------------------------------------------------------------------
//  Type conversion rules
//    widening (implicit):  LETTER -> NUM -> REAL ,  LETTER -> TEXT
//    narrowing (explicit only):  REAL -> NUM, NUM -> LETTER, any -> TEXT, NUM -> FLAG ...
// ---------------------------------------------------------------------------
int SemanticAnalyzer::convCost(BaseType from, BaseType to) {
    if (from == to) return 0;
    if (from == BaseType::Letter && to == BaseType::Num) return 1;
    if (from == BaseType::Num && to == BaseType::Real) return 1;
    if (from == BaseType::Letter && to == BaseType::Real) return 2;
    if (from == BaseType::Letter && to == BaseType::Text) return 1;
    return -1;
}

static bool explicitCastAllowed(BaseType from, BaseType to) {
    if (from == to) return true;
    switch (to) {
        case BaseType::Num: return from == BaseType::Real || from == BaseType::Letter || from == BaseType::Flag;
        case BaseType::Real: return from == BaseType::Num || from == BaseType::Letter;
        case BaseType::Letter: return from == BaseType::Num;
        case BaseType::Text: return from != BaseType::Void;
        case BaseType::Flag: return from == BaseType::Num;
        default: return false;
    }
}

void SemanticAnalyzer::insertCast(NodePtr& e, BaseType to) {
    auto c = makeNode(NK::Cast, e->line, e->col);
    c->type = Type(to);
    c->implicit = true;
    c->a = e;
    conversions.push_back("line " + to_string(e->line) + ": implicit " + e->type.str() + " -> " +
                          typeName(to) + "  on  " + nodeLabel(*e, false));
    e = c;
}

// make expression e have type 'to' (inserting a widening conversion if needed)
bool SemanticAnalyzer::coerce(NodePtr& e, BaseType to, const string& context) {
    if (e->type.isError() || to == BaseType::Error) return true;
    if (e->type.isArray) { error(e, "array '" + e->name + "' cannot be used as a single value " + context); return false; }
    int c = convCost(e->type.base, to);
    if (c < 0) {
        string hint;
        if (explicitCastAllowed(e->type.base, to))
            hint = " (narrowing is not implicit; use " + typeName(to) + "(...) for an explicit conversion)";
        error(e, "type mismatch " + context + ": cannot convert " + e->type.str() + " to " + typeName(to) + hint);
        return false;
    }
    if (c > 0) insertCast(e, to);
    return true;
}

// ---------------------------------------------------------------------------
//  Driver
// ---------------------------------------------------------------------------
void SemanticAnalyzer::analyze(const NodePtr& prog) {
    syms.enterScope("global", prog->line);
    declareFunctions(prog);
    curFunc = nullptr;
    for (auto& item : prog->kids) {
        if (item->kind == NK::DeclStmt) visitDecl(item);
        else if (item->kind == NK::FuncDecl) visitFunction(item);
    }
    syms.exitScope();
}

// pass 1: collect all function signatures so calls may appear before definitions
void SemanticAnalyzer::declareFunctions(const NodePtr& prog) {
    for (auto& item : prog->kids) {
        if (item->kind != NK::FuncDecl) continue;
        vector<Type> ps;
        for (auto& p : item->kids) ps.push_back(p->type);
        if (item->name == "MAIN" && item != prog->kids.back()) {
            error(item, "'MAIN' is reserved for the program entry block");
            continue;
        }
        bool dup = false;
        for (auto* f : syms.overloads(item->name)) {
            bool same = f->params.size() == ps.size();
            for (size_t i = 0; same && i < ps.size(); i++)
                same = f->params[i].base == ps[i].base && f->params[i].isArray == ps[i].isArray;
            if (same) {
                error(item, "function '" + f->signature() + "' is already defined at line " + to_string(f->line));
                dup = true;
            }
        }
        if (dup) continue;
        Symbol* s = syms.declareFunction(item->name, item->type, ps, item->line, item->col);
        s->decl = item.get();
        item->sym = s;
    }
    // mangle names of overloaded functions:  area(NUM,NUM) -> area.NUM.NUM
    for (auto& item : prog->kids) {
        if (item->kind != NK::FuncDecl || !item->sym) continue;
        Symbol* s = item->sym;
        if (syms.overloads(s->name).size() > 1) {
            s->irName = s->name;
            for (auto& p : s->params) s->irName += "." + typeName(p.base) + (p.isArray ? "[]" : "");
            overloadLog.push_back("overloaded function " + s->signature() + "  mangled as '" + s->irName + "'");
        } else {
            s->irName = (s->name == "MAIN") ? "main" : s->name;
        }
    }
}

Symbol* SemanticAnalyzer::declareVar(const NodePtr& node, const string& name, SymKind kind, const Type& t) {
    Symbol* prev = syms.lookupCurrent(name);
    if (prev) {
        error(node, "redeclaration of '" + name + "' (previously declared as " + symKindName(prev->kind) +
                    " " + prev->type.str() + " at line " + to_string(prev->line) + ")");
        return nullptr;
    }
    Symbol* outer = syms.lookup(name);
    Symbol* s = syms.declare(name, kind, t, node->line, node->col);
    s->decl = node.get();
    if (!curFunc) {
        s->isGlobal = true;
        s->offset = globalSize;
        globalSize += t.width();
        s->irName = name;
        globalNames.insert(name);
    } else {
        if (outer && !outer->isGlobal)
            warn(node, "'" + name + "' shadows an outer declaration at line " + to_string(outer->line));
        s->ownerFunc = curFunc->irName;
        s->byRef = (kind == SymKind::Parameter && t.isArray);
        s->offset = frameOffset;
        frameOffset += s->byRef ? 8 : t.width();
        string ir = name;
        int k = 1;
        while (usedIrNames.count(ir)) ir = name + "." + to_string(k++);
        usedIrNames.insert(ir);
        s->irName = ir;
        if (kind != SymKind::Parameter) scopeLocals.push_back(s);
    }
    return s;
}

void SemanticAnalyzer::exitScopeChecked() {
    syms.exitScope();
}

void SemanticAnalyzer::visitFunction(const NodePtr& fn) {
    if (!fn->sym) return;
    curFunc = fn->sym;
    frameOffset = 0;
    usedIrNames = globalNames;
    scopeLocals.clear();
    syms.enterScope("function " + fn->name, fn->line);
    for (auto& p : fn->kids) {
        Symbol* s = declareVar(p, p->name, SymKind::Parameter, p->type);
        p->sym = s;
    }
    visitBlock(fn->a, false);                  // the body shares the parameter scope
    if (fn->type.base != BaseType::Void && !returnsOnAllPaths(fn->a))
        error(fn, "function '" + fn->name + "' must GIVE a " + fn->type.str() + " value on every path");
    for (auto* s : scopeLocals)
        if (!s->used) diag.warn("semantic", s->line, s->col, "variable '" + s->name + "' is declared but never used");
    syms.exitScope();
    frameSize[curFunc->irName] = frameOffset;
    curFunc = nullptr;
}

void SemanticAnalyzer::visitBlock(const NodePtr& b, bool newScope) {
    if (newScope) syms.enterScope("block@line " + to_string(b->line), b->line);
    bool terminated = false;
    for (auto& s : b->kids) {
        if (terminated) { warn(s, "unreachable statement (follows GIVE/STOP/SKIP)"); terminated = false; }
        visitStmt(s);
        if (s->kind == NK::Return || s->kind == NK::Break || s->kind == NK::Continue) terminated = true;
    }
    if (newScope) exitScopeChecked();
}

bool SemanticAnalyzer::returnsOnAllPaths(const NodePtr& s) {
    if (!s) return false;
    switch (s->kind) {
        case NK::Return: return true;
        case NK::Block:
            for (auto& k : s->kids) if (returnsOnAllPaths(k)) return true;
            return false;
        case NK::If: return s->c && returnsOnAllPaths(s->b) && returnsOnAllPaths(s->c);
        case NK::DoWhile: return returnsOnAllPaths(s->a);
        case NK::Switch: {
            bool hasDefault = false;
            for (auto& c : s->kids) if (c->isDefault) hasDefault = true;
            if (!hasDefault || s->kids.empty()) return false;
            // last clause must return; earlier ones either return or fall through
            for (auto& c : s->kids) {
                bool ret = false, brk = false;
                for (auto& st : c->kids) {
                    if (st->kind == NK::Break) { brk = true; break; }
                    if (returnsOnAllPaths(st)) { ret = true; break; }
                }
                if (brk) return false;
                if (!ret && c == s->kids.back()) return false;
            }
            return true;
        }
        default: return false;
    }
}

void SemanticAnalyzer::visitDecl(const NodePtr& ds) {
    for (auto& v : ds->kids) {
        // initializers are checked BEFORE the name is visible (NUM x = x; is an error)
        if (v->isArrayInit) {
            if ((int)v->kids.size() > v->type.size)
                error(v, "too many initializers for array '" + v->name + "[" + to_string(v->type.size) +
                         "]' (" + to_string(v->kids.size()) + " given)");
            for (auto& init : v->kids) {
                visitScalar(init, "in array initializer");
                coerce(init, v->type.base, "in initializer of '" + v->name + "'");
            }
        } else if (!v->kids.empty()) {
            visitScalar(v->kids[0], "in initializer");
            coerce(v->kids[0], v->type.base, "in initialization of '" + v->name + "'");
        }
        Symbol* s = declareVar(v, v->name, v->type.isArray ? SymKind::Array : SymKind::Variable, v->type);
        v->sym = s;
    }
}

void SemanticAnalyzer::checkCondition(NodePtr& e, const string& what) {
    Type t = visitScalar(e, "in " + what + " condition");
    if (!t.isError() && t.base != BaseType::Flag)
        error(e, what + " condition must be FLAG, found " + t.str() + " (use a comparison such as x != 0)");
}

// ---------------------------------------------------------------------------
//  Statements
// ---------------------------------------------------------------------------
void SemanticAnalyzer::visitStmt(NodePtr& s) {
    switch (s->kind) {
        case NK::DeclStmt: visitDecl(s); break;
        case NK::Block: visitBlock(s, true); break;
        case NK::Assign: {
            Type tt = visitExpr(s->a);
            if (s->a->kind == NK::VarRef && s->a->sym && s->a->sym->kind == SymKind::Function) break;
            if (tt.isArray) { error(s->a, "cannot assign to array '" + s->a->name + "' as a whole; assign elements a[i]"); break; }
            if (s->op != "=") {
                // syntax-directed desugaring:  x op= e   ==>   x = x op e
                auto b = makeNode(NK::Binary, s->line, s->col);
                b->op = s->op.substr(0, 1);
                auto copy = make_shared<Node>(*s->a);
                if (s->a->a) copy->a = make_shared<Node>(*s->a->a);
                b->a = copy;
                b->b = s->b;
                typeLog.push_back("line " + to_string(s->line) + ": '" + s->a->name + " " + s->op +
                                  " e' rewritten as '" + s->a->name + " = " + s->a->name + " " + b->op + " e'");
                s->b = b;
                s->op = "=";
            }
            visitScalar(s->b, "in assignment");
            coerce(s->b, tt.base, "in assignment to '" + s->a->name + "'");
            break;
        }
        case NK::CallStmt: checkCall(s->a, true); break;
        case NK::If:
            checkCondition(s->a, "IF");
            visitStmt(s->b);
            if (s->c) visitStmt(s->c);
            break;
        case NK::While:
            checkCondition(s->a, "WHILE");
            loopDepth++; visitStmt(s->b); loopDepth--;
            break;
        case NK::DoWhile:
            loopDepth++; visitStmt(s->a); loopDepth--;
            checkCondition(s->b, "DO-WHILE");
            break;
        case NK::For:
            syms.enterScope("for@line " + to_string(s->line), s->line);   // loop variable scope
            if (s->a) visitStmt(s->a);
            if (s->b) checkCondition(s->b, "FOR");
            if (s->c) visitStmt(s->c);
            loopDepth++; visitStmt(s->d); loopDepth--;
            exitScopeChecked();
            break;
        case NK::Switch: {
            Type t = visitScalar(s->a, "as CHOOSE selector");
            if (!t.isError() && t.base != BaseType::Num && t.base != BaseType::Letter)
                error(s->a, "CHOOSE selector must be NUM or LETTER, found " + t.str());
            map<long long, int> seen;
            switchDepth++;
            for (auto& c : s->kids) {
                if (!c->isDefault) {
                    if (!t.isError() && (t.base == BaseType::Num || t.base == BaseType::Letter) &&
                        c->value.t != t.base)
                        error(c, "OPTION label " + c->value.literal() + " (" + typeName(c->value.t) +
                                 ") does not match selector type " + t.str());
                    if (seen.count(c->value.i))
                        error(c, "duplicate OPTION label " + c->value.literal() + " (first at line " +
                                 to_string(seen[c->value.i]) + ")");
                    else seen[c->value.i] = c->line;
                }
                syms.enterScope("option@line " + to_string(c->line), c->line);
                for (auto& st : c->kids) visitStmt(st);
                exitScopeChecked();
            }
            switchDepth--;
            break;
        }
        case NK::Return: {
            if (!curFunc) break;
            if (s->a) {
                Type t = visitScalar(s->a, "in GIVE");
                if (curFunc->type.base == BaseType::Void)
                    error(s, "VOID function '" + curFunc->name + "' cannot GIVE a value");
                else if (!t.isError())
                    coerce(s->a, curFunc->type.base, "in GIVE of function '" + curFunc->name + "' (returns " +
                                                       curFunc->type.str() + ")");
            } else if (curFunc->type.base != BaseType::Void) {
                error(s, "function '" + curFunc->name + "' must GIVE a " + curFunc->type.str() + " value");
            }
            break;
        }
        case NK::Break:
            if (loopDepth == 0 && switchDepth == 0) error(s, "STOP used outside of a loop or CHOOSE");
            break;
        case NK::Continue:
            if (loopDepth == 0) error(s, "SKIP used outside of a loop");
            break;
        case NK::Show:
            for (auto& e : s->kids) visitScalar(e, "in SHOW");
            break;
        case NK::Ask:
            for (auto& e : s->kids) {
                Type t = visitExpr(e);
                if (t.isArray) error(e, "ASK needs a single variable or array element, not array '" + e->name + "'");
            }
            break;
        default: break;
    }
}

// ---------------------------------------------------------------------------
//  Expressions
// ---------------------------------------------------------------------------
Type SemanticAnalyzer::visitScalar(NodePtr& e, const string& context) {
    Type t = visitExpr(e);
    if (t.isArray) {
        error(e, "array '" + e->name + "' used without an index " + context);
        e->type = Type(BaseType::Error);
        return e->type;
    }
    if (t.base == BaseType::Void && !t.isError()) {
        error(e, "VOID value used " + context);
        e->type = Type(BaseType::Error);
    }
    return e->type;
}

Type SemanticAnalyzer::visitExpr(NodePtr& e) {
    switch (e->kind) {
        case NK::IntLit: e->type = Type(BaseType::Num); break;
        case NK::RealLit: e->type = Type(BaseType::Real); break;
        case NK::CharLit: e->type = Type(BaseType::Letter); break;
        case NK::StrLit: e->type = Type(BaseType::Text); break;
        case NK::BoolLit: e->type = Type(BaseType::Flag); break;
        case NK::VarRef: {
            Symbol* s = syms.lookup(e->name);
            if (!s) {
                if (syms.hasFunction(e->name)) error(e, "function '" + e->name + "' used as a variable (missing '(...)')");
                else error(e, "undeclared identifier '" + e->name + "'");
                e->type = Type(BaseType::Error);
                break;
            }
            s->used = true;
            e->sym = s;
            e->type = s->type;
            break;
        }
        case NK::ArrayRef: {
            Symbol* s = syms.lookup(e->name);
            Type it = visitScalar(e->a, "as array index");
            if (!s) {
                error(e, "undeclared array '" + e->name + "'");
                e->type = Type(BaseType::Error);
                break;
            }
            s->used = true;
            e->sym = s;
            if (!s->type.isArray) {
                error(e, "'" + e->name + "' is not an array (declared " + s->type.str() + ")");
                e->type = Type(BaseType::Error);
                break;
            }
            if (!it.isError() && it.base != BaseType::Num && it.base != BaseType::Letter)
                error(e->a, "array index must be NUM, found " + it.str());
            else if (!it.isError()) coerce(e->a, BaseType::Num, "in array index");
            if (e->a->kind == NK::IntLit && s->type.size > 0 &&
                (e->a->value.i < 0 || e->a->value.i >= s->type.size))
                error(e->a, "array index " + to_string(e->a->value.i) + " is out of bounds for '" +
                            e->name + "[" + to_string(s->type.size) + "]'");
            e->type = Type(s->type.base);
            break;
        }
        case NK::Call: return checkCall(e, false);
        case NK::Cast: {
            Type from = visitScalar(e->a, "in type conversion");
            if (!from.isError() && !explicitCastAllowed(from.base, e->type.base)) {
                error(e, "cannot convert " + from.str() + " to " + e->type.str());
                e->type = Type(BaseType::Error);
            }
            break;
        }
        case NK::Unary: {
            Type t = visitScalar(e->a, "as operand of '" + e->op + "'");
            if (t.isError()) { e->type = t; break; }
            if (e->op == "NOT") {
                if (t.base != BaseType::Flag) { error(e, "NOT requires a FLAG operand, found " + t.str()); e->type = Type(BaseType::Error); }
                else e->type = Type(BaseType::Flag);
            } else {
                if (!t.isNumeric()) { error(e, "unary '-' requires a numeric operand, found " + t.str()); e->type = Type(BaseType::Error); }
                else {
                    if (t.base == BaseType::Letter) coerce(e->a, BaseType::Num, "");
                    e->type = Type(t.base == BaseType::Real ? BaseType::Real : BaseType::Num);
                }
            }
            break;
        }
        case NK::Binary: {
            Type l = visitScalar(e->a, "as left operand of '" + e->op + "'");
            Type r = visitScalar(e->b, "as right operand of '" + e->op + "'");
            if (l.isError() || r.isError()) { e->type = Type(BaseType::Error); break; }
            const string& op = e->op;
            auto mismatch = [&]() {
                error(e, "operator '" + op + "' cannot be applied to " + l.str() + " and " + r.str());
                e->type = Type(BaseType::Error);
            };
            auto numericCommon = [&]() {
                BaseType c = (l.base == BaseType::Real || r.base == BaseType::Real) ? BaseType::Real : BaseType::Num;
                coerce(e->a, c, ""); coerce(e->b, c, "");
                return c;
            };
            string rule;
            if (op == "+" && (l.base == BaseType::Text || r.base == BaseType::Text)) {
                // operator overloading: '+' on TEXT means concatenation
                if (l.base != BaseType::Text) insertCast(e->a, BaseType::Text);
                if (r.base != BaseType::Text) insertCast(e->b, BaseType::Text);
                e->type = Type(BaseType::Text);
                rule = "'+' overloaded as TEXT concatenation";
            } else if (op == "+" || op == "-" || op == "*" || op == "/") {
                if (!l.isNumeric() || !r.isNumeric()) { mismatch(); break; }
                e->type = Type(numericCommon());
                rule = "arithmetic on " + l.str() + ", " + r.str() + " -> " + e->type.str();
                if (op == "/" && e->b->kind == NK::IntLit && e->b->value.i == 0) warn(e, "division by constant zero");
            } else if (op == "%") {
                bool li = l.base == BaseType::Num || l.base == BaseType::Letter;
                bool ri = r.base == BaseType::Num || r.base == BaseType::Letter;
                if (!li || !ri) { error(e, "operator '%' requires NUM operands, found " + l.str() + " and " + r.str()); e->type = Type(BaseType::Error); break; }
                coerce(e->a, BaseType::Num, ""); coerce(e->b, BaseType::Num, "");
                e->type = Type(BaseType::Num);
                rule = "modulo on NUM";
                if (e->b->kind == NK::IntLit && e->b->value.i == 0) warn(e, "modulo by constant zero");
            } else if (op == "<" || op == "<=" || op == ">" || op == ">=") {
                if (l.isNumeric() && r.isNumeric()) {
                    if (!(l.base == BaseType::Letter && r.base == BaseType::Letter)) numericCommon();
                } else if (!(l.base == BaseType::Text && r.base == BaseType::Text)) { mismatch(); break; }
                e->type = Type(BaseType::Flag);
                rule = "relational on " + l.str() + ", " + r.str() + " -> FLAG";
            } else if (op == "==" || op == "!=") {
                if (l.isNumeric() && r.isNumeric()) {
                    if (!(l.base == BaseType::Letter && r.base == BaseType::Letter)) numericCommon();
                } else if (l.base != r.base) { mismatch(); break; }
                e->type = Type(BaseType::Flag);
                rule = "equality on " + l.str() + ", " + r.str() + " -> FLAG";
            } else if (op == "AND" || op == "OR") {
                if (l.base != BaseType::Flag || r.base != BaseType::Flag) { mismatch(); break; }
                e->type = Type(BaseType::Flag);
                rule = "logical on FLAG, FLAG -> FLAG";
            }
            if (!rule.empty() && typeLog.size() < 400)
                typeLog.push_back("line " + to_string(e->line) + ": " + rule);
            break;
        }
        default: break;
    }
    return e->type;
}

Type SemanticAnalyzer::checkCall(NodePtr& call, bool asStatement) {
    vector<Type> argTypes;
    for (auto& a : call->kids) argTypes.push_back(visitExpr(a));
    call->type = Type(BaseType::Error);
    if (!syms.hasFunction(call->name)) {
        if (call->name == "MAIN") error(call, "MAIN cannot be called");
        else if (syms.lookup(call->name)) error(call, "'" + call->name + "' is a variable, not a function");
        else error(call, "call to undeclared function '" + call->name + "'");
        return call->type;
    }
    for (auto& t : argTypes) if (t.isError()) return call->type;

    auto& cands = syms.overloads(call->name);
    auto argStr = [&]() {
        string s = call->name + "(";
        for (size_t i = 0; i < argTypes.size(); i++) s += (i ? ", " : "") + argTypes[i].str();
        return s + ")";
    };
    Symbol* best = nullptr;
    int bestCost = 1 << 30, ties = 0;
    for (auto* f : cands) {
        if (f->params.size() != argTypes.size()) continue;
        int cost = 0;
        for (size_t i = 0; i < argTypes.size() && cost >= 0; i++) {
            const Type& p = f->params[i];
            const Type& a = argTypes[i];
            if (p.isArray || a.isArray) {
                if (!(p.isArray && a.isArray && p.base == a.base)) cost = -1;
            } else {
                int c = convCost(a.base, p.base);
                cost = c < 0 ? -1 : cost + c;
            }
        }
        if (cost < 0) continue;
        if (cost < bestCost) { bestCost = cost; best = f; ties = 0; }
        else if (cost == bestCost) ties++;
    }
    if (!best) {
        if (cands.size() == 1) {
            Symbol* f = cands[0];
            if (f->params.size() != argTypes.size()) {
                error(call, "function '" + f->signature() + "' expects " + to_string(f->params.size()) +
                            " argument(s) but " + to_string(argTypes.size()) + " were given");
            } else {
                for (size_t i = 0; i < argTypes.size(); i++) {
                    const Type& p = f->params[i];
                    const Type& a = argTypes[i];
                    bool ok = (p.isArray || a.isArray) ? (p.isArray && a.isArray && p.base == a.base)
                                                       : convCost(a.base, p.base) >= 0;
                    if (!ok)
                        error(call->kids[i], "argument " + to_string(i + 1) + " of '" + f->name +
                                             "': expected " + p.str() + " but got " + a.str());
                }
            }
        } else {
            string list;
            for (auto* f : cands) list += (list.empty() ? "" : ", ") + f->signature();
            error(call, "no matching overload for " + argStr() + "; candidates are: " + list);
        }
        return call->type;
    }
    if (ties > 0) {
        error(call, "ambiguous call " + argStr() + ": several overloads match equally well");
        return call->type;
    }
    if (cands.size() > 1)
        overloadLog.push_back("line " + to_string(call->line) + ": call " + argStr() + " resolved to " +
                              best->signature() + " (conversion cost " + to_string(bestCost) + ")");
    for (size_t i = 0; i < call->kids.size(); i++)
        if (!best->params[i].isArray) coerce(call->kids[i], best->params[i].base, "in argument " + to_string(i + 1));
    call->sym = best;
    call->callTarget = best->irName;
    call->type = best->type;
    if (!asStatement && best->type.base == BaseType::Void) {
        error(call, "VOID function '" + call->name + "' does not return a value and cannot be used in an expression");
        call->type = Type(BaseType::Error);
    }
    return call->type;
}
