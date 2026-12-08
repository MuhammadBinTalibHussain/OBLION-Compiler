// ============================================================================
//  OBLION Compiler - Grammar toolkit: BNF, transformations, FIRST/FOLLOW, LL(1)
// ============================================================================
#include "grammar.h"
using namespace std;

static vector<string> splitWS(const string& s) {
    istringstream is(s);
    vector<string> v;
    string w;
    while (is >> w) v.push_back(w);
    return v;
}

Grammar Grammar::parse(const string& text, string& err) {
    Grammar g;
    istringstream is(text);
    string line, cur;
    int ln = 0;
    auto addAlts = [&](const string& lhs, const string& body) {
        // alternatives are separated by a stand-alone '|'
        vector<string> words = splitWS(body);
        vector<string> curAlt;
        for (auto& w : words) {
            if (w == "|") { g.prods.push_back({lhs, curAlt}); curAlt.clear(); continue; }
            if (w != "eps" && w != "ε") curAlt.push_back(w);
        }
        g.prods.push_back({lhs, curAlt});
    };
    while (getline(is, line)) {
        ln++;
        auto hash = line.find('#');
        if (hash != string::npos) line = line.substr(0, hash);
        auto words = splitWS(line);
        if (words.empty()) continue;
        auto arrow = line.find("->");
        if (arrow != string::npos) {
            auto lhsWords = splitWS(line.substr(0, arrow));
            if (lhsWords.size() != 1) { err = "line " + to_string(ln) + ": expected one non-terminal before '->'"; return g; }
            cur = lhsWords[0];
            if (g.start.empty()) g.start = cur;
            addAlts(cur, line.substr(arrow + 2));
        } else if (words[0] == "|") {
            if (cur.empty()) { err = "line " + to_string(ln) + ": '|' without a rule"; return g; }
            addAlts(cur, line.substr(line.find('|') + 1));
        } else {
            err = "line " + to_string(ln) + ": expected 'A -> ...' or '| ...'";
            return g;
        }
    }
    g.finalize();
    return g;
}

void Grammar::finalize() {
    nonterms.clear(); ntSet.clear(); terms.clear();
    for (auto& p : prods) if (!ntSet.count(p.lhs)) { ntSet.insert(p.lhs); nonterms.push_back(p.lhs); }
    for (auto& p : prods) for (auto& s : p.rhs) if (!ntSet.count(s)) terms.insert(s);
    if (start.empty() && !prods.empty()) start = prods[0].lhs;
}

vector<int> Grammar::prodsOf(const string& a) const {
    vector<int> v;
    for (size_t i = 0; i < prods.size(); i++) if (prods[i].lhs == a) v.push_back((int)i);
    return v;
}

string Grammar::prodStr(int i) const {
    string s = prods[i].lhs + " ->";
    if (prods[i].rhs.empty()) return s + " eps";
    for (auto& x : prods[i].rhs) s += " " + x;
    return s;
}

void Grammar::print(ostream& os) const {
    size_t w = 0;
    for (auto& n : nonterms) w = max(w, n.size());
    for (auto& n : nonterms) {
        auto ps = prodsOf(n);
        string line = "  " + padRight(n, w) + " ->";
        for (size_t k = 0; k < ps.size(); k++) {
            string alt;
            if (prods[ps[k]].rhs.empty()) alt = " eps";
            for (auto& x : prods[ps[k]].rhs) alt += " " + x;
            if (k) {
                if (line.size() + alt.size() > 100) { os << line << "\n"; line = "  " + string(w, ' ') + "  |"; }
                else line += " |";
            }
            line += alt;
        }
        os << line << "\n";
    }
}

string Grammar::freshName(const string& base) const {
    string n = base;
    while (isNT(n) || terms.count(n)) n += "'";
    return n;
}

// ---------------------------------------------------------------------------
//  nullable, FIRST, FOLLOW
// ---------------------------------------------------------------------------
set<string> Grammar::firstOfSeq(const vector<string>& seq, size_t from, bool& seqNullable) const {
    set<string> r;
    seqNullable = true;
    for (size_t i = from; i < seq.size(); i++) {
        const string& x = seq[i];
        if (!isNT(x)) { r.insert(x); seqNullable = false; return r; }
        auto it = first.find(x);
        if (it != first.end()) r.insert(it->second.begin(), it->second.end());
        if (!nullable.count(x)) { seqNullable = false; return r; }
    }
    return r;
}

