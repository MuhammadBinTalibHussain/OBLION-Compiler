// ============================================================================
//  OBLION Compiler - Phase 6: Code Optimization (machine independent)
//   basic blocks, control-flow graph, DAG of basic blocks, constant folding,
//   constant propagation (global), copy propagation (global), local CSE (DAG /
//   value numbering), global CSE (available expressions), dead-code
//   elimination (liveness), unreachable-code and jump optimisation,
//   loop optimisation (loop-invariant code motion, induction-variable
//   strength reduction).  Machine-dependent (peephole) optimisation is done on
//   the target code in codegen.cpp.
// ============================================================================
#pragma once
#include "tac.h"
using namespace std;

struct BasicBlock {
    int id = 0;
    int start = 0, end = 0;               // quads [start, end)
    vector<int> succ, pred;
};

struct CFG {
    vector<BasicBlock> blocks;
    map<string, int> labelBlock; // label -> block id
    void build(const vector<Quad>& code);
    void print(ostream& os, const vector<Quad>& code) const;
    void printDot(ostream& os, const vector<Quad>& code, const string& fname) const;
};

// DAG of a basic block (nodes with attached identifiers)
struct DagNode {
    int id = 0;
    string op;                  // "leaf", "const" or operator
    string leaf;                // leaf: initial name / const literal
    int l = -1, r = -1;
    BaseType type = BaseType::Void;
    vector<string> labels; // identifiers holding this value at block end
    vector<string> history;// every identifier ever attached
};
struct BlockDAG {
    vector<DagNode> nodes;
    int quadCount = 0;
};
BlockDAG buildDAG(const vector<Quad>& code, int start, int end);
void printDAG(ostream& os, const BlockDAG& d);

struct LoopInfo {
    int header = 0;
    set<int> blocks;
    int backFrom = 0;
};

class Optimizer {
public:
    explicit Optimizer(IRProgram& p) : prog(p) {}
    void run();

    // technique name -> list of changes made (for the comparison report)
    vector<pair<string, vector<string>>> techniques;
    vector<string> loopReport;
    int rounds = 0;

private:
    vector<string>& tech(const string& name);
    void optimizeFunction(IRFunction& f);

    bool constantFolding(IRFunction& f);
    bool constantPropagation(IRFunction& f);
    bool copyPropagation(IRFunction& f);
    bool localCSE(IRFunction& f);
    bool globalCSE(IRFunction& f);
    bool deadCodeElimination(IRFunction& f);
    bool jumpOptimization(IRFunction& f);
    bool loopOptimization(IRFunction& f);

    // dataflow helpers
    map<int, set<string>> liveOut(IRFunction& f, CFG& cfg);
    set<string> globalScalars() const;
    vector<vector<bool>> dominators(const CFG& cfg);
    vector<LoopInfo> findLoops(const CFG& cfg);
    Operand newTemp(IRFunction& f, BaseType t);
    string newLabel();

    IRProgram& prog;
    string curFunc;
};

// operand slots that are READ by a quad (pointers so passes can rewrite them)
vector<Operand*> useSlots(Quad& q);
