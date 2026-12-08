// ============================================================================
//  OBLION Compiler - phase reports 1-3 (language/grammar, lexical, syntax)
// ============================================================================
#include "report.h"
using namespace std;

// copy of grammar/oblion.bnf, used when the file cannot be found next to the compiler
const char* EMBEDDED_OBLION_GRAMMAR = R"BNF(
program         -> OBLION id { global_list main_block }
global_list     -> global_list global_item | eps
global_item     -> var_decl | func_decl
main_block      -> MAIN block
func_decl       -> FUNC ret_type id ( param_opt ) block
ret_type        -> type | VOID
type            -> NUM | REAL | LETTER | TEXT | FLAG
param_opt       -> param_list | eps
param_list      -> param_list , param | param
param           -> type id | type id [ ]
var_decl        -> type declarator_list ;
declarator_list -> declarator_list , declarator | declarator
declarator      -> id | id = expr | id [ num_lit ] | id [ num_lit ] = { expr_list }
block           -> { stmt_list }
stmt_list       -> stmt_list stmt | eps
stmt            -> var_decl
                 | id ( arg_opt ) ;
                 | id asg_op expr ;
                 | id [ expr ] asg_op expr ;
                 | id ++ ;
                 | id -- ;
                 | if_stmt
                 | switch_stmt
                 | while_stmt
                 | do_stmt
                 | for_stmt
                 | GIVE expr ;
                 | GIVE ;
                 | STOP ;
                 | SKIP ;
                 | SHOW ( expr_list ) ;
                 | ASK ( lvalue_list ) ;
                 | block
asg_op          -> = | += | -= | *= | /= | %=
if_stmt         -> IF ( expr ) stmt | IF ( expr ) stmt ELSE stmt
switch_stmt     -> CHOOSE ( expr ) { case_list default_opt }
case_list       -> case_list case_clause | eps
case_clause     -> OPTION case_label : stmt_list
case_label      -> num_lit | char_lit | - num_lit
default_opt     -> OTHERWISE : stmt_list | eps
while_stmt      -> WHILE ( expr ) stmt
do_stmt         -> DO stmt WHILE ( expr ) ;
for_stmt        -> FOR ( for_init ; expr ; for_update ) stmt
for_init        -> type declarator_list | id asg_op expr | id [ expr ] asg_op expr | id ++ | id -- | eps
for_update      -> id asg_op expr | id [ expr ] asg_op expr | id ++ | id -- | eps
lvalue_list     -> lvalue_list , lvalue | lvalue
lvalue          -> id | id [ expr ]
arg_opt         -> expr_list | eps
expr_list       -> expr_list , expr | expr
expr            -> expr OR and_expr | and_expr
and_expr        -> and_expr AND eq_expr | eq_expr
eq_expr         -> eq_expr eq_op rel_expr | rel_expr
eq_op           -> == | !=
rel_expr        -> add_expr rel_op add_expr | add_expr
rel_op          -> < | <= | > | >=
add_expr        -> add_expr add_op mul_expr | mul_expr
add_op          -> + | -
mul_expr        -> mul_expr mul_op unary | unary
mul_op          -> * | / | %
unary           -> - unary | + unary | NOT unary | primary
primary         -> id | id [ expr ] | id ( arg_opt ) | ( expr ) | literal | type ( expr )
literal         -> num_lit | real_lit | char_lit | str_lit | TRUE | FALSE
)BNF";

vector<pair<string, string>> terminalStream(const vector<Token>& toks) {
    vector<pair<string, string>> v;
    for (auto& t : toks) if (t.type != TT::END_OF_FILE) v.push_back({terminalName(t.type), t.lexeme});
    return v;
}

