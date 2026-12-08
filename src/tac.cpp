// ============================================================================
//  OBLION Compiler - Phase 5: Three-Address Code generation
// ============================================================================
#include "tac.h"
using namespace std;

// ---------------------------------------------------------------------------
//  Quad helpers
// ---------------------------------------------------------------------------
string opName(Op op) {
    static const char* n[] = {"+", "-", "*", "/", "%", "concat", "neg", "not", "conv",
                              "<", "<=", ">", ">=", "==", "!=", "=", "=[]", "[]=", "label", "goto",
                              "if", "if", "ifFalse", "param", "param&", "call", "return", "read",
                              "print", "println", "nop"};
    return n[(int)op];
}
string relSymbol(Op rel) { return opName(rel); }
bool isRelOp(Op op) { return op >= Op::Lt && op <= Op::Ne; }
bool isArithOp(Op op) { return op >= Op::Add && op <= Op::Concat; }
bool isBinaryOp(Op op) { return isArithOp(op) || isRelOp(op); }
bool isUnaryOp(Op op) { return op == Op::Neg || op == Op::Not || op == Op::Conv; }
bool isJump(Op op) { return op == Op::Goto || op == Op::IfRel || op == Op::IfTrue || op == Op::IfFalse; }
bool isCondJump(Op op) { return op == Op::IfRel || op == Op::IfTrue || op == Op::IfFalse; }

Op negateRel(Op r) {
    switch (r) {
        case Op::Lt: return Op::Ge;
        case Op::Le: return Op::Gt;
        case Op::Gt: return Op::Le;
        case Op::Ge: return Op::Lt;
        case Op::Eq: return Op::Ne;
        default: return Op::Eq;
    }
}

bool hasSideEffect(const Quad& q) {
    switch (q.op) {
        case Op::StoreIdx: case Op::Call: case Op::Read: case Op::Print: case Op::PrintLn:
        case Op::Param: case Op::ParamRef: case Op::Return: case Op::Label: case Op::Goto:
        case Op::IfRel: case Op::IfTrue: case Op::IfFalse:
            return true;
        default: return false;
    }
}

vector<Operand> usesOf(const Quad& q) {
    vector<Operand> u;
    auto add = [&](const Operand& o) { if (o.isName()) u.push_back(o); };
    if (isBinaryOp(q.op)) { add(q.a1); add(q.a2); }
    else if (isUnaryOp(q.op) || q.op == Op::Copy) add(q.a1);
    else switch (q.op) {
        case Op::LoadIdx: add(q.a2); break;
        case Op::StoreIdx: add(q.a1); add(q.a2); break;
        case Op::IfRel: add(q.a1); add(q.a2); break;
        case Op::IfTrue: case Op::IfFalse: case Op::Param: case Op::Return: case Op::Print: add(q.a1); break;
        default: break;
    }
    return u;
}

Operand defOf(const Quad& q) {
    if (isBinaryOp(q.op) || isUnaryOp(q.op) || q.op == Op::Copy || q.op == Op::LoadIdx || q.op == Op::Read)
        return q.res;
    if (q.op == Op::Call && q.res.isName()) return q.res;
    return Operand();
}

string Quad::str() const {
    string r = res.str(), x = a1.str(), y = a2.str();
    switch (op) {
        case Op::Concat: return r + " = concat " + x + ", " + y;
        case Op::Neg: return r + " = - " + x;
        case Op::Not: return r + " = NOT " + x;
        case Op::Conv: return r + " = (" + typeName(res.type) + ") " + x;
        case Op::Copy: return r + " = " + x;
        case Op::LoadIdx: return r + " = " + x + "[" + y + "]";
        case Op::StoreIdx: return r + "[" + x + "] = " + y;
        case Op::Label: return r + ":";
        case Op::Goto: return "goto " + r;
        case Op::IfRel: return "if " + x + " " + relSymbol(rel) + " " + y + " goto " + r;
        case Op::IfTrue: return "if " + x + " goto " + r;
        case Op::IfFalse: return "ifFalse " + x + " goto " + r;
        case Op::Param: return "param " + x;
        case Op::ParamRef: return "param &" + x;
        case Op::Call: return (res.none() ? "" : r + " = ") + "call " + x + ", " + y;
        case Op::Return: return a1.none() ? "return" : "return " + x;
        case Op::Read: return "read " + r;
        case Op::Print: return "print " + x;
        case Op::PrintLn: return "println";
        case Op::Nop: return "nop";
        default: return r + " = " + x + " " + opName(op) + " " + y;
    }
}

