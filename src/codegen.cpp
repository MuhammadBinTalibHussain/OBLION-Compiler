// ============================================================================
//  OBLION Compiler - Phase 7: Target Code Generation (implementation)
// ============================================================================
#include "codegen.h"
using namespace std;

// ---------------------------------------------------------------------------
//  Instruction set
// ---------------------------------------------------------------------------
string mopName(MOp op) {
    static const char* n[] = {"LD", "LDI", "LDX", "ST", "STX", "MOV", "ADD", "SUB", "MUL", "DIV", "MOD",
                              "FADD", "FSUB", "FMUL", "FDIV", "NEG", "FNEG", "CAT", "NOT", "SLT", "SLE",
                              "SGT", "SGE", "SEQ", "SNE", "CVT", "SHL", "INC", "DEC", "JMP", "BLT", "BLE",
                              "BGT", "BGE", "BEQ", "BNE", "BZ", "BNZ", "PUSH", "PUSHA", "CALL", "RET",
                              "IN", "OUT", "OUTLN", "HALT", "LABEL"};
    return n[(int)op];
}

// base cycle cost of the operation itself
static int baseCost(MOp op) {
    switch (op) {
        case MOp::MUL: case MOp::FMUL: return 3;
        case MOp::DIV: case MOp::MOD: case MOp::FDIV: return 5;
        case MOp::CAT: case MOp::CALL: return 3;
        case MOp::LABEL: return 0;
        default: return 1;
    }
}

int MInstr::cost() const {
    if (op == MOp::LABEL) return 0;
    int c = baseCost(op);
    for (const MOperand* o : {&d, &s1, &s2})
        if (o->kind == MOperand::Mem || o->kind == MOperand::Imm || o->kind == MOperand::Label) c++;
    return c;
}

string MOperand::str() const {
    switch (kind) {
        case Reg: return "R" + to_string(reg);
        case Imm: return "#" + imm.literal();
        case Mem: return mem.name + (mem.disp ? "+" + to_string(mem.disp) : "");
        case Label: return label;
        default: return "";
    }
}

bool MOperand::operator==(const MOperand& o) const {
    if (kind != o.kind) return false;
    switch (kind) {
        case Reg: return reg == o.reg;
        case Imm: return imm.sameAs(o.imm);
        case Mem: return mem.name == o.mem.name && mem.disp == o.mem.disp && mem.global == o.mem.global;
        case Label: return label == o.label;
        default: return true;
    }
}

string MInstr::str() const {
    if (op == MOp::LABEL) return d.label + ":";
    string m = padRight(mopName(op), 6), s;
    switch (op) {
        case MOp::LDX: s = d.str() + ", " + s1.str() + "(" + s2.str() + ")"; break;
        case MOp::ST: s = d.str() + ", " + s1.str(); break;
        case MOp::STX: s = d.str() + "(" + s2.str() + "), " + s1.str(); break;
        case MOp::CVT: s = d.str() + ", " + s1.str() + ", " + typeName(type); break;
        case MOp::IN: s = d.str() + ", " + typeName(type); break;
        case MOp::JMP: case MOp::CALL: case MOp::PUSH: case MOp::PUSHA: case MOp::OUT: s = s1.str(); break;
        case MOp::RET: s = s1.str(); break;
        case MOp::BZ: case MOp::BNZ: s = s1.str() + ", " + d.str(); break;
        case MOp::BLT: case MOp::BLE: case MOp::BGT: case MOp::BGE: case MOp::BEQ: case MOp::BNE:
            s = s1.str() + ", " + s2.str() + ", " + d.str(); break;
        case MOp::OUTLN: case MOp::HALT: break;
        case MOp::INC: case MOp::DEC: s = d.str(); break;
        default:
            s = d.str();
            if (s1.kind != MOperand::None) s += ", " + s1.str();
            if (s2.kind != MOperand::None) s += ", " + s2.str();
    }
    return m + s;
}

void MProgram::print(ostream& os, bool withComments) const {
    os << "; ORVM assembly   registers: R0..R" << numRegs - 1 << "   (R0 = return value)\n";
    os << "; global data area: " << globalSize << " bytes\n";
    for (auto& g : globals)
        os << ";   " << padRight(g.first, 12) << " offset " << padLeft(to_string(g.second.offset), 4)
           << "  " << typeName(g.second.type) << (g.second.isArray ? "[" + to_string(g.second.size) + "]" : "") << "\n";
    for (auto& f : funcs) {
        os << "\n; ---- function " << f.name << "   frame " << f.frameSize << " bytes, " << f.size()
           << " instructions, cost " << f.cost() << "\n";
        for (auto& i : f.code) {
            if (i.op == MOp::LABEL) { os << i.str() << "\n"; continue; }
            string line = "        " + i.str();
            if (withComments && !i.comment.empty()) line = padRight(line, 40) + "; " + i.comment;
            os << line << "\n";
        }
    }
}

