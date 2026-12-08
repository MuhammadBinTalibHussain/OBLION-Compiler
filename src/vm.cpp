// ============================================================================
//  OBLION Compiler - ORVM virtual machine (implementation)
// ============================================================================
#include "vm.h"
#include "eval.h"
using namespace std;

void VM::fail(const string& msg) {
    error = msg;
    throw RuntimeError{};
}

void VM::initFrame(Frame& fr, const MFunction& f) {
    fr.mem.assign(max(f.frameSize, 1) + 8, Value());
    for (auto& kv : f.vars) {
        const VarInfo& v = kv.second;
        if (v.isParam) continue;
        int w = max(1, typeWidth(v.type));
        if (v.isArray) for (int k = 0; k < v.size; k++) fr.mem[v.offset + k * w] = Value::defaultOf(v.type);
        else fr.mem[v.offset] = Value::defaultOf(v.type);
    }
}

Value& VM::slot(const MemRef& m, long long extra) {
    long long off = m.disp + extra;
    if (m.byRef) {
        Value& ref = frames.back().mem[m.offset];
        if (!ref.isRef) fail("invalid array reference '" + m.name + "'");
        if (off < 0 || off >= ref.bound)
            fail("array index " + to_string(off / max(1, ref.width)) + " out of bounds for '" + m.name +
                 "' (size " + to_string(ref.bound / max(1, ref.width)) + ")");
        auto& mem = ref.frame < 0 ? globals : frames[ref.frame].mem;
        return mem[ref.addr + off];
    }
    if (m.bound > 0 && (off < 0 || off >= m.bound))
        fail("array index " + to_string(off / m.width) + " out of bounds for '" + m.name + "[" +
             to_string(m.bound / m.width) + "]'");
    auto& mem = m.global ? globals : frames.back().mem;
    long long a = m.offset + off;
    if (a < 0 || a >= (long long)mem.size()) fail("memory access out of range at '" + m.name + "'");
    return mem[a];
}

Value VM::val(const MOperand& o) {
    if (o.kind == MOperand::Reg) return regs[o.reg];
    if (o.kind == MOperand::Imm) return o.imm;
    if (o.kind == MOperand::Mem) return slot(o.mem, 0);
    return Value();
}

bool VM::readValue(BaseType t, Value& v) {
    if (t == BaseType::Text) {
        string line;
        in >> ws;
        if (!getline(in, line)) return false;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        v = Value::text(line);
        return true;
    }
    string tok;
    if (!(in >> tok)) return false;
    try {
        switch (t) {
            case BaseType::Num: { size_t p; long long x = stoll(tok, &p); if (p != tok.size()) return false; v = Value::num(wrap32(x)); return true; }
            case BaseType::Real: { size_t p; double x = stod(tok, &p); if (p != tok.size()) return false; v = Value::real(x); return true; }
            case BaseType::Letter: v = Value::letter(tok[0]); return true;
            case BaseType::Flag: {
                string u = tok;
                for (auto& c : u) c = (char)toupper((unsigned char)c);
                if (u == "TRUE" || u == "1") { v = Value::flag(true); return true; }
                if (u == "FALSE" || u == "0") { v = Value::flag(false); return true; }
                return false;
            }
            default: return false;
        }
    } catch (...) { return false; }
}

static Op toOp(MOp m) {
    switch (m) {
        case MOp::ADD: case MOp::FADD: return Op::Add;
        case MOp::SUB: case MOp::FSUB: return Op::Sub;
        case MOp::MUL: case MOp::FMUL: return Op::Mul;
        case MOp::DIV: case MOp::FDIV: return Op::Div;
        case MOp::MOD: return Op::Mod;
        case MOp::CAT: return Op::Concat;
        case MOp::SLT: case MOp::BLT: return Op::Lt;
        case MOp::SLE: case MOp::BLE: return Op::Le;
        case MOp::SGT: case MOp::BGT: return Op::Gt;
        case MOp::SGE: case MOp::BGE: return Op::Ge;
        case MOp::SEQ: case MOp::BEQ: return Op::Eq;
        default: return Op::Ne;
    }
}

