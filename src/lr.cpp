// ============================================================================
//  OBLION Compiler - LR(0), SLR(1), CLR(1), LALR(1) and operator precedence
// ============================================================================
#include "grammar.h"
using namespace std;

string lrKindName(LRKind k) {
    switch (k) {
        case LRKind::LR0: return "LR(0)";
        case LRKind::SLR1: return "SLR(1)";
        case LRKind::CLR1: return "CLR(1) (canonical LR(1))";
        default: return "LALR(1)";
    }
}

// 128-bit lookahead set
struct LA {
    uint64_t w[2] = {0, 0};
    void set(int i) { w[i >> 6] |= (1ULL << (i & 63)); }
    bool test(int i) const { return (w[i >> 6] >> (i & 63)) & 1ULL; }
    bool merge(const LA& o) {
        uint64_t a = w[0] | o.w[0], b = w[1] | o.w[1];
        bool ch = a != w[0] || b != w[1];
        w[0] = a; w[1] = b;
        return ch;
    }
    bool operator<(const LA& o) const { return w[0] != o.w[0] ? w[0] < o.w[0] : w[1] < o.w[1]; }
    bool operator==(const LA& o) const { return w[0] == o.w[0] && w[1] == o.w[1]; }
};

using Core = pair<int, int>;                 // (production, dot)
using LR1State = map<Core, LA>;

int LRParser::prodPrec(int p, const map<string, PrecInfo>* prec) const {
    if (!prec) return -1;
    auto& rhs = aug.prods[p].rhs;
    for (auto it = rhs.rbegin(); it != rhs.rend(); ++it) {
        auto f = prec->find(*it);
        if (f != prec->end()) return f->second.level;
    }
    return -1;
}

void LRParser::setAction(int s, const string& t, LRAction a, const map<string, PrecInfo>* prec) {
    auto& cell = action[s];
    auto it = cell.find(t);
    if (it == cell.end() || it->second.type == 'e') { cell[t] = a; return; }
    LRAction old = it->second;
    if (old.type == a.type && old.target == a.target) return;
    if (old.type == 'a' || a.type == 'a') { cell[t].type = 'a'; return; }
    string desc = "state " + to_string(s) + ", on '" + t + "': ";
    auto name = [&](const LRAction& x) {
        return x.type == 's' ? "shift " + to_string(x.target) : "reduce by (" + to_string(x.target) + ") " + aug.prodStr(x.target);
    };
    desc += name(old) + "  vs  " + name(a);
    if (old.type == 'r' && a.type == 'r') {
        rrConflicts++;
        LRAction keep = old.target < a.target ? old : a;
        cell[t] = keep;
        desc += "\n      reduce/reduce -> keep the earlier production (" + to_string(keep.target) + ")";
    } else {
        srConflicts++;
        LRAction sh = old.type == 's' ? old : a, rd = old.type == 'r' ? old : a;
        int pp = prodPrec(rd.target, prec);
        auto tp = prec ? prec->find(t) : map<string, PrecInfo>::const_iterator();
        if (prec && pp >= 0 && tp != prec->end()) {
            resolved++;
            if (pp > tp->second.level) { cell[t] = rd; desc += "\n      precedence(production) > precedence('" + t + "') -> REDUCE"; }
            else if (pp < tp->second.level) { cell[t] = sh; desc += "\n      precedence('" + t + "') > precedence(production) -> SHIFT"; }
            else if (tp->second.assoc == 'L') { cell[t] = rd; desc += "\n      equal precedence, '" + t + "' is left-associative -> REDUCE"; }
            else if (tp->second.assoc == 'R') { cell[t] = sh; desc += "\n      equal precedence, '" + t + "' is right-associative -> SHIFT"; }
            else { cell[t] = LRAction(); desc += "\n      '" + t + "' is non-associative -> ERROR entry"; }
        } else {
            cell[t] = sh;
            resolved++;
            desc += "\n      shift/reduce -> resolved in favour of SHIFT (dangling-else: ELSE binds to the nearest IF)";
        }
    }
    if (conflicts.size() < 40) conflicts.push_back(desc);
    else if (conflicts.size() == 40) conflicts.push_back("... (further conflicts not listed)");
}

