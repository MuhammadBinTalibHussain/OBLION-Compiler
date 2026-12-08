# OBLION Compiler

**A complete seven-phase compiler for OBLION, a programming language designed from scratch. Written in C++17, with no Lex, Flex, Yacc or Bison.**

OBLION source files (`.on`) are compiled through every classic compiler phase down to assembly for **ORVM**, a custom register machine. A built-in simulator then runs the result. Each phase writes a detailed report, so the compiler also works as a teaching tool.

> Course project by **Muhammad Bin Talib Hussain** and **Muhammad Mursaleen Mustafvi**.

```
OBLION Showcase {
    FUNC NUM factorial(NUM n) {
        IF (n <= 1) GIVE 1;
        GIVE n * factorial(n - 1);
    }
    MAIN {
        FOR (NUM i = 1; i <= 5; i++) SHOW(i, "! = ", factorial(i));
    }
}
```

## Features

- **Hand-written lexer:** two-buffer input with sentinels, table-driven DFA, panic-mode error recovery.
- **Three parsers:** recursive descent (builds the AST), plus LL(1) and LALR(1) table-driven parsers. SLR(1), CLR(1), LR(0) and operator-precedence tables are generated for the reports.
- **Semantic analysis:** scoped symbol table, type checking, implicit type conversion, function overloading, SDD / S-attributed / L-attributed evaluation.
- **Intermediate code:** three-address code as quadruples and triples, generated with a syntax-directed translation scheme (SDT).
- **Optimizer:** constant folding, constant and copy propagation, local (DAG) and global common-subexpression elimination, dead-code elimination, unreachable-code removal, loop-invariant code motion, strength reduction. Uses basic blocks, a control-flow graph and block DAGs.
- **Code generator:** instruction selection, register allocation with spilling, peephole optimization, and a cost model.
- **ORVM virtual machine:** runs the generated code and reports executed instructions and cycles.
- **Reports and diagrams:** a text report for every phase, plus Graphviz `.dot` files for the AST and CFG.

## The OBLION language

| Concept | OBLION |
|---|---|
| Program | `OBLION name { ... MAIN { ... } }` |
| Types | `NUM`, `REAL`, `LETTER`, `TEXT`, `FLAG`, `VOID` |
| Function / return | `FUNC`, `GIVE` |
| Output / input | `SHOW(...)`, `ASK(...)` |
| Conditions | `IF` / `ELSE` |
| Switch | `CHOOSE` / `OPTION` / `OTHERWISE` |
| Loops | `FOR`, `WHILE`, `DO ... WHILE` |
| Break / continue | `STOP` / `SKIP` |
| Logic | `AND`, `OR`, `NOT`, `TRUE`, `FALSE` |

Keywords are reserved, so a variable cannot be named `TEXT` or `NUM`. Declare variables as `TYPE name = value;`:

```
OBLION Hello {
    MAIN {
        TEXT name = "AIZAZ";
        SHOW(name);
    }
}
```

The full grammar is in [`grammar/oblion.bnf`](grammar/oblion.bnf).

## Compiler phases and source files

| Phase | What it does | Files in `src/` |
|---|---|---|
| 1. Language and grammar | BNF, FIRST/FOLLOW, LL(1) check | `grammar.cpp/.h`, `report1.cpp` |
| 2. Lexical analysis | tokens, DFA, input buffering | `token.h`, `lexer.cpp/.h` |
| 3. Syntax analysis | parsing, AST | `parser.cpp/.h`, `ast.h`, `lr.cpp` |
| 4. Semantic analysis | symbol table, types, SDD | `semantic.cpp/.h`, `symtab.h`, `sdd.cpp/.h` |
| 5. Intermediate code | three-address code | `tac.cpp/.h` |
| 6. Optimization | CFG, DAG, loop optimizations | `optimizer.cpp/.h`, `loopopt.cpp`, `eval.h` |
| 7. Target code | ORVM assembly, VM | `codegen.cpp/.h`, `vm.cpp/.h` |

The driver is `main.cpp`. `common.h`, `report.h` and `report2.cpp` are shared by all phases.

## Build

You need a C++17 compiler (g++ or clang++).