bool VM::run() {
    regs.assign(prog.numRegs, Value::num(0));
    globals.assign(prog.globalSize + 8, Value());
    for (auto& kv : prog.globals) {
        const VarInfo& v = kv.second;
        int w = max(1, typeWidth(v.type));
        if (v.isArray) for (int k = 0; k < v.size; k++) globals[v.offset + k * w] = Value::defaultOf(v.type);
        else globals[v.offset] = Value::defaultOf(v.type);
    }
    labels.assign(prog.funcs.size(), {});
    for (size_t f = 0; f < prog.funcs.size(); f++) {
        funcIndex[prog.funcs[f].name] = (int)f;
        for (size_t i = 0; i < prog.funcs[f].code.size(); i++)
            if (prog.funcs[f].code[i].op == MOp::LABEL) labels[f][prog.funcs[f].code[i].d.label] = (int)i;
    }
    if (!funcIndex.count("main")) { error = "no main function"; return false; }
    int fi = funcIndex["main"], pc = 0;
    frames.clear();
    frames.push_back(Frame{fi, {}, -1, 0});
    initFrame(frames.back(), prog.funcs[fi]);
    try {
        for (;;) {
            const auto& code = prog.funcs[fi].code;
            if (pc >= (int)code.size()) fail("execution ran past the end of function " + prog.funcs[fi].name);
            const MInstr& I = code[pc++];
            if (I.op == MOp::LABEL) continue;
            if (++steps > stepLimit) fail("step limit exceeded (possible infinite loop)");
            cycles += I.cost();
            auto jump = [&](const string& l) {
                auto it = labels[fi].find(l);
                if (it == labels[fi].end()) fail("unknown label " + l);
                pc = it->second;
            };
            switch (I.op) {
                case MOp::LD: regs[I.d.reg] = slot(I.s1.mem, 0); break;
                case MOp::LDI: regs[I.d.reg] = I.s1.imm; break;
                case MOp::LDX: regs[I.d.reg] = slot(I.s1.mem, regs[I.s2.reg].i); break;
                case MOp::ST: slot(I.d.mem, 0) = regs[I.s1.reg]; break;
                case MOp::STX: slot(I.d.mem, regs[I.s2.reg].i) = regs[I.s1.reg]; break;
                case MOp::MOV: regs[I.d.reg] = regs[I.s1.reg]; break;
                case MOp::ADD: case MOp::SUB: case MOp::MUL: case MOp::DIV: case MOp::MOD:
                case MOp::FADD: case MOp::FSUB: case MOp::FMUL: case MOp::FDIV: case MOp::CAT:
                case MOp::SLT: case MOp::SLE: case MOp::SGT: case MOp::SGE: case MOp::SEQ: case MOp::SNE: {
                    Value a = val(I.s1), b = val(I.s2), r;
                    string err;
                    if (!evalBinary(toOp(I.op), a, b, r, &err)) fail(err);
                    regs[I.d.reg] = r;
                    break;
                }
                case MOp::SHL: regs[I.d.reg] = Value::num(wrap32(regs[I.s1.reg].i << I.s2.imm.i)); break;
                case MOp::INC: regs[I.d.reg] = Value::num(wrap32(regs[I.d.reg].i + 1)); break;
                case MOp::DEC: regs[I.d.reg] = Value::num(wrap32(regs[I.d.reg].i - 1)); break;
                case MOp::NEG: case MOp::FNEG: { Value r; evalUnary(Op::Neg, regs[I.s1.reg], BaseType::Void, r); regs[I.d.reg] = r; break; }
                case MOp::NOT: regs[I.d.reg] = Value::flag(!regs[I.s1.reg].truthy()); break;
                case MOp::CVT: regs[I.d.reg] = convertValue(regs[I.s1.reg], I.type); break;
                case MOp::JMP: jump(I.s1.label); break;
                case MOp::BLT: case MOp::BLE: case MOp::BGT: case MOp::BGE: case MOp::BEQ: case MOp::BNE:
                    if (relHolds(toOp(I.op), compareValues(val(I.s1), val(I.s2)))) jump(I.d.label);
                    break;
                case MOp::BZ: if (!regs[I.s1.reg].truthy()) jump(I.d.label); break;
                case MOp::BNZ: if (regs[I.s1.reg].truthy()) jump(I.d.label); break;
                case MOp::PUSH: args.push_back(val(I.s1)); break;
                case MOp::PUSHA: {
                    const MemRef& m = I.s1.mem;
                    if (m.byRef) args.push_back(frames.back().mem[m.offset]);   // pass the reference on
                    else {
                        Value r = Value::ref(m.global ? -1 : (int)frames.size() - 1, m.offset);
                        r.bound = m.bound; r.width = m.width;
                        args.push_back(r);
                    }
                    break;
                }
                case MOp::CALL: {
                    auto it = funcIndex.find(I.s1.label);
                    if (it == funcIndex.end()) fail("call to unknown function " + I.s1.label);
                    const MFunction& callee = prog.funcs[it->second];
                    size_t n = callee.params.size();
                    if (args.size() < n) fail("argument stack underflow calling " + callee.name);
                    if (frames.size() >= 4000) fail("stack overflow: recursion too deep in '" + callee.name + "'");
                    Frame fr{it->second, {}, fi, pc};
                    initFrame(fr, callee);
                    for (size_t k = 0; k < n; k++) {
                        const VarInfo& pv = callee.vars.at(callee.params[k]);
                        fr.mem[pv.offset] = args[args.size() - n + k];
                    }
                    args.resize(args.size() - n);
                    frames.push_back(move(fr));
                    maxDepth = max(maxDepth, (int)frames.size());
                    fi = it->second; pc = 0;
                    break;
                }
                case MOp::RET: {
                    Value rv = I.s1.kind == MOperand::Reg ? regs[I.s1.reg] : Value();
                    Frame done = move(frames.back());
                    frames.pop_back();
                    if (frames.empty()) return true;
                    fi = done.retFunc; pc = done.retPc;
                    regs[0] = rv;
                    break;
                }
                case MOp::IN: {
                    out.flush();
                    Value v;
                    if (!readValue(I.type, v)) fail("ASK: expected a " + typeName(I.type) + " value on input");
                    regs[I.d.reg] = v;
                    break;
                }
                case MOp::OUT: out << val(I.s1).str(); break;
                case MOp::OUTLN: out << "\n"; break;
                case MOp::HALT: out.flush(); return true;
                default: break;
            }
        }
    } catch (RuntimeError&) {
        out.flush();
        return false;
    }
}
