// ============================================================================
//  OBLION Compiler - SDD / SDT demonstrations (Phase 4)
// ============================================================================
#include "sdd.h"
#include "eval.h"
using namespace std;

static int precOf(const string& op) {
    if (op == "OR") return 1;
    if (op == "AND") return 2;
    if (op == "==" || op == "!=") return 3;
    if (op == "<" || op == "<=" || op == ">" || op == ">=") return 4;
    if (op == "+" || op == "-") return 5;
    return 6;
}

string exprToString(const NodePtr& e) {
    if (!e) return "";
    switch (e->kind) {
        case NK::IntLit: case NK::RealLit: case NK::CharLit: case NK::StrLit: case NK::BoolLit: return e->value.literal();
        case NK::VarRef: return e->name;
        case NK::ArrayRef: return e->name + "[" + exprToString(e->a) + "]";
        case NK::Call: {
            string s = e->name + "(";
            for (size_t i = 0; i < e->kids.size(); i++) s += (i ? ", " : "") + exprToString(e->kids[i]);
            return s + ")";
        }
        case NK::Cast: return e->implicit ? exprToString(e->a) : e->type.str() + "(" + exprToString(e->a) + ")";
        case NK::Unary: return (e->op == "NOT" ? "NOT " : "-") + exprToString(e->a);
        case NK::Binary: {
            auto side = [&](const NodePtr& c, bool right) {
                NodePtr x = c;
                while (x->kind == NK::Cast && x->implicit) x = x->a;
                string s = exprToString(c);
                if (x->kind == NK::Binary && (precOf(x->op) < precOf(e->op) || (right && precOf(x->op) == precOf(e->op))))
                    return "(" + s + ")";
                return s;
            };
            return side(e->a, false) + " " + e->op + " " + side(e->b, true);
        }
        default: return "?";
    }
}

static int countOps(const NodePtr& e) {
    if (!e) return 0;
    int n = (e->kind == NK::Binary || e->kind == NK::Unary) ? 1 : 0;
    return n + countOps(e->a) + countOps(e->b) + [&] { int k = 0; for (auto& c : e->kids) k += countOps(c); return k; }();
}

vector<NodePtr> collectExpressions(const NodePtr& program, int minOps) {
    vector<NodePtr> out;
    function<void(const NodePtr&)> walk = [&](const NodePtr& n) {
        if (!n) return;
        if (n->kind == NK::Assign && countOps(n->b) >= minOps) out.push_back(n->b);
        if (n->kind == NK::VarDecl && !n->isArrayInit && !n->kids.empty() && countOps(n->kids[0]) >= minOps) out.push_back(n->kids[0]);
        if (n->kind == NK::Return && n->a && countOps(n->a) >= minOps) out.push_back(n->a);
        if (n->isExpr()) return;
        for (auto& ch : nodeChildren(*n)) walk(ch.second);
    };
    walk(program);
    return out;
}

