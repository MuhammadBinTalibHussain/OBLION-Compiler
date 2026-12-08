// ============================================================================
//  OBLION Compiler - Phase 6: Loop optimisation (part 2 of the optimizer)
//   dominators -> back edges -> natural loops -> preheader insertion ->
//   loop-invariant code motion  +  induction-variable strength reduction
// ============================================================================
#include "optimizer.h"
using namespace std;

vector<vector<bool>> Optimizer::dominators(const CFG& cfg) {
    size_t n = cfg.blocks.size();
    vector<vector<bool>> dom(n, vector<bool>(n, true));
    if (n == 0) return dom;
    dom[0].assign(n, false);
    dom[0][0] = true;
    bool change = true;
    while (change) {
        change = false;
        for (size_t b = 1; b < n; b++) {
            vector<bool> d(n, true);
            if (cfg.blocks[b].pred.empty()) d.assign(n, false);
            for (int p : cfg.blocks[b].pred)
                for (size_t k = 0; k < n; k++) d[k] = d[k] && dom[p][k];
            d[b] = true;
            if (d != dom[b]) { dom[b] = d; change = true; }
        }
    }
    return dom;
}

vector<LoopInfo> Optimizer::findLoops(const CFG& cfg) {
    auto dom = dominators(cfg);
    map<int, LoopInfo> byHeader;
    for (auto& b : cfg.blocks) {
        for (int h : b.succ) {
            if (!dom[b.id][h]) continue;                 // back edge b -> h  (h dominates b)
            LoopInfo& L = byHeader[h];
            L.header = h;
            L.backFrom = b.id;
            L.blocks.insert(h);
            vector<int> work{b.id};
            while (!work.empty()) {                       // nodes that reach b without passing h
                int x = work.back(); work.pop_back();
                if (L.blocks.count(x)) continue;
                L.blocks.insert(x);
                for (int p : cfg.blocks[x].pred) work.push_back(p);
            }
        }
    }
    vector<LoopInfo> loops;
    for (auto& kv : byHeader) loops.push_back(kv.second);
    sort(loops.begin(), loops.end(), [](const LoopInfo& a, const LoopInfo& b) { return a.blocks.size() < b.blocks.size(); });
    return loops;
}

