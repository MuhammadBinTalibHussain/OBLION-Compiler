// ============================================================================
//  OBLION Compiler - phase reports 4-7 (semantic, TAC, optimisation, target)
// ============================================================================
#include "report.h"
using namespace std;

// ---------------------------------------------------------------------------
//  PHASE 4 - semantic analysis and syntax-directed translation
// ---------------------------------------------------------------------------
void writePhase4(Context& c, ostream& os) {
    os << banner("PHASE 4 : SYNTAX-DIRECTED TRANSLATION AND SEMANTIC ANALYSIS");
    os << subBanner("4.1 Abstract syntax tree (decorated with types; Graphviz version in ast.dot)");
    printTree(os, c.ast, true);

    os << subBanner("4.2 Symbol table");
    c.syms->print(os);
    os << "  offset = position in the activation record (locals/params/temps) or in the global data area.\n"
          "  IR name = unique name used in three-address code (shadowed names get a suffix, overloaded\n"
          "  functions are mangled with their parameter types).\n";
    os << "\n  Scope management (a stack of hash tables; entering a block pushes, leaving pops):\n";
    for (auto& l : c.syms->log) os << "    " << l << "\n";
    os << "\n  Activation record sizes: ";
    for (auto& kv : c.sema->frameSize) os << kv.first << "=" << kv.second << "B  ";
    os << " global area=" << c.sema->globalSize << "B\n";

    os << subBanner("4.3 Type checking, type equivalence and type conversion");
    os << "  Type equivalence: NAME equivalence for scalar types (NUM is only equivalent to NUM);\n"
          "  STRUCTURAL equivalence for arrays (same element type, and same size when both sizes are known).\n"
          "  Widening conversions inserted automatically: LETTER->NUM, NUM->REAL, LETTER->REAL, LETTER->TEXT,\n"
          "  and any value -> TEXT in a concatenation.  Narrowing requires an explicit conversion NUM(...), etc.\n\n";
    os << "  Type rules applied (sample):\n";
    size_t n = 0;
    for (auto& l : c.sema->typeLog) { if (n++ >= 40) { os << "    ...\n"; break; } os << "    " << l << "\n"; }
    os << "\n  Implicit conversions inserted into the AST (" << c.sema->conversions.size() << "):\n";
    n = 0;
    for (auto& l : c.sema->conversions) { if (n++ >= 40) { os << "    ...\n"; break; } os << "    " << l << "\n"; }

    os << subBanner("4.4 Functions: overloading, argument and return checks");
    if (c.sema->overloadLog.empty()) os << "  (no overloaded functions in this program)\n";
    for (auto& l : c.sema->overloadLog) os << "  " << l << "\n";
    os << "  Overload resolution: candidates with the right number of arguments are ranked by total\n"
          "  conversion cost (exact = 0, each widening step = 1); the unique cheapest one is chosen,\n"
          "  a tie is reported as an ambiguous call.  This is ad-hoc polymorphism; '+' is likewise\n"
          "  overloaded for NUM, REAL and TEXT (concatenation).\n"
          "  Checks: argument count, argument types, array arguments must match array parameters,\n"
          "  GIVE value type vs declared return type, VOID functions cannot return a value or be used\n"
          "  in expressions, non-VOID functions must GIVE a value on every path.\n";

    os << subBanner("4.5 Syntax-directed definitions and translation schemes");
    printSDDTables(os);
    os << subBanner("4.6 S-attributed definition - bottom-up attribute evaluation");
    sAttributedDemo(os, c.ast);
    os << "  (The same S-attributed scheme executed during LR parsing is shown in 3b_lr_parsing.txt, 3.13.)\n";
    os << subBanner("4.7 L-attributed definitions - inherited attributes");
    lAttributedDemo(os, c.ast, c.declLog);
    os << subBanner("4.8 DAG construction for expressions");
    expressionDAGDemo(os, c.ast);

    os << subBanner("4.9 Semantic errors and warnings");
    if (c.diag.errors("semantic") + c.diag.warnings("semantic") == 0) os << "  none\n";
    else c.diag.print(os, "semantic");
    os << "  Detected errors include: undeclared / redeclared identifiers, type mismatches, invalid operands,\n"
          "  non-FLAG conditions, wrong argument count/types, ambiguous overloads, bad GIVE, STOP/SKIP outside\n"
          "  loops, CHOOSE label type/duplicate errors, indexing a non-array, constant index out of bounds,\n"
          "  whole-array assignment, VOID values in expressions.  Warnings: unused variables, shadowing,\n"
          "  unreachable statements, constant division by zero.\n";
}