void IRProgram::print(ostream& os, bool numbered) const {
    for (auto& f : funcs) {
        os << "FUNCTION " << f.name << "(";
        for (size_t i = 0; i < f.params.size(); i++) os << (i ? ", " : "") << f.params[i];
        os << ")   returns " << typeName(f.ret) << "\n";
        int n = 0;
        for (auto& q : f.code) {
            if (q.op == Op::Label) { os << "  " << q.str() << "\n"; continue; }
            ++n;
            if (numbered) os << padLeft(to_string(n), 6) << ":   ";
            else os << "        ";
            os << q.str() << "\n";
        }
        os << "END " << f.name << "\n\n";
    }
}

void IRProgram::printQuadruples(ostream& os) const {
    for (auto& f : funcs) {
        os << "Function " << f.name << "\n";
        TextTable t({"#", "op", "arg1", "arg2", "result", "type"});
        int n = 0;
        for (auto& q : f.code) {
            string op = opName(q.op), a1 = q.a1.str(), a2 = q.a2.str(), r = q.res.str();
            if (q.op == Op::IfRel) op = "if" + relSymbol(q.rel);
            if (q.op == Op::StoreIdx) { op = "[]="; }
            t.add({to_string(n++), op, a1, a2, r, q.type == BaseType::Void ? "" : typeName(q.type)});
        }
        t.print(os);
        os << "\n";
    }
}

// triples: results are referred to by the position of the computing instruction
void IRProgram::printTriples(ostream& os, const string& func) const {
    for (auto& f : funcs) {
        if (f.name != func) continue;
        TextTable t({"#", "op", "arg1", "arg2"});
        map<string, int> lastDef;    // temp -> triple index
        int n = 0;
        auto ref = [&](const Operand& o) {
            if (o.kind == Operand::Temp && lastDef.count(o.name)) return "(" + to_string(lastDef[o.name]) + ")";
            return o.str();
        };
        for (auto& q : f.code) {
            if (q.op == Op::Label) continue;
            string op = opName(q.op);
            if (q.op == Op::IfRel) op = "if" + relSymbol(q.rel);
            string a1 = ref(q.a1), a2 = ref(q.a2);
            if (q.op == Op::Copy || q.op == Op::Read) { a2 = a1; a1 = q.res.str(); op = q.op == Op::Copy ? "=" : "read"; }
            if (q.op == Op::Goto || isCondJump(q.op)) a2 = q.op == Op::Goto ? q.res.str() : a2 + " -> " + q.res.str();
            if (q.res.kind == Operand::Temp && q.op != Op::Copy) {
                lastDef[q.res.name] = n;
            } else if (q.res.kind == Operand::Temp && q.op == Op::Copy) {
                lastDef[q.res.name] = n;
            }
            t.add({"(" + to_string(n++) + ")", op, a1, a2});
        }
        t.print(os);
    }
}

// ---------------------------------------------------------------------------
//  Generator
// ---------------------------------------------------------------------------
Operand TACGenerator::newTemp(BaseType t) {
    string n = "t" + to_string(++fn->tempCount);
    VarInfo vi; vi.name = n; vi.type = t; vi.isTemp = true;
    vi.width = max(typeWidth(t), 1);
    vi.offset = fn->frameSize; fn->frameSize += vi.width;
    fn->vars[n] = vi;
    return Operand::temp(n, t);
}

string TACGenerator::newLabel() { return "L" + to_string(++prog.labelCount); }

void TACGenerator::emit(Op op, Operand res, Operand a1, Operand a2, BaseType type) {
    Quad q; q.op = op; q.res = res; q.a1 = a1; q.a2 = a2; q.type = type; q.line = curLine;
    fn->code.push_back(q);
}