// ---------------------------------------------------------------------------
//  PHASE 1 - language specification and grammar design
// ---------------------------------------------------------------------------
void writePhase1(Context& c, ostream& os) {
    os << banner("PHASE 1 : LANGUAGE SPECIFICATION AND GRAMMAR DESIGN  -  OBLION");
    os << "\n  Language name : OBLION   (source files: *.on)\n"
          "  Paradigm      : imperative, statically typed, block structured, case-sensitive\n"
          "  Program shape : OBLION <name> { <global declarations and FUNC definitions>  MAIN { ... } }\n";

    os << subBanner("1.1 Keywords / reserved words");
    TextTable kw({"keyword", "meaning", "keyword", "meaning"});
    vector<pair<string, string>> k = {
        {"OBLION", "program header"}, {"MAIN", "entry block"}, {"FUNC", "function definition"}, {"GIVE", "return"},
        {"NUM", "integer type"}, {"REAL", "floating type"}, {"LETTER", "character type"}, {"TEXT", "string type"},
        {"FLAG", "boolean type"}, {"VOID", "no value"}, {"TRUE", "FLAG literal"}, {"FALSE", "FLAG literal"},
        {"IF", "conditional"}, {"ELSE", "alternative"}, {"CHOOSE", "switch"}, {"OPTION", "case label"},
        {"OTHERWISE", "default case"}, {"STOP", "break"}, {"SKIP", "continue"}, {"FOR", "counted loop"},
        {"WHILE", "pre-test loop"}, {"DO", "post-test loop"}, {"AND", "logical and (&&)"}, {"OR", "logical or (||)"},
        {"NOT", "logical not (!)"}, {"SHOW", "output"}, {"ASK", "input"}, {"", ""}};
    for (size_t i = 0; i + 1 < k.size(); i += 2) kw.add({k[i].first, k[i].second, k[i + 1].first, k[i + 1].second});
    kw.print(os);

    os << subBanner("1.2 Identifiers and naming conventions");
    os << "  * regular definition:  id -> (letter | _) (letter | digit | _)*      maximum length 31\n"
          "  * case-sensitive: 'total' and 'Total' are different; keywords are UPPER-CASE and reserved\n"
          "  * convention: variables and functions in camelCase (sumArray), constants in UPPER case (PI)\n"
          "  * a name must be declared before use; it may not be redeclared in the same scope\n";

    os << subBanner("1.3 Data types");
    TextTable dt({"type", "meaning", "width", "literal examples", "default"});
    dt.add({"NUM", "32-bit signed integer", "4", "0  42  2147483647", "0"});
    dt.add({"REAL", "double-precision float", "8", "3.14  2.5e-3  1e6", "0.0"});
    dt.add({"LETTER", "single character", "1", "'A'  '\\n'  '\\''", "'\\0'"});
    dt.add({"TEXT", "character string", "8 (ref)", "\"hello\\n\"", "\"\""});
    dt.add({"FLAG", "boolean", "1", "TRUE  FALSE", "FALSE"});
    dt.add({"T name[n]", "1-D array of n elements", "n*width", "NUM a[3] = {1, 2, 3};", "all default"});
    dt.print(os);
    os << "  implicit (widening) conversions: LETTER -> NUM -> REAL, LETTER -> TEXT\n"
          "  explicit conversions use the type name as a function: NUM(3.9) = 3, REAL(5), LETTER(65), TEXT(x), FLAG(n)\n";

    os << subBanner("1.4 Operators, precedence and associativity (highest first)");
    TextTable op({"level", "operators", "kind", "associativity"});
    op.add({"1", "( )  [ ]  f(...)  T(...)", "grouping, index, call, conversion", "left"});
    op.add({"2", "-  +  NOT  !", "unary", "right"});
    op.add({"3", "*  /  %", "multiplicative", "left"});
    op.add({"4", "+  -", "additive (+ also concatenates TEXT)", "left"});
    op.add({"5", "<  <=  >  >=", "relational", "non-associative"});
    op.add({"6", "==  !=", "equality", "left"});
    op.add({"7", "AND  &&", "logical and (short-circuit)", "left"});
    op.add({"8", "OR  ||", "logical or (short-circuit)", "left"});
    op.add({"9", "=  +=  -=  *=  /=  %=  ++  --", "assignment (statement level)", "right"});
    op.print(os);
    os << "  Precedence is encoded in the grammar by one non-terminal per level\n"
          "  (expr > and_expr > eq_expr > rel_expr > add_expr > mul_expr > unary > primary);\n"
          "  left associativity comes from left-recursive rules such as add_expr -> add_expr add_op mul_expr,\n"
          "  non-associativity of relational operators from rel_expr -> add_expr rel_op add_expr | add_expr.\n";

    os << subBanner("1.5 Statements, comments and delimiters");
    os << "  declaration   NUM a = 5, b;   REAL r = 2.5;   NUM v[5] = {1, 2, 3};\n"
          "  assignment    x = e;   x += e;   a[i] = e;   i++;   i--;\n"
          "  conditional   IF (cond) stmt   |   IF (cond) stmt ELSE stmt      (nested IF / ELSE IF allowed)\n"
          "  selection     CHOOSE (e) { OPTION 1: ... STOP;  OPTION 'A': ...  OTHERWISE: ... }\n"
          "  loops         FOR (NUM i = 0; i < n; i++) stmt    WHILE (cond) stmt    DO stmt WHILE (cond);\n"
          "  jumps         STOP;  (break)      SKIP;  (continue)      GIVE e;  (return)\n"
          "  functions     FUNC NUM add(NUM a, NUM b) { GIVE a + b; }     arrays parameters: NUM v[] (by reference)\n"
          "  input/output  ASK(x, a[i]);      SHOW(\"x = \", x);   (SHOW prints its arguments and a newline)\n"
          "  comments      // to end of line          /* multi-line */\n"
          "  delimiters    ;  ,  :  ( )  { }  [ ]\n";

    os << subBanner("1.6 Grammar in BNF (" + c.grammarSource + ")");
    if (c.grammarLoaded) {
        c.grammar.print(os);
        os << "\n  " << c.grammar.prods.size() << " productions, " << c.grammar.nonterms.size() << " non-terminals, "
           << c.grammar.terms.size() << " terminals, start symbol '" << c.grammar.start << "'\n";
        os << subBanner("1.7 Chomsky classification");
        vector<string> why;
        string cls = c.grammar.chomsky(why);
        os << "  Classification: " << cls << "\n";
        for (auto& w : why) os << "  " << w << "\n";
        os << "  The lexical level (tokens) is regular (Type 3): every token class is described by a regular\n"
              "  expression and recognised by a finite automaton (see Phase 2).\n"
              "  The language is a deterministic context-free language: the grammar is LALR(1) once the single\n"
              "  dangling-else conflict is resolved (Phase 3).  Context-sensitive rules such as 'declare before\n"
              "  use' and type compatibility are NOT expressed in the grammar; they are checked by the semantic\n"
              "  analyser (Phase 4).\n";
    } else {
        os << "  (grammar file could not be loaded)\n";
    }

    os << subBanner("1.8 Ambiguities and how they are resolved");
    os << "  (1) Expressions.  The naive grammar  E -> E + E | E * E | ( E ) | id  is ambiguous ('a + b * c' has two\n"
          "      parse trees).  OBLION's grammar is stratified by precedence level (1.4), which removes the ambiguity.\n"
          "      Phase 3 also shows the ambiguous grammar's LR conflicts and their resolution by precedence and\n"
          "      associativity declarations (the YACC approach).\n"
          "  (2) Dangling else.  'IF (a) IF (b) s1; ELSE s2;' could attach ELSE to either IF.  Rule: ELSE belongs to\n"
          "      the NEAREST unmatched IF.  LL(1): the table entry M[if_stmt', ELSE] chooses 'ELSE stmt' over eps.\n"
          "      LR: the shift/reduce conflict on ELSE is resolved in favour of SHIFT.  Recursive descent: the parser\n"
          "      greedily consumes ELSE after the inner statement.\n"
          "  (3) Chained comparisons 'a < b < c' are made a syntax error (non-associative), avoiding the\n"
          "      surprising meaning '(a < b) < c' on FLAG values.\n"
          "  (4) Statements beginning with an identifier (call, assignment, array assignment, x++) share the\n"
          "      prefix 'id'; left factoring gives  stmt -> id stmt'  so one token of lookahead suffices.\n";

    os << subBanner("1.9 Compiler architecture");
    os << R"ARCH(
     source.on
        |
        v
  +---------------------+   tokens    +-----------------------+    AST     +-------------------------+
  | 1. Lexical analyser |-----------> | 2. Syntax analyser    |----------> | 3. Semantic analyser    |
  |  lexer.cpp          |             |  parser.cpp (RD)      |            |  semantic.cpp, symtab.h |
  |  buffer pair + DFA  |             |  grammar.cpp  LL(1)   |            |  scopes, types, calls   |
  +---------------------+             |  lr.cpp LR/SLR/LALR   |            |  sdd.cpp (SDD/SDT, DAG) |
                                      +-----------------------+            +-------------------------+
                                                                                 | decorated AST
                                                                                 v
  +---------------------+  ORVM asm   +-----------------------+  opt. TAC  +-------------------------+
  | 7. Target code gen. |<----------- | 6. Code optimiser     |<---------- | 5. Intermediate code    |
  |  codegen.cpp        |             |  optimizer.cpp        |            |  tac.cpp (quadruples)   |
  |  instr. selection,  |             |  loopopt.cpp          |            |  syntax-directed        |
  |  getReg, peephole   |             |  blocks, CFG, DAG,    |            |  translation            |
  +---------------------+             |  data-flow analyses   |            +-------------------------+
        |                             +-----------------------+
        v
  +---------------------+
  |  ORVM simulator     |   vm.cpp : registers, frames, run-time stack, I/O
  +---------------------+

  Cross-cutting: Diagnostics (all phases report errors with line/column), SymbolTable (phases 4-7),
  report1.cpp / report2.cpp (one report file per phase), main.cpp (driver, command-line options).
)ARCH";
}