void printInstructionSet(ostream& os) {
    TextTable t({"instruction", "meaning", "cost"});
    t.add({"LD   Rd, x", "Rd = memory[x]", "2"});
    t.add({"LDI  Rd, #c", "Rd = constant c", "2"});
    t.add({"LDX  Rd, a(Ri)", "Rd = memory[a + Ri]   (array element)", "2"});
    t.add({"ST   x, Rs", "memory[x] = Rs", "2"});
    t.add({"STX  a(Ri), Rs", "memory[a + Ri] = Rs", "2"});
    t.add({"MOV  Rd, Rs", "Rd = Rs", "1"});
    t.add({"ADD/SUB  Rd, Rs, Rt|#c", "integer + / -", "1 (+1 imm)"});
    t.add({"MUL  Rd, Rs, Rt|#c", "integer *", "3 (+1 imm)"});
    t.add({"DIV/MOD  Rd, Rs, Rt|#c", "integer / and %", "5 (+1 imm)"});
    t.add({"FADD/FSUB/FMUL/FDIV", "REAL arithmetic", "1/1/3/5"});
    t.add({"NEG/FNEG Rd, Rs", "negation", "1"});
    t.add({"CAT  Rd, Rs, Rt|#s", "TEXT concatenation", "3"});
    t.add({"NOT  Rd, Rs", "logical NOT", "1"});
    t.add({"SLT/SLE/SGT/SGE/SEQ/SNE Rd,Rs,Rt", "Rd = (Rs rel Rt) as FLAG", "1"});
    t.add({"CVT  Rd, Rs, T", "type conversion to T", "1"});
    t.add({"SHL  Rd, Rs, #k", "Rd = Rs << k  (peephole)", "2"});
    t.add({"INC/DEC Rd", "Rd = Rd +/- 1  (peephole)", "1"});
    t.add({"JMP  L", "unconditional jump", "2"});
    t.add({"BLT/BLE/BGT/BGE/BEQ/BNE Rs, Rt|#c, L", "compare and branch", "2 (+1 imm)"});
    t.add({"BZ/BNZ Rs, L", "branch if FALSE / TRUE", "2"});
    t.add({"PUSH Rs|#c", "push argument", "1 (+1 imm)"});
    t.add({"PUSHA a", "push address of array a (by reference)", "2"});
    t.add({"CALL f", "call function f (new activation record)", "4"});
    t.add({"RET  [Rs]", "return (value copied to R0)", "1"});
    t.add({"IN   Rd, T", "read a value of type T", "1"});
    t.add({"OUT  Rs|#c", "print value", "1 (+1 imm)"});
    t.add({"OUTLN", "print newline", "1"});
    t.add({"HALT", "stop the machine", "1"});
    t.print(os);
}

// ---------------------------------------------------------------------------
//  Liveness for the code generator
// ---------------------------------------------------------------------------
static vector<set<string>> computeLiveOut(const IRFunction& f, const CFG& cfg,
                                                         const set<string>& globals) {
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
    return out;
}

// ---------------------------------------------------------------------------
//  Code generator
// ---------------------------------------------------------------------------
MProgram CodeGenerator::generate() {
    MProgram mp;
    mp.globals = ir.globals;
    mp.globalSize = ir.globalSize;
    mp.numRegs = K;
    for (auto& f : ir.funcs) {
        MFunction mf;
        mf.name = f.name; mf.frameSize = f.frameSize; mf.params = f.params; mf.vars = f.vars;
        genFunction(f, mf);
        mp.funcs.push_back(mf);
    }
    return mp;
}

void CodeGenerator::emit(vector<MInstr>& out, MOp op, MOperand d, MOperand s1, MOperand s2, BaseType t) {
    MInstr i; i.op = op; i.d = d; i.s1 = s1; i.s2 = s2; i.type = t;
    i.comment = comment;
    comment.clear();                      // only the first instruction of a TAC statement carries it
    out.push_back(i);
}

MemRef CodeGenerator::memOf(const string& name) const {
    MemRef m; m.name = name;
    const VarInfo* v = ir.lookup(*cf, name);
    if (v) {
        m.global = v->isGlobal; m.byRef = v->byRef; m.offset = v->offset;
        m.bound = v->isArray ? v->size * typeWidth(v->type) : 0;
        m.width = max(1, typeWidth(v->type));
    }
    return m;
}

bool CodeGenerator::isLiveAfter(const string& v, int qi) const {
    return qi >= 0 && qi < (int)liveAfter.size() && liveAfter[qi].count(v);
}