void TACGenerator::emitLabel(const string& l) { emit(Op::Label, Operand::label(l)); }

Operand TACGenerator::varOf(Symbol* s) { return Operand::var(s->irName, s->type.base); }

IRProgram TACGenerator::generate(const NodePtr& program, SymbolTable& syms, const map<string, int>& frames) {
    prog = IRProgram();
    // global storage
    for (auto& s : syms.all) {
        if (!s->isGlobal || s->kind == SymKind::Function) continue;
        VarInfo vi; vi.name = s->irName; vi.type = s->type.base; vi.isArray = s->type.isArray;
        vi.size = s->type.size; vi.isGlobal = true; vi.offset = s->offset; vi.width = s->type.width();
        prog.globals[vi.name] = vi;
    }
    vector<NodePtr> globalDecls;
    for (auto& item : program->kids) if (item->kind == NK::DeclStmt) globalDecls.push_back(item);
    for (auto& item : program->kids)
        if (item->kind == NK::FuncDecl && item->sym) genFunction(item, globalDecls);

    // locals & parameters storage from the symbol table
    for (auto& s : syms.all) {
        if (s->isGlobal || s->kind == SymKind::Function) continue;
        for (auto& f : prog.funcs) {
            if (f.name != s->ownerFunc) continue;
            VarInfo vi; vi.name = s->irName; vi.type = s->type.base; vi.isArray = s->type.isArray;
            vi.size = s->type.size; vi.isParam = s->kind == SymKind::Parameter; vi.byRef = s->byRef;
            vi.offset = s->offset; vi.width = s->byRef ? 8 : s->type.width();
            f.vars[vi.name] = vi;
        }
    }
    // temporaries were laid out from 0; shift them after the named variables
    for (auto& f : prog.funcs) {
        int base = frames.count(f.name) ? frames.at(f.name) : 0;
        for (auto& kv : f.vars) if (kv.second.isTemp) kv.second.offset += base;
        f.frameSize += base;
    }
    prog.globalSize = 0;
    for (auto& g : prog.globals) prog.globalSize = max(prog.globalSize, g.second.offset + g.second.width);
    // put main last (it is already last because MAIN is the last item)
    return prog;
}

void TACGenerator::genFunction(const NodePtr& f, const vector<NodePtr>& globalDecls) {
    prog.funcs.emplace_back();
    fn = &prog.funcs.back();
    fn->name = f->sym->irName;
    fn->srcName = f->name;
    fn->ret = f->type.base;
    for (auto& p : f->kids) if (p->sym) fn->params.push_back(p->sym->irName);
    curLine = f->line;
    if (fn->name == "main") {
        for (auto& g : globalDecls) genDecl(g);      // global initialisation runs first
    }
    genStmt(f->a);
    if (fn->code.empty() || fn->code.back().op != Op::Return) {
        Quad q; q.op = Op::Return; q.line = curLine;
        fn->code.push_back(q);
    }
}

void TACGenerator::genDecl(const NodePtr& ds) {
    for (auto& v : ds->kids) {
        if (!v->sym) continue;
        curLine = v->line;
        Operand x = varOf(v->sym);
        if (v->type.isArray) {
            BaseType bt = v->type.base;
            for (size_t k = 0; k < v->kids.size(); k++) {
                Operand val = genExpr(v->kids[k]);
                emit(Op::StoreIdx, x, Operand::cnst(Value::num((long long)k * typeWidth(bt))), val, bt);
            }
            sdtLog.push_back("line " + to_string(v->line) + ": array " + v->name + "[" + to_string(v->type.size) +
                             "] width " + to_string(typeWidth(bt)) + " -> " + to_string(v->kids.size()) +
                             " element store(s)  a[i*w] = e");
            continue;
        }
        if (!v->kids.empty()) {
            Operand r = genExpr(v->kids[0], &x);
            if (r != x) emit(Op::Copy, x, r, {}, x.type);
        } else {
            emit(Op::Copy, x, Operand::cnst(Value::defaultOf(x.type)), {}, x.type);
        }
    }
}

