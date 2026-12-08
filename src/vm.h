// ============================================================================
//  OBLION Compiler - ORVM virtual machine (simulator for the target code)
//  Executes the generated assembly: register file, global data area,
//  activation records (frames) on a run-time stack, argument stack, I/O.
// ============================================================================
#pragma once
#include "codegen.h"
using namespace std;

class VM {
public:
    VM(const MProgram& p, istream& in, ostream& out) : prog(p), in(in), out(out) {}
    bool run();
    string error;
    long long steps = 0;          // instructions executed
    long long cycles = 0;         // dynamic cost (sum of instruction costs)
    int maxDepth = 0;
    long long stepLimit = 200000000;

private:
    struct Frame {
        int func;
        vector<Value> mem;
        int retFunc = -1, retPc = 0;
    };
    void initFrame(Frame& fr, const MFunction& f);
    Value& slot(const MemRef& m, long long extra);
    Value val(const MOperand& o);
    [[noreturn]] void fail(const string& msg);
    bool readValue(BaseType t, Value& v);

    const MProgram& prog;
    istream& in;
    ostream& out;
    vector<Value> globals;
    vector<Frame> frames;
    vector<Value> regs;
    vector<Value> args;
    vector<map<string, int>> labels;
    map<string, int> funcIndex;
    struct RuntimeError {};
};