int CodeGenerator::pickRegister(const set<int>& avoid, int qi, vector<MInstr>& out) {
    for (int r = 0; r < K; r++) if (!avoid.count(r) && regDesc[r].empty()) return r;
    // every register is busy: choose the one that needs the fewest stores.
    // A value is still needed if it is live after this instruction or is an operand of it.
    auto needed = [&](const string& v) { return isLiveAfter(v, qi) || curUses.count(v); };
    int best = -1, bestCost = 1 << 30;
    for (int r = 0; r < K; r++) {
        if (avoid.count(r)) continue;
        int cost = 0;
        for (auto& v : regDesc[r]) {
            auto& L = addrDesc[v];
            if (curUses.count(v)) cost += 100;            // prefer not to evict an operand of this instruction
            if (L.regs.size() > 1 || L.inMem) continue;
            if (needed(v)) cost++;
        }
        if (cost < bestCost) { bestCost = cost; best = r; }
    }
    for (auto& v : regDesc[best]) {
        auto& L = addrDesc[v];
        if (L.regs.size() == 1 && !L.inMem && needed(v)) {
            emit(out, MOp::ST, MOperand::M(memOf(v)), MOperand::R(best));
            out.back().comment = "spill " + v;
            L.inMem = true;
            if (spillLog.size() < 200) spillLog.push_back("[" + cf->name + "] spilled " + v + " from R" + to_string(best));
        }
        L.regs.erase(best);
    }
    regDesc[best].clear();
    return best;
}

int CodeGenerator::getReg(const Operand& y, const set<int>& avoid, int qi, vector<MInstr>& out) {
    if (y.isConst()) {
        int r = pickRegister(avoid, qi, out);
        emit(out, MOp::LDI, MOperand::R(r), MOperand::I(y.c));
        return r;
    }
    auto& L = addrDesc[y.name];
    // a value already in a register is used from there (even when it is the other operand, x = y * y)
    if (!L.regs.empty()) return *L.regs.begin();
    int r = pickRegister(avoid, qi, out);
    emit(out, MOp::LD, MOperand::R(r), MOperand::M(memOf(y.name)));
    regDesc[r] = {y.name};
    L.regs.insert(r);
    return r;
}

// register for the result of x = y op z
int CodeGenerator::destReg(const Quad& q, int ry, int rz, int qi, vector<MInstr>& out) {
    auto reusable = [&](int r, const Operand& o) {
        if (r < 0) return false;
        if (o.isConst()) return regDesc[r].empty();
        if (!o.isName()) return false;
        if (regDesc[r].size() != 1 || !regDesc[r].count(o.name)) return false;
        if (o.name == q.res.name) return true;                 // x = x op z
        return !isLiveAfter(o.name, qi);                       // operand dies here: reuse its register
    };
    if (reusable(ry, q.a1)) return ry;
    if (reusable(rz, q.a2)) return rz;
    set<int> avoid;
    if (ry >= 0) avoid.insert(ry);
    if (rz >= 0) avoid.insert(rz);
    return pickRegister(avoid, qi, out);
}

void CodeGenerator::assignToReg(const string& x, int r, bool dirty) {
    for (int k = 0; k < K; k++) if (k != r) regDesc[k].erase(x);
    for (auto& v : regDesc[r]) if (v != x) addrDesc[v].regs.erase(r);
    regDesc[r] = {x};
    addrDesc[x].regs = {r};
    addrDesc[x].inMem = !dirty;
    const VarInfo* vi = ir.lookup(*cf, x);
    if (vi && vi->isTemp) tempRegs[cf->name + ": " + x].insert("R" + to_string(r));
}

// store every value that lives only in a register and is still needed
void CodeGenerator::spillAll(const set<string>& keep, vector<MInstr>& out, bool clear) {
    for (auto& kv : addrDesc) {
        auto& L = kv.second;
        if (L.inMem || L.regs.empty() || !keep.count(kv.first)) continue;
        emit(out, MOp::ST, MOperand::M(memOf(kv.first)), MOperand::R(*L.regs.begin()));
        L.inMem = true;
    }
    if (clear) {
        for (auto& r : regDesc) r.clear();
        addrDesc.clear();
    }
}

static MOp arithOp(Op op, BaseType t) {
    bool real = t == BaseType::Real;
    switch (op) {
        case Op::Add: return real ? MOp::FADD : MOp::ADD;
        case Op::Sub: return real ? MOp::FSUB : MOp::SUB;
        case Op::Mul: return real ? MOp::FMUL : MOp::MUL;
        case Op::Div: return real ? MOp::FDIV : MOp::DIV;
        case Op::Mod: return MOp::MOD;
        case Op::Concat: return MOp::CAT;
        case Op::Lt: return MOp::SLT;
        case Op::Le: return MOp::SLE;
        case Op::Gt: return MOp::SGT;
        case Op::Ge: return MOp::SGE;
        case Op::Eq: return MOp::SEQ;
        default: return MOp::SNE;
    }
}

static MOp branchOp(Op rel) {
    switch (rel) {
        case Op::Lt: return MOp::BLT;
        case Op::Le: return MOp::BLE;
        case Op::Gt: return MOp::BGT;
        case Op::Ge: return MOp::BGE;
        case Op::Eq: return MOp::BEQ;
        default: return MOp::BNE;
    }
}

