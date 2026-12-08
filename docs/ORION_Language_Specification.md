# OBLION Programming Language — Specification (Phase 1)

OBLION is a small, statically typed, block-structured, imperative language.
Source files use the extension **`.on`**. Keywords are UPPER-CASE and reserved; the language is case-sensitive.

## 1. Program structure

```
OBLION <ProgramName> {
    <global variable declarations>
    <FUNC definitions>
    MAIN {
        <statements>
    }
}
```

`MAIN` must be the last item. Functions may call each other in any order (all signatures are collected before checking), and recursion is allowed.

```orn
OBLION Hello {
    MAIN {
        SHOW("Hello, world!");
    }
}
```

## 2. Lexical elements

| Element | Definition |
|---|---|
| identifier | `(letter \| _)(letter \| digit \| _)*`, at most 31 characters, not a keyword |
| NUM literal | `digit+` (0 … 2147483647) |
| REAL literal | `digit+ . digit+ ((e\|E)(+\|-)? digit+)?` or `digit+ (e\|E)(+\|-)? digit+` |
| LETTER literal | `'c'` or an escape `'\n' '\t' '\0' '\\' '\'' '\"'` |
| TEXT literal | `"..."` with the same escapes, on one line |
| FLAG literal | `TRUE`, `FALSE` |
| comments | `// to end of line` and `/* multi-line */` (not nested) |
| delimiters | `;  ,  :  (  )  {  }  [  ]` |

### Keywords (reserved words)

| Keyword | Meaning | Keyword | Meaning |
|---|---|---|---|
| `OBLION` | program header | `MAIN` | entry block |
| `FUNC` | function definition | `GIVE` | return |
| `NUM` | integer type | `REAL` | floating-point type |
| `LETTER` | character type | `TEXT` | string type |
| `FLAG` | boolean type | `VOID` | no value |
| `TRUE` / `FALSE` | FLAG literals | `IF` / `ELSE` | conditional |
| `CHOOSE` | switch | `OPTION` | case label |
| `OTHERWISE` | default case | `STOP` | break |
| `SKIP` | continue | `FOR` / `WHILE` / `DO` | loops |
| `AND` / `OR` / `NOT` | logical operators (also `&&` `\|\|` `!`) | `SHOW` / `ASK` | output / input |

Naming conventions: variables and functions in camelCase (`sumArray`), constants in UPPER case (`PI`).

## 3. Data types

| Type | Meaning | Width | Default |
|---|---|---|---|
| `NUM` | 32-bit signed integer | 4 | `0` |
| `REAL` | double-precision float | 8 | `0.0` |
| `LETTER` | one character | 1 | `'\0'` |
| `TEXT` | character string | 8 (reference) | `""` |
| `FLAG` | boolean | 1 | `FALSE` |
| `T name[n]` | one-dimensional array of `n` elements of type `T` | n × width | all default |

**Conversions.** Widening conversions are implicit: `LETTER → NUM → REAL`, and `LETTER → TEXT`; in `+` with a `TEXT` operand, the other operand is converted to `TEXT`.
Narrowing needs an explicit conversion written like a function call with the type name:
`NUM(3.9)` = 3, `REAL(5)`, `LETTER(65)` = `'A'`, `TEXT(x)`, `FLAG(n)` (n ≠ 0).

**Type equivalence.** Scalars use name equivalence; arrays use structural equivalence (same element type, and same size if both sizes are known).

## 4. Declarations and assignment

```orn
NUM a = 5, b;                 // several names in one declaration (b gets 0)
REAL r = 2.5;
TEXT name = "Oblion";
NUM v[5] = {1, 2, 3};         // remaining elements are 0
a = a + 1;   a += 2;   a -= 1;   a *= 3;   a /= 2;   a %= 4;
a++;   a--;                   // statements, not expressions
v[2] = a * 2;
```

A name must be declared before it is used and cannot be declared twice in the same scope. An inner block may shadow an outer name (with a warning).

## 5. Operators — precedence and associativity (highest first)

| Level | Operators | Associativity |
|---|---|---|
| 1 | `( )` grouping, `a[i]`, `f(...)`, `T(...)` conversion | left |
| 2 | unary `-` `+` `NOT` `!` | right |
| 3 | `*` `/` `%` | left |
| 4 | `+` `-` (`+` also concatenates TEXT) | left |
| 5 | `<` `<=` `>` `>=` | non-associative |
| 6 | `==` `!=` | left |
| 7 | `AND` `&&` (short-circuit) | left |
| 8 | `OR` `\|\|` (short-circuit) | left |
| 9 | `=` `+=` `-=` `*=` `/=` `%=` `++` `--` (statements only) | right |

`%` requires NUM operands; arithmetic on NUM and REAL gives REAL; relational operators give FLAG; `AND`/`OR`/`NOT` need FLAG operands. `a < b < c` is a syntax error.

## 6. Statements