// array element address:  offset = index * width
Operand TACGenerator::genOffset(const NodePtr& index, BaseType elem) {
    Operand i = genExpr(index);
    int w = typeWidth(elem);
    if (i.isConst()) return Operand::cnst(Value::num(i.c.i * w));
    Operand t = newTemp(BaseType::Num);
    emit(Op::Mul, t, i, Operand::cnst(Value::num(w)), BaseType::Num);
    return t;
}

void TACGenerator::genStmt(const NodePtr& s) {
    if (!s) return;
    curLine = s->line;
    switch (s->kind) {
        case NK::Block: for (auto& k : s->kids) genStmt(k); break;
        case NK::DeclStmt: genDecl(s); break;
        case NK::Assign: {
            if (!s->a->sym) break;
            if (s->a->kind == NK::VarRef) {
                Operand x = varOf(s->a->sym);
                Operand r = genExpr(s->b, &x);
                if (r != x) emit(Op::Copy, x, r, {}, x.type);
            } else {
                BaseType bt = s->a->sym->type.base;
                Operand off = genOffset(s->a->a, bt);
                Operand val = genExpr(s->b);
                emit(Op::StoreIdx, varOf(s->a->sym), off, val, bt);
            }
            break;
        }
        case NK::CallStmt: genCall(s->a, false, nullptr); break;
        case NK::If: {
            string lElse = newLabel(), lEnd = s->c ? newLabel() : lElse;
            genCond(s->a, "", lElse);
            genStmt(s->b);
            if (s->c) {
                emit(Op::Goto, Operand::label(lEnd));
                emitLabel(lElse);
                genStmt(s->c);
            }
            emitLabel(lEnd);
            sdtLog.push_back("line " + to_string(s->line) + ": S -> IF (B) S1" + (s->c ? " ELSE S2" : "") +
                             "   B.false = " + lElse + (s->c ? ", S.next = " + lEnd : ""));
            break;
        }
        case NK::While: {
            string lBegin = newLabel(), lEnd = newLabel();
            emitLabel(lBegin);
            genCond(s->a, "", lEnd);
            breakStack.push_back(lEnd); continueStack.push_back(lBegin);
            genStmt(s->b);
            breakStack.pop_back(); continueStack.pop_back();
            emit(Op::Goto, Operand::label(lBegin));
            emitLabel(lEnd);
            sdtLog.push_back("line " + to_string(s->line) + ": S -> WHILE (B) S1   begin = " + lBegin +
                             ", B.false = S.next = " + lEnd + ", S1.next = begin");
            break;
        }
        case NK::DoWhile: {
            string lBody = newLabel(), lCont = newLabel(), lEnd = newLabel();
            emitLabel(lBody);
            breakStack.push_back(lEnd); continueStack.push_back(lCont);
            genStmt(s->a);
            breakStack.pop_back(); continueStack.pop_back();
            emitLabel(lCont);
            curLine = s->b->line;
            genCond(s->b, lBody, "");
            emitLabel(lEnd);
            sdtLog.push_back("line " + to_string(s->line) + ": S -> DO S1 WHILE (B)   B.true = " + lBody +
                             ", B.false = S.next = " + lEnd);
            break;
        }
        case NK::For: {
            string lCond = newLabel(), lUpd = newLabel(), lEnd = newLabel();
            genStmt(s->a);
            emitLabel(lCond);
            curLine = s->line;
            genCond(s->b, "", lEnd);
            breakStack.push_back(lEnd); continueStack.push_back(lUpd);
            genStmt(s->d);
            breakStack.pop_back(); continueStack.pop_back();
            emitLabel(lUpd);
            genStmt(s->c);
            emit(Op::Goto, Operand::label(lCond));
            emitLabel(lEnd);
            sdtLog.push_back("line " + to_string(s->line) + ": S -> FOR (I; B; U) S1   test = " + lCond +
                             ", continue = " + lUpd + ", B.false = " + lEnd);
            break;
        }
        case NK::Switch: {
            Operand sel = genExpr(s->a);
            if (sel.kind == Operand::Var) {          // evaluate selector once into a temporary
                Operand t = newTemp(sel.type);
                emit(Op::Copy, t, sel, {}, sel.type);
                sel = t;
            }
            string lEnd = newLabel(), lDefault = lEnd;
            vector<string> caseLabels;
            for (auto& c : s->kids) {
                string l = newLabel();
                caseLabels.push_back(l);
                if (c->isDefault) { lDefault = l; continue; }
                Quad q; q.op = Op::IfRel; q.rel = Op::Eq; q.a1 = sel; q.a2 = Operand::cnst(c->value);
                q.res = Operand::label(l); q.line = c->line; q.type = sel.type;
                fn->code.push_back(q);
            }
            emit(Op::Goto, Operand::label(lDefault));
            breakStack.push_back(lEnd);
            for (size_t i = 0; i < s->kids.size(); i++) {
                emitLabel(caseLabels[i]);
                for (auto& st : s->kids[i]->kids) genStmt(st);     // falls through unless STOP
            }
            breakStack.pop_back();
            emitLabel(lEnd);
            sdtLog.push_back("line " + to_string(s->line) + ": CHOOSE -> test sequence 'if t == c goto Lc', " +
                             to_string(s->kids.size()) + " clause(s), exit = " + lEnd);
            break;
        }
        case NK::Break: emit(Op::Goto, Operand::label(breakStack.back())); break;
        case NK::Continue: emit(Op::Goto, Operand::label(continueStack.back())); break;
        case NK::Return: {
            Quad q; q.op = Op::Return; q.line = s->line;
            if (s->a) { q.a1 = genExpr(s->a); q.type = q.a1.type; }
            fn->code.push_back(q);
            break;
        }
        case NK::Show:
            for (auto& e : s->kids) {
                Operand v = genExpr(e);
                emit(Op::Print, {}, v, {}, v.type);
            }
            emit(Op::PrintLn);
            break;
        case NK::Ask:
            for (auto& e : s->kids) {
                if (!e->sym) continue;
                if (e->kind == NK::VarRef) {
                    Operand x = varOf(e->sym);
                    emit(Op::Read, x, {}, {}, x.type);
                } else {
                    BaseType bt = e->sym->type.base;
                    Operand off = genOffset(e->a, bt);
                    Operand t = newTemp(bt);
                    emit(Op::Read, t, {}, {}, bt);
                    emit(Op::StoreIdx, varOf(e->sym), off, t, bt);
                }
            }
            break;
        default: break;
    }
}