void Grammar::computeFirstFollow() {
    nullable.clear(); first.clear(); follow.clear();
    for (auto& n : nonterms) { first[n]; follow[n]; }
    bool change = true;
    while (change) {
        change = false;
        for (auto& p : prods) {
            bool nul;
            auto f = firstOfSeq(p.rhs, 0, nul);
            auto& F = first[p.lhs];
            size_t before = F.size();
            F.insert(f.begin(), f.end());
            if (F.size() != before) change = true;
            if (nul && !nullable.count(p.lhs)) { nullable.insert(p.lhs); change = true; }
        }
    }
    follow[start].insert("$");
    change = true;
    while (change) {
        change = false;
        for (auto& p : prods) {
            for (size_t i = 0; i < p.rhs.size(); i++) {
                const string& B = p.rhs[i];
                if (!isNT(B)) continue;
                bool nul;
                auto f = firstOfSeq(p.rhs, i + 1, nul);
                auto& FB = follow[B];
                size_t before = FB.size();
                FB.insert(f.begin(), f.end());
                if (nul) FB.insert(follow[p.lhs].begin(), follow[p.lhs].end());
                if (FB.size() != before) change = true;
            }
        }
    }
}

void Grammar::printFirstFollow(ostream& os) const {
    TextTable t({"non-terminal", "nullable", "FIRST", "FOLLOW"});
    auto join = [](const set<string>& s, bool eps) {
        string r = "{ ";
        bool f = true;
        for (auto& x : s) { r += (f ? "" : ", ") + x; f = false; }
        if (eps) r += (f ? "" : ", ") + string("eps");
        return r + " }";
    };
    for (auto& n : nonterms)
        t.add({n, nullable.count(n) ? "yes" : "no", join(first.at(n), nullable.count(n) > 0), join(follow.at(n), false)});
    t.print(os);
}

// ---------------------------------------------------------------------------
//  Left recursion
// ---------------------------------------------------------------------------
vector<string> Grammar::leftRecursiveNTs() const {
    // X left-derives Y  if  X -> Y1..Yk Y ...  with Y1..Yk nullable
    Grammar tmp = *this;
    tmp.computeFirstFollow();
    map<string, set<string>> reach;
    for (auto& p : prods)
        for (auto& s : p.rhs) {
            if (!isNT(s)) break;
            reach[p.lhs].insert(s);
            if (!tmp.nullable.count(s)) break;
        }
    bool change = true;
    while (change) {
        change = false;
        for (auto& kv : reach) {
            set<string> add;
            for (auto& y : kv.second) for (auto& z : reach[y]) if (!kv.second.count(z)) add.insert(z);
            if (!add.empty()) { kv.second.insert(add.begin(), add.end()); change = true; }
        }
    }
    vector<string> r;
    for (auto& n : nonterms) if (reach[n].count(n)) r.push_back(n);
    return r;
}