// ---------------------------------------------------------------------------
//  PHASE 2 - lexical analysis
// ---------------------------------------------------------------------------
void writePhase2(Context& c, ostream& os) {
    os << banner("PHASE 2 : LEXICAL ANALYSIS");
    os << subBanner("2.1 Regular definitions of the tokens");
    Lexer::printRegularDefinitions(os);
    os << subBanner("2.2 Finite state machines used for token recognition");
    Lexer::printDFA(os);
    os << subBanner("2.3 Input buffering");
    os << "  Scheme: buffer pair with sentinels.  Two halves of N = " << InputBuffer::N << " characters, each followed\n"
          "  by a '\\0' sentinel.  The forward pointer needs only ONE test per character (is it the sentinel?);\n"
          "  at a sentinel the other half is reloaded (unless it is still valid after a retract).\n"
          "  The lexer retracts (moves 'forward' back) after reading one character of lookahead, e.g. for\n"
          "  '<' vs '<=' or at the end of identifiers and numbers.\n";
    os << "  Source size: " << c.sourceText.size() << " characters, buffer half loads: " << c.bufferReloads << "\n";

    os << subBanner("2.4 Token stream (token, lexeme)");
    TextTable t({"#", "line:col", "token class", "token", "lexeme", "value"});
    int i = 0;
    map<string, int> counts;
    for (auto& tk : c.tokens) {
        counts[tokenClass(tk.type)]++;
        if (tk.type == TT::END_OF_FILE) continue;
        string v;
        if (tk.type == TT::NUM_LIT || tk.type == TT::REAL_LIT || tk.type == TT::CHAR_LIT || tk.type == TT::STR_LIT ||
            tk.type == TT::KW_TRUE || tk.type == TT::KW_FALSE) v = typeName(tk.value.t) + " " + tk.value.literal();
        t.add({to_string(++i), to_string(tk.line) + ":" + to_string(tk.col), tokenClass(tk.type),
               terminalName(tk.type), tk.lexeme, v});
    }
    t.print(os);
    os << "\n  Token counts:";
    for (auto& kv : counts) os << "  " << kv.first << "=" << kv.second;
    os << "\n";

    os << subBanner("2.5 Identifier table (lexemes recognised as identifiers, not keywords)");
    map<string, vector<int>> ids;
    for (auto& tk : c.tokens) if (tk.type == TT::ID) ids[tk.lexeme].push_back(tk.line);
    TextTable it({"identifier", "occurrences", "lines"});
    for (auto& kv : ids) {
        string ls;
        set<int> uniq(kv.second.begin(), kv.second.end());
        for (int l : uniq) ls += (ls.empty() ? "" : ",") + to_string(l);
        if (ls.size() > 60) ls = ls.substr(0, 57) + "...";
        it.add({kv.first, to_string(kv.second.size()), ls});
    }
    it.print(os);
    os << "  Keyword recognition: an identifier lexeme is looked up in the keyword table; e.g. 'SHOW' becomes\n"
          "  the reserved token SHOW, while 'show' (lower case) would be an ordinary identifier.\n";

    os << subBanner("2.6 Lexical errors");
    if (c.diag.errors("lexical") + c.diag.warnings("lexical") == 0) os << "  none\n";
    else c.diag.print(os, "lexical");
    os << "  Handled errors: illegal characters, unterminated TEXT/LETTER literals and comments, empty or\n"
          "  multi-character LETTER literals, invalid escape sequences, malformed numbers (3. / 1e+),\n"
          "  identifiers starting with a digit (9abc), over-long identifiers, NUM literals out of range.\n"
          "  Recovery: panic mode - the offending characters are skipped and scanning continues.\n";
}