Operand TACGenerator::genCall(const NodePtr& call, bool wantValue, const Operand* target) {
    vector<pair<bool, Operand>> args;      // (byRef, operand)
    for (size_t i = 0; i < call->kids.size(); i++) {
        auto& a = call->kids[i];
        bool byRef = call->sym && call->sym->params[i].isArray;
        if (byRef) args.push_back({true, varOf(a->sym)});
        else args.push_back({false, genExpr(a)});
    }
    for (auto& a : args) emit(a.first ? Op::ParamRef : Op::Param, {}, a.second, {}, a.second.type);
    Operand res;
    if (wantValue) res = target ? *target : newTemp(call->type.base);
    emit(Op::Call, res, Operand::func(call->callTarget), Operand::cnst(Value::num((long long)args.size())),
         call->type.base);
    return res;
}

// value of an expression; if 'target' is given the result may be written straight into it
Operand TACGenerator::genExpr(const NodePtr& e, const Operand* target) {
    auto dest = [&](BaseType t) { return target ? *target : newTemp(t); };
    switch (e->kind) {
        case NK::IntLit: case NK::RealLit: case NK::CharLit: case NK::StrLit: case NK::BoolLit:
            return Operand::cnst(e->value);
        case NK::VarRef: return e->sym ? varOf(e->sym) : Operand();
        case NK::ArrayRef: {
            BaseType bt = e->sym->type.base;
            Operand off = genOffset(e->a, bt);
            Operand d = dest(bt);
            emit(Op::LoadIdx, d, varOf(e->sym), off, bt);
            return d;
        }
        case NK::Call: return genCall(e, true, target);
        case NK::Cast: {
            Operand x = genExpr(e->a);
            Operand d = dest(e->type.base);
            if (target && d.type != e->type.base) d = newTemp(e->type.base);
            emit(Op::Conv, d, x, {}, e->type.base);
            fn->code.back().res.type = e->type.base;
            return d;
        }
        case NK::Unary: {
            Operand x = genExpr(e->a);
            Operand d = dest(e->type.base);
            emit(e->op == "NOT" ? Op::Not : Op::Neg, d, x, {}, e->type.base);
            return d;
        }
        case NK::Binary: {
            const string& op = e->op;
            if (op == "AND" || op == "OR") {
                // value of a short-circuit expression via jumping code
                Operand d = dest(BaseType::Flag);
                string lFalse = newLabel(), lEnd = newLabel();
                genCond(e, "", lFalse);
                emit(Op::Copy, d, Operand::cnst(Value::flag(true)), {}, BaseType::Flag);
                emit(Op::Goto, Operand::label(lEnd));
                emitLabel(lFalse);
                emit(Op::Copy, d, Operand::cnst(Value::flag(false)), {}, BaseType::Flag);
                emitLabel(lEnd);
                return d;
            }
            Operand x = genExpr(e->a);
            Operand y = genExpr(e->b);
            Op o;
            if (op == "+") o = e->type.base == BaseType::Text ? Op::Concat : Op::Add;
            else if (op == "-") o = Op::Sub;
            else if (op == "*") o = Op::Mul;
            else if (op == "/") o = Op::Div;
            else if (op == "%") o = Op::Mod;
            else if (op == "<") o = Op::Lt;
            else if (op == "<=") o = Op::Le;
            else if (op == ">") o = Op::Gt;
            else if (op == ">=") o = Op::Ge;
            else if (op == "==") o = Op::Eq;
            else o = Op::Ne;
            Operand d = dest(e->type.base);
            // operation type: operand type for comparisons, result type otherwise
            BaseType ot = isRelOp(o) ? e->a->type.base : e->type.base;
            emit(o, d, x, y, ot);
            return d;
        }
        default: break;
    }
    return Operand();
}