void LRParser::build(const Grammar& g, LRKind k, const map<string, PrecInfo>* prec) {
    kind = k;
    aug = Grammar();
    string S = g.start + "'";
    while (g.isNT(S)) S += "'";
    aug.start = S;
    aug.prods.push_back({S, {g.start}});
    for (auto& p : g.prods) aug.prods.push_back(p);
    aug.finalize();
    aug.computeFirstFollow();
    termList.assign(aug.terms.begin(), aug.terms.end());
    termList.push_back("$");
    map<string, int> tIndex;
    for (size_t i = 0; i < termList.size(); i++) tIndex[termList[i]] = (int)i;
    if (termList.size() > 128) throw runtime_error("too many terminals for the LR builder");
    action.clear(); gotoTab.clear(); stateItems.clear(); conflicts.clear();
    srConflicts = rrConflicts = resolved = 0;

    auto symAfterDot = [&](const Core& c) -> string {
        auto& rhs = aug.prods[c.first].rhs;
        return c.second < (int)rhs.size() ? rhs[c.second] : "";
    };
    auto itemText = [&](const Core& c) {
        string s = aug.prods[c.first].lhs + " ->";
        auto& rhs = aug.prods[c.first].rhs;
        for (int i = 0; i <= (int)rhs.size(); i++) {
            if (i == c.second) s += " .";
            if (i < (int)rhs.size()) s += " " + rhs[i];
        }
        return s;
    };

    if (k == LRKind::LR0 || k == LRKind::SLR1) {
        // ---------------- LR(0) canonical collection ----------------
        auto closure = [&](set<Core> items) {
            vector<Core> work(items.begin(), items.end());
            while (!work.empty()) {
                Core c = work.back(); work.pop_back();
                string B = symAfterDot(c);
                if (B.empty() || !aug.isNT(B)) continue;
                for (int q : aug.prodsOf(B)) if (items.insert({q, 0}).second) work.push_back({q, 0});
            }
            return items;
        };
        map<set<Core>, int> ids;
        vector<set<Core>> states;
        vector<map<string, int>> trans;
        set<Core> k0{{0, 0}};
        ids[k0] = 0;
        states.push_back(closure(k0));
        trans.emplace_back();
        for (size_t s = 0; s < states.size(); s++) {
            map<string, set<Core>> next;
            for (auto& c : states[s]) {
                string X = symAfterDot(c);
                if (!X.empty()) next[X].insert({c.first, c.second + 1});
            }
            for (auto& kv : next) {
                auto it = ids.find(kv.second);
                int id;
                if (it == ids.end()) {
                    id = (int)states.size();
                    ids[kv.second] = id;
                    states.push_back(closure(kv.second));
                    trans.emplace_back();
                } else id = it->second;
                trans[s][kv.first] = id;
            }
        }
        action.assign(states.size(), {});
        gotoTab.assign(states.size(), {});
        for (size_t s = 0; s < states.size(); s++) {
            vector<string> txt;
            for (int pass = 0; pass < 2; pass++)          // kernel items first, then closure items
                for (auto& c : states[s])
                    if ((c.second > 0 || c.first == 0) == (pass == 0)) txt.push_back(itemText(c));
            stateItems.push_back(txt);
            for (auto& kv : trans[s]) {
                if (aug.isNT(kv.first)) gotoTab[s][kv.first] = kv.second;
                else setAction((int)s, kv.first, LRAction{'s', kv.second}, prec);
            }
            for (auto& c : states[s]) {
                if (!symAfterDot(c).empty()) continue;
                if (c.first == 0) { setAction((int)s, "$", LRAction{'a', 0}, prec); continue; }
                if (k == LRKind::LR0) {
                    for (auto& t : termList) setAction((int)s, t, LRAction{'r', c.first}, prec);
                } else {
                    for (auto& t : aug.follow.at(aug.prods[c.first].lhs)) setAction((int)s, t, LRAction{'r', c.first}, prec);
                }
            }
        }
        return;
    }

    // ---------------- canonical LR(1) collection ----------------
    map<string, LA> firstLA;
    for (auto& n : aug.nonterms) for (auto& t : aug.first[n]) firstLA[n].set(tIndex[t]);
    auto closure1 = [&](LR1State st) {
        vector<Core> work;
        for (auto& kv : st) work.push_back(kv.first);
        while (!work.empty()) {
            Core c = work.back(); work.pop_back();
            string B = symAfterDot(c);
            if (B.empty() || !aug.isNT(B)) continue;
            // lookahead = FIRST(beta L)
            LA la;
            auto& rhs = aug.prods[c.first].rhs;
            bool allNullable = true;
            for (size_t i = c.second + 1; i < rhs.size(); i++) {
                const string& x = rhs[i];
                if (!aug.isNT(x)) { la.set(tIndex[x]); allNullable = false; break; }
                la.merge(firstLA[x]);
                if (!aug.nullable.count(x)) { allNullable = false; break; }
            }
            if (allNullable) la.merge(st[c]);
            for (int q : aug.prodsOf(B)) {
                Core nc{q, 0};
                auto it = st.find(nc);
                if (it == st.end()) { st[nc] = la; work.push_back(nc); }
                else if (it->second.merge(la)) work.push_back(nc);
            }
        }
        return st;
    };
    map<LR1State, int> ids;                    // kernel -> state
    vector<LR1State> kernels, states;
    vector<map<string, int>> trans;
    LR1State k0;
    LA dollar; dollar.set(tIndex["$"]);
    k0[{0, 0}] = dollar;
    ids[k0] = 0; kernels.push_back(k0); states.push_back(closure1(k0)); trans.emplace_back();
    for (size_t s = 0; s < states.size(); s++) {
        map<string, LR1State> next;
        for (auto& kv : states[s]) {
            string X = symAfterDot(kv.first);
            if (!X.empty()) next[X][{kv.first.first, kv.first.second + 1}].merge(kv.second);
        }
        for (auto& kv : next) {
            auto it = ids.find(kv.second);
            int id;
            if (it == ids.end()) {
                id = (int)states.size();
                ids[kv.second] = id;
                kernels.push_back(kv.second);
                states.push_back(closure1(kv.second));
                trans.emplace_back();
            } else id = it->second;
            trans[s][kv.first] = id;
        }
        if (states.size() > 20000) throw runtime_error("LR(1) automaton too large");
    }

    vector<int> mapTo(states.size());
    vector<LR1State> finalStates;
    vector<map<string, int>> finalTrans;
    if (k == LRKind::CLR1) {
        for (size_t i = 0; i < states.size(); i++) mapTo[i] = (int)i;
        finalStates = states;
        finalTrans = trans;
    } else {
        // LALR(1): merge LR(1) states having the same core
        map<set<Core>, int> coreId;
        for (size_t i = 0; i < states.size(); i++) {
            set<Core> core;
            for (auto& kv : kernels[i]) core.insert(kv.first);
            auto it = coreId.find(core);
            if (it == coreId.end()) {
                int id = (int)finalStates.size();
                coreId[core] = id;
                mapTo[i] = id;
                finalStates.push_back(states[i]);
            } else {
                mapTo[i] = it->second;
                for (auto& kv : states[i]) finalStates[it->second][kv.first].merge(kv.second);
            }
        }
        finalTrans.assign(finalStates.size(), {});
        for (size_t i = 0; i < states.size(); i++)
            for (auto& kv : trans[i]) finalTrans[mapTo[i]][kv.first] = mapTo[kv.second];
    }
    action.assign(finalStates.size(), {});
    gotoTab.assign(finalStates.size(), {});
    for (size_t s = 0; s < finalStates.size(); s++) {
        vector<string> txt;
        for (int pass = 0; pass < 2; pass++)
            for (auto& kv : finalStates[s]) {
                if ((kv.first.second > 0 || kv.first.first == 0) != (pass == 0)) continue;
                string la;
                for (size_t t = 0; t < termList.size(); t++) if (kv.second.test((int)t)) la += (la.empty() ? "" : " ") + termList[t];
                txt.push_back(padRight(itemText(kv.first), 22) + "  lookahead { " + la + " }");
            }
        stateItems.push_back(txt);
        for (auto& kv : finalTrans[s]) {
            if (aug.isNT(kv.first)) gotoTab[s][kv.first] = kv.second;
            else setAction((int)s, kv.first, LRAction{'s', kv.second}, prec);
        }
        for (auto& kv : finalStates[s]) {
            if (!symAfterDot(kv.first).empty()) continue;
            if (kv.first.first == 0) { setAction((int)s, "$", LRAction{'a', 0}, prec); continue; }
            for (size_t t = 0; t < termList.size(); t++)
                if (kv.second.test((int)t)) setAction((int)s, termList[t], LRAction{'r', kv.first.first}, prec);
        }
    }
}