static Op mirrorRel(Op r) {   // c < x  ==  x > c
    switch (r) {
        case Op::Lt: return Op::Gt;
        case Op::Le: return Op::Ge;
        case Op::Gt: return Op::Lt;
        case Op::Ge: return Op::Le;
        default: return r;
    }
}

void CodeGenerator::genFunction(const IRFunction& f, MFunction& mf) {
    cf = &f;
    set<string> globals;
    for (auto& g : ir.globals) if (!g.second.isArray) globals.insert(g.first);
    bool isMain = f.name == "main";
    CFG cfg; cfg.build(f.code);
    auto liveOut = computeLiveOut(f, cfg, globals);
    auto& out = mf.code;
    MInstr fl; fl.op = MOp::LABEL; fl.d = MOperand::L(f.name);
    out.push_back(fl);
    auto sel = [&](const string& tac, const string& instr) {
        string p = padRight(tac, 30) + " ->  " + instr;
        if (!selSeen.count(p) && selectionLog.size() < 120) { selSeen.insert(p); selectionLog.push_back(p); }
    };

    for (auto& B : cfg.blocks) {
        regDesc.assign(K, {});
        addrDesc.clear();
        blockLiveOut = liveOut[B.id];
        int n = B.end - B.start;
        liveAfter.assign(n, {});
        set<string> live = blockLiveOut;
        for (int i = B.end - 1; i >= B.start; i--) {
            const Quad& q = f.code[i];
            liveAfter[i - B.start] = live;
            Operand d = defOf(q);
            if (d.isName()) live.erase(d.name);
            for (auto& u : usesOf(q)) live.insert(u.name);
            if (q.op == Op::Call || (q.op == Op::Return && !isMain)) live.insert(globals.begin(), globals.end());
        }
        bool endsWithJump = false;
        for (int i = B.start; i < B.end; i++) {
            Quad q = f.code[i];
            int qi = i - B.start;
            comment = q.op == Op::Label ? "" : q.str();
            curUses.clear();
            for (auto& u : usesOf(q)) curUses.insert(u.name);
            bool dirty = true;
            switch (q.op) {
                case Op::Label: {
                    MInstr l; l.op = MOp::LABEL; l.d = MOperand::L(q.res.name);
                    out.push_back(l);
                    break;
                }
                case Op::Add: case Op::Sub: case Op::Mul: case Op::Div: case Op::Mod: case Op::Concat:
                case Op::Lt: case Op::Le: case Op::Gt: case Op::Ge: case Op::Eq: case Op::Ne: {
                    bool comm = q.op == Op::Add || q.op == Op::Mul || q.op == Op::Eq || q.op == Op::Ne;
                    if (comm && q.a1.isConst() && q.a2.isName()) swap(q.a1, q.a2);
                    int ry = getReg(q.a1, {}, qi, out);
                    int rz = -1;
                    MOperand s2;
                    if (q.a2.isConst()) s2 = MOperand::I(q.a2.c);
                    else { rz = getReg(q.a2, {ry}, qi, out); s2 = MOperand::R(rz); }
                    int rx = destReg(q, ry, rz, qi, out);
                    MOp op = arithOp(q.op, q.type);
                    emit(out, op, MOperand::R(rx), MOperand::R(ry), s2);
                    assignToReg(q.res.name, rx, dirty);
                    sel("x = y " + opName(q.op) + (q.a2.isConst() ? " c" : " z") + "  (" + typeName(q.type) + ")",
                        mopName(op) + " Rx, Ry, " + (q.a2.isConst() ? "#c" : "Rz"));
                    break;
                }
                case Op::Neg: case Op::Not: case Op::Conv: {
                    int ry = getReg(q.a1, {}, qi, out);
                    int rx = destReg(q, ry, -1, qi, out);
                    if (q.op == Op::Conv) {
                        emit(out, MOp::CVT, MOperand::R(rx), MOperand::R(ry), {}, q.res.type);
                        sel("x = (" + typeName(q.res.type) + ") y", "CVT Rx, Ry, " + typeName(q.res.type));
                    } else {
                        MOp op = q.op == Op::Not ? MOp::NOT : (q.type == BaseType::Real ? MOp::FNEG : MOp::NEG);
                        emit(out, op, MOperand::R(rx), MOperand::R(ry));
                        sel("x = " + opName(q.op) + " y", mopName(op) + " Rx, Ry");
                    }
                    assignToReg(q.res.name, rx, dirty);
                    break;
                }
                case Op::Copy: {
                    if (q.a1.isConst()) {
                        int r = pickRegister({}, qi, out);
                        emit(out, MOp::LDI, MOperand::R(r), MOperand::I(q.a1.c));
                        assignToReg(q.res.name, r, dirty);
                        sel("x = c", "LDI Rx, #c");
                    } else {
                        int ry = getReg(q.a1, {}, qi, out);
                        for (int k = 0; k < K; k++) regDesc[k].erase(q.res.name);
                        regDesc[ry].insert(q.res.name);
                        addrDesc[q.res.name].regs = {ry};
                        addrDesc[q.res.name].inMem = false;
                        const VarInfo* vi = ir.lookup(f, q.res.name);
                        if (vi && vi->isTemp) tempRegs[f.name + ": " + q.res.name].insert("R" + to_string(ry));
                        sel("x = y", "(no code: x now shares y's register)");
                    }
                    break;
                }
                case Op::LoadIdx: {
                    MemRef m = memOf(q.a1.name);
                    int rx;
                    if (q.a2.isConst()) {
                        m.disp = (int)q.a2.c.i;
                        rx = pickRegister({}, qi, out);
                        emit(out, MOp::LD, MOperand::R(rx), MOperand::M(m));
                        sel("x = a[c]", "LD Rx, a+c");
                    } else {
                        int ri = getReg(q.a2, {}, qi, out);
                        rx = destReg(q, -1, ri, qi, out);
                        emit(out, MOp::LDX, MOperand::R(rx), MOperand::M(m), MOperand::R(ri));
                        sel("x = a[i]", "LDX Rx, a(Ri)");
                    }
                    assignToReg(q.res.name, rx, dirty);
                    break;
                }
                case Op::StoreIdx: {
                    MemRef m = memOf(q.res.name);
                    int rv = getReg(q.a2, {}, qi, out);
                    if (q.a1.isConst()) {
                        m.disp = (int)q.a1.c.i;
                        emit(out, MOp::ST, MOperand::M(m), MOperand::R(rv));
                        sel("a[c] = y", "ST a+c, Ry");
                    } else {
                        int ri = getReg(q.a1, {rv}, qi, out);
                        emit(out, MOp::STX, MOperand::M(m), MOperand::R(rv), MOperand::R(ri));
                        sel("a[i] = y", "STX a(Ri), Ry");
                    }
                    break;
                }
                case Op::IfRel: {
                    Op rel = q.rel;
                    if (q.a1.isConst() && q.a2.isName()) { swap(q.a1, q.a2); rel = mirrorRel(rel); }
                    int ra = getReg(q.a1, {}, qi, out);
                    MOperand s2;
                    if (q.a2.isConst()) s2 = MOperand::I(q.a2.c);
                    else s2 = MOperand::R(getReg(q.a2, {ra}, qi, out));
                    spillAll(blockLiveOut, out, false);
                    emit(out, branchOp(rel), MOperand::L(q.res.name), MOperand::R(ra), s2);
                    sel("if x " + relSymbol(rel) + " y goto L", mopName(branchOp(rel)) + " Rx, Ry|#c, L  (fused compare+branch)");
                    endsWithJump = true;
                    break;
                }
                case Op::IfTrue: case Op::IfFalse: {
                    int ra = getReg(q.a1, {}, qi, out);
                    spillAll(blockLiveOut, out, false);
                    MOp op = q.op == Op::IfTrue ? MOp::BNZ : MOp::BZ;
                    emit(out, op, MOperand::L(q.res.name), MOperand::R(ra));
                    sel(string(q.op == Op::IfTrue ? "if" : "ifFalse") + " x goto L", mopName(op) + " Rx, L");
                    endsWithJump = true;
                    break;
                }
                case Op::Goto:
                    spillAll(blockLiveOut, out, false);
                    emit(out, MOp::JMP, {}, MOperand::L(q.res.name));
                    sel("goto L", "JMP L");
                    endsWithJump = true;
                    break;
                case Op::Param:
                    if (q.a1.isConst()) { emit(out, MOp::PUSH, {}, MOperand::I(q.a1.c)); sel("param c", "PUSH #c"); }
                    else { emit(out, MOp::PUSH, {}, MOperand::R(getReg(q.a1, {}, qi, out))); sel("param x", "PUSH Rx"); }
                    break;
                case Op::ParamRef:
                    emit(out, MOp::PUSHA, {}, MOperand::M(memOf(q.a1.name)));
                    sel("param &a", "PUSHA a");
                    break;
                case Op::Call: {
                    set<string> keep = liveAfter[qi];
                    keep.insert(globals.begin(), globals.end());
                    if (q.res.isName()) keep.erase(q.res.name);
                    spillAll(keep, out, true);                // caller-saved registers
                    emit(out, MOp::CALL, {}, MOperand::L(q.a1.name));
                    if (q.res.isName()) assignToReg(q.res.name, 0, dirty);
                    sel("x = call f, n", "CALL f   (result in R0)");
                    break;
                }
                case Op::Return: {
                    if (isMain) { emit(out, MOp::HALT); endsWithJump = true; break; }
                    int r = -1;
                    if (!q.a1.none()) r = getReg(q.a1, {}, qi, out);
                    spillAll(globals, out, false);
                    emit(out, MOp::RET, {}, r >= 0 ? MOperand::R(r) : MOperand());
                    sel("return x", "RET Rx");
                    endsWithJump = true;
                    break;
                }
                case Op::Read: {
                    int r = pickRegister({}, qi, out);
                    emit(out, MOp::IN, MOperand::R(r), {}, {}, q.type);
                    assignToReg(q.res.name, r, dirty);
                    sel("read x", "IN Rx, T");
                    break;
                }
                case Op::Print:
                    if (q.a1.isConst()) { emit(out, MOp::OUT, {}, MOperand::I(q.a1.c)); sel("print c", "OUT #c"); }
                    else { emit(out, MOp::OUT, {}, MOperand::R(getReg(q.a1, {}, qi, out))); sel("print x", "OUT Rx"); }
                    break;
                case Op::PrintLn: emit(out, MOp::OUTLN); break;
                default: break;
            }
            if (i == B.end - 1 && !endsWithJump) spillAll(blockLiveOut, out, false);   // fall-through
        }
    }
}