bool Optimizer::loopOptimization(IRFunction& f) {
    auto globals = globalScalars();
    auto& licmLog = tech("Loop-invariant code motion");
    auto& srLog = tech("Strength reduction of induction variables");
    bool changedAny = false;
    set<string> reported;

    for (int guard = 0; guard < 20; guard++) {
        CFG cfg; cfg.build(f.code);
        auto loops = findLoops(cfg);
        bool did = false;
        for (auto& L : loops) {
            string desc = "[" + f.name + "] natural loop: header B" + to_string(L.header) + ", blocks {";
            bool first = true;
            for (int b : L.blocks) { desc += (first ? "B" : ", B") + to_string(b); first = false; }
            desc += "}, back edge B" + to_string(L.backFrom) + " -> B" + to_string(L.header);
            if (guard == 0 && !reported.count(desc) &&
                find(loopReport.begin(), loopReport.end(), desc) == loopReport.end()) {
                loopReport.push_back(desc);
                reported.insert(desc);
            }

            auto inLoop = [&](int idx) {
                for (int b : L.blocks) if (idx >= cfg.blocks[b].start && idx < cfg.blocks[b].end) return true;
                return false;
            };
            vector<int> loopIdx;
            for (int i = 0; i < (int)f.code.size(); i++) if (inLoop(i)) loopIdx.push_back(i);

            map<string, int> defLoop, defFunc;
            bool hasCall = false;
            for (int i = 0; i < (int)f.code.size(); i++) {
                Operand d = defOf(f.code[i]);
                if (d.isName()) defFunc[d.name]++;
            }
            for (int i : loopIdx) {
                const Quad& q = f.code[i];
                Operand d = defOf(q);
                if (d.isName()) defLoop[d.name]++;
                if (q.op == Op::Call) { hasCall = true; for (auto& g : globals) defLoop[g] += 100; }
            }

            // ---------------- loop-invariant code motion ----------------
            set<string> invariant;
            vector<int> hoist;
            bool grew = true;
            while (grew) {
                grew = false;
                for (int i : loopIdx) {
                    const Quad& q = f.code[i];
                    if (find(hoist.begin(), hoist.end(), i) != hoist.end()) continue;
                    if (!(isBinaryOp(q.op) || isUnaryOp(q.op))) continue;
                    if (q.res.kind != Operand::Temp || defFunc[q.res.name] != 1) continue;
                    if ((q.op == Op::Div || q.op == Op::Mod) &&
                        !(q.a2.isConst() && (q.a2.c.t == BaseType::Real ? q.a2.c.r != 0.0 : q.a2.c.i != 0))) continue;
                    auto inv = [&](const Operand& o) {
                        return o.none() || o.isConst() || (o.isName() && (defLoop[o.name] == 0 || invariant.count(o.name)));
                    };
                    if (!inv(q.a1) || !inv(q.a2)) continue;
                    hoist.push_back(i);
                    invariant.insert(q.res.name);
                    grew = true;
                }
            }
            sort(hoist.begin(), hoist.end());

            // ---------------- induction-variable strength reduction ----------------
            // basic IV i: every definition inside the loop is i = i + c  or  i = i - c
            vector<Quad> srPre;                         // code for the preheader
            vector<pair<int, Quad>> srAfter;       // insert after index
            vector<pair<int, Quad>> srReplace;
            if (hoist.empty()) {
                map<string, vector<int>> ivDefs;
                set<string> notIV;
                for (int i : loopIdx) {
                    const Quad& q = f.code[i];
                    Operand d = defOf(q);
                    if (!d.isName()) continue;
                    bool basic = (q.op == Op::Add || q.op == Op::Sub) && q.type == BaseType::Num &&
                                 q.a1.isName() && q.a1.name == d.name && q.a2.isConst();
                    if (basic) ivDefs[d.name].push_back(i); else notIV.insert(d.name);
                }
                for (auto& kv : ivDefs) {
                    const string& iv = kv.first;
                    if (notIV.count(iv) || (hasCall && globals.count(iv))) continue;
                    // derived induction variables  t = iv * c   (c constant)
                    map<long long, vector<int>> cands;
                    for (int i : loopIdx) {
                        const Quad& q = f.code[i];
                        if (q.op != Op::Mul || q.type != BaseType::Num || q.res.kind != Operand::Temp || defFunc[q.res.name] != 1) continue;
                        if (q.a1.isName() && q.a1.name == iv && q.a2.isConst()) cands[q.a2.c.i].push_back(i);
                        else if (q.a2.isName() && q.a2.name == iv && q.a1.isConst()) cands[q.a1.c.i].push_back(i);
                    }
                    if (cands.empty()) continue;
                    auto& c = *cands.begin();
                    long long factor = c.first;
                    Operand ivOp = f.code[c.second[0]].a1.isName() ? f.code[c.second[0]].a1 : f.code[c.second[0]].a2;
                    Operand s = newTemp(f, BaseType::Num);
                    Quad init; init.op = Op::Mul; init.res = s; init.a1 = ivOp; init.a2 = Operand::cnst(Value::num(factor));
                    init.type = BaseType::Num; init.line = f.code[c.second[0]].line;
                    srPre.push_back(init);
                    for (int di : kv.second) {
                        const Quad& dq = f.code[di];
                        Quad up; up.op = dq.op; up.res = s; up.a1 = s;
                        up.a2 = Operand::cnst(Value::num(dq.a2.c.i * factor)); up.type = BaseType::Num; up.line = dq.line;
                        srAfter.push_back({di, up});
                    }
                    for (int ci : c.second) {
                        Quad rq = f.code[ci];
                        string before = rq.str();
                        rq.op = Op::Copy; rq.a1 = s; rq.a2 = Operand();
                        srReplace.push_back({ci, rq});
                        if (srLog.size() < 400)
                            srLog.push_back("[" + f.name + "] line " + to_string(rq.line) + ": " + padRight(before, 22) +
                                            " =>  " + rq.str() + "   (" + s.name + " = " + iv + "*" + to_string(factor) +
                                            " kept up to date with '" + s.name + " = " + s.name + " +/- " +
                                            to_string(factor) + "*step' after each update of " + iv + ")");
                    }
                    break;   // one induction variable per round
                }
                if (srReplace.empty()) continue;
            }

            // ---------------- build the preheader ----------------
            int h = L.header;
            vector<string> headerLabels;
            for (int i = cfg.blocks[h].start; i < cfg.blocks[h].end && f.code[i].op == Op::Label; i++)
                headerLabels.push_back(f.code[i].res.name);
            if (headerLabels.empty()) continue;            // cannot place a preheader safely
            string lp = newLabel();
            // jumps from OUTSIDE the loop into the header now go to the preheader
            for (int i = 0; i < (int)f.code.size(); i++) {
                Quad& q = f.code[i];
                if (!isJump(q.op) || inLoop(i)) continue;
                if (find(headerLabels.begin(), headerLabels.end(), q.res.name) != headerLabels.end())
                    q.res = Operand::label(lp);
            }
            vector<Quad> pre;
            if (h > 0 && L.blocks.count(h - 1)) {            // loop block falls into header: keep it out of the preheader
                Op lastOp = f.code[cfg.blocks[h - 1].end - 1].op;
                if (lastOp != Op::Goto && lastOp != Op::Return) {
                    Quad g; g.op = Op::Goto; g.res = Operand::label(headerLabels[0]);
                    pre.push_back(g);
                }
            }
            Quad lpq; lpq.op = Op::Label; lpq.res = Operand::label(lp);
            pre.push_back(lpq);
            for (int i : hoist) {
                pre.push_back(f.code[i]);
                if (licmLog.size() < 400)
                    licmLog.push_back("[" + f.name + "] line " + to_string(f.code[i].line) + ": " +
                                      padRight(f.code[i].str(), 30) + " =>  moved out of loop (header B" +
                                      to_string(h) + ") into preheader " + lp);
                f.code[i].op = Op::Nop;
            }
            for (auto& q : srPre) pre.push_back(q);
            for (auto& r : srReplace) f.code[r.first] = r.second;
            sort(srAfter.begin(), srAfter.end(), [](auto& a, auto& b) { return a.first > b.first; });
            for (auto& a : srAfter) f.code.insert(f.code.begin() + a.first + 1, a.second);
            int hs = -1;
            for (int i = 0; i < (int)f.code.size(); i++)
                if (f.code[i].op == Op::Label && f.code[i].res.name == headerLabels[0]) { hs = i; break; }
            while (hs > 0 && f.code[hs - 1].op == Op::Label &&
                   find(headerLabels.begin(), headerLabels.end(), f.code[hs - 1].res.name) != headerLabels.end()) hs--;
            f.code.insert(f.code.begin() + hs, pre.begin(), pre.end());
            f.code.erase(remove_if(f.code.begin(), f.code.end(), [](const Quad& q) { return q.op == Op::Nop; }), f.code.end());
            did = true;
            break;                                          // CFG changed: rebuild
        }
        if (!did) break;
        changedAny = true;
    }
    return changedAny;
}