// ---------------------------------------------------------------------------
//  PHASE 5 - intermediate code
// ---------------------------------------------------------------------------
void writePhase5(Context& c, ostream& os) {
    os << banner("PHASE 5 : INTERMEDIATE CODE GENERATION  (three-address code)");
    os << "  Instruction forms:  x = y op z | x = op y | x = y | x = a[i] | a[i] = y | goto L | if x relop y goto L |\n"
          "  if x goto L | ifFalse x goto L | param x | param &a | x = call f, n | return [x] | read x | print x | println\n"
          "  Arrays: element offset = index * width  (NUM 4, REAL 8, LETTER 1, FLAG 1, TEXT 8 bytes).\n"
          "  Booleans in conditions use jumping (short-circuit) code; CHOOSE becomes a sequence of tests.\n";
    os << subBanner("5.1 Three-address code");
    c.ir.print(os);
    os << "  Total: " << c.ir.instrCount() << " instructions, " << c.ir.labelCount << " labels.\n";
    os << subBanner("5.2 Quadruples  (op, arg1, arg2, result)");
    c.ir.printQuadruples(os);
    string tf;
    size_t best = 0;
    for (auto& f : c.ir.funcs) if (f.name != "main" && f.code.size() > best && f.code.size() < 40) { best = f.code.size(); tf = f.name; }
    if (!tf.empty()) {
        os << subBanner("5.3 Triples for function " + tf + "  (results referenced by position)");
        c.ir.printTriples(os, tf);
    }
    os << subBanner("5.4 Translation-scheme actions applied (labels chosen for each construct)");
    for (auto& l : c.sdtLog) os << "  " << l << "\n";
    map<string, int> kinds;
    for (auto& f : c.ir.funcs)
        for (auto& q : f.code) kinds[q.op == Op::IfRel ? "if relop goto" : opName(q.op)]++;
    os << "\n  Instruction mix:";
    for (auto& kv : kinds) os << "  " << kv.first << "=" << kv.second;
    os << "\n";
}

// ---------------------------------------------------------------------------
//  PHASE 6 - optimisation
// ---------------------------------------------------------------------------
static const map<string, string>& techniqueExplanation() {
    static const map<string, string> m = {
        {"Constant folding & algebraic simplification",
         "Operations whose operands are constants are evaluated at compile time (4 * 8 => 32), identities such as\n"
         "  x+0, x*1, x*0, x-x are simplified, and conditional jumps on constant conditions become 'goto' or vanish."},
        {"Constant propagation (global)",
         "Iterative forward data-flow analysis over the CFG with the lattice UNDEF > CONST c > NAC.  Uses of a\n"
         "  variable whose value is the same constant on every path are replaced by that constant (enables folding)."},
        {"Copy propagation (global)",
         "Available-copies analysis: after 'x = y', later uses of x are replaced by y while neither x nor y is\n"
         "  redefined on any path; the copy then often becomes dead."},
        {"Common subexpression elimination (local, DAG-based)",
         "Each basic block is turned into a DAG (value numbering).  If an expression node already exists and its\n"
         "  value is still held by some name, the recomputation is replaced by a copy from that name."},
        {"Common subexpression elimination (global, available expressions)",
         "Available-expressions analysis across blocks: an expression computed on every path to a point (and not\n"
         "  killed) is saved in a new temporary at each computation and reused instead of recomputed."},
        {"Dead-code elimination (liveness)",
         "Backward live-variable analysis; an assignment whose target is never used afterwards (and has no side\n"
         "  effect) is deleted.  Repeated until nothing changes."},
        {"Unreachable code & jump optimization",
         "Blocks not reachable from the entry are removed; jumps to jumps are threaded; 'if c goto L1; goto L2; L1:'\n"
         "  becomes 'ifNot c goto L2'; jumps to the next instruction and unused labels are deleted."},
        {"Loop-invariant code motion",
         "Natural loops are found from back edges (n -> h where h dominates n).  Computations whose operands do not\n"
         "  change inside the loop are moved to a new preheader block, so they run once instead of every iteration."},
        {"Strength reduction of induction variables",
         "For a basic induction variable i (i = i +/- c only) a derived value t = i * k is replaced by a new\n"
         "  variable s initialised to i*k in the preheader and increased by c*k next to every update of i:\n"
         "  an expensive multiplication per iteration becomes an addition."}};
    return m;
}

static void sideBySide(ostream& os, const IRFunction& a, const IRFunction& b) {
    auto lines = [](const IRFunction& f) {
        vector<string> v;
        for (auto& q : f.code) v.push_back(q.op == Op::Label ? q.str() : "    " + q.str());
        return v;
    };
    auto L = lines(a), R = lines(b);
    os << "  " << padRight("ORIGINAL  (" + to_string(a.code.size()) + " lines)", 46) << "| OPTIMIZED  ("
       << b.code.size() << " lines)\n  " << string(46, '-') << "+" << string(46, '-') << "\n";
    for (size_t i = 0; i < max(L.size(), R.size()); i++) {
        string l = i < L.size() ? L[i] : "", r = i < R.size() ? R[i] : "";
        if (l.size() > 45) l = l.substr(0, 42) + "...";
        os << "  " << padRight(l, 46) << "| " << r << "\n";
    }
}