**Windows (MinGW-w64 / WinLibs)**
```
build.bat
```

**Any platform**
```
g++ -std=c++17 -O2 -o oblionc src/*.cpp
```

**CMake**
```
cmake -S . -B build
cmake --build build
```

## Usage

Run these from the project root folder (the one that contains `oblionc.exe`):

```
oblionc examples\demo.on                         compile, write phase reports, run the program
oblionc examples\calculator.on --input examples\calculator_input.txt
oblionc examples\demo.on --show 6                also print the optimization report on screen
oblionc examples\demo.on -O0                     turn off optimization
oblionc examples\demo.on --regs 3                use only 3 registers (forces spilling)
oblionc examples\demo.on --no-run                compile only
oblionc --help
```

On Linux or macOS use `./oblionc examples/demo.on`.

| Option | Meaning |
|---|---|
| `-o <dir>` | folder for the reports (default `out/<name>`) |
| `-O0` | disable machine-independent optimization |
| `--regs <n>` | number of ORVM registers, 3 to 16 (default 8) |
| `--input <file>` | read `ASK` input from a file |
| `--no-run` | compile only |
| `--show <phase>` | print a phase report: `1 2 3 3b 4 5 6 7 asm` |
| `--grammar <file>` | grammar file to analyze |
| `--quiet` | print only the program output |

## Output reports

Each run writes to `out/<program name>/`:

| File | Contents |
|---|---|
| `1_language_and_grammar.txt` | language specification, BNF, ambiguity, Chomsky class |
| `2_lexical.txt` | DFA tables, token table, identifier table, lexical errors |
| `3_syntax.txt`, `3b_lr_parsing.txt` | FIRST/FOLLOW, LL(1) and LR tables, parse traces |
| `3_rd_trace.txt`, `3_ll1_trace.txt` | full parser traces |
| `4_semantic.txt` | symbol table, type checking, overloading, SDD/SDT |
| `5_intermediate_code.txt` | three-address code, quadruples, triples |
| `6_optimization.txt` | CFG, DAGs, loops, every optimization before and after |
| `7_target_code.txt` | ORVM instruction set, register allocation, cost comparison |
| `program.asm` | final ORVM assembly |
| `ast.dot`, `cfg.dot` | Graphviz drawings (`dot -Tpng ast.dot -o ast.png`) |

## ORVM target machine

ORVM is a load/store register machine with 8 general registers (`R0` to `R7`), a global data area, a stack of activation records and an argument stack. Each instruction has a cost: 1 cycle for most operations, 3 for `MUL`, `CAT` and `CALL`-related work, and 5 for `DIV`/`MOD`, plus 1 for each memory, immediate or label operand. See section 7.1 and the cost comparison in 7.6 of `7_target_code.txt`.

## Examples

| Program | Shows |
|---|---|
| `examples/demo.on` | every language feature and every optimization |
| `examples/algorithms.on` | sorting, binary search, recursion, primes, scopes |
| `examples/matrix.on` | matrix multiplication, register pressure |
| `examples/calculator.on` | interactive input with `ASK` |
| `examples/grades.on` | small example from the language specification |
| `examples/errors_lexical.on` | lexical errors |
| `examples/errors_syntax.on` | syntax errors with panic-mode recovery |
| `examples/errors_semantic.on` | type, scope and function errors |
| `examples/errors_runtime.on` | runtime error (array index out of bounds) |

## Tests

```
powershell -ExecutionPolicy Bypass -File tests\run_tests.ps1
```

Runs each example with the default settings, `-O0`, and several register counts, and compares the output with `tests/expected/`.

## Project layout

```
src/        compiler source, one module per phase
grammar/    oblion.bnf, the language grammar
examples/   sample OBLION programs
docs/       language specification and compiler design notes
tests/      test script and expected outputs
out/        generated phase reports (created when you compile)
```

## Documentation

- [Compiler Design](docs/Compiler_Design.md): architecture and the algorithm of each phase
- [Language Specification](docs/ORION_Language_Specification.md): syntax, types, operators, statements

## Authors

- Muhammad Bin Talib Hussain
- Muhammad Mursaleen Mustafvi