// ---------------------------------------------------------------------------
void printSDDTables(ostream& os) {
    os << "  (a) S-attributed SDD for expressions  (all attributes synthesized: val, type, node)\n\n";
    TextTable t({"production", "semantic rules"});
    t.add({"E -> E1 + T", "E.type = max(E1.type, T.type);  E.val = E1.val + T.val;  E.node = mknode('+', E1.node, T.node)"});
    t.add({"E -> E1 - T", "E.type = max(E1.type, T.type);  E.val = E1.val - T.val;  E.node = mknode('-', E1.node, T.node)"});
    t.add({"E -> T", "E.type = T.type;  E.val = T.val;  E.node = T.node"});
    t.add({"T -> T1 * F", "T.type = max(T1.type, F.type);  T.val = T1.val * F.val;  T.node = mknode('*', T1.node, F.node)"});
    t.add({"T -> T1 / F", "T.type = max(T1.type, F.type);  T.val = T1.val / F.val;  T.node = mknode('/', T1.node, F.node)"});
    t.add({"T -> F", "T.type = F.type;  T.val = F.val;  T.node = F.node"});
    t.add({"F -> ( E )", "F.type = E.type;  F.val = E.val;  F.node = E.node"});
    t.add({"F -> num_lit", "F.type = NUM;   F.val = num_lit.lexval;  F.node = mkleaf(num, num_lit.lexval)"});
    t.add({"F -> real_lit", "F.type = REAL;  F.val = real_lit.lexval; F.node = mkleaf(num, real_lit.lexval)"});
    t.add({"F -> id", "F.type = lookup(id.entry).type;  F.node = mkleaf(id, id.entry)"});
    t.print(os);
    os << "\n  (b) L-attributed SDD for declarations  (inherited attribute L.inh flows from the type to each name)\n\n";
    TextTable d({"production", "semantic rules"});
    d.add({"D -> T L ;", "L.inh = T.type"});
    d.add({"T -> NUM | REAL | LETTER | TEXT | FLAG", "T.type = NUM | REAL | LETTER | TEXT | FLAG"});
    d.add({"L -> L1 , V", "L1.inh = L.inh;  V.inh = L.inh"});
    d.add({"L -> V", "V.inh = L.inh"});
    d.add({"V -> id", "addType(id.entry, V.inh)"});
    d.add({"V -> id [ num_lit ]", "addType(id.entry, array(num_lit.val, V.inh))"});
    d.print(os);
    os << "\n  (c) L-attributed SDD for expressions over the LL(1) grammar  (E' has inherited 'inh', synthesized 'syn')\n\n";
    TextTable l({"production", "semantic rules"});
    l.add({"E  -> T E'", "E'.inh = T.val;   E.val = E'.syn"});
    l.add({"E' -> + T E1'", "E1'.inh = E'.inh + T.val;   E'.syn = E1'.syn"});
    l.add({"E' -> - T E1'", "E1'.inh = E'.inh - T.val;   E'.syn = E1'.syn"});
    l.add({"E' -> eps", "E'.syn = E'.inh"});
    l.add({"T  -> F T'", "T'.inh = F.val;   T.val = T'.syn"});
    l.add({"T' -> * F T1'", "T1'.inh = T'.inh * F.val;   T'.syn = T1'.syn"});
    l.add({"T' -> / F T1'", "T1'.inh = T'.inh / F.val;   T'.syn = T1'.syn"});
    l.add({"T' -> eps", "T'.syn = T'.inh"});
    l.add({"F  -> ( E ) | num", "F.val = E.val | num.lexval"});
    l.print(os);
    os << "\n  (d) Syntax-directed translation scheme (SDT) used by the TAC generator  (actions embedded in productions)\n\n"
          "    S -> IF ( B ) S1                { B.true = newlabel(); B.false = S.next; S1.next = S.next }\n"
          "                                     code = B.code || label(B.true) || S1.code\n"
          "    S -> IF ( B ) S1 ELSE S2        { B.false = newlabel(); S.next = newlabel() }\n"
          "                                     code = B.code || S1.code || goto S.next || label(B.false) || S2.code\n"
          "    S -> WHILE ( B ) S1             { begin = newlabel(); B.false = S.next; S1.next = begin }\n"
          "                                     code = label(begin) || B.code || S1.code || goto begin\n"
          "    S -> DO S1 WHILE ( B ) ;        { B.true = begin; B.false = S.next }\n"
          "    S -> FOR ( I ; B ; U ) S1       { test = newlabel(); cont = newlabel(); B.false = S.next }\n"
          "                                     code = I.code || label(test) || B.code || S1.code || label(cont) || U.code || goto test\n"
          "    S -> CHOOSE ( E ) { cases }     { t = E.addr; for each OPTION c: emit('if t == c goto Lc') ; emit('goto Ldefault') }\n"
          "    B -> B1 AND B2                  { B1.true = newlabel(); B1.false = B.false; B2.true = B.true; B2.false = B.false }\n"
          "    B -> B1 OR B2                   { B1.true = B.true; B1.false = newlabel(); B2.true = B.true; B2.false = B.false }\n"
          "    B -> NOT B1                     { B1.true = B.false; B1.false = B.true }\n"
          "    B -> E1 relop E2                { emit('if' E1.addr relop E2.addr 'goto' B.true); emit('goto' B.false) }\n"
          "    E -> E1 + E2                    { E.addr = newtemp(); emit(E.addr '=' E1.addr '+' E2.addr) }\n"
          "    E -> id [ E1 ]                  { t = newtemp(); emit(t '=' E1.addr '*' width); E.addr = newtemp(); emit(E.addr '=' id '[' t ']') }\n";
}