Grammar Grammar::eliminateLeftRecursion(vector<string>& log) const {
    Grammar tmp = *this;
    tmp.computeFirstFollow();
    map<string, set<string>> reach;   // left-derivation relation (transitive)
    for (auto& p : prods)
        for (auto& s : p.rhs) {
            if (!isNT(s)) break;
            reach[p.lhs].insert(s);
            if (!tmp.nullable.count(s)) break;
        }
    for (bool ch = true; ch;) {
        ch = false;
        for (auto& kv : reach) {
            set<string> add;
            for (auto& y : kv.second) for (auto& z : reach[y]) if (!kv.second.count(z)) add.insert(z);
            if (!add.empty()) { kv.second.insert(add.begin(), add.end()); ch = true; }
        }
    }
    map<string, vector<vector<string>>> alts;
    vector<string> order = nonterms;
    for (auto& p : prods) alts[p.lhs].push_back(p.rhs);
    vector<string> outOrder;
    Grammar names = *this;    // used for fresh names
    for (size_t i = 0; i < order.size(); i++) {
        const string& Ai = order[i];
        // substitute earlier non-terminals that can derive Ai in leftmost position (indirect recursion)
        for (size_t j = 0; j < i; j++) {
            const string& Aj = order[j];
            if (!reach[Aj].count(Ai)) continue;
            vector<vector<string>> nw;
            bool did = false;
            for (auto& a : alts[Ai]) {
                if (!a.empty() && a[0] == Aj) {
                    for (auto& b : alts[Aj]) {
                        vector<string> c = b;
                        c.insert(c.end(), a.begin() + 1, a.end());
                        nw.push_back(c);
                    }
                    did = true;
                } else nw.push_back(a);
            }
            if (did) {
                alts[Ai] = nw;
                log.push_back("substitute " + Aj + " into " + Ai + " (indirect left recursion " + Ai + " =>+ " + Aj + " ... =>+ " + Ai + " ...)");
            }
        }
        // immediate left recursion:  A -> A a1 | ... | b1 | ...   =>   A -> b1 A' | ... ;  A' -> a1 A' | ... | eps
        vector<vector<string>> alpha, beta;
        for (auto& a : alts[Ai]) {
            if (!a.empty() && a[0] == Ai) alpha.push_back(vector<string>(a.begin() + 1, a.end()));
            else beta.push_back(a);
        }
        outOrder.push_back(Ai);
        if (alpha.empty()) continue;
        string Ap = names.freshName(Ai + "'");
        names.ntSet.insert(Ap);
        vector<vector<string>> nA, nAp;
        for (auto& b : beta) { auto c = b; c.push_back(Ap); nA.push_back(c); }
        for (auto& a : alpha) { auto c = a; c.push_back(Ap); nAp.push_back(c); }
        nAp.push_back({});
        auto show = [](const string& l, const vector<vector<string>>& v) {
            string s = l + " ->";
            for (size_t k = 0; k < v.size(); k++) {
                if (k) s += " |";
                if (v[k].empty()) s += " eps";
                for (auto& x : v[k]) s += " " + x;
            }
            return s;
        };
        log.push_back("immediate left recursion in " + Ai + ":  " + show(Ai, alts[Ai]));
        log.push_back("      becomes  " + show(Ai, nA) + "   ;   " + show(Ap, nAp));
        alts[Ai] = nA;
        alts[Ap] = nAp;
        outOrder.push_back(Ap);
    }
    Grammar out;
    out.start = start;
    for (auto& n : outOrder) for (auto& a : alts[n]) out.prods.push_back({n, a});
    out.finalize();
    return out;
}

// ---------------------------------------------------------------------------
//  Left factoring
// ---------------------------------------------------------------------------
Grammar Grammar::leftFactor(vector<string>& log) const {
    map<string, vector<vector<string>>> alts;
    vector<string> order = nonterms;
    for (auto& p : prods) alts[p.lhs].push_back(p.rhs);
    Grammar names = *this;
    bool changed = true;
    while (changed) {
        changed = false;
        for (size_t idx = 0; idx < order.size() && !changed; idx++) {
            string A = order[idx];
            auto& v = alts[A];
            for (size_t i = 0; i < v.size() && !changed; i++) {
                if (v[i].empty()) continue;
                vector<size_t> group;
                for (size_t j = 0; j < v.size(); j++) if (!v[j].empty() && v[j][0] == v[i][0]) group.push_back(j);
                if (group.size() < 2) continue;
                // longest common prefix of the group
                size_t len = v[group[0]].size();
                for (size_t g : group) {
                    size_t k = 0;
                    while (k < len && k < v[g].size() && v[g][k] == v[group[0]][k]) k++;
                    len = k;
                }
                vector<string> prefix(v[group[0]].begin(), v[group[0]].begin() + len);
                string An = names.freshName(A + "'");
                names.ntSet.insert(An);
                vector<vector<string>> suffixes;
                for (size_t g : group) suffixes.push_back(vector<string>(v[g].begin() + len, v[g].end()));
                vector<vector<string>> nv;
                for (size_t j = 0; j < v.size(); j++) {
                    if (j == group[0]) { auto c = prefix; c.push_back(An); nv.push_back(c); }
                    else if (find(group.begin(), group.end(), j) == group.end()) nv.push_back(v[j]);
                }
                string pre, suf;
                for (auto& x : prefix) pre += " " + x;
                for (size_t k = 0; k < suffixes.size(); k++) {
                    if (k) suf += " |";
                    if (suffixes[k].empty()) suf += " eps";
                    for (auto& x : suffixes[k]) suf += " " + x;
                }
                log.push_back("left factor " + A + ": common prefix '" + pre.substr(1) + "'  =>  " + A + " ->" + pre +
                              " " + An + "   ;   " + An + " ->" + suf);
                alts[A] = nv;
                alts[An] = suffixes;
                order.insert(order.begin() + idx + 1, An);
                changed = true;
            }
        }
    }
    Grammar out;
    out.start = start;
    for (auto& n : order) for (auto& a : alts[n]) out.prods.push_back({n, a});
    out.finalize();
    return out;
}