// ---------------------------------------------------------------------------
//  Peephole optimisation (machine dependent)
// ---------------------------------------------------------------------------
static bool isUncond(MOp op) { return op == MOp::JMP || op == MOp::RET || op == MOp::HALT; }
static bool isBranch(MOp op) { return op == MOp::JMP || (op >= MOp::BLT && op <= MOp::BNZ); }

int Peephole::run(MProgram& p) {
    int total = 0;
    for (auto& f : p.funcs) {
        auto& c = f.code;
        auto note = [&](size_t i, const string& what) {
            if (log.size() < 300) log.push_back("[" + f.name + "] " + what);
            total++;
            (void)i;
        };
        bool changed = true;
        while (changed) {
            changed = false;
            for (size_t i = 0; i < c.size(); i++) {
                MInstr& a = c[i];
                MInstr* b = i + 1 < c.size() ? &c[i + 1] : nullptr;
                // 1. redundant load after store:  ST x,Ri ; LD Rj,x
                if (b && a.op == MOp::ST && b->op == MOp::LD && a.d == b->s1) {
                    if (a.s1.reg == b->d.reg) { note(i, "redundant load removed: " + a.str() + " ; " + b->str()); b->op = MOp::LABEL; b->d = MOperand::L("__del"); }
                    else { note(i, "load replaced by register move: " + b->str() + "  ->  MOV " + b->d.str() + ", " + a.s1.str()); b->op = MOp::MOV; b->s1 = a.s1; }
                    changed = true; continue;
                }
                // 2. redundant store after load:  LD Ri,x ; ST x,Ri
                if (b && a.op == MOp::LD && b->op == MOp::ST && a.s1 == b->d && a.d.reg == b->s1.reg) {
                    note(i, "redundant store removed: " + b->str());
                    b->op = MOp::LABEL; b->d = MOperand::L("__del"); changed = true; continue;
                }
                // 3. jump to the next instruction
                if (a.op == MOp::JMP) {
                    for (size_t j = i + 1; j < c.size() && c[j].op == MOp::LABEL; j++)
                        if (c[j].d.label == a.s1.label) { note(i, "jump to next instruction removed: " + a.str()); a.op = MOp::LABEL; a.d = MOperand::L("__del"); changed = true; break; }
                    if (a.op == MOp::LABEL) continue;
                }
                // 4. jump chains: branch to a label whose first instruction is JMP M
                if (isBranch(a.op)) {
                    string& tgt = a.op == MOp::JMP ? a.s1.label : a.d.label;
                    for (size_t j = 0; j < c.size(); j++) {
                        if (c[j].op == MOp::LABEL && c[j].d.label == tgt) {
                            size_t k = j;
                            while (k < c.size() && c[k].op == MOp::LABEL) k++;
                            if (k < c.size() && c[k].op == MOp::JMP && c[k].s1.label != tgt) {
                                note(i, "jump chain shortened: " + a.str() + "  ->  " + c[k].s1.label);
                                tgt = c[k].s1.label; changed = true;
                            }
                            break;
                        }
                    }
                }
                // 5. unreachable code after an unconditional transfer
                if (isUncond(a.op) && b && b->op != MOp::LABEL) {
                    note(i, "unreachable instruction removed: " + b->str());
                    b->op = MOp::LABEL; b->d = MOperand::L("__del"); changed = true; continue;
                }
                // 6. algebraic simplification with immediates
                bool imm = a.s2.kind == MOperand::Imm;
                if (imm && (((a.op == MOp::ADD || a.op == MOp::SUB) && a.s2.imm.i == 0 && a.s2.imm.t == BaseType::Num) ||
                            ((a.op == MOp::MUL || a.op == MOp::DIV) && a.s2.imm.i == 1 && a.s2.imm.t == BaseType::Num))) {
                    note(i, "algebraic identity: " + a.str() + "  ->  MOV");
                    a.op = MOp::MOV; a.s2 = MOperand(); changed = true;
                }
                // 7. strength reduction:  MUL Rd, Rs, #2^k  ->  SHL Rd, Rs, #k
                if (a.op == MOp::MUL && imm && a.s2.imm.t == BaseType::Num && a.s2.imm.i > 1 &&
                    (a.s2.imm.i & (a.s2.imm.i - 1)) == 0) {
                    int k = 0; long long v = a.s2.imm.i; while (v > 1) { v >>= 1; k++; }
                    note(i, "strength reduction: " + a.str() + "  ->  SHL by " + to_string(k));
                    a.op = MOp::SHL; a.s2 = MOperand::I(Value::num(k)); changed = true;
                }
                // 8. machine idioms:  ADD Rd, Rd, #1  ->  INC Rd
                if ((a.op == MOp::ADD || a.op == MOp::SUB) && imm && a.s2.imm.t == BaseType::Num && a.s2.imm.i == 1 &&
                    a.d.kind == MOperand::Reg && a.s1.kind == MOperand::Reg && a.d.reg == a.s1.reg) {
                    note(i, "machine idiom: " + a.str() + "  ->  " + (a.op == MOp::ADD ? "INC " : "DEC ") + a.d.str());
                    a.op = a.op == MOp::ADD ? MOp::INC : MOp::DEC; a.s1 = MOperand(); a.s2 = MOperand(); changed = true;
                }
                // 9. useless move
                if (a.op == MOp::MOV && a.d.reg == a.s1.reg) {
                    note(i, "useless move removed: " + a.str());
                    a.op = MOp::LABEL; a.d = MOperand::L("__del"); changed = true;
                }
            }
            // physically delete removed instructions, keep comments on the next instruction
            vector<MInstr> kept;
            string pending;
            for (auto& x : c) {
                if (x.op == MOp::LABEL && x.d.label == "__del") { if (pending.empty()) pending = x.comment; continue; }
                if (!pending.empty() && x.op != MOp::LABEL && x.comment.empty()) { x.comment = pending; pending.clear(); }
                kept.push_back(x);
            }
            c = kept;
        }
    }
    return total;
}