// ---------------------------------------------------------------------------
//  S-attributed: post-order (bottom-up) evaluation of synthesized attributes
// ---------------------------------------------------------------------------
struct SVal { int id; bool known; Value v; string type; };

static SVal sEval(const NodePtr& e, int& counter, ostream& os) {
    if (e->kind == NK::Cast && e->implicit) {
        SVal c = sEval(e->a, counter, os);
        int id = ++counter;
        Value cv = c.known ? convertValue(c.v, e->type.base) : Value();
        os << "      n" << padRight(to_string(id) + ":", 5) << padRight("coercion " + c.type + " -> " + e->type.str(), 34)
           << "type = " << e->type.str() << (c.known ? ",  val = " + cv.literal() : "") << ",  node = n" << id << "\n";
        return {id, c.known, cv, e->type.str()};
    }
    if (e->kind == NK::Binary) {
        SVal l = sEval(e->a, counter, os), r = sEval(e->b, counter, os);
        int id = ++counter;
        bool known = false;
        Value out;
        if (l.known && r.known) {
            static const map<string, Op> m = {{"+", Op::Add}, {"-", Op::Sub}, {"*", Op::Mul}, {"/", Op::Div}, {"%", Op::Mod},
                                                        {"<", Op::Lt}, {"<=", Op::Le}, {">", Op::Gt}, {">=", Op::Ge}, {"==", Op::Eq}, {"!=", Op::Ne}};
            if (m.count(e->op)) {
                Op o = m.at(e->op);
                if (o == Op::Add && e->type.base == BaseType::Text) o = Op::Concat;
                known = evalBinary(o, l.v, r.v, out);
            }
        }
        string rule = "E -> E1 " + e->op + " E2";
        os << "      n" << padRight(to_string(id) + ":", 5) << padRight(rule, 34) << "type = " << e->type.str()
           << (known ? ",  val = n" + to_string(l.id) + ".val " + e->op + " n" + to_string(r.id) + ".val = " + out.literal() : ",  val = ? (depends on variables)")
           << ",  node = mknode('" << e->op << "', n" << l.id << ", n" << r.id << ")\n";
        return {id, known, out, e->type.str()};
    }
    if (e->kind == NK::Unary) {
        SVal c = sEval(e->a, counter, os);
        int id = ++counter;
        Value out;
        bool known = c.known && evalUnary(e->op == "NOT" ? Op::Not : Op::Neg, c.v, e->type.base, out);
        os << "      n" << padRight(to_string(id) + ":", 5) << padRight("E -> " + e->op + " E1", 34) << "type = " << e->type.str()
           << (known ? ",  val = " + out.literal() : "") << ",  node = mknode('" << e->op << "', n" << c.id << ")\n";
        return {id, known, out, e->type.str()};
    }
    int id = ++counter;
    string desc;
    bool known = e->isLiteral();
    if (known) desc = "F -> literal " + e->value.literal();
    else if (e->kind == NK::VarRef) desc = "F -> id (" + e->name + ")";
    else desc = "F -> " + exprToString(e);
    os << "      n" << padRight(to_string(id) + ":", 5) << padRight(desc, 34) << "type = " << e->type.str()
       << (known ? ",  val = " + e->value.literal() : "") << ",  node = mkleaf(n" << id << ")\n";
    return {id, known, e->value, e->type.str()};
}