// ---------------------------------------------------------------------------
//  Chomsky hierarchy classification
// ---------------------------------------------------------------------------
string Grammar::chomsky(vector<string>& why) const {
    bool rightLinear = true, leftLinear = true;
    for (auto& p : prods) {
        size_t nts = 0;
        for (auto& s : p.rhs) if (isNT(s)) nts++;
        if (nts > 1) { rightLinear = leftLinear = false; break; }
        if (nts == 1) {
            if (!isNT(p.rhs.back())) rightLinear = false;
            if (!isNT(p.rhs.front())) leftLinear = false;
        }
    }
    why.push_back("Every production has exactly ONE non-terminal on its left-hand side (A -> alpha),");
    why.push_back("so the grammar is context-free (Chomsky Type 2); no context is needed to apply a rule.");
    if (rightLinear || leftLinear) {
        why.push_back("All productions are " + string(rightLinear ? "right" : "left") + "-linear, so it is also regular (Type 3).");
        return "Type 3 (regular)";
    }
    // find a self-embedding witness  A =>* x A y   (x, y non-empty)  => not regular
    map<string, set<string>> reach;
    for (auto& p : prods) for (auto& s : p.rhs) if (isNT(s)) reach[p.lhs].insert(s);
    for (bool ch = true; ch;) {
        ch = false;
        for (auto& kv : reach) {
            set<string> add;
            for (auto& y : kv.second) for (auto& z : reach[y]) if (!kv.second.count(z)) add.insert(z);
            if (!add.empty()) { kv.second.insert(add.begin(), add.end()); ch = true; }
        }
    }
    for (size_t pi = 0; pi < prods.size(); pi++) {
        auto& p = prods[pi];
        for (size_t i = 1; i + 1 < p.rhs.size(); i++) {
            const string& B = p.rhs[i];
            if (!isNT(B) || isNT(p.rhs[i - 1]) || isNT(p.rhs[i + 1])) continue;
            if (B == p.lhs || reach[B].count(p.lhs)) {
                why.push_back("It is NOT regular: it is self-embedding.  Production '" + prodStr((int)pi) + "' together with");
                why.push_back("  " + B + " =>* ... " + p.lhs + " ...  gives  " + p.lhs + " =>* " + p.rhs[i - 1] + " ... " + p.lhs +
                              " ... " + p.rhs[i + 1] + ", i.e. nested, balanced '" + p.rhs[i - 1] + "' '" + p.rhs[i + 1] + "' pairs.");
                why.push_back("  Like the language  '" + p.rhs[i - 1] + "'^n x '" + p.rhs[i + 1] + "'^n  (n >= 0), such nesting is not regular (pumping lemma): a finite automaton cannot");
                why.push_back("  recognise OBLION programs; a push-down automaton (the parser's stack) is required.");
                return "Type 2 (context-free), not Type 3";
            }
        }
    }
    why.push_back("Several productions contain more than one non-terminal, so it is not right/left-linear.");
    return "Type 2 (context-free)";
}

