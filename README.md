# OBLION Compiler

A complete compiler, written in C++17, for **OBLION**, a programming language designed for this project.
It implements all seven phases of compiler construction and runs the generated target code on a built-in simulator of the ORVM register machine.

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

## Build

You need a C++17 compiler. On Windows with MinGW-w64 / WinLibs g++:

```
build.bat
```

Alternatively, with CMake:

```
cmake -S . -B build -G "MinGW Makefiles"
cmake --build build
```

Or with any g++ / clang++:

```
g++ -std=c++17 -O2 -o oblionc src/*.cpp
```

## Run

```
oblionc examples\demo.on                      compile, write all phase reports, run the program
oblionc examples\calculator.on --input examples\calculator_input.txt
oblionc examples\demo.on --show 6             also print the optimisation report on the console
oblionc examples\demo.on -O0                  without machine-independent optimisation
oblionc examples\demo.on --regs 3             only 3 machine registers (forces spilling)
oblionc examples\demo.on --no-run             compile only
oblionc --help
```

The console shows a one-line summary per phase, then the program output and execution statistics.
Each phase writes a report to `out/<program>/`:

| File | Contents |
|---|---|
| `1_language_and_grammar.txt` | language specification, BNF, precedence/associativity, ambiguities, Chomsky class, architecture |
| `2_lexical.txt` | regular definitions, DFA transition tables, input buffering, token table, identifier table, lexical errors |
| `3_syntax.txt` | recursive descent, left-recursion elimination, left factoring, FIRST/FOLLOW, LL(1) table and parse, dangling else |
| `3b_lr_parsing.txt` | operator-precedence parsing, LR(0) items, SLR(1)/CLR(1)/LALR(1) tables, shift-reduce traces, ambiguous grammars |
| `3_rd_trace.txt`, `3_ll1_trace.txt` | complete recursive-descent and LL(1) parse traces |
| `4_semantic.txt` | decorated AST, symbol table and scopes, type checking/conversion, overloading, SDD/SDT, S-/L-attributed evaluation, DAGs |
| `5_intermediate_code.txt` | three-address code, quadruples, triples |
| `6_optimization.txt` | basic blocks, CFG, block DAGs, loops, every optimisation (before ⇒ after), side-by-side comparison, statistics |
| `7_target_code.txt` | instruction set, instruction selection, register allocation, peephole, assembly, cost comparison, DAG-based code generation |
| `program.asm` | final ORVM assembly |
| `ast.dot`, `cfg.dot` | Graphviz drawings (render with `dot -Tpng ast.dot -o ast.png`) |

## Examples

| Program | Shows |
|---|---|
| `examples/demo.on` | every language feature, plus functions written to exercise every optimisation |
| `examples/algorithms.on` | sorting (array by reference), binary search, recursion, primes, nested loops, CHOOSE fall-through, scopes |
| `examples/matrix.on` | matrix multiplication with 1-D arrays, many live values (register pressure) |
| `examples/calculator.on` | interactive input with `ASK` (use `calculator_input.txt` for unattended runs) |
| `examples/grades.on` | the small example from the language specification |
| `examples/errors_lexical.on` | lexical errors |
| `examples/errors_syntax.on` | syntax errors with panic-mode recovery |
| `examples/errors_semantic.on` | semantic errors (types, scopes, functions, overloading, ...) |
| `examples/errors_runtime.on` | runtime error detected by ORVM (array index out of bounds) |

## Tests

```
powershell -ExecutionPolicy Bypass -File tests\run_tests.ps1
```

The script runs each example with `default`, `-O0`, `--regs 3`, `-O0 --regs 3` and `--regs 4`, and compares every run with `tests/expected/`. It also checks that the error programs are rejected.

## Project layout

```
src/            compiler sources (one module per phase, see docs/Compiler_Design.md)
grammar/        oblion.bnf - the language grammar in BNF (read by the compiler)
examples/       OBLION programs
docs/           OBLION_Language_Specification.md, Compiler_Design.md
tests/          regression test script and expected outputs
```

## Documentation

* [OBLION Language Specification](docs/OBLION_Language_Specification.md): syntax, types, operators, statements, BNF, Chomsky classification, ambiguity resolution.
* [Compiler Design](docs/Compiler_Design.md): architecture, algorithms of each phase, and a table that maps each project requirement to the code and report that cover it.