// ---------------------------------------------------------------------------
//  PHASE 3 - syntax analysis (recursive descent + LL(1))
// ---------------------------------------------------------------------------
void writePhase3(Context& c, ostream& os) {
    os << banner("PHASE 3 : SYNTAX ANALYSIS  (part 1: recursive descent, LL(1))");
    os << subBanner("3.1 Recursive-descent parser (the parser that builds the AST)");
    os << "  One procedure per non-terminal (src/parser.cpp), using the left-factored, non-left-recursive\n"
          "  grammar of 3.3; expression levels are implemented with loops  (add_expr -> mul_expr {add_op mul_expr}).\n"
          "  Result: " << (c.diag.errors("syntax") ? "SYNTAX ERRORS" : "program accepted") << ", " << c.tokens.size()
       << " tokens.\n";
    os << "  Error handling: panic-mode recovery; on an error the parser reports 'expected X but found Y',\n"
          "  skips to a synchronising token (';', '}', OPTION, a statement keyword) and continues.\n";
    if (c.diag.errors("syntax")) c.diag.print(os, "syntax");
    os << "  First lines of the recursive-descent trace (complete trace in 3_rd_trace.txt):\n";
    for (size_t i = 0; i < c.rdTrace.size() && i < 45; i++) os << "    " << c.rdTrace[i] << "\n";

    if (!c.grammarLoaded) { os << "\n  (grammar file not available - grammar analysis skipped)\n"; return; }

    os << subBanner("3.2 Left recursion elimination");
    auto lr = c.grammar.leftRecursiveNTs();
    os << "  Left-recursive non-terminals in the natural grammar: ";
    for (auto& n : lr) os << n << " ";
    os << "\n  Algorithm: order the non-terminals A1..An; for each Ai substitute every Aj (j < i) that can derive\n"
          "  Ai in leftmost position (indirect recursion), then remove immediate recursion:\n"
          "      A -> A a | b    ==>    A -> b A'    A' -> a A' | eps\n\n";
    for (auto& l : c.leftRecLog) os << "  " << l << "\n";
    {
        string err;
        Grammar demo = Grammar::parse("S -> A a | b\nA -> A c | S d | eps\n", err);
        vector<string> log;
        Grammar r = demo.eliminateLeftRecursion(log);
        os << "\n  Indirect left recursion example (textbook):\n";
        demo.print(os);
        for (auto& l : log) os << "    " << l << "\n";
        os << "  result:\n";
        r.print(os);
    }

    os << subBanner("3.3 Left factoring");
    os << "  A -> a b1 | a b2   ==>   A -> a A'    A' -> b1 | b2\n\n";
    for (auto& l : c.factorLog) os << "  " << l << "\n";
    os << "\n  Transformed grammar used by the LL(1) parser:\n";
    c.llGrammar.print(os);

    os << subBanner("3.4 FIRST and FOLLOW sets (transformed grammar)");
    c.llGrammar.printFirstFollow(os);

    os << subBanner("3.5 LL(1) parsing table");
    os << "  M[A, a] = A -> alpha   for every a in FIRST(alpha);  if alpha is nullable also for every a in FOLLOW(A).\n\n";
    c.ll1.print(os, 0);
    os << "\n  Conflicts: " << c.ll1.conflicts.size() << "\n";
    for (auto& cf : c.ll1.conflicts) os << "  " << cf << "\n";
    os << "  => the grammar is LL(1) after resolving the dangling-else entry.\n";

    os << subBanner("3.6 Table-driven LL(1) parse of the program");
    os << "  Result: " << (c.ll1Accepted ? "ACCEPTED" : "REJECTED: " + c.ll1Error) << " in " << c.ll1Steps << " steps.\n";
    os << "  " << padRight("stack (top at right)", 48) << "| " << padRight("input", 34) << "| action\n";
    for (size_t i = 0; i < c.ll1Trace.size() && i < 60; i++) os << "  " << c.ll1Trace[i] << "\n";
    if (c.ll1Trace.size() > 60) os << "  ... (full trace in 3_ll1_trace.txt)\n";

    os << subBanner("3.7 Dangling-else resolution in the recursive-descent parser");
    {
        string src = "OBLION D { MAIN { IF (x > 0) IF (y > 0) SHOW(1); ELSE SHOW(2); } }";
        Diagnostics d;
        Lexer lx(src, d);
        auto toks = lx.tokenize();
        Parser p(toks, d, false);
        auto ast = p.parseProgram();
        os << "  input: " << src << "\n  AST (ELSE attached to the inner IF):\n";
        if (!ast->kids.empty()) printTree(os, ast->kids.back()->a->kids[0], false, "    ");
    }
}