void sAttributedDemo(ostream& os, const NodePtr& program) {
    auto exprs = collectExpressions(program, 2);
    if (exprs.empty()) exprs = collectExpressions(program, 1);
    int shown = 0;
    for (auto& e : exprs) {
        if (shown == 3) break;
        os << "    Expression (line " << e->line << "):  " << exprToString(e) << "\n";
        os << "    attributes evaluated bottom-up (post-order), each node only after its children:\n";
        int counter = 0;
        SVal r = sEval(e, counter, os);
        os << "    => result: type " << r.type << (r.known ? ", value " + r.v.literal() : "") << ", AST root n" << r.id << "\n\n";
        shown++;
    }
    if (!shown) os << "    (no compound expressions in this program)\n";
}

// ---------------------------------------------------------------------------
//  L-attributed: top-down evaluation with inherited attributes
// ---------------------------------------------------------------------------
namespace {
struct LEval {
    vector<string> toks;
    size_t p = 0;
    ostream& os;
    int depth = 0;
    explicit LEval(ostream& o) : os(o) {}
    string ind() const { return string(6 + depth * 2, ' '); }
    double E() {
        double t = T();
        os << ind() << "E  -> T E'      E'.inh = T.val = " << t << "\n";
        depth++;
        double r = Ep(t);
        depth--;
        os << ind() << "                E.val = E'.syn = " << r << "\n";
        return r;
    }
    double Ep(double inh) {
        if (p < toks.size() && (toks[p] == "+" || toks[p] == "-")) {
            string op = toks[p++];
            double t = T();
            double ni = op == "+" ? inh + t : inh - t;
            os << ind() << "E' -> " << op << " T E1'    E1'.inh = E'.inh " << op << " T.val = " << inh << " " << op << " " << t << " = " << ni << "\n";
            depth++;
            double r = Ep(ni);
            depth--;
            os << ind() << "                E'.syn = E1'.syn = " << r << "\n";
            return r;
        }
        os << ind() << "E' -> eps       E'.syn = E'.inh = " << inh << "\n";
        return inh;
    }
    double T() {
        double f = F();
        os << ind() << "T  -> F T'      T'.inh = F.val = " << f << "\n";
        depth++;
        double r = Tp(f);
        depth--;
        os << ind() << "                T.val = T'.syn = " << r << "\n";
        return r;
    }
    double Tp(double inh) {
        if (p < toks.size() && (toks[p] == "*" || toks[p] == "/")) {
            string op = toks[p++];
            double f = F();
            double ni = op == "*" ? inh * f : (f != 0 ? inh / f : 0);
            os << ind() << "T' -> " << op << " F T1'    T1'.inh = T'.inh " << op << " F.val = " << inh << " " << op << " " << f << " = " << ni << "\n";
            depth++;
            double r = Tp(ni);
            depth--;
            os << ind() << "                T'.syn = T1'.syn = " << r << "\n";
            return r;
        }
        os << ind() << "T' -> eps       T'.syn = T'.inh = " << inh << "\n";
        return inh;
    }
    double F() {
        if (p < toks.size() && toks[p] == "(") {
            p++;
            depth++;
            double v = E();
            depth--;
            p++;   // ')'
            os << ind() << "F  -> ( E )     F.val = E.val = " << v << "\n";
            return v;
        }
        double v = p < toks.size() ? stod(toks[p]) : 0;
        os << ind() << "F  -> num       F.val = num.lexval = " << toks[p] << "\n";
        p++;
        return v;
    }
};

bool constArith(const NodePtr& e) {
    if (!e) return false;
    if (e->kind == NK::Cast && e->implicit) return constArith(e->a);
    if (e->kind == NK::IntLit || e->kind == NK::RealLit) return true;
    if (e->kind == NK::Binary && (e->op == "+" || e->op == "-" || e->op == "*" || e->op == "/"))
        return constArith(e->a) && constArith(e->b);
    return false;
}
}  // namespace

