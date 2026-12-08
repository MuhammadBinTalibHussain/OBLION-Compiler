// ============================================================================
//  OBLION Compiler - driver
//  usage: oblionc <file.on> [options]      (oblionc --help)
// ============================================================================
#include <filesystem>
#include <fstream>
#include "report.h"
using namespace std;

namespace fs = filesystem;

static void usage() {
    cout <<
        "OBLION Compiler 1.0\n"
        "usage: oblionc <source.on> [options]\n\n"
        "options:\n"
        "  -o <dir>          directory for the phase reports (default: out/<source name>)\n"
        "  -O0               disable machine-independent optimisation\n"
        "  --regs <n>        number of ORVM registers, 3..16 (default 8)\n"
        "  --input <file>    take ASK input from a file instead of the keyboard\n"
        "  --no-run          compile only, do not execute the program\n"
        "  --show <phase>    also print a phase report on the console: 1 2 3 3b 4 5 6 7 asm\n"
        "  --grammar <file>  grammar file for the grammar analysis (default grammar/oblion.bnf)\n"
        "  --quiet           print only the program output\n"
        "  --help            this text\n";
}

static bool readFile(const string& path, string& out) {
    ifstream f(path, ios::binary);
    if (!f) return false;
    stringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

static string findGrammar(const string& exe, const string& explicitPath, string& text) {
    vector<fs::path> candidates;
    if (!explicitPath.empty()) candidates.push_back(explicitPath);
    fs::path exeDir = fs::path(exe).parent_path();
    candidates.push_back(exeDir / "grammar" / "oblion.bnf");
    candidates.push_back(exeDir / ".." / "grammar" / "oblion.bnf");
    candidates.push_back(fs::path("grammar") / "oblion.bnf");
    for (auto& p : candidates) {
        error_code ec;
        if (fs::exists(p, ec) && readFile(p.string(), text)) return p.lexically_normal().string();
    }
    text = EMBEDDED_OBLION_GRAMMAR;
    return "built-in copy of grammar/oblion.bnf";
}

static void writeReport(const fs::path& dir, const string& name, const function<void(ostream&)>& fn) {
    ofstream f(dir / name, ios::binary);
    fn(f);
}

int main(int argc, char** argv) {
    Context c;
    Options& o = c.opt;
    for (int i = 1; i < argc; i++) {
        string a = argv[i];
        auto need = [&](const char* what) -> string {
            if (i + 1 >= argc) { cerr << "oblionc: " << a << " needs " << what << "\n"; exit(3); }
            return argv[++i];
        };
        if (a == "--help" || a == "-h") { usage(); return 0; }
        else if (a == "-o") o.outDir = need("a directory");
        else if (a == "-O0") o.optimize = false;
        else if (a == "-O" || a == "-O1" || a == "-O2") o.optimize = true;
        else if (a == "--regs") o.regs = max(3, min(16, atoi(need("a number").c_str())));
        else if (a == "--input") o.inputFile = need("a file");
        else if (a == "--no-run") o.run = false;
        else if (a == "--show") o.show = need("a phase");
        else if (a == "--grammar") o.grammarFile = need("a file");
        else if (a == "--quiet" || a == "-q") o.quiet = true;
        else if (!a.empty() && a[0] == '-') { cerr << "oblionc: unknown option " << a << "\n"; usage(); return 3; }
        else o.source = a;
    }
    if (o.source.empty()) { usage(); return 3; }
    if (!readFile(o.source, c.sourceText)) { cerr << "oblionc: cannot open '" << o.source << "'\n"; return 3; }
    c.programFile = fs::path(o.source).stem().string();
    fs::path outDir = o.outDir.empty() ? fs::path("out") / c.programFile : fs::path(o.outDir);
    error_code ec;
    fs::create_directories(outDir, ec);

    ostream& con = cout;
    ostringstream nullStream;
    ostream& log = o.quiet ? static_cast<ostream&>(nullStream) : con;
    log << "OBLION Compiler 1.0  -  compiling " << o.source << "\n";

    // ---------------- grammar (phase 1) ----------------
    c.grammarSource = findGrammar(argv[0], o.grammarFile, c.grammarText);
    {
        string err;
        c.grammar = Grammar::parse(c.grammarText, err);
        c.grammarLoaded = err.empty() && !c.grammar.prods.empty();
        if (!err.empty()) log << "  warning: grammar file: " << err << "\n";
    }
    if (c.grammarLoaded) {
        vector<string> why;
        log << "  [1] Language & grammar : " << c.grammar.prods.size() << " BNF productions, "
            << c.grammar.chomsky(why) << "\n";
        // program-independent grammar analysis: transformations, FIRST/FOLLOW, LL(1) table
        Grammar g1 = c.grammar.eliminateLeftRecursion(c.leftRecLog);
        c.llGrammar = g1.leftFactor(c.factorLog);
        c.llGrammar.computeFirstFollow();
        c.ll1.build(c.llGrammar);
    }

    // ---------------- phase 2: lexical analysis ----------------
    Lexer lexer(c.sourceText, c.diag);
    c.tokens = lexer.tokenize();
    c.bufferReloads = lexer.bufferReloads();
    log << "  [2] Lexical analysis   : " << c.tokens.size() - 1 << " tokens, " << c.diag.errors("lexical") << " error(s)\n";

    auto finishWithErrors = [&](const string& phase) {
        writeReport(outDir, "1_language_and_grammar.txt", [&](ostream& f) { writePhase1(c, f); });
        writeReport(outDir, "2_lexical.txt", [&](ostream& f) { writePhase2(c, f); });
        if (c.ast) writeReport(outDir, "3_syntax.txt", [&](ostream& f) { writePhase3(c, f); });
        cerr << "\n" << c.diag.errors() << " error(s) found during " << phase << ":\n";
        c.diag.print(cerr);
        cerr << "compilation stopped.  Reports in " << outDir.string() << "\n";
        writeReport(outDir, "0_errors.txt", [&](ostream& f) { c.diag.print(f); });
        return 1;
    };
    if (c.diag.errors("lexical")) return finishWithErrors("lexical analysis");

    // ---------------- phase 3: syntax analysis ----------------
    Parser parser(c.tokens, c.diag, true);
    c.ast = parser.parseProgram();
    c.rdTrace = parser.trace();
    c.declLog = parser.lattrLog();
    string llRes = "n/a", lalrRes = "n/a";
    if (c.grammarLoaded) {                  // the table-driven LL(1) parser checks the same token stream
        vector<string> in;
        for (auto& t : terminalStream(c.tokens)) in.push_back(t.first);
        c.ll1Accepted = c.ll1.parse(in, c.ll1Trace, 200000, c.ll1Error, c.ll1Steps);
        llRes = c.ll1Accepted ? "accepted" : "rejected";
    }
    if (c.diag.errors("syntax")) {
        log << "  [3] Syntax analysis    : " << c.diag.errors("syntax") << " error(s)  (LL(1) parser: " << llRes
            << (c.ll1Accepted ? "" : " - " + c.ll1Error) << ")\n";
        return finishWithErrors("syntax analysis");
    }
    if (c.grammarLoaded) {
        LRParser lalr;
        lalr.build(c.grammar, LRKind::LALR1);
        vector<string> tr;
        string e;
        int steps;
        lalrRes = lalr.parse(terminalStream(c.tokens), tr, 0, e, steps) ? "accepted" : "rejected";
    }
    log << "  [3] Syntax analysis    : OK   recursive descent: accepted, LL(1): " << llRes << ", LALR(1): " << lalrRes << "\n";

    // ---------------- phase 4: semantic analysis ----------------
    c.syms = make_unique<SymbolTable>();
    c.sema = make_unique<SemanticAnalyzer>(c.diag, *c.syms);
    c.sema->analyze(c.ast);
    if (c.diag.errors("semantic")) {
        log << "  [4] Semantic analysis  : " << c.diag.errors("semantic") << " error(s)\n";
        writeReport(outDir, "4_semantic.txt", [&](ostream& f) { writePhase4(c, f); });
        return finishWithErrors("semantic analysis");
    }
    log << "  [4] Semantic analysis  : OK   " << c.syms->all.size() << " symbols, " << c.diag.warnings() << " warning(s)\n";

    // ---------------- phase 5: intermediate code ----------------
    TACGenerator tg;
    c.ir = tg.generate(c.ast, *c.syms, c.sema->frameSize);
    c.sdtLog = tg.sdtLog;
    log << "  [5] Intermediate code  : " << c.ir.instrCount() << " three-address instructions\n";

    // ---------------- phase 6: optimisation ----------------
    c.optIR = c.ir;
    if (o.optimize) {
        c.optimizer = make_unique<Optimizer>(c.optIR);
        c.optimizer->run();
        int a = c.ir.instrCount(), b = c.optIR.instrCount();
        log << "  [6] Optimization       : " << a << " -> " << b << " instructions (-" << (a ? 100 * (a - b) / a : 0) << "%)\n";
    } else {
        log << "  [6] Optimization       : disabled (-O0)\n";
    }

    // ---------------- phase 7: target code ----------------
    {
        CodeGenerator raw(c.ir, o.regs);
        c.asmUnopt = raw.generate();
    }
    c.codegen = make_unique<CodeGenerator>(c.optIR, o.regs);
    c.asmBeforePeep = c.codegen->generate();
    c.asmFinal = c.asmBeforePeep;
    c.peephole.run(c.asmFinal);
    log << "  [7] Target code        : " << c.asmFinal.size() << " ORVM instructions, cost " << c.asmFinal.cost()
        << "  (without optimisation: " << c.asmUnopt.size() << " / " << c.asmUnopt.cost() << ")\n";

    // dynamic cost of the unoptimised program (only when it needs no input)
    bool usesInput = false;
    for (auto& f : c.ir.funcs) for (auto& q : f.code) if (q.op == Op::Read) usesInput = true;
    if (!usesInput && o.run) {
        istringstream noInput;
        ostringstream sink;
        VM vm(c.asmUnopt, noInput, sink);
        vm.stepLimit = 20000000;
        if (vm.run()) { c.unoptSteps = vm.steps; c.unoptCycles = vm.cycles; }
    }

    // ---------------- reports ----------------
    writeReport(outDir, "1_language_and_grammar.txt", [&](ostream& f) { writePhase1(c, f); });
    writeReport(outDir, "2_lexical.txt", [&](ostream& f) { writePhase2(c, f); });
    writeReport(outDir, "3_syntax.txt", [&](ostream& f) { writePhase3(c, f); });
    writeReport(outDir, "3_rd_trace.txt", [&](ostream& f) { for (auto& l : c.rdTrace) f << l << "\n"; });
    writeReport(outDir, "3_ll1_trace.txt", [&](ostream& f) {
        f << padRight("stack (top at right)", 48) << "| " << padRight("input", 34) << "| action\n";
        for (auto& l : c.ll1Trace) f << l << "\n";
    });
    writeReport(outDir, "3b_lr_parsing.txt", [&](ostream& f) { writePhase3LR(c, f); });
    writeReport(outDir, "4_semantic.txt", [&](ostream& f) { writePhase4(c, f); });
    writeReport(outDir, "ast.dot", [&](ostream& f) { printDot(f, c.ast); });
    writeReport(outDir, "5_intermediate_code.txt", [&](ostream& f) { writePhase5(c, f); });
    writeReport(outDir, "6_optimization.txt", [&](ostream& f) { writePhase6(c, f); });
    writeReport(outDir, "cfg.dot", [&](ostream& f) {
        f << "digraph CFG {\n";
        for (auto& fn : c.optIR.funcs) { CFG g; g.build(fn.code); g.printDot(f, fn.code, fn.name); }
        f << "}\n";
    });
    writeReport(outDir, "7_target_code.txt", [&](ostream& f) { writePhase7(c, f); });
    writeReport(outDir, "program.asm", [&](ostream& f) { c.asmFinal.print(f); });
    if (c.diag.warnings()) {
        log << "  warnings:\n";
        if (!o.quiet) c.diag.print(con);
    }
    log << "  Phase reports written to " << outDir.string() << "\n";

    if (!o.show.empty()) {
        const string& s = o.show;
        if (s == "1") writePhase1(c, con);
        else if (s == "2") writePhase2(c, con);
        else if (s == "3") writePhase3(c, con);
        else if (s == "3b") writePhase3LR(c, con);
        else if (s == "4") writePhase4(c, con);
        else if (s == "5") writePhase5(c, con);
        else if (s == "6") writePhase6(c, con);
        else if (s == "7") writePhase7(c, con);
        else if (s == "asm") c.asmFinal.print(con);
    }

    // ---------------- run ----------------
    if (!o.run) return 0;
    ifstream inputFile;
    istream* in = &cin;
    if (!o.inputFile.empty()) {
        inputFile.open(o.inputFile);
        if (!inputFile) { cerr << "oblionc: cannot open input file '" << o.inputFile << "'\n"; return 3; }
        in = &inputFile;
    }
    log << "\n=============================== program output ===============================\n";
    log.flush();
    VM vm(c.asmFinal, *in, con);
    bool ok = vm.run();
    con.flush();
    if (!ok) {
        con << endl;
        cerr << "*** runtime error: " << vm.error << endl;
        return 2;
    }
    log << "==============================================================================\n";
    log << "  ORVM executed " << vm.steps << " instructions, " << vm.cycles << " cycles, max call depth " << vm.maxDepth;
    if (c.unoptCycles > 0) log << "   (unoptimized build: " << c.unoptSteps << " instructions, " << c.unoptCycles << " cycles)";
    log << "\n";
    return 0;
}