void LRParser::printItems(ostream& os) const {
    for (size_t s = 0; s < stateItems.size(); s++) {
        os << "  I" << s << ":\n";
        for (auto& it : stateItems[s]) os << "      " << it << "\n";
    }
}

void LRParser::printTable(ostream& os) const {
    vector<string> head{"state"};
    for (auto& t : termList) head.push_back(t);
    for (auto& n : aug.nonterms) if (n != aug.start) head.push_back(n);
    TextTable tt(head);
    for (size_t s = 0; s < action.size(); s++) {
        vector<string> row{to_string(s)};
        for (auto& t : termList) { auto it = action[s].find(t); row.push_back(it == action[s].end() ? "" : it->second.str()); }
        for (auto& n : aug.nonterms) {
            if (n == aug.start) continue;
            auto it = gotoTab[s].find(n);
            row.push_back(it == gotoTab[s].end() ? "" : to_string(it->second));
        }
        tt.add(row);
    }
    tt.print(os);
    os << "  productions:  ";
    for (size_t p = 1; p < aug.prods.size(); p++) os << "(" << p << ") " << aug.prodStr((int)p) << "   ";
    os << "\n";
}

bool LRParser::parse(const vector<pair<string, string>>& input0, vector<string>& trace,
                     size_t maxTrace, string& error, int& steps, SemFn sem, string* result) const {
    auto input = input0;
    input.push_back({"$", "$"});
    vector<int> states{0};
    vector<string> syms;
    vector<string> vals;
    size_t ip = 0;
    steps = 0;
    auto stackStr = [&]() {
        string s = "0";
        for (size_t i = 0; i < syms.size(); i++) s += " " + syms[i] + " " + to_string(states[i + 1]);
        if (s.size() > 44) s = "..." + s.substr(s.size() - 41);
        return s;
    };
    auto inStr = [&]() {
        string s;
        for (size_t k = ip; k < input.size() && k < ip + 5; k++) s += input[k].first + " ";
        if (ip + 5 < input.size()) s += "...";
        return s;
    };
    while (true) {
        steps++;
        int s = states.back();
        const string& a = input[ip].first;
        string line = padRight(stackStr(), 46) + "| " + padRight(inStr(), 30) + "| ";
        auto it = action[s].find(a);
        if (it == action[s].end() || it->second.type == 'e') {
            error = "unexpected '" + input[ip].second + "' (" + a + ") in state " + to_string(s);
            if (trace.size() < maxTrace) trace.push_back(line + "ERROR: " + error);
            return false;
        }
        LRAction act = it->second;
        if (act.type == 'a') {
            if (trace.size() < maxTrace) trace.push_back(line + "ACCEPT");
            if (result && !vals.empty()) *result = vals.back();
            return true;
        }
        if (act.type == 's') {
            states.push_back(act.target);
            syms.push_back(a);
            vals.push_back(input[ip].second);
            ip++;
            if (trace.size() < maxTrace) trace.push_back(line + "shift " + to_string(act.target));
            continue;
        }
        const Production& p = aug.prods[act.target];
        size_t n = p.rhs.size();
        vector<string> rhsVals(vals.end() - n, vals.end());
        for (size_t k = 0; k < n; k++) { states.pop_back(); syms.pop_back(); vals.pop_back(); }
        auto g = gotoTab[states.back()].find(p.lhs);
        if (g == gotoTab[states.back()].end()) { error = "goto error"; return false; }
        states.push_back(g->second);
        syms.push_back(p.lhs);
        string v = sem ? sem(act.target, rhsVals) : "";
        vals.push_back(v);
        if (trace.size() < maxTrace)
            trace.push_back(line + "reduce " + aug.prodStr(act.target) + (sem && !v.empty() ? "    {" + v + "}" : ""));
    }
}