// ---------------------------------------------------------------------------
//  PHASE 3 (part 2) - bottom-up parsing: operator precedence, LR family
// ---------------------------------------------------------------------------
static vector<pair<string, string>> pickExpression(const vector<Token>& toks) {
    vector<pair<string, string>> best;
    for (size_t i = 0; i < toks.size(); i++) {
        if (toks[i].type != TT::ASSIGN) continue;
        vector<pair<string, string>> cur;
        int depth = 0;
        bool ok = true;
        size_t j = i + 1;
        for (; j < toks.size() && toks[j].type != TT::SEMI; j++) {
            TT t = toks[j].type;
            if (t == TT::ID || t == TT::NUM_LIT || t == TT::REAL_LIT) {
                if (j + 1 < toks.size() && (toks[j + 1].type == TT::LPAREN || toks[j + 1].type == TT::LBRACKET)) { ok = false; break; }
                cur.push_back({"id", toks[j].lexeme});
            } else if (t == TT::PLUS || t == TT::MINUS || t == TT::STAR || t == TT::SLASH) cur.push_back({terminalName(t), toks[j].lexeme});
            else if (t == TT::LPAREN) { depth++; cur.push_back({"(", "("}); }
            else if (t == TT::RPAREN) { if (--depth < 0) { ok = false; break; } cur.push_back({")", ")"}); }
            else { ok = false; break; }
        }
        if (!ok || depth != 0 || j >= toks.size() || cur.size() < 3 || cur.size() > 15) continue;
        // unary minus is not part of the demo grammar
        bool unary = false;
        for (size_t k = 0; k < cur.size(); k++)
            if (cur[k].first == "-" && (k == 0 || cur[k - 1].first != "id") && (k == 0 || cur[k - 1].first != ")")) unary = true;
        if (unary) continue;
        if (cur.size() > best.size()) best = cur;
    }
    if (best.empty()) best = {{"id", "a"}, {"+", "+"}, {"id", "b"}, {"*", "*"}, {"id", "c"}};
    return best;
}

