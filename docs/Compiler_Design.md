# OBLION Compiler — Design and Requirement Coverage

The compiler `oblionc` is written in C++17. It translates OBLION programs (`.on`) into assembly for **ORVM**, a simulated register machine, and then runs that code on the built-in simulator.
Each phase writes a report file to `out/<program>/`, so each phase can be shown on its own during evaluation.

## 1. Architecture

```
source.on
   │  characters (buffer pair with sentinels)
   ▼
[Phase 2] Lexer ─────────── lexer.cpp / token.h ── tokens
   ▼
[Phase 3] Parser ────────── parser.cpp (recursive descent) ── AST
          Grammar toolkit ─ grammar.cpp, lr.cpp (LL(1), LR(0), SLR(1), CLR(1), LALR(1), operator precedence)
   ▼
[Phase 4] Semantic analysis semantic.cpp, symtab.h, sdd.cpp ── decorated AST + symbol table
   ▼
[Phase 5] TAC generator ─── tac.cpp ── quadruples
   ▼
[Phase 6] Optimizer ─────── optimizer.cpp, loopopt.cpp ── optimized TAC
   ▼
[Phase 7] Code generator ── codegen.cpp ── ORVM assembly (+ peephole)
   ▼
ORVM simulator ──────────── vm.cpp ── program output
```

Shared code: `common.h` (types, values, diagnostics, tables), `eval.h` (operation semantics, shared by constant folding and the VM so they always agree), `report1.cpp`/`report2.cpp` (phase reports), `main.cpp` (driver).

## 2. Phase-by-phase design

### Phase 1 — Specification and grammar
* Language reference: [OBLION_Language_Specification.md](OBLION_Language_Specification.md).
* `grammar/oblion.bnf` is the grammar in BNF. The compiler loads it (`Grammar::parse`), prints it, and computes its Chomsky classification (`Grammar::chomsky`). The classification checks the left-hand sides for Type 2, checks for right/left-linearity for Type 3, and searches for a self-embedding witness that proves the grammar is not regular.
* Report: `1_language_and_grammar.txt` (keywords, types, operators with precedence and associativity, statements, BNF, Chomsky class, ambiguities and their resolution, architecture diagram).

### Phase 2 — Lexical analysis (`lexer.cpp`)
* **Input buffering**: a buffer pair, two halves of N = 64 characters, each ending in a `'\0'` sentinel. Each character costs one test. `retract()` can move back across the boundary between the halves without reloading.
* **Finite automata**: identifiers, keywords and numbers use a *table-driven DFA* (`DFA_TABLE[8][7]` over character classes) with maximal munch. Operators use a hand-coded DFA with one character of lookahead and a retract. Strings, characters and comments have their own small DFAs.
* **Keywords** are recognised by looking up the scanned identifier in the keyword table, so `SHOW` is a reserved token and `show` is an identifier.
* **Errors**: illegal characters, unterminated strings, characters and comments, empty or multi-character LETTER literals, bad escapes, malformed numbers, `9abc`, identifiers that are too long, out-of-range NUM literals. Recovery is panic mode (skip and continue).

### Phase 3 — Syntax analysis
* **Recursive descent** (`parser.cpp`): one function per non-terminal of the transformed grammar. It builds the AST, can record a trace, and uses panic-mode recovery with synchronising tokens. Dangling else is handled by consuming `ELSE` greedily.
* **Left-recursion elimination** (`Grammar::eliminateLeftRecursion`) handles both indirect recursion (substitution, Algorithm 4.19) and immediate recursion.
* **Left factoring** (`Grammar::leftFactor`) is repeated until no common prefix remains.
* **FIRST / FOLLOW / nullable** are computed by fixed-point iteration.
* **LL(1)**: the parsing table is built with conflict detection. The only conflict, `M[if_stmt', ELSE]`, is resolved in favour of `ELSE stmt`. The table-driven predictive parser parses the real program.
* **Operator precedence**: LEADING/TRAILING sets give the precedence relation table, and a shift-reduce parser uses it with a handle trace.
* **LR family** (`lr.cpp`): the LR(0) canonical collection, SLR(1) (reduce on FOLLOW), canonical LR(1) items with lookahead sets, and LALR(1) (CLR states with equal cores merged). Shift/reduce and reduce/reduce conflicts are detected. They can be resolved by precedence and associativity, or by shift preference (dangling else).
* Results on the OBLION grammar: LR(0) has 118 conflicts; SLR(1) and LALR(1) have 242 states and only the dangling-else conflict; CLR(1) has 1119 states. The LL(1), SLR(1), LALR(1) and CLR(1) parsers all accept the example programs.
* Reports: `3_syntax.txt`, `3b_lr_parsing.txt`, `3_rd_trace.txt`, `3_ll1_trace.txt`.