// ---------------------------------------------------------------------------
//  Operator precedence parsing (LEADING / TRAILING)
// ---------------------------------------------------------------------------
bool OperatorPrecedence::build(const Grammar& gr, string& err) {
    g = &gr;
    for (auto& p : gr.prods) {
        if (p.rhs.empty()) { err = "not an operator grammar: epsilon production " + p.lhs + " -> eps"; return false; }
        for (size_t i = 0; i + 1 < p.rhs.size(); i++)
            if (gr.isNT(p.rhs[i]) && gr.isNT(p.rhs[i + 1])) { err = "not an operator grammar: adjacent non-terminals"; return false; }
    }
    for (auto& n : gr.nonterms) { leading[n]; trailing[n]; }
    for (bool ch = true; ch;) {
        ch = false;
        for (auto& p : gr.prods) {
            auto& L = leading[p.lhs];
            auto& T = trailing[p.lhs];
            size_t b1 = L.size(), b2 = T.size();
            // LEADING: first terminal, or the terminal after a leading non-terminal; plus LEADING(first NT)
            if (!gr.isNT(p.rhs[0])) L.insert(p.rhs[0]);
            else {
                L.insert(leading[p.rhs[0]].begin(), leading[p.rhs[0]].end());
                if (p.rhs.size() > 1) L.insert(p.rhs[1]);
            }
            const string& last = p.rhs.back();
            if (!gr.isNT(last)) T.insert(last);
            else {
                T.insert(trailing[last].begin(), trailing[last].end());
                if (p.rhs.size() > 1) T.insert(p.rhs[p.rhs.size() - 2]);
            }
            if (L.size() != b1 || T.size() != b2) ch = true;
        }
    }
    auto setRel = [&](const string& a, const string& b, char r) {
        auto& cell = rel[a];
        auto it = cell.find(b);
        if (it != cell.end() && it->second != r)
            conflicts.push_back(string("conflict at (") + a + ", " + b + "): " + it->second + " and " + r);
        cell[b] = r;
    };
    for (auto& p : gr.prods) {
        auto& x = p.rhs;
        for (size_t i = 0; i + 1 < x.size(); i++) {
            bool t0 = !gr.isNT(x[i]), t1 = !gr.isNT(x[i + 1]);
            if (t0 && t1) setRel(x[i], x[i + 1], '=');
            if (i + 2 < x.size() && t0 && !t1 && !gr.isNT(x[i + 2])) setRel(x[i], x[i + 2], '=');
            if (t0 && !t1) for (auto& b : leading[x[i + 1]]) setRel(x[i], b, '<');
            if (!t0 && t1) for (auto& a : trailing[x[i]]) setRel(a, x[i + 1], '>');
        }
    }
    for (auto& b : leading[gr.start]) setRel("$", b, '<');
    for (auto& a : trailing[gr.start]) setRel(a, "$", '>');
    termOrder.assign(gr.terms.begin(), gr.terms.end());
    termOrder.push_back("$");
    return true;
}