static const char* EXPR_GRAMMAR = "E -> E + T | E - T | T\nT -> T * F | T / F | F\nF -> ( E ) | id\n";

void writePhase3LR(Context& c, ostream& os) {
    os << banner("PHASE 3 : SYNTAX ANALYSIS  (part 2: bottom-up / shift-reduce parsing)");
    string err;
    Grammar eg = Grammar::parse(EXPR_GRAMMAR, err);
    auto expr = pickExpression(c.tokens);
    string exprText, exprTerms;
    vector<string> exprT;
    for (auto& e : expr) { exprText += e.second + " "; exprTerms += e.first + " "; exprT.push_back(e.first); }
    os << "  Expression taken from the program for the demonstrations:  " << exprText << "\n"
       << "  as terminals:  " << exprTerms << "\n";
    os << "  Expression grammar (OBLION's additive/multiplicative levels):\n";
    eg.print(os);

    // ---------------- operator precedence ----------------
    os << subBanner("3.8 Operator-precedence parsing");
    OperatorPrecedence opp;
    if (opp.build(eg, err)) {
        opp.print(os);
        vector<string> tr;
        string e2;
        bool ok = opp.parse(exprT, tr, e2);
        os << "\n  Parse of '" << exprText << "':  " << (ok ? "ACCEPTED" : "REJECTED: " + e2) << "\n";
        os << "  " << padRight("stack", 30) << "| " << padRight("input", 34) << "| action\n";
        for (auto& l : tr) os << "  " << l << "\n";
    }

    // ---------------- LR(0) items ----------------
    os << subBanner("3.9 LR(0) items and the canonical collection");
    LRParser lr0;
    lr0.build(eg, LRKind::LR0);
    lr0.printItems(os);
    os << "\n  LR(0) parsing table (reduce in every column):\n";
    lr0.printTable(os);
    os << "  LR(0) conflicts: " << lr0.srConflicts << " shift/reduce, " << lr0.rrConflicts << " reduce/reduce\n";
    for (auto& cf : lr0.conflicts) os << "    " << cf << "\n";
    os << "  => the expression grammar is NOT LR(0); one token of lookahead is needed.\n";

    // ---------------- SLR(1) ----------------
    os << subBanner("3.10 SLR(1) table (reduce A -> alpha only on FOLLOW(A))");
    LRParser slr;
    slr.build(eg, LRKind::SLR1);
    slr.printTable(os);
    os << "  SLR(1) conflicts: " << slr.srConflicts + slr.rrConflicts << "  => the grammar is SLR(1).\n";

    // ---------------- CLR(1) ----------------
    os << subBanner("3.11 Canonical LR(1) items and CLR(1) table");
    LRParser clr;
    clr.build(eg, LRKind::CLR1);
    clr.printItems(os);
    clr.printTable(os);
    os << "  CLR(1): " << clr.states() << " states, conflicts: " << clr.srConflicts + clr.rrConflicts << "\n";

    // ---------------- LALR(1) ----------------
    os << subBanner("3.12 LALR(1) table (LR(1) states with identical cores merged)");
    LRParser lalr;
    lalr.build(eg, LRKind::LALR1);
    lalr.printTable(os);
    os << "  LALR(1): " << lalr.states() << " states (CLR(1) had " << clr.states() << "), conflicts: "
       << lalr.srConflicts + lalr.rrConflicts << "\n";

    // ---------------- shift-reduce parse with S-attributed actions ----------------
    os << subBanner("3.13 Shift-reduce parse (LALR(1)) with S-attributed semantic actions building the AST");
    {
        auto sem = [&](int p, const vector<string>& v) -> string {
            const auto& rhs = lalr.aug.prods[p].rhs;
            if (rhs.size() == 3 && rhs[0] == "(") return v[1];
            if (rhs.size() == 3) return "(" + rhs[1] + " " + v[0] + " " + v[2] + ")";
            return v[0];
        };
        vector<string> tr;
        string e2, result;
        int steps;
        bool ok = lalr.parse(expr, tr, 200, e2, steps, sem, &result);
        os << "  " << padRight("stack (state symbol state ...)", 46) << "| " << padRight("input", 30) << "| action  {E.node}\n";
        for (auto& l : tr) os << "  " << l << "\n";
        os << "  " << (ok ? "ACCEPTED" : "REJECTED: " + e2) << " in " << steps << " steps;  synthesized E.node = " << result << "\n";
    }

    // ---------------- comparison grammars ----------------
    os << subBanner("3.14 Where the LR methods differ");
    auto show = [&](const string& title, const string& text) {
        Grammar g = Grammar::parse(text, err);
        os << "  " << title << "\n";
        g.print(os);
        TextTable t({"method", "states", "shift/reduce", "reduce/reduce", "verdict"});
        for (LRKind k : {LRKind::LR0, LRKind::SLR1, LRKind::LALR1, LRKind::CLR1}) {
            LRParser p;
            p.build(g, k);
            int n = p.srConflicts + p.rrConflicts;
            t.add({lrKindName(k), to_string(p.states()), to_string(p.srConflicts), to_string(p.rrConflicts),
                   n ? "NOT " + lrKindName(k).substr(0, lrKindName(k).find(' ')) : "ok"});
        }
        t.print(os);
        os << "\n";
    };
    show("(a) S -> L = R | R ... : SLR(1) fails (FOLLOW(R) contains '='), LALR(1) succeeds", "S -> L = R | R\nL -> * R | id\nR -> L\n");
    show("(b) merging LR(1) cores creates a reduce/reduce conflict: CLR(1) succeeds, LALR(1) fails",
         "S -> a A d | b B d | a B e | b A e\nA -> c\nB -> c\n");

    os << subBanner("3.15 Ambiguous grammars and their resolution");
    {
        Grammar amb = Grammar::parse("E -> E + E | E - E | E * E | E / E | ( E ) | id\n", err);
        os << "  (a) Ambiguous expression grammar:\n";
        amb.print(os);
        LRParser raw;
        raw.build(amb, LRKind::SLR1);
        os << "  SLR(1) without precedence information: " << raw.srConflicts << " shift/reduce conflicts\n";
        map<string, PrecInfo> prec = {{"+", {1, 'L'}}, {"-", {1, 'L'}}, {"*", {2, 'L'}}, {"/", {2, 'L'}}};
        LRParser res;
        res.build(amb, LRKind::SLR1, &prec);
        os << "  With declarations  %left + -   %left * /   (* / bind tighter) every conflict is resolved:\n";
        for (auto& cf : res.conflicts) os << "    " << cf << "\n";
        res.printTable(os);
        vector<string> tr;
        string e2, result;
        int steps;
        auto sem = [&](int p, const vector<string>& v) -> string {
            const auto& rhs = res.aug.prods[p].rhs;
            if (rhs.size() == 3 && rhs[0] == "(") return v[1];
            if (rhs.size() == 3) return "(" + rhs[1] + " " + v[0] + " " + v[2] + ")";
            return v[0];
        };
        bool ok = res.parse(expr, tr, 0, e2, steps, sem, &result);
        os << "  Parsing '" << exprText << "' with the resolved table: " << (ok ? "tree " + result : "error " + e2) << "\n\n";
    }
    {
        Grammar de = Grammar::parse("S -> IF ( C ) S | IF ( C ) S ELSE S | other\nC -> cond\n", err);
        os << "  (b) Dangling else:\n";
        de.print(os);
        LRParser p;
        p.build(de, LRKind::SLR1);
        for (auto& cf : p.conflicts) os << "    " << cf << "\n";
        vector<pair<string, string>> in;
        for (auto& s : {"IF", "(", "cond", ")", "IF", "(", "cond", ")", "other", "ELSE", "other"}) in.push_back({s, s});
        vector<string> tr;
        string e2, result;
        int steps;
        auto sem = [&](int pr, const vector<string>& v) -> string {
            const auto& rhs = p.aug.prods[pr].rhs;
            if (rhs.size() == 5) return "IF(" + v[4] + ")";
            if (rhs.size() == 7) return "IF-ELSE(" + v[4] + ", " + v[6] + ")";
            return v.empty() ? "" : v[0];
        };
        bool ok = p.parse(in, tr, 0, e2, steps, sem, &result);
        os << "  'IF (cond) IF (cond) other ELSE other'  parses as  " << (ok ? result : e2)
           << "   (ELSE matched with the inner IF)\n";
    }

    // ---------------- the full OBLION grammar ----------------
    os << subBanner("3.16 LR analysis of the complete OBLION grammar");
    if (!c.grammarLoaded) { os << "  (grammar not loaded)\n"; return; }
    TextTable t({"method", "states", "shift/reduce", "reduce/reduce", "parse of this program"});
    auto stream = terminalStream(c.tokens);
    vector<string> lalrConf;
    for (LRKind k : {LRKind::LR0, LRKind::SLR1, LRKind::LALR1, LRKind::CLR1}) {
        LRParser p;
        p.build(c.grammar, k);
        vector<string> tr;
        string e2;
        int steps = 0;
        bool ok = p.parse(stream, tr, 0, e2, steps);
        t.add({lrKindName(k), to_string(p.states()), to_string(p.srConflicts), to_string(p.rrConflicts),
               ok ? "ACCEPTED (" + to_string(steps) + " steps)" : "REJECTED: " + e2});
        if (k == LRKind::LALR1) lalrConf = p.conflicts;
    }
    t.print(os);
    os << "  LALR(1) conflicts on the OBLION grammar:\n";
    for (auto& cf : lalrConf) os << "    " << cf << "\n";
    os << "  => apart from the dangling-else conflict (resolved by SHIFT) the OBLION grammar is SLR(1), LALR(1)\n"
          "     and LR(1); LR(0) fails because of the epsilon productions (e.g. stmt_list -> eps).\n";
}