void writePhase6(Context& c, ostream& os) {
    os << banner("PHASE 6 : CODE OPTIMIZATION");
    if (!c.optimizer) { os << "  Optimisation disabled (-O0).\n"; return; }
    os << subBanner("6.1 Basic blocks and control-flow graph of the ORIGINAL code");
    os << "  Leaders: (1) the first instruction, (2) every jump target (label), (3) every instruction after a jump\n"
          "  or return.  A block runs from a leader up to (not including) the next leader.\n\n";
    for (auto& f : c.ir.funcs) {
        CFG cfg; cfg.build(f.code);
        os << "  Function " << f.name << ": " << cfg.blocks.size() << " basic blocks\n";
        cfg.print(os, f.code);
        os << "\n";
    }
    os << subBanner("6.2 DAG representation of the basic blocks (original code)");
    int shown = 0;
    for (auto& f : c.ir.funcs) {
        CFG cfg; cfg.build(f.code);
        for (auto& b : cfg.blocks) {
            int ops = 0;
            for (int i = b.start; i < b.end; i++) if (isBinaryOp(f.code[i].op) || isUnaryOp(f.code[i].op) || f.code[i].op == Op::LoadIdx) ops++;
            if (ops < 2 || shown >= 12) continue;
            shown++;
            os << "  " << f.name << " / B" << b.id << ":\n";
            printDAG(os, buildDAG(f.code, b.start, b.end));
            os << "\n";
        }
    }
    os << "  (leaf x0 = initial value of x on entry to the block; 'labels' = names holding the node's value at\n"
          "   the end of the block.  A node with several labels, or reached twice, is a common subexpression.)\n";

    os << subBanner("6.3 Loops (dominators and back edges)");
    if (c.optimizer->loopReport.empty()) os << "  no loops\n";
    for (auto& l : c.optimizer->loopReport) os << "  " << l << "\n";

    os << subBanner("6.4 Optimisations applied (each change shown as  before  =>  after)");
    auto& ex = techniqueExplanation();
    int k = 0;
    for (auto& t : c.optimizer->techniques) {
        os << "\n  [" << ++k << "] " << t.first << "   (" << t.second.size() << " change" << (t.second.size() == 1 ? "" : "s") << ")\n";
        auto it = ex.find(t.first);
        if (it != ex.end()) os << "  " << it->second << "\n";
        size_t n = 0;
        for (auto& l : t.second) { if (n++ >= 60) { os << "      ... (" << t.second.size() - 60 << " more)\n"; break; } os << "      " << l << "\n"; }
        if (t.second.empty()) os << "      (no opportunity in this program)\n";
    }
    os << "\n  [" << ++k << "] Machine-dependent optimisation: peephole optimisation of the target code (Phase 7).\n";
    os << "  Global optimisation = the data-flow based passes above (constant/copy propagation, global CSE,\n"
          "  liveness-based dead-code elimination, loop optimisation), iterated " << c.optimizer->rounds << " rounds to a fixed point.\n";

    os << subBanner("6.5 Optimized three-address code");
    c.optIR.print(os);
    os << subBanner("6.6 Original vs optimized, side by side");
    for (size_t i = 0; i < c.ir.funcs.size() && i < c.optIR.funcs.size(); i++) {
        os << "\n  FUNCTION " << c.ir.funcs[i].name << "\n";
        sideBySide(os, c.ir.funcs[i], c.optIR.funcs[i]);
    }
    os << subBanner("6.7 Summary");
    TextTable t({"function", "TAC before", "TAC after", "saved", "blocks before", "blocks after"});
    for (size_t i = 0; i < c.ir.funcs.size(); i++) {
        auto cnt = [](const IRFunction& f) { int n = 0; for (auto& q : f.code) if (q.op != Op::Label) n++; return n; };
        CFG a, b; a.build(c.ir.funcs[i].code); b.build(c.optIR.funcs[i].code);
        int x = cnt(c.ir.funcs[i]), y = cnt(c.optIR.funcs[i]);
        t.add({c.ir.funcs[i].name, to_string(x), to_string(y), to_string(x - y),
               to_string(a.blocks.size()), to_string(b.blocks.size())});
    }
    int x = c.ir.instrCount(), y = c.optIR.instrCount();
    t.add({"TOTAL", to_string(x), to_string(y),
           to_string(x - y) + " (" + to_string(x ? (100 * (x - y)) / x : 0) + "%)", "", ""});
    t.print(os);
}

