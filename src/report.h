// ============================================================================
//  OBLION Compiler - compilation context and phase report writers
// ============================================================================
#pragma once
#include "codegen.h"
#include "grammar.h"
#include "lexer.h"
#include "parser.h"
#include "semantic.h"
#include "sdd.h"
#include "tac.h"
#include "vm.h"
using namespace std;

struct Options {
    string source;
    string outDir;
    string grammarFile;
    string inputFile;
    string show;           // phase report to echo on the console
    int regs = 8;
    bool optimize = true;
    bool run = true;
    bool quiet = false;
    bool trace = false;
};

struct Context {
    Options opt;
    string sourceText;
    string programFile;     // base name of the source file
    Diagnostics diag;

    // phase 2
    vector<Token> tokens;
    int bufferReloads = 0;
    // phase 3
    NodePtr ast;
    vector<string> rdTrace, declLog;
    string grammarText, grammarSource;
    Grammar grammar;             // natural OBLION grammar
    Grammar llGrammar;           // after left-recursion removal and left factoring
    vector<string> leftRecLog, factorLog;
    LL1Table ll1;
    bool ll1Accepted = false; int ll1Steps = 0; string ll1Error;
    vector<string> ll1Trace;
    bool grammarLoaded = false;
    // phase 4
    unique_ptr<SymbolTable> syms;
    unique_ptr<SemanticAnalyzer> sema;
    // phase 5-7
    IRProgram ir, optIR;
    vector<string> sdtLog;
    unique_ptr<Optimizer> optimizer;
    MProgram asmUnopt, asmBeforePeep, asmFinal;
    unique_ptr<CodeGenerator> codegen;
    Peephole peephole;
    long long unoptSteps = -1, unoptCycles = -1;
};

// terminal/lexeme pairs of the token stream (without EOF)
vector<pair<string, string>> terminalStream(const vector<Token>& toks);

void writePhase1(Context& c, ostream& os);
void writePhase2(Context& c, ostream& os);
void writePhase3(Context& c, ostream& os);
void writePhase3LR(Context& c, ostream& os);
void writePhase4(Context& c, ostream& os);
void writePhase5(Context& c, ostream& os);
void writePhase6(Context& c, ostream& os);
void writePhase7(Context& c, ostream& os);

extern const char* EMBEDDED_OBLION_GRAMMAR;