### Phase 4 — Semantic analysis and syntax-directed translation
* **Symbol table**: a stack of hash tables, one per scope (global, function, block, FOR header, OPTION). It records kind, type, scope level, storage offset and width, and a unique IR name.
* **Type checking**: operator typing rules, conditions must be FLAG, array indexing rules, and assignment compatibility. **Type conversion**: widening is inserted as `Cast` nodes in the AST; narrowing needs an explicit conversion. **Type equivalence**: name equivalence for scalars, structural for arrays.
* **Functions**: arity and argument checks, return-type checks, "must GIVE on every path" (path analysis), and **overloading** with cost-based resolution and name mangling (`square.NUM`, `square.REAL`). `+` is overloaded for TEXT concatenation (polymorphism).
* **Errors**: undeclared or redeclared names, misuse of STOP/SKIP, duplicate or ill-typed OPTION labels, constant index out of bounds, whole-array assignment, VOID used as a value. **Warnings**: unused variables, shadowing, unreachable code, division by constant zero.
* **SDD/SDT** (`sdd.cpp`):
  * an S-attributed SDD (val, type, node), evaluated bottom-up on the program's expressions, and also executed as semantic actions during LALR parsing;
  * an L-attributed SDD for declarations (`L.inh = T.type`), recorded by the parser;
  * an L-attributed expression SDD over the LL(1) grammar (`E'.inh`);
  * the translation scheme used for code generation;
  * AST printing and Graphviz export (`ast.dot`), and expression DAGs built by value numbering.
* Report: `4_semantic.txt`.

### Phase 5 — Intermediate code (`tac.cpp`)
* Quadruples `(op, arg1, arg2, result, type)`. The listing also shows quadruple and triple tables.
* Translation covers declarations, arithmetic, short-circuit jumping code for conditions, IF/ELSE and nested conditions, CHOOSE (test sequence, fall-through, STOP), FOR/WHILE/DO-WHILE with STOP/SKIP, calls (`param`/`call`/`return`, arrays by reference with `param &a`), and arrays (`offset = index × width`, `x = a[i]`, `a[i] = x`).
* Report: `5_intermediate_code.txt`.

### Phase 6 — Optimisation (`optimizer.cpp`, `loopopt.cpp`)
| Technique | Method |
|---|---|
| Basic blocks | leader rules |
| Control-flow graph | successors/predecessors, Graphviz `cfg.dot` |
| DAG-based optimisation | DAG per block (value numbering), local CSE |
| Constant folding | compile-time evaluation and algebraic identities, constant branches |
| Constant propagation | global data-flow analysis, lattice UNDEF > CONST > NAC |
| Common subexpression elimination | local (DAG) and global (available expressions + backward search) |
| Copy propagation | global available-copies analysis |
| Dead-code elimination | live-variable analysis, unreachable blocks, useless jumps and labels |
| Loop optimisation | dominators, back edges, natural loops, preheaders, loop-invariant code motion, induction-variable strength reduction |
| Global optimisation | all of the data-flow passes above, iterated to a fixed point |
| Machine-dependent | peephole optimiser on the target code (Phase 7) |

Every change is logged as `before => after`, together with a side-by-side listing of the original and optimised code and per-function statistics. Report: `6_optimization.txt`.

