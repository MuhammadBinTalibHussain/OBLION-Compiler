// ============================================================================
//  OBLION Compiler - Phase 6: Code Optimization (implementation, part 1)
// ============================================================================
#include "optimizer.h"
#include "eval.h"
using namespace std;

static const size_t LOG_CAP = 400;

vector<Operand*> useSlots(Quad& q) {
    vector<Operand*> u;
    auto add = [&](Operand& o) { if (o.isName()) u.push_back(&o); };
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

static void removeNops(vector<Quad>& code) {
    code.erase(remove_if(code.begin(), code.end(), [](const Quad& q) { return q.op == Op::Nop; }), code.end());
}

static string where(const string& f, const Quad& q) {
    return "[" + f + "] line " + to_string(q.line) + ": ";
}

// ---------------------------------------------------------------------------
//  Basic blocks and control-flow graph
// ---------------------------------------------------------------------------
void CFG::build(const vector<Quad>& code) {
    blocks.clear();
    labelBlock.clear();
    int n = (int)code.size();
    vector<bool> leader(n, false);
    if (n) leader[0] = true;
    for (int i = 0; i < n; i++) {
        // rule 2: the target of a jump (a label) starts a block
        if (code[i].op == Op::Label && (i == 0 || code[i - 1].op != Op::Label)) leader[i] = true;
        // rule 3: the instruction after a jump / return starts a block
        if ((isJump(code[i].op) || code[i].op == Op::Return) && i + 1 < n) leader[i + 1] = true;
    }
    for (int i = 0; i < n; i++) {
        if (leader[i]) {
            BasicBlock b; b.id = (int)blocks.size(); b.start = i;
            blocks.push_back(b);
        }
        blocks.back().end = i + 1;
        if (code[i].op == Op::Label) labelBlock[code[i].res.name] = blocks.back().id;
    }
    for (auto& b : blocks) {
        const Quad& last = code[b.end - 1];
        auto addSucc = [&](int s) {
            if (s >= 0 && s < (int)blocks.size() &&
                find(b.succ.begin(), b.succ.end(), s) == b.succ.end()) b.succ.push_back(s);
        };
        if (last.op == Op::Goto) addSucc(labelBlock.count(last.res.name) ? labelBlock[last.res.name] : -1);
        else if (isCondJump(last.op)) {
            addSucc(labelBlock.count(last.res.name) ? labelBlock[last.res.name] : -1);
            addSucc(b.id + 1);
        } else if (last.op != Op::Return) addSucc(b.id + 1);
    }
    for (auto& b : blocks) for (int s : b.succ) blocks[s].pred.push_back(b.id);
}

void CFG::print(ostream& os, const vector<Quad>& code) const {
    for (auto& b : blocks) {
        os << "  B" << b.id << "   (quads " << b.start << ".." << b.end - 1 << ")   pred: {";
        for (size_t i = 0; i < b.pred.size(); i++) os << (i ? "," : "") << "B" << b.pred[i];
        os << "}   succ: {";
        for (size_t i = 0; i < b.succ.size(); i++) os << (i ? "," : "") << "B" << b.succ[i];
        os << "}\n";
        for (int i = b.start; i < b.end; i++)
            os << "        " << (code[i].op == Op::Label ? "" : "  ") << code[i].str() << "\n";
    }
}

void CFG::printDot(ostream& os, const vector<Quad>& code, const string& fname) const {
    os << "  subgraph \"cluster_" << fname << "\" {\n    label=\"" << fname << "\";\n";
    for (auto& b : blocks) {
        os << "    \"" << fname << "_B" << b.id << "\" [shape=box, fontname=\"Consolas\", label=\"B" << b.id << "\\l";
        for (int i = b.start; i < b.end; i++) {
            string s = code[i].str(), e;
            for (char c : s) { if (c == '"' || c == '\\') e += '\\'; e += c; }
            os << e << "\\l";
        }
        os << "\"];\n";
    }
    for (auto& b : blocks)
        for (int s : b.succ) os << "    \"" << fname << "_B" << b.id << "\" -> \"" << fname << "_B" << s << "\";\n";
    os << "  }\n";
}

// ---------------------------------------------------------------------------
//  DAG construction for a basic block
// ---------------------------------------------------------------------------
BlockDAG buildDAG(const vector<Quad>& code, int start, int end) {
    BlockDAG d;
    map<string, int> cur;          // identifier -> node currently holding its value
    map<string, int> exprMap;      // op signature -> node
    auto mk = [&](const string& op, const string& leaf, int l, int r, BaseType t) {
        DagNode n; n.id = (int)d.nodes.size(); n.op = op; n.leaf = leaf; n.l = l; n.r = r; n.type = t;
        d.nodes.push_back(n);
        return n.id;
    };
    auto nodeFor = [&](const Operand& o) -> int {
        if (o.isConst()) {
            string key = "c|" + o.key();
            if (!exprMap.count(key)) exprMap[key] = mk("const", o.c.literal(), -1, -1, o.type);
            return exprMap[key];
        }
        if (o.none()) return -1;
        if (!cur.count(o.name)) cur[o.name] = mk("leaf", o.name + "0", -1, -1, o.type);
        return cur[o.name];
    };
    auto attach = [&](const string& x, int n) {
        if (cur.count(x)) {
            auto& lbl = d.nodes[cur[x]].labels;
            lbl.erase(remove(lbl.begin(), lbl.end(), x), lbl.end());
        }
        cur[x] = n;
        d.nodes[n].labels.push_back(x);
        d.nodes[n].history.push_back(x);
    };
    auto killLoads = [&]() {
        for (auto it = exprMap.begin(); it != exprMap.end();) {
            if (it->first.rfind("[]", 0) == 0) it = exprMap.erase(it); else ++it;
        }
    };
    for (int i = start; i < end; i++) {
        const Quad& q = code[i];
        if (q.op == Op::Label) continue;
        d.quadCount++;
        if (isBinaryOp(q.op) || isUnaryOp(q.op)) {
            int l = nodeFor(q.a1), r = isBinaryOp(q.op) ? nodeFor(q.a2) : -1;
            bool comm = q.op == Op::Add || q.op == Op::Mul || q.op == Op::Eq || q.op == Op::Ne;
            if (comm && r >= 0 && l > r) swap(l, r);
            string op = q.op == Op::Conv ? "(" + typeName(q.res.type) + ")" : opName(q.op);
            string key = op + "|" + typeName(q.type) + "|" + to_string(l) + "|" + to_string(r);
            if (!exprMap.count(key)) exprMap[key] = mk(op, "", l, r, q.type);
            attach(q.res.name, exprMap[key]);
        } else if (q.op == Op::Copy) {
            attach(q.res.name, nodeFor(q.a1));
        } else if (q.op == Op::LoadIdx) {
            int off = nodeFor(q.a2);
            string key = "[]" + q.a1.name + "|" + to_string(off);
            if (!exprMap.count(key)) {
                int arr = nodeFor(q.a1);
                exprMap[key] = mk("=[]", "", arr, off, q.type);
            }
            attach(q.res.name, exprMap[key]);
        } else if (q.op == Op::StoreIdx) {
            int arr = nodeFor(q.res);
            int off = nodeFor(q.a1), val = nodeFor(q.a2);
            int n = mk("[]=", q.res.name, off, val, q.type);
            (void)arr;
            d.nodes[n].labels.push_back(q.res.name + "[]");
            killLoads();
        } else if (q.op == Op::Read) {
            attach(q.res.name, mk("read", "", -1, -1, q.type));
        } else if (q.op == Op::Call) {
            int n = mk("call " + q.a1.name, "", -1, -1, q.type);
            killLoads();
            if (q.res.isName()) attach(q.res.name, n);
        } else if (q.op == Op::IfRel) {
            int n = mk("if" + relSymbol(q.rel), "", nodeFor(q.a1), nodeFor(q.a2), q.type);
            d.nodes[n].labels.push_back("goto " + q.res.name);
        } else if (q.op == Op::IfTrue || q.op == Op::IfFalse) {
            int n = mk(opName(q.op), "", nodeFor(q.a1), -1, q.type);
            d.nodes[n].labels.push_back("goto " + q.res.name);
        } else if (q.op == Op::Print || q.op == Op::Param || q.op == Op::Return) {
            if (!q.a1.none()) {
                int n = mk(opName(q.op), "", q.op == Op::Param || q.a1.isName() || q.a1.isConst() ? nodeFor(q.a1) : -1, -1, q.type);
                (void)n;
            }
        }
    }
    return d;
}

void printDAG(ostream& os, const BlockDAG& d) {
    for (auto& n : d.nodes) {
        os << "      n" << padRight(to_string(n.id) + ":", 4) << " ";
        if (n.op == "leaf" || n.op == "const") os << padRight(n.op + " " + n.leaf, 24);
        else {
            string s = "[" + n.op + "]";
            if (n.l >= 0) s += " n" + to_string(n.l);
            if (n.r >= 0) s += ", n" + to_string(n.r);
            os << padRight(s, 24);
        }
        if (!n.labels.empty()) {
            os << " labels: ";
            for (size_t i = 0; i < n.labels.size(); i++) os << (i ? ", " : "") << n.labels[i];
        }
        os << "\n";
    }
}

// ---------------------------------------------------------------------------
//  Driver
// ---------------------------------------------------------------------------
vector<string>& Optimizer::tech(const string& name) {
    for (auto& t : techniques) if (t.first == name) return t.second;
    techniques.push_back({name, {}});
    return techniques.back().second;
}

Operand Optimizer::newTemp(IRFunction& f, BaseType t) {
    string n = "t" + to_string(++f.tempCount);
    VarInfo vi; vi.name = n; vi.type = t; vi.isTemp = true;
    vi.width = max(typeWidth(t), 1);
    vi.offset = f.frameSize; f.frameSize += vi.width;
    f.vars[n] = vi;
    return Operand::temp(n, t);
}

string Optimizer::newLabel() { return "L" + to_string(++prog.labelCount); }

set<string> Optimizer::globalScalars() const {
    set<string> g;
    for (auto& kv : prog.globals) if (!kv.second.isArray) g.insert(kv.first);
    return g;
}

void Optimizer::run() {
    for (const char* t : {"Constant folding & algebraic simplification", "Constant propagation (global)",
                          "Copy propagation (global)", "Common subexpression elimination (local, DAG-based)",
                          "Common subexpression elimination (global, available expressions)",
                          "Dead-code elimination (liveness)", "Unreachable code & jump optimization",
                          "Loop-invariant code motion", "Strength reduction of induction variables"})
        tech(t);
    for (auto& f : prog.funcs) optimizeFunction(f);
}

void Optimizer::optimizeFunction(IRFunction& f) {
    curFunc = f.name;
    auto cleanup = [&]() {
        int r = 0;
        bool ch;
        do {
            ch = false;
            ch |= constantFolding(f);
            ch |= constantPropagation(f);
            ch |= constantFolding(f);
            ch |= copyPropagation(f);
            ch |= localCSE(f);
            ch |= globalCSE(f);
            ch |= deadCodeElimination(f);
            ch |= jumpOptimization(f);
            r++;
        } while (ch && r < 15);
        rounds += r;
    };
    cleanup();
    for (int k = 0; k < 3; k++) {
        if (!loopOptimization(f)) break;
        cleanup();
    }
}

// ---------------------------------------------------------------------------
//  Constant folding + algebraic identities + constant branch folding
// ---------------------------------------------------------------------------
static bool isZero(const Operand& o) {
    return o.isConst() && ((o.c.t == BaseType::Num && o.c.i == 0) || (o.c.t == BaseType::Real && o.c.r == 0.0));
}
static bool isOne(const Operand& o) {
    return o.isConst() && ((o.c.t == BaseType::Num && o.c.i == 1) || (o.c.t == BaseType::Real && o.c.r == 1.0));
}

bool Optimizer::constantFolding(IRFunction& f) {
    bool changed = false;
    auto& lg = tech("Constant folding & algebraic simplification");
    for (auto& q : f.code) {
        string before = q.str();
        Value out;
        bool did = false;
        if (isBinaryOp(q.op) && q.a1.isConst() && q.a2.isConst()) {
            if (evalBinary(q.op, q.a1.c, q.a2.c, out)) {
                q.op = Op::Copy; q.a1 = Operand::cnst(out); q.a2 = Operand(); did = true;
            }
        } else if (isUnaryOp(q.op) && q.a1.isConst()) {
            if (evalUnary(q.op, q.a1.c, q.res.type, out)) {
                q.op = Op::Copy; q.a1 = Operand::cnst(out); did = true;
            }
        } else if (q.op == Op::IfRel && q.a1.isConst() && q.a2.isConst()) {
            if (evalBinary(q.rel, q.a1.c, q.a2.c, out)) {
                if (out.i) { q.op = Op::Goto; q.a1 = q.a2 = Operand(); } else q.op = Op::Nop;
                did = true;
            }
        } else if ((q.op == Op::IfTrue || q.op == Op::IfFalse) && q.a1.isConst()) {
            bool jump = q.a1.c.truthy() == (q.op == Op::IfTrue);
            if (jump) { q.op = Op::Goto; q.a1 = Operand(); } else q.op = Op::Nop;
            did = true;
        } else if (q.op == Op::Add || q.op == Op::Sub || q.op == Op::Mul || q.op == Op::Div) {
            // algebraic simplification: x+0, 0+x, x-0, x*1, 1*x, x/1, x*0, x-x
            bool num = q.type == BaseType::Num;
            if ((q.op == Op::Add && isZero(q.a2)) || (q.op == Op::Sub && isZero(q.a2)) ||
                (q.op == Op::Mul && isOne(q.a2)) || (q.op == Op::Div && isOne(q.a2))) {
                q.op = Op::Copy; q.a2 = Operand(); did = true;
            } else if ((q.op == Op::Add && isZero(q.a1)) || (q.op == Op::Mul && isOne(q.a1))) {
                q.op = Op::Copy; q.a1 = q.a2; q.a2 = Operand(); did = true;
            } else if (num && q.op == Op::Mul && (isZero(q.a1) || isZero(q.a2))) {
                q.op = Op::Copy; q.a1 = Operand::cnst(Value::num(0)); q.a2 = Operand(); did = true;
            } else if (num && q.op == Op::Sub && q.a1.isName() && q.a1 == q.a2) {
                q.op = Op::Copy; q.a1 = Operand::cnst(Value::num(0)); q.a2 = Operand(); did = true;
            }
        }
        if (did) {
            changed = true;
            if (lg.size() < LOG_CAP)
                lg.push_back(where(f.name, q) + padRight(before, 30) + " =>  " + (q.op == Op::Nop ? "(removed: condition always false)" : q.str()));
        }
    }
    removeNops(f.code);
    return changed;
}

// ---------------------------------------------------------------------------
//  Global constant propagation (iterative data-flow over the CFG)
//  lattice:  UNDEF  >  CONST c  >  NAC
// ---------------------------------------------------------------------------
struct CPVal {
    enum K { Undef, Const, Nac } k = Undef;
    Value v;
};
using CPState = map<string, CPVal>;

static CPVal cpMeet(const CPVal& a, const CPVal& b) {
    if (a.k == CPVal::Undef) return b;
    if (b.k == CPVal::Undef) return a;
    if (a.k == CPVal::Nac || b.k == CPVal::Nac) return CPVal{CPVal::Nac, {}};
    if (a.v.sameAs(b.v)) return a;
    return CPVal{CPVal::Nac, {}};
}

static bool cpSame(const CPState& a, const CPState& b) {
    if (a.size() != b.size()) return false;
    for (auto& kv : a) {
        auto it = b.find(kv.first);
        if (it == b.end() || it->second.k != kv.second.k) return false;
        if (kv.second.k == CPVal::Const && !kv.second.v.sameAs(it->second.v)) return false;
    }
    return true;
}

bool Optimizer::constantPropagation(IRFunction& f) {
    CFG cfg; cfg.build(f.code);
    auto globals = globalScalars();
    set<string> names = globals;
    for (auto& q : f.code) {
        for (auto& u : usesOf(q)) names.insert(u.name);
        Operand d = defOf(q);
        if (d.isName()) names.insert(d.name);
    }
    auto val = [](const Operand& o, const CPState& s) -> CPVal {
        if (o.isConst()) return CPVal{CPVal::Const, o.c};
        auto it = s.find(o.name);
        return it == s.end() ? CPVal{} : it->second;
    };
    auto transfer = [&](const Quad& q, CPState& s) {
        if (q.op == Op::Call) for (auto& g : globals) s[g] = CPVal{CPVal::Nac, {}};
        Operand d = defOf(q);
        if (!d.isName()) return;
        CPVal r;
        if (q.op == Op::Copy) r = val(q.a1, s);
        else if (isBinaryOp(q.op) || isUnaryOp(q.op)) {
            CPVal a = val(q.a1, s), b = isBinaryOp(q.op) ? val(q.a2, s) : CPVal{CPVal::Const, {}};
            if (a.k == CPVal::Nac || b.k == CPVal::Nac) r.k = CPVal::Nac;
            else if (a.k == CPVal::Undef || b.k == CPVal::Undef) r.k = CPVal::Undef;
            else {
                Value out;
                bool ok = isBinaryOp(q.op) ? evalBinary(q.op, a.v, b.v, out) : evalUnary(q.op, a.v, q.res.type, out);
                r = ok ? CPVal{CPVal::Const, out} : CPVal{CPVal::Nac, {}};
            }
        } else r.k = CPVal::Nac;
        s[d.name] = r;
    };

    size_t nb = cfg.blocks.size();
    vector<CPState> in(nb), out(nb);
    vector<bool> visited(nb, false);
    bool change = true;
    int iter = 0;
    while (change && iter++ < 100) {
        change = false;
        for (size_t b = 0; b < nb; b++) {
            CPState s;
            if (b == 0) { for (auto& n : names) s[n] = CPVal{CPVal::Nac, {}}; }
            else {
                bool first = true;
                for (int p : cfg.blocks[b].pred) {
                    if (!visited[p]) continue;
                    if (first) { s = out[p]; first = false; continue; }
                    for (auto& n : names) {
                        CPVal a = s.count(n) ? s[n] : CPVal{}, c = out[p].count(n) ? out[p].at(n) : CPVal{};
                        s[n] = cpMeet(a, c);
                    }
                }
            }
            in[b] = s;
            for (int i = cfg.blocks[b].start; i < cfg.blocks[b].end; i++) transfer(f.code[i], s);
            if (!visited[b] || !cpSame(s, out[b])) { out[b] = s; visited[b] = true; change = true; }
        }
    }
    // rewrite: replace uses of names known to be constant
    bool changed = false;
    auto& lg = tech("Constant propagation (global)");
    for (size_t b = 0; b < nb; b++) {
        CPState s = in[b];
        for (int i = cfg.blocks[b].start; i < cfg.blocks[b].end; i++) {
            Quad& q = f.code[i];
            string before = q.str();
            bool did = false;
            for (Operand* u : useSlots(q)) {
                CPVal v = val(*u, s);
                if (v.k == CPVal::Const) {
                    Value c = v.v;
                    if (c.t != u->type && u->type != BaseType::Void) c = convertValue(c, u->type);
                    *u = Operand::cnst(c);
                    did = true;
                }
            }
            if (did) {
                changed = true;
                if (lg.size() < LOG_CAP) lg.push_back(where(f.name, q) + padRight(before, 30) + " =>  " + q.str());
            }
            transfer(q, s);
        }
    }
    return changed;
}

// ---------------------------------------------------------------------------
//  Global copy propagation (available copies)
// ---------------------------------------------------------------------------
bool Optimizer::copyPropagation(IRFunction& f) {
    using Copy = pair<string, string>;
    using CSet = set<Copy>;
    CFG cfg; cfg.build(f.code);
    auto globals = globalScalars();
    CSet universe;
    map<string, Operand> operandOf;
    for (auto& q : f.code) {
        if (q.op == Op::Copy && q.a1.isName() && q.res.isName() && q.a1.name != q.res.name && q.a1.type == q.res.type) {
            universe.insert({q.res.name, q.a1.name});
            operandOf[q.a1.name] = q.a1;
        }
    }
    if (universe.empty()) return false;
    auto transfer = [&](const Quad& q, CSet& s) {
        auto killName = [&](const string& n) {
            for (auto it = s.begin(); it != s.end();) {
                if (it->first == n || it->second == n) it = s.erase(it); else ++it;
            }
        };
        if (q.op == Op::Call) for (auto& g : globals) killName(g);
        Operand d = defOf(q);
        if (d.isName()) killName(d.name);
        if (q.op == Op::Copy && q.a1.isName() && q.res.isName() && q.a1.name != q.res.name && q.a1.type == q.res.type)
            s.insert({q.res.name, q.a1.name});
    };
    size_t nb = cfg.blocks.size();
    vector<CSet> in(nb), out(nb, universe);
    bool change = true;
    while (change) {
        change = false;
        for (size_t b = 0; b < nb; b++) {
            CSet s;
            if (b != 0 && !cfg.blocks[b].pred.empty()) {
                s = out[cfg.blocks[b].pred[0]];
                for (size_t k = 1; k < cfg.blocks[b].pred.size(); k++) {
                    CSet t;
                    const CSet& o = out[cfg.blocks[b].pred[k]];
                    set_intersection(s.begin(), s.end(), o.begin(), o.end(), inserter(t, t.begin()));
                    s = t;
                }
            }
            in[b] = s;
            for (int i = cfg.blocks[b].start; i < cfg.blocks[b].end; i++) transfer(f.code[i], s);
            if (s != out[b]) { out[b] = s; change = true; }
        }
    }
    bool changed = false;
    auto& lg = tech("Copy propagation (global)");
    for (size_t b = 0; b < nb; b++) {
        CSet s = in[b];
        for (int i = cfg.blocks[b].start; i < cfg.blocks[b].end; i++) {
            Quad& q = f.code[i];
            string before = q.str();
            bool did = false;
            for (Operand* u : useSlots(q)) {
                for (auto& c : s) {
                    if (c.first == u->name) { *u = operandOf[c.second]; did = true; break; }
                }
            }
            if (did) {
                changed = true;
                if (lg.size() < LOG_CAP) lg.push_back(where(f.name, q) + padRight(before, 30) + " =>  " + q.str());
            }
            transfer(q, s);
        }
    }
    return changed;
}

// ---------------------------------------------------------------------------
//  Local common-subexpression elimination using the block DAG (value numbering)
// ---------------------------------------------------------------------------
bool Optimizer::localCSE(IRFunction& f) {
    CFG cfg; cfg.build(f.code);
    auto globals = globalScalars();
    bool changed = false;
    auto& lg = tech("Common subexpression elimination (local, DAG-based)");
    for (auto& b : cfg.blocks) {
        map<string, int> vn;            // name -> value number
        map<string, int> expr;          // expression signature -> value number
        map<string, Operand> nameOp;
        int next = 0;
        auto vnOf = [&](const Operand& o) -> int {
            if (o.isConst()) {
                string k = "c|" + o.key();
                if (!expr.count(k)) expr[k] = next++;
                return expr[k];
            }
            if (!vn.count(o.name)) vn[o.name] = next++;
            return vn[o.name];
        };
        auto holder = [&](int n, const string& not_) -> string {
            for (auto& kv : vn) if (kv.second == n && kv.first != not_ && nameOp.count(kv.first)) return kv.first;
            return "";
        };
        for (int i = b.start; i < b.end; i++) {
            Quad& q = f.code[i];
            if (q.op == Op::Call) {
                for (auto& g : globals) vn.erase(g);
                for (auto it = expr.begin(); it != expr.end();) { if (it->first.rfind("[]", 0) == 0) it = expr.erase(it); else ++it; }
            }
            if (q.op == Op::StoreIdx) {
                for (auto it = expr.begin(); it != expr.end();) { if (it->first.rfind("[]", 0) == 0) it = expr.erase(it); else ++it; }
                continue;
            }
            Operand d = defOf(q);
            if (!d.isName()) continue;
            string key;
            if (isBinaryOp(q.op) || isUnaryOp(q.op)) {
                int l = vnOf(q.a1), r = isBinaryOp(q.op) ? vnOf(q.a2) : -1;
                bool comm = q.op == Op::Add || q.op == Op::Mul || q.op == Op::Eq || q.op == Op::Ne;
                if (comm && l > r) swap(l, r);
                key = opName(q.op) + "|" + typeName(q.type) + "|" + typeName(q.res.type) + "|" + to_string(l) + "|" + to_string(r);
            } else if (q.op == Op::LoadIdx) {
                key = "[]" + q.a1.name + "|" + to_string(vnOf(q.a2));
            } else if (q.op == Op::Copy) {
                int n = vnOf(q.a1);
                vn[d.name] = n; nameOp[d.name] = d;
                continue;
            } else {                               // read / call result: a fresh value
                vn[d.name] = next++; nameOp[d.name] = d;
                continue;
            }
            auto it = expr.find(key);
            if (it != expr.end()) {
                string h = holder(it->second, "");
                if (h == d.name) {                 // d already holds this value: instruction is redundant
                    if (lg.size() < LOG_CAP) lg.push_back(where(f.name, q) + padRight(q.str(), 30) + " =>  (removed: value already in " + h + ")");
                    q.op = Op::Nop; changed = true;
                    continue;
                }
                if (!h.empty()) {
                    string before = q.str();
                    q.op = Op::Copy; q.a1 = nameOp[h]; q.a2 = Operand();
                    changed = true;
                    if (lg.size() < LOG_CAP) lg.push_back(where(f.name, q) + padRight(before, 30) + " =>  " + q.str());
                    vn[d.name] = it->second; nameOp[d.name] = d;
                    continue;
                }
            }
            int n = next++;
            expr[key] = n;
            vn[d.name] = n; nameOp[d.name] = d;
        }
    }
    removeNops(f.code);
    return changed;
}

// ---------------------------------------------------------------------------
//  Global common-subexpression elimination (available expressions)
// ---------------------------------------------------------------------------
static string exprKey(const Quad& q) {
    if (!(isBinaryOp(q.op) || isUnaryOp(q.op))) return "";
    if (!q.a1.isName() && !(isBinaryOp(q.op) && q.a2.isName())) return "";
    string a = q.a1.key(), b = isBinaryOp(q.op) ? q.a2.key() : "";
    bool comm = q.op == Op::Add || q.op == Op::Mul || q.op == Op::Eq || q.op == Op::Ne;
    if (comm && b < a) swap(a, b);
    return opName(q.op) + "|" + typeName(q.type) + "|" + typeName(q.res.type) + "|" + a + "|" + b;
}

bool Optimizer::globalCSE(IRFunction& f) {
    auto globals = globalScalars();
    auto& lg = tech("Common subexpression elimination (global, available expressions)");
    bool changedAny = false;
    for (int guard = 0; guard < 50; guard++) {
        CFG cfg; cfg.build(f.code);
        set<string> universe;
        map<string, set<string>> exprNames;   // expression -> operand names
        for (auto& q : f.code) {
            string k = exprKey(q);
            if (k.empty()) continue;
            universe.insert(k);
            if (q.a1.isName()) exprNames[k].insert(q.a1.name);
            if (isBinaryOp(q.op) && q.a2.isName()) exprNames[k].insert(q.a2.name);
        }
        if (universe.empty()) return changedAny;
        auto transfer = [&](const Quad& q, set<string>& s) {
            auto killName = [&](const string& n) {
                for (auto it = s.begin(); it != s.end();) {
                    if (exprNames[*it].count(n)) it = s.erase(it); else ++it;
                }
            };
            string k = exprKey(q);
            if (!k.empty()) s.insert(k);
            if (q.op == Op::Call) for (auto& g : globals) killName(g);
            Operand d = defOf(q);
            if (d.isName()) killName(d.name);
        };
        size_t nb = cfg.blocks.size();
        vector<set<string>> in(nb), out(nb, universe);
        bool change = true;
        while (change) {
            change = false;
            for (size_t b = 0; b < nb; b++) {
                set<string> s;
                if (b != 0 && !cfg.blocks[b].pred.empty()) {
                    s = out[cfg.blocks[b].pred[0]];
                    for (size_t k = 1; k < cfg.blocks[b].pred.size(); k++) {
                        set<string> t;
                        auto& o = out[cfg.blocks[b].pred[k]];
                        set_intersection(s.begin(), s.end(), o.begin(), o.end(), inserter(t, t.begin()));
                        s = t;
                    }
                }
                in[b] = s;
                for (int i = cfg.blocks[b].start; i < cfg.blocks[b].end; i++) transfer(f.code[i], s);
                if (s != out[b]) { out[b] = s; change = true; }
            }
        }
        // find one statement whose expression is available on entry to its block
        bool did = false;
        for (size_t b = 0; b < nb && !did; b++) {
            set<string> s = in[b];
            set<string> localGen;
            for (int i = cfg.blocks[b].start; i < cfg.blocks[b].end && !did; i++) {
                Quad& q = f.code[i];
                string k = exprKey(q);
                if (!k.empty() && s.count(k) && !localGen.count(k)) {
                    // search backwards along all paths for the computations that reach here
                    vector<int> found;
                    set<int> visited;
                    vector<int> work(cfg.blocks[b].pred.begin(), cfg.blocks[b].pred.end());
                    bool ok = true;
                    while (!work.empty() && ok) {
                        int p = work.back(); work.pop_back();
                        if (visited.count(p)) continue;
                        visited.insert(p);
                        int hit = -1;
                        for (int j = cfg.blocks[p].end - 1; j >= cfg.blocks[p].start; j--)
                            if (exprKey(f.code[j]) == k) { hit = j; break; }
                        if (hit >= 0) { found.push_back(hit); continue; }
                        if (cfg.blocks[p].pred.empty()) { ok = false; break; }
                        for (int pp : cfg.blocks[p].pred) work.push_back(pp);
                    }
                    bool selfReach = find(found.begin(), found.end(), i) != found.end();
                    if (ok && !found.empty() && !selfReach) {
                        string before = q.str();
                        Operand u = newTemp(f, q.res.type);
                        sort(found.rbegin(), found.rend());
                        vector<string> sites;
                        int shift = 0;
                        for (int j : found) {                    // w = x op y  =>  u = x op y ; w = u
                            Quad orig = f.code[j];
                            sites.push_back(orig.str());
                            Quad cp; cp.op = Op::Copy; cp.res = orig.res; cp.a1 = u; cp.type = orig.res.type; cp.line = orig.line;
                            f.code[j].res = u;
                            f.code.insert(f.code.begin() + j + 1, cp);
                            if (j < i) shift++;
                        }
                        Quad& s2 = f.code[i + shift];
                        s2.op = Op::Copy; s2.a1 = u; s2.a2 = Operand();
                        if (lg.size() < LOG_CAP) {
                            string all;
                            for (auto& x : sites) all += (all.empty() ? "" : " ; ") + x;
                            lg.push_back(where(f.name, s2) + padRight(before, 30) + " =>  " + s2.str() +
                                         "   (value saved in " + u.name + " at: " + all + ")");
                        }
                        did = true;
                    }
                }
                if (!k.empty()) localGen.insert(k);
                transfer(q, s);
            }
        }
        if (!did) break;
        changedAny = true;
    }
    return changedAny;
}

// ---------------------------------------------------------------------------
//  Liveness analysis + dead-code elimination
// ---------------------------------------------------------------------------
map<int, set<string>> Optimizer::liveOut(IRFunction& f, CFG& cfg) {
    auto globals = globalScalars();
    bool isMain = f.name == "main";
    size_t nb = cfg.blocks.size();
    vector<set<string>> use(nb), def(nb), in(nb), out(nb);
    for (size_t b = 0; b < nb; b++) {
        for (int i = cfg.blocks[b].start; i < cfg.blocks[b].end; i++) {
            const Quad& q = f.code[i];
            auto addUse = [&](const string& n) { if (!def[b].count(n)) use[b].insert(n); };
            for (auto& u : usesOf(q)) addUse(u.name);
            if (q.op == Op::Call || (q.op == Op::Return && !isMain)) for (auto& g : globals) addUse(g);
            Operand d = defOf(q);
            if (d.isName()) def[b].insert(d.name);
        }
    }
    bool change = true;
    while (change) {
        change = false;
        for (int b = (int)nb - 1; b >= 0; b--) {
            set<string> o;
            for (int s : cfg.blocks[b].succ) o.insert(in[s].begin(), in[s].end());
            set<string> i2 = use[b];
            for (auto& n : o) if (!def[b].count(n)) i2.insert(n);
            if (o != out[b] || i2 != in[b]) { out[b] = o; in[b] = i2; change = true; }
        }
    }
    map<int, set<string>> r;
    for (size_t b = 0; b < nb; b++) r[(int)b] = out[b];
    return r;
}

bool Optimizer::deadCodeElimination(IRFunction& f) {
    auto globals = globalScalars();
    bool isMain = f.name == "main";
    auto& lg = tech("Dead-code elimination (liveness)");
    bool changedAny = false;
    for (int guard = 0; guard < 50; guard++) {
        CFG cfg; cfg.build(f.code);
        auto lo = liveOut(f, cfg);
        bool changed = false;
        for (auto& b : cfg.blocks) {
            set<string> live = lo[b.id];
            for (int i = b.end - 1; i >= b.start; i--) {
                Quad& q = f.code[i];
                Operand d = defOf(q);
                bool selfCopy = q.op == Op::Copy && q.a1.isName() && q.a1.name == q.res.name;
                if ((d.isName() && !hasSideEffect(q) && !live.count(d.name)) || selfCopy) {
                    if (lg.size() < LOG_CAP)
                        lg.push_back(where(f.name, q) + padRight(q.str(), 30) + " =>  (removed: " +
                                     (selfCopy ? "copy to itself" : "'" + d.name + "' is never used afterwards") + ")");
                    q.op = Op::Nop;
                    changed = true;
                    continue;
                }
                if (q.op == Op::Call && q.res.isName() && !live.count(q.res.name)) {
                    if (lg.size() < LOG_CAP)
                        lg.push_back(where(f.name, q) + padRight(q.str(), 30) + " =>  (result unused, call kept)");
                    q.res = Operand();
                    changed = true;
                }
                if (d.isName()) live.erase(d.name);
                for (auto& u : usesOf(q)) live.insert(u.name);
                if (q.op == Op::Call || (q.op == Op::Return && !isMain)) live.insert(globals.begin(), globals.end());
            }
        }
        removeNops(f.code);
        if (!changed) break;
        changedAny = true;
    }
    return changedAny;
}

// ---------------------------------------------------------------------------
//  Unreachable code elimination and jump optimisations
// ---------------------------------------------------------------------------
bool Optimizer::jumpOptimization(IRFunction& f) {
    auto& lg = tech("Unreachable code & jump optimization");
    bool changedAny = false;
    auto labelIndex = [&](const string& l) {
        for (size_t i = 0; i < f.code.size(); i++)
            if (f.code[i].op == Op::Label && f.code[i].res.name == l) return (int)i;
        return -1;
    };
    // is label l among the labels that immediately follow position i ?
    auto labelFollows = [&](size_t i, const string& l) {
        for (size_t j = i + 1; j < f.code.size() && f.code[j].op == Op::Label; j++)
            if (f.code[j].res.name == l) return true;
        return false;
    };
    for (int guard = 0; guard < 50; guard++) {
        bool changed = false;
        // 1. jump threading:  goto L1 ... L1: goto L2   =>  goto L2
        for (auto& q : f.code) {
            if (!isJump(q.op)) continue;
            for (int hop = 0; hop < 10; hop++) {
                int li = labelIndex(q.res.name);
                if (li < 0) break;
                size_t j = li;
                while (j < f.code.size() && f.code[j].op == Op::Label) j++;
                if (j < f.code.size() && f.code[j].op == Op::Goto && f.code[j].res.name != q.res.name) {
                    if (lg.size() < LOG_CAP) lg.push_back(where(f.name, q) + padRight(q.str(), 30) + " =>  jump threaded to " + f.code[j].res.name);
                    q.res = f.code[j].res;
                    changed = true;
                } else break;
            }
        }
        // 2. if c goto L1 ; goto L2 ; L1:   =>   ifNot c goto L2 ; L1:
        for (size_t i = 0; i + 2 < f.code.size(); i++) {
            Quad& c = f.code[i];
            Quad& g = f.code[i + 1];
            if (isCondJump(c.op) && g.op == Op::Goto && labelFollows(i + 1, c.res.name)) {
                string before = c.str() + " ; " + g.str();
                if (c.op == Op::IfRel) c.rel = negateRel(c.rel);
                else c.op = (c.op == Op::IfTrue) ? Op::IfFalse : Op::IfTrue;
                c.res = g.res;
                g.op = Op::Nop;
                if (lg.size() < LOG_CAP) lg.push_back(where(f.name, c) + padRight(before, 30) + " =>  " + c.str() + "  (condition inverted)");
                changed = true;
            }
        }
        removeNops(f.code);
        // 3. jump to the next instruction
        for (size_t i = 0; i < f.code.size(); i++) {
            Quad& q = f.code[i];
            if (isJump(q.op) && labelFollows(i, q.res.name)) {
                if (lg.size() < LOG_CAP) lg.push_back(where(f.name, q) + padRight(q.str(), 30) + " =>  (removed: jumps to the next instruction)");
                q.op = Op::Nop;
                changed = true;
            }
        }
        removeNops(f.code);
        // 4. unreachable blocks
        CFG cfg; cfg.build(f.code);
        vector<bool> reach(cfg.blocks.size(), false);
        vector<int> work{0};
        while (!work.empty()) {
            int b = work.back(); work.pop_back();
            if (b < 0 || b >= (int)reach.size() || reach[b]) continue;
            reach[b] = true;
            for (int s : cfg.blocks[b].succ) work.push_back(s);
        }
        for (auto& b : cfg.blocks) {
            if (reach[b.id]) continue;
            for (int i = b.start; i < b.end; i++) {
                if (f.code[i].op != Op::Label) {
                    if (lg.size() < LOG_CAP) lg.push_back(where(f.name, f.code[i]) + padRight(f.code[i].str(), 30) + " =>  (removed: unreachable code)");
                    changed = true;
                }
                f.code[i].op = Op::Nop;
            }
        }
        removeNops(f.code);
        // 5. labels that are never targeted
        set<string> targets;
        for (auto& q : f.code) if (isJump(q.op)) targets.insert(q.res.name);
        for (auto& q : f.code)
            if (q.op == Op::Label && !targets.count(q.res.name)) { q.op = Op::Nop; }
        removeNops(f.code);
        if (!changed) break;
        changedAny = true;
    }
    return changedAny;
}