// ---------------------------------------------------------------------------
//  DAG-based code generation (demonstration on one basic block)
// ---------------------------------------------------------------------------
static bool dagArith(const string& op) {
    static const set<string> ops = {"+", "-", "*", "/", "%", "concat", "neg", "not",
                                              "<", "<=", ">", ">=", "==", "!="};
    return ops.count(op) || (!op.empty() && op[0] == '(');
}

void dagCodegenDemo(ostream& os, const IRFunction& f, int K) {
    CFG cfg; cfg.build(f.code);
    // choose the block with the most arithmetic on non-constant operands
    int bestB = -1, bestN = 0;
    for (auto& b : cfg.blocks) {
        set<string> constNames;
        int n = 0;
        for (int i = b.start; i < b.end; i++) {
            const Quad& q = f.code[i];
            if (q.op == Op::Copy && q.a1.isConst()) { constNames.insert(q.res.name); continue; }
            if (!isArithOp(q.op)) continue;
            auto var = [&](const Operand& o) { return o.isName() && !constNames.count(o.name); };
            if (var(q.a1) || var(q.a2)) n += var(q.a1) && var(q.a2) ? 2 : 1;
        }
        if (n > bestN) { bestN = n; bestB = b.id; }
    }
    if (bestB < 0 || bestN < 2) { os << "  (function " << f.name << " has no block with enough arithmetic)\n"; return; }
    auto& B = cfg.blocks[bestB];
    os << "  Function " << f.name << ", basic block B" << bestB << ":\n";
    for (int i = B.start; i < B.end; i++) os << "      " << f.code[i].str() << "\n";
    BlockDAG d = buildDAG(f.code, B.start, B.end);
    os << "\n  DAG of the block:\n";
    printDAG(os, d);

    // Ershov numbers (registers needed to evaluate a node as a tree without stores)
    vector<int> ershov(d.nodes.size(), 1);
    vector<vector<int>> parents(d.nodes.size());
    for (auto& n : d.nodes) {
        if (!dagArith(n.op)) continue;
        int l = n.l >= 0 ? ershov[n.l] : 0, r = n.r >= 0 ? ershov[n.r] : 0;
        ershov[n.id] = (n.r < 0) ? max(1, l) : (l == r ? l + 1 : max(l, r));
        if (n.l >= 0) parents[n.l].push_back(n.id);
        if (n.r >= 0) parents[n.r].push_back(n.id);
    }
    // heuristic node-listing order (list a node only after all of its parents)
    vector<int> listed;
    set<int> isListed;
    auto interior = [&](int id) { return id >= 0 && dagArith(d.nodes[id].op); };
    auto parentsListed = [&](int id) {
        for (int p : parents[id]) if (interior(p) && !isListed.count(p)) return false;
        return true;
    };
    bool progress = true;
    while (progress) {
        progress = false;
        for (int id = (int)d.nodes.size() - 1; id >= 0; id--) {
            if (!interior(id) || isListed.count(id) || !parentsListed(id)) continue;
            int n = id;
            listed.push_back(n); isListed.insert(n);
            int m = d.nodes[n].l;
            while (interior(m) && !isListed.count(m) && parentsListed(m)) {
                listed.push_back(m); isListed.insert(m);
                m = d.nodes[m].l;
            }
            progress = true;
            break;
        }
    }
    vector<int> order(listed.rbegin(), listed.rend());
    os << "\n  Node-listing evaluation order (reverse of listing): ";
    for (size_t i = 0; i < order.size(); i++) os << (i ? ", " : "") << "n" << order[i];
    os << "\n  Ershov numbers (min registers per node): ";
    for (size_t i = 0; i < order.size(); i++) os << (i ? ", " : "") << "n" << order[i] << "=" << ershov[order[i]];
    os << "\n\n  Code generated from the DAG (each shared node is computed once):\n";

    vector<MInstr> code;
    map<int, int> regOf;
    set<int> freeRegs;
    for (int r = 0; r < K; r++) freeRegs.insert(r);
    map<int, int> remainingUses;
    for (int id : order) {
        if (d.nodes[id].l >= 0) remainingUses[d.nodes[id].l]++;
        if (d.nodes[id].r >= 0) remainingUses[d.nodes[id].r]++;
    }
    auto takeReg = [&]() { int r = freeRegs.empty() ? 0 : *freeRegs.begin(); freeRegs.erase(r); return r; };
    auto operandReg = [&](int child) -> int {
        if (regOf.count(child)) return regOf[child];
        auto& c = d.nodes[child];
        int r = takeReg();
        MInstr mi; mi.d = MOperand::R(r);
        if (c.op == "const") { mi.op = MOp::LDI; mi.s1 = MOperand::L("#" + c.leaf); }
        else {
            mi.op = MOp::LD;
            MemRef m;
            if (c.op == "leaf") m.name = c.leaf.substr(0, c.leaf.size() - 1);       // initial value x0 -> x
            else m.name = c.labels.empty() ? "n" + to_string(child) : c.labels[0];
            mi.s1 = MOperand::M(m);
        }
        code.push_back(mi);
        regOf[child] = r;
        return r;
    };
    auto release = [&](int child) {
        if (--remainingUses[child] == 0 && regOf.count(child)) freeRegs.insert(regOf[child]);
    };
    for (int id : order) {
        auto& n = d.nodes[id];
        int rl = operandReg(n.l);
        MOperand s2;
        if (n.r >= 0) {
            if (d.nodes[n.r].op == "const") s2 = MOperand::L("#" + d.nodes[n.r].leaf);
            else s2 = MOperand::R(operandReg(n.r));
        }
        release(n.l);
        if (n.r >= 0) release(n.r);
        int rd = takeReg();
        regOf[id] = rd;
        MInstr mi; mi.d = MOperand::R(rd); mi.s1 = MOperand::R(rl); mi.s2 = s2;
        Op o = Op::Add;
        static const map<string, Op> m = {{"+", Op::Add}, {"-", Op::Sub}, {"*", Op::Mul}, {"/", Op::Div},
                                                    {"%", Op::Mod}, {"concat", Op::Concat}, {"<", Op::Lt}, {"<=", Op::Le},
                                                    {">", Op::Gt}, {">=", Op::Ge}, {"==", Op::Eq}, {"!=", Op::Ne}};
        if (m.count(n.op)) { o = m.at(n.op); mi.op = arithOp(o, n.type); }
        else if (n.op == "neg") mi.op = n.type == BaseType::Real ? MOp::FNEG : MOp::NEG;
        else if (n.op == "not") mi.op = MOp::NOT;
        else { mi.op = MOp::CVT; mi.type = BaseType::Real; }
        code.push_back(mi);
        for (auto& lbl : n.labels) {
            const VarInfo* vi = nullptr;
            auto it = f.vars.find(lbl);
            if (it != f.vars.end()) vi = &it->second;
            if (vi && vi->isTemp) continue;          // temporaries stay in registers
            MInstr st; st.op = MOp::ST; MemRef mr; mr.name = lbl; st.d = MOperand::M(mr); st.s1 = MOperand::R(rd);
            code.push_back(st);
        }
    }
    int cost = 0;
    for (auto& mi : code) { os << "      " << mi.str() << "\n"; cost += mi.cost(); }
    int tacOps = 0;
    for (int i = B.start; i < B.end; i++) if (isArithOp(f.code[i].op) || isUnaryOp(f.code[i].op)) tacOps++;
    os << "\n  " << tacOps << " operator instruction(s) in the TAC block -> " << order.size()
       << " DAG node(s) evaluated; generated " << code.size() << " instructions, cost " << cost << ".\n";
}
