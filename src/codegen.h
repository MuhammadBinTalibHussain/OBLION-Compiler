// ============================================================================
//  OBLION Compiler - Phase 7: Target Code Generation for the ORVM machine
//
//  ORVM: a load/store register machine with K general registers R0..R(K-1)
//   * instruction selection from TAC (typed opcodes, immediate operands,
//     fused compare-and-branch, indexed addressing for arrays)
//   * register allocation with register & address descriptors (getReg),
//     temporaries assigned to registers, spilling when registers run out
//   * instruction cost model: cost = 1 + (# memory / immediate / label operands)
//   * DAG-based code generation (node-listing order) for basic blocks
//   * machine-dependent peephole optimisation
// ============================================================================
#pragma once
#include "optimizer.h"
using namespace std;

enum class MOp {
    LD, LDI, LDX, ST, STX, MOV,
    ADD, SUB, MUL, DIV, MOD, FADD, FSUB, FMUL, FDIV, NEG, FNEG, CAT, NOT,
    SLT, SLE, SGT, SGE, SEQ, SNE, CVT, SHL, INC, DEC,
    JMP, BLT, BLE, BGT, BGE, BEQ, BNE, BZ, BNZ,
    PUSH, PUSHA, CALL, RET, IN, OUT, OUTLN, HALT, LABEL
};

struct MemRef {
    string name;
    bool global = false;
    bool byRef = false;     // array parameter: the slot holds a reference
    int offset = 0;         // byte offset of the variable
    int disp = 0;           // constant displacement (a[const])
    int bound = 0;          // array size in bytes (0 = scalar / unknown)
    int width = 1;          // element width (arrays)
};

struct MOperand {
    enum Kind { None, Reg, Imm, Mem, Label } kind = None;
    int reg = 0;
    Value imm;
    MemRef mem;
    string label;
    static MOperand R(int r) { MOperand o; o.kind = Reg; o.reg = r; return o; }
    static MOperand I(const Value& v) { MOperand o; o.kind = Imm; o.imm = v; return o; }
    static MOperand M(const MemRef& m) { MOperand o; o.kind = Mem; o.mem = m; return o; }
    static MOperand L(const string& l) { MOperand o; o.kind = Label; o.label = l; return o; }
    string str() const;
    bool operator==(const MOperand& o) const;
};

struct MInstr {
    MOp op;
    MOperand d, s1, s2;
    BaseType type = BaseType::Void;   // CVT target type / IN type
    string comment;              // the TAC instruction it came from
    int cost() const;
    string str() const;
};

struct MFunction {
    string name;
    int frameSize = 0;
    vector<string> params;
    map<string, VarInfo> vars;
    vector<MInstr> code;
    int cost() const { int c = 0; for (auto& i : code) c += i.cost(); return c; }
    int size() const { int n = 0; for (auto& i : code) if (i.op != MOp::LABEL) n++; return n; }
};

struct MProgram {
    vector<MFunction> funcs;
    map<string, VarInfo> globals;
    int globalSize = 0;
    int numRegs = 8;
    void print(ostream& os, bool withComments = true) const;
    int cost() const { int c = 0; for (auto& f : funcs) c += f.cost(); return c; }
    int size() const { int n = 0; for (auto& f : funcs) n += f.size(); return n; }
};

string mopName(MOp op);
void printInstructionSet(ostream& os);

class CodeGenerator {
public:
    CodeGenerator(const IRProgram& ir, int numRegs) : ir(ir), K(numRegs) {}
    MProgram generate();
    vector<string> selectionLog;               // TAC -> instruction selection decisions
    map<string, set<string>> tempRegs; // "func: temp" -> registers used
    vector<string> spillLog;

private:
    void genFunction(const IRFunction& f, MFunction& mf);
    // register / address descriptors
    struct Loc { bool inMem = true; set<int> regs; };
    vector<set<string>> regDesc;
    map<string, Loc> addrDesc;
    vector<set<string>> liveAfter;        // per quad index in the block
    set<string> blockLiveOut;

    MemRef memOf(const string& name) const;
    int getReg(const Operand& y, const set<int>& avoid, int qi, vector<MInstr>& out);
    int pickRegister(const set<int>& avoid, int qi, vector<MInstr>& out);
    int destReg(const Quad& q, int ry, int rz, int qi, vector<MInstr>& out);
    void assignToReg(const string& x, int r, bool dirty);
    void spillAll(const set<string>& keep, vector<MInstr>& out, bool clear);
    bool isLiveAfter(const string& v, int qi) const;
    void emit(vector<MInstr>& out, MOp op, MOperand d = {}, MOperand s1 = {}, MOperand s2 = {},
              BaseType t = BaseType::Void);

    const IRProgram& ir;
    const IRFunction* cf = nullptr;
    int K;
    string comment;
    set<string> selSeen;
    set<string> curUses;                       // operands of the TAC instruction being translated
};

// machine-dependent peephole optimiser
class Peephole {
public:
    int run(MProgram& p);
    vector<string> log;
};

// DAG-based code generation demonstration for one basic block
void dagCodegenDemo(ostream& os, const IRFunction& f, int K);