### Phase 7 — Target code (`codegen.cpp`, `vm.cpp`)
* **Instruction set**: load/store with immediate, direct and indexed addressing; typed arithmetic (`ADD`/`FADD`/`CAT`); set-on-compare; fused compare-and-branch; calls with an argument stack; I/O. Cost = cycles + 1 per memory, immediate or label operand.
* **Instruction selection**: immediate forms, fused branches, typed opcodes chosen from the TAC types, and direct or indexed addressing.
* **Register allocation**: register and address descriptors with `getReg` (reuse a register, take a free one, or evict the cheapest), next-use information from liveness, spilling at block ends and around calls. Temporaries are assigned to registers, and the report shows the assignment table.
* **DAG-based code generation**: node-listing order, Ershov numbers, and code from the DAG of a basic block.
* **Peephole**: redundant load/store removal, jump-to-next removal, jump chains, unreachable code, algebraic identities, `MUL #2^k → SHL`, `ADD R,R,#1 → INC`.
* **ORVM simulator**: registers, global area, activation records on a run-time stack, references for array parameters, runtime checks (index bounds, division by zero, stack depth), and execution statistics.
* Reports: `7_target_code.txt`, `program.asm`.

## 3. Requirement → implementation → evidence

| Requirement | Implementation | Shown in |
|---|---|---|
| Language name, keywords, identifiers, types, operators, comments, delimiters | `token.h`, spec doc | `1_language_and_grammar.txt` §1.1–1.5 |
| BNF, precedence and associativity, ambiguity resolution, Chomsky class, architecture | `grammar/oblion.bnf`, `grammar.cpp` | §1.4, §1.6–1.9 |
| Regular expressions, FSMs, tokens/lexemes, keywords, buffering, lexical errors | `lexer.cpp` | `2_lexical.txt`, `examples/errors_lexical.on` |
| Recursive descent, LL(1), FIRST/FOLLOW, left recursion, left factoring, dangling else | `parser.cpp`, `grammar.cpp` | `3_syntax.txt` §3.1–3.7 |
| Operator precedence parsing, shift-reduce, LR(0)/SLR(1)/CLR(1)/LALR(1) tables | `lr.cpp` | `3b_lr_parsing.txt` §3.8–3.16 |
| Syntax errors (IF, CHOOSE, FOR, WHILE, DO-WHILE, functions) | `parser.cpp` | `examples/errors_syntax.on` |
| AST, DAG, SDD, SDT, S-/L-attributed evaluation | `ast.h`, `sdd.cpp`, `tac.cpp` | `4_semantic.txt` §4.1, §4.5–4.8, `ast.dot` |
| Symbol tables, scopes, type checking, equivalence, conversion, arguments/returns, undeclared/redeclared, overloading | `symtab.h`, `semantic.cpp` | `4_semantic.txt` §4.2–4.4, `examples/errors_semantic.on` |
| TAC for declarations, expressions, IF-ELSE, nesting, CHOOSE, FOR, WHILE, DO-WHILE, functions, arrays | `tac.cpp` | `5_intermediate_code.txt` |
| Basic blocks, CFG, DAG optimisation, folding, propagation, CSE, DCE, copy propagation, loop/global/machine-dependent optimisation, before/after comparison | `optimizer.cpp`, `loopopt.cpp`, `codegen.cpp` (peephole) | `6_optimization.txt`, `cfg.dot`, `7_target_code.txt` §7.4 |
| Instruction set, selection, cost, register allocation, temporaries in registers, DAG-based code generation, executable target code | `codegen.cpp`, `vm.cpp` | `7_target_code.txt`, `program.asm`, program run |

## 4. Testing

`tests/run_tests.ps1` compiles every example with five option sets (`default`, `-O0`, `--regs 3`, `-O0 --regs 3`, `--regs 4`). It checks that every run prints exactly the expected output, and that the four error programs are rejected with the right exit code. Running unoptimised against optimised code, and 8 registers against 3, cross-checks the optimiser and the register allocator.