// ---------------------------------------------------------------------------
//  PHASE 7 - target code
// ---------------------------------------------------------------------------
void writePhase7(Context& c, ostream& os) {
    os << banner("PHASE 7 : TARGET CODE GENERATION  (ORVM)");
    os << subBanner("7.1 Target machine and instruction set");
    os << "  ORVM is a load/store register machine: " << c.opt.regs << " general registers R0..R" << c.opt.regs - 1
       << " (R0 also carries return values),\n"
          "  a global data area, a run-time stack of activation records (one per call), and an argument stack.\n"
          "  Memory operands name a variable; the simulator resolves them to (global | frame) + offset from the\n"
          "  symbol table.  Cost model: cost = cycles of the operation (1; MUL 3; DIV/MOD 5; CALL/CAT 3)\n"
          "  + 1 for every memory, immediate or label operand (an extra instruction word).\n\n";
    printInstructionSet(os);

    os << subBanner("7.2 Instruction selection (TAC pattern -> ORVM instructions)");
    for (auto& l : c.codegen->selectionLog) os << "  " << l << "\n";
    os << "  Choices made by the selector: immediate operands instead of loading constants, fused compare-and-\n"
          "  branch instead of compare + jump, typed opcodes (ADD vs FADD vs CAT) chosen from the TAC type,\n"
          "  direct addressing a+c for constant indices, indexed addressing a(Ri) otherwise.\n";

    os << subBanner("7.3 Register allocation and assignment");
    os << "  Algorithm (per basic block): register descriptors (what each register holds) and address\n"
          "  descriptors (where each name's current value is).  getReg(y) reuses a register already holding y,\n"
          "  else takes an empty register, else evicts the register whose values need the fewest stores\n"
          "  (values that are dead or already in memory need none).  The result of x = y op z goes into y's\n"
          "  register when y dies there.  At block ends and before calls, live values that exist only in a\n"
          "  register are stored (spilled); calls use a caller-saved convention.\n\n";
    TextTable t({"temporary", "registers"});
    int n = 0;
    for (auto& kv : c.codegen->tempRegs) {
        if (n++ >= 80) break;
        string r;
        for (auto& x : kv.second) r += (r.empty() ? "" : ", ") + x;
        t.add({kv.first, r});
    }
    os << "  Temporaries assigned to registers:\n";
    t.print(os);
    os << "  Spills because registers ran out: " << c.codegen->spillLog.size() << "\n";
    for (auto& l : c.codegen->spillLog) os << "    " << l << "\n";

    os << subBanner("7.4 Machine-dependent (peephole) optimisation");
    if (c.peephole.log.empty()) os << "  no peephole opportunities\n";
    for (auto& l : c.peephole.log) os << "  " << l << "\n";
    os << "  Rules: redundant load/store elimination, jump-to-next removal, jump chaining, unreachable code,\n"
          "  algebraic identities (ADD #0, MUL #1), strength reduction (MUL #2^k -> SHL), machine idioms\n"
          "  (ADD R,R,#1 -> INC R), useless moves.\n";

    os << subBanner("7.5 Generated target code (also written to program.asm)");
    c.asmFinal.print(os);

    os << subBanner("7.6 Cost comparison");
    TextTable ct({"version", "instructions", "static cost", "executed instr.", "dynamic cycles"});
    auto dyn = [](long long v) { return v < 0 ? string("-") : to_string(v); };
    ct.add({"from unoptimized TAC", to_string(c.asmUnopt.size()), to_string(c.asmUnopt.cost()), dyn(c.unoptSteps), dyn(c.unoptCycles)});
    ct.add({"from optimized TAC", to_string(c.asmBeforePeep.size()), to_string(c.asmBeforePeep.cost()), "", ""});
    ct.add({"+ peephole (final)", to_string(c.asmFinal.size()), to_string(c.asmFinal.cost()), "see run", "see run"});
    ct.print(os);

    os << subBanner("7.7 DAG-based code generation");
    os << "  For a basic block the DAG is built, interior nodes are ordered with the node-listing heuristic\n"
          "  (a node is listed only after all its parents, then its leftmost child is followed), and code is\n"
          "  emitted in the reverse order.  Each shared node is evaluated once; Ershov numbers give the minimum\n"
          "  number of registers needed for each sub-tree.\n\n";
    // prefer a function whose arithmetic works on parameters / variables (not constants)
    const IRFunction* best = nullptr;
    int bestN = -1;
    for (auto& f : c.ir.funcs) {
        int k = 0;
        for (auto& q : f.code) if (isArithOp(q.op) && q.a1.isName() && q.a2.isName()) k++;
        if (f.name == "main") k /= 2;
        if (k > bestN) { bestN = k; best = &f; }
    }
    if (best) dagCodegenDemo(os, *best, c.opt.regs);
}