// ---------------------------------------------------------------------------
//  LL(1) table and predictive parser
// ---------------------------------------------------------------------------
void LL1Table::build(const Grammar& gr) {
    g = &gr;
    table.clear(); conflicts.clear(); unresolved = 0;
    for (size_t pi = 0; pi < gr.prods.size(); pi++) {
        auto& p = gr.prods[pi];
        bool nul;
        auto f = gr.firstOfSeq(p.rhs, 0, nul);
        set<string> la = f;
        if (nul) la.insert(gr.follow.at(p.lhs).begin(), gr.follow.at(p.lhs).end());
        for (auto& a : la) {
            auto& cell = table[p.lhs];
            auto it = cell.find(a);
            if (it == cell.end()) { cell[a] = (int)pi; continue; }
            if (it->second == (int)pi) continue;
            int old = it->second;
            bool oldEps = gr.prods[old].rhs.empty(), newEps = p.rhs.empty();
            string msg = "M[" + p.lhs + ", " + a + "] = { " + gr.prodStr(old) + "  ,  " + gr.prodStr((int)pi) + " }";
            if (oldEps != newEps) {
                int keep = oldEps ? (int)pi : old;
                cell[a] = keep;
                msg += "\n      resolved: choose '" + gr.prodStr(keep) + "' (non-empty alternative; for IF this is the"
                       "\n      dangling-else rule: ELSE is matched with the nearest unmatched IF)";
            } else {
                unresolved++;
                msg += "\n      UNRESOLVED (first production kept)";
            }
            conflicts.push_back(msg);
        }
    }
}

void LL1Table::print(ostream& os, size_t maxCols) const {
    vector<string> cols(g->terms.begin(), g->terms.end());
    cols.push_back("$");
    if (maxCols && cols.size() <= maxCols) {
        vector<string> head{"M[A,a]"};
        head.insert(head.end(), cols.begin(), cols.end());
        TextTable t(head);
        for (auto& n : g->nonterms) {
            vector<string> row{n};
            for (auto& c : cols) {
                auto it = table.find(n);
                if (it != table.end() && it->second.count(c)) {
                    auto& p = g->prods[it->second.at(c)];
                    string s = p.lhs + "->";
                    if (p.rhs.empty()) s += "eps";
                    for (auto& x : p.rhs) s += x;
                    row.push_back(s);
                } else row.push_back("");
            }
            t.add(row);
        }
        t.print(os);
        return;
    }
    // wide grammar: list the non-empty entries row by row
    for (auto& n : g->nonterms) {
        auto it = table.find(n);
        if (it == table.end()) continue;
        map<int, vector<string>> byProd;
        for (auto& kv : it->second) byProd[kv.second].push_back(kv.first);
        for (auto& bp : byProd) {
            string ts;
            for (auto& x : bp.second) ts += (ts.empty() ? "" : " ") + x;
            os << "  M[" << n << ", {" << ts << "}] = " << g->prodStr(bp.first) << "\n";
        }
    }
}

bool LL1Table::parse(const vector<string>& input0, vector<string>& trace, size_t maxTrace,
                     string& error, int& steps) const {
    vector<string> input = input0;
    input.push_back("$");
    vector<string> st{"$", g->start};
    size_t ip = 0;
    steps = 0;
    auto stackStr = [&]() {
        string s;
        for (auto& x : st) s += x + " ";
        if (s.size() > 46) s = "..." + s.substr(s.size() - 43);
        return s;
    };
    auto inStr = [&]() {
        string s;
        for (size_t k = ip; k < input.size() && k < ip + 6; k++) s += input[k] + " ";
        if (ip + 6 < input.size()) s += "...";
        return s;
    };
    while (true) {
        steps++;
        string X = st.back(), a = input[ip];
        string line = padRight(stackStr(), 48) + "| " + padRight(inStr(), 34) + "| ";
        if (X == "$" && a == "$") {
            if (trace.size() < maxTrace) trace.push_back(line + "ACCEPT");
            return true;
        }
        if (!g->isNT(X)) {
            if (X == a) {
                st.pop_back(); ip++;
                if (trace.size() < maxTrace) trace.push_back(line + "match " + a);
                continue;
            }
            error = "expected '" + X + "' but found '" + a + "' (token " + to_string(ip + 1) + ")";
            if (trace.size() < maxTrace) trace.push_back(line + "ERROR: " + error);
            return false;
        }
        auto it = table.find(X);
        if (it == table.end() || !it->second.count(a)) {
            error = "no entry M[" + X + ", " + a + "] (token " + to_string(ip + 1) + ")";
            if (trace.size() < maxTrace) trace.push_back(line + "ERROR: " + error);
            return false;
        }
        int p = it->second.at(a);
        st.pop_back();
        for (auto r = g->prods[p].rhs.rbegin(); r != g->prods[p].rhs.rend(); ++r) st.push_back(*r);
        if (trace.size() < maxTrace) trace.push_back(line + g->prodStr(p));
    }
}