// jumping code for boolean expressions (short-circuit); "" means fall through
void TACGenerator::genCond(const NodePtr& e, const string& t, const string& f) {
    if (e->kind == NK::BoolLit) {
        if (e->value.i && !t.empty()) emit(Op::Goto, Operand::label(t));
        if (!e->value.i && !f.empty()) emit(Op::Goto, Operand::label(f));
        return;
    }
    if (e->kind == NK::Unary && e->op == "NOT") { genCond(e->a, f, t); return; }
    if (e->kind == NK::Binary && e->op == "AND") {
        if (!f.empty()) { genCond(e->a, "", f); genCond(e->b, t, f); }
        else { string lf = newLabel(); genCond(e->a, "", lf); genCond(e->b, t, ""); emitLabel(lf); }
        return;
    }
    if (e->kind == NK::Binary && e->op == "OR") {
        if (!t.empty()) { genCond(e->a, t, ""); genCond(e->b, t, f); }
        else { string lt = newLabel(); genCond(e->a, lt, ""); genCond(e->b, "", f); emitLabel(lt); }
        return;
    }
    static const map<string, Op> rels = {{"<", Op::Lt}, {"<=", Op::Le}, {">", Op::Gt},
                                                   {">=", Op::Ge}, {"==", Op::Eq}, {"!=", Op::Ne}};
    if (e->kind == NK::Binary && rels.count(e->op)) {
        Operand x = genExpr(e->a), y = genExpr(e->b);
        Op r = rels.at(e->op);
        auto ifrel = [&](Op rel, const string& l) {
            Quad q; q.op = Op::IfRel; q.rel = rel; q.a1 = x; q.a2 = y; q.res = Operand::label(l);
            q.type = e->a->type.base; q.line = curLine;
            fn->code.push_back(q);
        };
        if (!t.empty()) { ifrel(r, t); if (!f.empty()) emit(Op::Goto, Operand::label(f)); }
        else if (!f.empty()) ifrel(negateRel(r), f);
        return;
    }
    Operand x = genExpr(e);
    if (!t.empty()) { emit(Op::IfTrue, Operand::label(t), x); if (!f.empty()) emit(Op::Goto, Operand::label(f)); }
    else if (!f.empty()) emit(Op::IfFalse, Operand::label(f), x);
}