void OperatorPrecedence::print(ostream& os) const {
    TextTable lt({"non-terminal", "LEADING", "TRAILING"});
    for (auto& n : g->nonterms) {
        string l, t;
        for (auto& x : leading.at(n)) l += (l.empty() ? "" : " ") + x;
        for (auto& x : trailing.at(n)) t += (t.empty() ? "" : " ") + x;
        lt.add({n, "{ " + l + " }", "{ " + t + " }"});
    }
    lt.print(os);
    os << "\n  Operator-precedence relations  ( <  yields precedence,  =  equal,  >  takes precedence )\n";
    vector<string> head{""};
    head.insert(head.end(), termOrder.begin(), termOrder.end());
    TextTable t(head);
    for (auto& a : termOrder) {
        vector<string> row{a};
        for (auto& b : termOrder) {
            auto it = rel.find(a);
            if (it != rel.end() && it->second.count(b)) {
                char c = it->second.at(b);
                row.push_back(c == '<' ? "<." : c == '>' ? ".>" : "=");
            } else row.push_back("");
        }
        t.add(row);
    }
    t.print(os);
    for (auto& c : conflicts) os << "  " << c << "\n";
}

bool OperatorPrecedence::parse(const vector<string>& input0, vector<string>& trace, string& error) const {
    auto input = input0;
    input.push_back("$");
    vector<string> st{"$"};
    size_t ip = 0;
    auto topTerm = [&]() { for (auto it = st.rbegin(); it != st.rend(); ++it) if (*it != "N") return *it; return string("$"); };
    auto relOf = [&](const string& a, const string& b) -> char {
        auto it = rel.find(a);
        if (it == rel.end() || !it->second.count(b)) return 0;
        return it->second.at(b);
    };
    string snapshot;
    auto snap = [&]() {
        string s, in;
        for (auto& x : st) s += x + " ";
        for (size_t k = ip; k < input.size(); k++) in += input[k] + " ";
        snapshot = padRight(s, 30) + "| " + padRight(in, 34) + "| ";
    };
    auto show = [&](const string& act) { trace.push_back(snapshot + act); };
    for (int guard = 0; guard < 10000; guard++) {
        string a = topTerm(), b = input[ip];
        snap();
        if (a == "$" && b == "$") { show("ACCEPT"); return true; }
        char r = relOf(a, b);
        if (r == '<' || r == '=') {
            show(string("shift  (") + a + (r == '<' ? " <. " : " = ") + b + ")");
            st.push_back(b); ip++;
        } else if (r == '>') {
            string handle;
            string popped;
            do {
                while (st.back() == "N") { handle = "N " + handle; st.pop_back(); }
                popped = st.back();
                handle = popped + " " + handle;
                st.pop_back();
            } while (relOf(topTerm(), popped) != '<');
            if (st.back() == "N") { handle = "N " + handle; st.pop_back(); }
            show(string("reduce (") + a + " .> " + b + ")  handle: " + handle);
            st.push_back("N");
        } else {
            error = "no precedence relation between '" + a + "' and '" + b + "'";
            show("ERROR: " + error);
            return false;
        }
    }
    error = "too many steps";
    return false;
}