```orn
// conditional (nested IF and ELSE IF chains allowed; ELSE binds to the nearest IF)
IF (age >= 18) SHOW("adult");
IF (x > 0) { ... } ELSE IF (x < 0) { ... } ELSE { ... }

// selection: OPTION labels are NUM or LETTER constants; execution falls through until STOP
CHOOSE (day) {
    OPTION 1: SHOW("Mon"); STOP;
    OPTION 2: SHOW("Tue"); STOP;
    OTHERWISE: SHOW("other");
}

// loops
FOR (NUM i = 0; i < 10; i++) { ... }
WHILE (n > 0) { n = n / 2; }
DO { k++; } WHILE (k < 5);
STOP;     // leave the innermost loop or CHOOSE
SKIP;     // next iteration of the innermost loop

// input / output
ASK(x, v[i]);                 // reads values of the variables' types (TEXT reads a whole line)
SHOW("x = ", x, ", y = ", y); // prints all arguments, then a newline
```

Conditions of `IF`, `WHILE`, `DO-WHILE` and `FOR` must be of type FLAG.

## 7. Functions

```orn
FUNC NUM add(NUM a, NUM b) { GIVE a + b; }
FUNC REAL add(REAL a, REAL b) { GIVE a + b; }     // overloading by parameter types
FUNC VOID log(TEXT msg) { SHOW("[log] ", msg); }   // VOID: no value, GIVE; allowed
FUNC NUM sum(NUM v[], NUM n) { ... }                // array parameters are passed by reference
```

* Scalars are passed by value, arrays by reference.
* A non-VOID function must `GIVE` a value on every path. A VOID function cannot return a value or be used in an expression.
* Overload resolution picks the candidate with the lowest total conversion cost (exact match = 0, each widening step = 1). Ties are reported as ambiguous calls.

## 8. Grammar (BNF)

The complete grammar is in [`grammar/oblion.bnf`](../grammar/oblion.bnf) (126 productions, 45 non-terminals, 60 terminals). The compiler loads this file, prints it in the Phase 1 report, and analyses it in Phase 3. Main rules:

```
program      -> OBLION id { global_list main_block }
func_decl    -> FUNC ret_type id ( param_opt ) block
var_decl     -> type declarator_list ;
stmt         -> var_decl | id ( arg_opt ) ; | id asg_op expr ; | id [ expr ] asg_op expr ;
              | id ++ ; | id -- ; | if_stmt | switch_stmt | while_stmt | do_stmt | for_stmt
              | GIVE expr ; | GIVE ; | STOP ; | SKIP ; | SHOW ( expr_list ) ; | ASK ( lvalue_list ) ; | block
if_stmt      -> IF ( expr ) stmt | IF ( expr ) stmt ELSE stmt
switch_stmt  -> CHOOSE ( expr ) { case_list default_opt }
expr         -> expr OR and_expr | and_expr
and_expr     -> and_expr AND eq_expr | eq_expr
eq_expr      -> eq_expr eq_op rel_expr | rel_expr
rel_expr     -> add_expr rel_op add_expr | add_expr
add_expr     -> add_expr add_op mul_expr | mul_expr
mul_expr     -> mul_expr mul_op unary | unary
unary        -> - unary | + unary | NOT unary | primary
primary      -> id | id [ expr ] | id ( arg_opt ) | ( expr ) | literal | type ( expr )
```

### Chomsky classification

Every production has a single non-terminal on its left-hand side, so the grammar is **context-free (Type 2)**. It is **not regular (Type 3)**: it is self-embedding (`block -> { stmt_list }` with `stmt_list =>* … block …`), so it generates arbitrarily deep balanced `{ }` and `( )` pairs, which no finite automaton can recognise (pumping lemma). The token level is regular (Type 3). Context-sensitive rules (declare before use, type compatibility) are enforced by semantic analysis, not by the grammar.

### Ambiguities and their resolution

1. **Operator precedence / associativity**: the grammar uses one non-terminal per precedence level, and left recursion for left associativity. This removes the ambiguity of `E -> E + E | E * E | id`.
2. **Dangling else**: `ELSE` is matched with the nearest unmatched `IF`. In LL(1) this is the choice `if_stmt' -> ELSE stmt` over `eps` in cell `M[if_stmt', ELSE]`. In LR parsing it is the shift/reduce conflict on `ELSE`, resolved as *shift*.
3. **Chained comparisons** are made non-associative (a syntax error).
4. **Statements starting with an identifier** are left-factored into `stmt -> id stmt'`.

## 9. Example

```orn
OBLION Grades {
    FUNC TEXT grade(NUM m) {
        IF (m >= 85) GIVE "A";
        ELSE IF (m >= 70) GIVE "B";
        ELSE GIVE "C";
    }
    MAIN {
        NUM marks[3] = {91, 74, 60};
        FOR (NUM i = 0; i < 3; i++)
            SHOW("student ", i + 1, ": ", marks[i], " -> ", grade(marks[i]));
    }
}
```