void lAttributedDemo(ostream& os, const NodePtr& program, const vector<string>& declLog) {
    os << "    (1) Declarations - the type is passed DOWN the declarator list as an inherited attribute\n";
    os << "        (recorded by the recursive-descent parser while parsing):\n";
    size_t n = 0;
    for (auto& l : declLog) { if (n++ >= 40) { os << "        ...\n"; break; } os << "      " << l << "\n"; }
    os << "\n    (2) Expression evaluated with the L-attributed SDD (c) over the LL(1) grammar\n";
    auto exprs = collectExpressions(program, 1);
    string text;
    for (auto& e : exprs) if (constArith(e) && countOps(e) >= 2) { text = exprToString(e); break; }
    if (text.empty()) for (auto& e : exprs) if (constArith(e)) { text = exprToString(e); break; }
    if (text.empty()) text = "(4 + 2) * 3 - 5";
    os << "        input: " << text << "\n\n";
    vector<string> toks;
    string cur;
    for (char c : text) {
        if (c == ' ') continue;
        if (string("+-*/()").find(c) != string::npos) { if (!cur.empty()) toks.push_back(cur); cur.clear(); toks.push_back(string(1, c)); }
        else cur += c;
    }
    if (!cur.empty()) toks.push_back(cur);
    LEval ev(os);
    ev.toks = toks;
    double v = ev.E();
    os << "\n        result: " << v << "   (inherited attributes flow left-to-right, so the SDD is L-attributed)\n";
}

// ---------------------------------------------------------------------------
//  DAG construction for expressions (value numbering on the AST)
// ---------------------------------------------------------------------------
void expressionDAGDemo(ostream& os, const NodePtr& program) {
    auto exprs = collectExpressions(program, 2);
    // prefer expressions with repeated sub-expressions
    stable_sort(exprs.begin(), exprs.end(), [](const NodePtr& a, const NodePtr& b) {
        auto rep = [](const NodePtr& e) {
            map<string, int> seen; int r = 0;
            function<void(const NodePtr&)> w = [&](const NodePtr& n) {
                if (!n) return;
                if (n->kind == NK::Binary && seen[exprToString(n)]++) r++;
                w(n->a); w(n->b);
            };
            w(e);
            return r;
        };
        return rep(a) > rep(b);
    });
    int shown = 0;
    for (auto& e : exprs) {
        if (shown == 3) break;
        shown++;
        os << "    Expression (line " << e->line << "):  " << exprToString(e) << "\n";
        map<string, int> table;
        vector<string> lines;
        int astNodes = 0;
        function<int(const NodePtr&)> vn = [&](const NodePtr& n) -> int {
            astNodes++;
            string key, desc;
            if (n->kind == NK::Cast && n->implicit) {
                int c = vn(n->a);
                key = "cast " + n->type.str() + " " + to_string(c);
                desc = "(" + n->type.str() + ") n" + to_string(c);
            } else if (n->kind == NK::Binary) {
                int l = vn(n->a), r = vn(n->b);
                key = n->op + " " + to_string(l) + " " + to_string(r);
                desc = "[" + n->op + "]  n" + to_string(l) + ", n" + to_string(r);
            } else if (n->kind == NK::Unary) {
                int c = vn(n->a);
                key = n->op + " " + to_string(c);
                desc = "[" + n->op + "]  n" + to_string(c);
            } else {
                key = "leaf " + exprToString(n);
                desc = "leaf " + exprToString(n);
            }
            auto it = table.find(key);
            if (it != table.end()) {
                bool leaf = key.rfind("leaf ", 0) == 0;
                lines.push_back("        reuse  n" + to_string(it->second) + "   (" + desc + " already exists" +
                                (leaf ? ")" : " - common sub-expression, computed only once)"));
                return it->second;
            }
            int id = (int)table.size() + 1;
            table[key] = id;
            lines.push_back("        create n" + to_string(id) + " = " + desc);
            return id;
        };
        vn(e);
        for (auto& l : lines) os << l << "\n";
        os << "        AST nodes: " << astNodes << "   DAG nodes: " << table.size()
           << (astNodes > (int)table.size() ? "   (shared nodes save " + to_string(astNodes - (int)table.size()) + ")" : "") << "\n\n";
    }
    if (!shown) os << "    (no compound expressions in this program)\n";
}
