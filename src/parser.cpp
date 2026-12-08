// ============================================================================
//  OBLION Compiler - Phase 3: recursive-descent parser (implementation)
// ============================================================================
#include "parser.h"
using namespace std;

Parser::Parser(const vector<Token>& t, Diagnostics& d, bool trace)
    : toks(t), diag(d), tracing(trace) {}

Parser::TraceGuard::TraceGuard(Parser& pp, const char* name) : p(pp) {
    if (p.tracing && p.traceLines.size() < 20000)
        p.traceLines.push_back(string(p.depth * 2, ' ') + "> " + name + "   [lookahead: " +
                               p.cur().lexeme + "  line " + to_string(p.cur().line) + "]");
    p.depth++;
}
Parser::TraceGuard::~TraceGuard() { p.depth--; }

#define TRACE(name) TraceGuard _tg(*this, name)

// ---------------------------------------------------------------------------
//  helpers
// ---------------------------------------------------------------------------
bool Parser::accept(TT t) {
    if (check(t)) { pos++; return true; }
    return false;
}

Token Parser::expect(TT t, const string& context) {
    if (check(t)) return toks[pos++];
    fail("expected " + tokenDesc(t) + " " + context + ", but found " +
         (cur().type == TT::END_OF_FILE ? "end of file" : "'" + cur().lexeme + "'"));
}

void Parser::fail(const string& msg) {
    errorCount++;
    diag.error("syntax", cur().line, cur().col, msg);
    if (errorCount > 30) {
        diag.error("syntax", cur().line, cur().col, "too many syntax errors, parsing stopped");
        pos = toks.size() - 1;
    }
    throw SyntaxError{};
}

bool Parser::isTypeToken(TT t) const {
    return t == TT::KW_NUM || t == TT::KW_REAL || t == TT::KW_LETTER || t == TT::KW_TEXT || t == TT::KW_FLAG;
}

bool Parser::isStmtStart(TT t) const {
    return isTypeToken(t) || t == TT::ID || t == TT::KW_IF || t == TT::KW_CHOOSE || t == TT::KW_FOR ||
           t == TT::KW_WHILE || t == TT::KW_DO || t == TT::KW_GIVE || t == TT::KW_STOP ||
           t == TT::KW_SKIP || t == TT::KW_SHOW || t == TT::KW_ASK || t == TT::LBRACE;
}

BaseType Parser::tokenToType(TT t) const {
    switch (t) {
        case TT::KW_NUM: return BaseType::Num;
        case TT::KW_REAL: return BaseType::Real;
        case TT::KW_LETTER: return BaseType::Letter;
        case TT::KW_TEXT: return BaseType::Text;
        case TT::KW_FLAG: return BaseType::Flag;
        default: return BaseType::Void;
    }
}

// panic mode: skip to a synchronising token
void Parser::syncStatement() {
    while (!check(TT::END_OF_FILE)) {
        if (accept(TT::SEMI)) return;
        if (check(TT::RBRACE) || check(TT::KW_OPTION) || check(TT::KW_OTHERWISE)) return;
        if (isStmtStart(cur().type) && cur().type != TT::ID) return;
        pos++;
    }
}

void Parser::syncGlobal() {
    while (!check(TT::END_OF_FILE)) {
        if (check(TT::KW_FUNC) || check(TT::KW_MAIN) || isTypeToken(cur().type)) return;
        pos++;
    }
}

// ---------------------------------------------------------------------------
//  program -> OBLION id { global_list MAIN block }
// ---------------------------------------------------------------------------
NodePtr Parser::parseProgram() {
    TRACE("program");
    auto prog = makeNode(NK::Program, cur().line, cur().col);
    try {
        expect(TT::KW_OBLION, "at the start of the program (programs begin with 'OBLION <name> {')");
        prog->name = expect(TT::ID, "after OBLION (program name)").lexeme;
        expect(TT::LBRACE, "after the program name");
    } catch (SyntaxError&) {
        syncGlobal();
    }
    while (!check(TT::KW_MAIN) && !check(TT::END_OF_FILE) && !check(TT::RBRACE)) {
        try {
            prog->kids.push_back(globalItem());
        } catch (SyntaxError&) {
            if (cur().type != TT::END_OF_FILE) pos++;
            syncGlobal();
        }
    }
    try {
        auto mainTok = expect(TT::KW_MAIN, "(every program needs a MAIN block)");
        auto mainFn = makeNode(NK::FuncDecl, mainTok.line, mainTok.col);
        mainFn->name = "MAIN";
        mainFn->type = Type(BaseType::Void);
        mainFn->a = block();
        prog->kids.push_back(mainFn);
        expect(TT::RBRACE, "to close the OBLION program block");
        if (!check(TT::END_OF_FILE)) fail("unexpected '" + cur().lexeme + "' after end of program");
    } catch (SyntaxError&) {
    }
    return prog;
}

// global_item -> var_decl | func_decl
NodePtr Parser::globalItem() {
    TRACE("global_item");
    if (check(TT::KW_FUNC)) return funcDecl();
    if (isTypeToken(cur().type)) return varDecl();
    fail("expected a global declaration, FUNC definition or MAIN, but found '" + cur().lexeme + "'");
}

// func_decl -> FUNC ret_type id ( param_opt ) block
NodePtr Parser::funcDecl() {
    TRACE("func_decl");
    auto fn = makeNode(NK::FuncDecl, cur().line, cur().col);
    expect(TT::KW_FUNC, "");
    if (check(TT::KW_VOID)) { pos++; fn->type = Type(BaseType::Void); }
    else if (isTypeToken(cur().type)) { fn->type = Type(tokenToType(cur().type)); pos++; }
    else fail("expected a return type (NUM, REAL, LETTER, TEXT, FLAG or VOID) after FUNC");
    Token nameTok = expect(TT::ID, "for the function name");
    fn->name = nameTok.lexeme; fn->line = nameTok.line; fn->col = nameTok.col;
    expect(TT::LPAREN, "after the function name");
    if (!check(TT::RPAREN)) {
        do {
            TRACE("param");
            if (!isTypeToken(cur().type)) fail("expected a parameter type, found '" + cur().lexeme + "'");
            auto p = makeNode(NK::Param, cur().line, cur().col);
            BaseType bt = tokenToType(cur().type); pos++;
            Token pn = expect(TT::ID, "for the parameter name");
            p->name = pn.lexeme; p->line = pn.line; p->col = pn.col;
            p->type = Type(bt);
            if (accept(TT::LBRACKET)) {               // array parameter (passed by reference)
                expect(TT::RBRACKET, "in array parameter");
                p->type = Type(bt, true, 0);
            }
            fn->kids.push_back(p);
        } while (accept(TT::COMMA));
    }
    expect(TT::RPAREN, "to close the parameter list");
    fn->a = block();
    return fn;
}

// var_decl -> type declarator_list ;        (L-attributed: declarator.inh = type)
NodePtr Parser::varDecl(bool requireSemi) {
    TRACE("var_decl");
    auto ds = makeNode(NK::DeclStmt, cur().line, cur().col);
    BaseType bt = tokenToType(cur().type);
    ds->type = Type(bt);
    pos++;
    lattr.push_back("line " + to_string(ds->line) + ": D -> T L ;   T.type = " + typeName(bt) +
                    "   =>  L.inh = T.type = " + typeName(bt));
    ds->kids.push_back(declarator(bt));
    while (accept(TT::COMMA)) {
        lattr.push_back("           L -> L1 , id   L1.inh = L.inh = " + typeName(bt));
        ds->kids.push_back(declarator(bt));
    }
    if (requireSemi) expect(TT::SEMI, "after the declaration");
    return ds;
}

// declarator -> id | id = expr | id [ num_lit ] | id [ num_lit ] = { expr_list }
NodePtr Parser::declarator(BaseType inh) {
    TRACE("declarator");
    Token id = expect(TT::ID, "in declaration");
    auto v = makeNode(NK::VarDecl, id.line, id.col);
    v->name = id.lexeme;
    v->type = Type(inh);
    if (accept(TT::LBRACKET)) {
        Token sz = expect(TT::NUM_LIT, "as the array size");
        if (sz.value.i <= 0) diag.error("syntax", sz.line, sz.col, "array size must be positive");
        v->type = Type(inh, true, (int)max<long long>(1, sz.value.i));
        expect(TT::RBRACKET, "after the array size");
        if (accept(TT::ASSIGN)) {
            expect(TT::LBRACE, "to start the array initializer list");
            v->isArrayInit = true;
            if (!check(TT::RBRACE)) {
                do { v->kids.push_back(expr()); } while (accept(TT::COMMA));
            }
            expect(TT::RBRACE, "to close the array initializer list");
        }
    } else if (accept(TT::ASSIGN)) {
        v->kids.push_back(expr());
    }
    lattr.push_back("           id = " + v->name + "   addType(" + v->name + ", " +
                    (v->type.isArray ? "array(" + to_string(v->type.size) + ", " + typeName(inh) + ")"
                                     : typeName(inh)) + ")");
    return v;
}

// block -> { stmt_list }
NodePtr Parser::block() {
    TRACE("block");
    auto b = makeNode(NK::Block, cur().line, cur().col);
    expect(TT::LBRACE, "to open a block");
    while (!check(TT::RBRACE) && !check(TT::END_OF_FILE)) {
        size_t before = pos;
        try {
            b->kids.push_back(statement());
        } catch (SyntaxError&) {
            syncStatement();
            if (pos == before && !check(TT::RBRACE)) pos++;   // guarantee progress
        }
    }
    expect(TT::RBRACE, "to close the block");
    return b;
}

// ---------------------------------------------------------------------------
//  Statements
// ---------------------------------------------------------------------------
NodePtr Parser::statement() {
    TRACE("stmt");
    TT t = cur().type;
    if (isTypeToken(t)) return varDecl();
    switch (t) {
        case TT::ID: return idStatement();
        case TT::KW_IF: return ifStmt();
        case TT::KW_CHOOSE: return switchStmt();
        case TT::KW_WHILE: return whileStmt();
        case TT::KW_DO: return doStmt();
        case TT::KW_FOR: return forStmt();
        case TT::KW_GIVE: return returnStmt();
        case TT::KW_SHOW: return showStmt();
        case TT::KW_ASK: return askStmt();
        case TT::LBRACE: return block();
        case TT::KW_STOP: {
            auto n = makeNode(NK::Break, cur().line, cur().col); pos++;
            expect(TT::SEMI, "after STOP"); return n;
        }
        case TT::KW_SKIP: {
            auto n = makeNode(NK::Continue, cur().line, cur().col); pos++;
            expect(TT::SEMI, "after SKIP"); return n;
        }
        case TT::KW_ELSE: fail("ELSE without a matching IF");
        case TT::KW_FUNC: fail("functions must be declared at program level, not inside a block");
        default: break;
    }
    fail("expected a statement, but found '" + cur().lexeme + "'");
}

// stmt -> id stmt_tail     (left factored)
// stmt_tail -> ( arg_opt ) ; | asg_op expr ; | [ expr ] asg_op expr ; | ++ ; | -- ;
NodePtr Parser::idStatement() {
    TRACE("id_stmt");
    Token id = toks[pos];
    if (peekTok().type == TT::LPAREN) {
        pos++;
        auto call = makeNode(NK::Call, id.line, id.col);
        call->name = id.lexeme;
        expect(TT::LPAREN, "");
        call->kids = argList(TT::RPAREN);
        expect(TT::RPAREN, "to close the argument list");
        expect(TT::SEMI, "after the function call");
        auto cs = makeNode(NK::CallStmt, id.line, id.col);
        cs->a = call;
        return cs;
    }
    NodePtr target = lvalue();
    auto st = assignmentTail(target);
    expect(TT::SEMI, "after the assignment");
    return st;
}

NodePtr Parser::assignmentTail(NodePtr target) {
    TRACE("assign_tail");
    auto as = makeNode(NK::Assign, cur().line, cur().col);
    as->a = target;
    TT t = cur().type;
    if (t == TT::INC || t == TT::DEC) {                     // x++  ==>  x += 1
        pos++;
        as->op = (t == TT::INC) ? "+=" : "-=";
        auto one = makeNode(NK::IntLit, as->line, as->col);
        one->value = Value::num(1);
        as->b = one;
        return as;
    }
    if (t == TT::ASSIGN || t == TT::PLUS_ASSIGN || t == TT::MINUS_ASSIGN || t == TT::STAR_ASSIGN ||
        t == TT::SLASH_ASSIGN || t == TT::PERCENT_ASSIGN) {
        as->op = cur().lexeme;
        pos++;
        as->b = expr();
        return as;
    }
    if (t == TT::EQ) fail("found '==' where an assignment was expected (did you mean '='?)");
    fail("expected an assignment operator (=, +=, -=, *=, /=, %=, ++, --) after '" + target->name +
         "', but found '" + cur().lexeme + "'");
}

NodePtr Parser::lvalue() {
    TRACE("lvalue");
    Token id = expect(TT::ID, "(a variable)");
    if (accept(TT::LBRACKET)) {
        auto ar = makeNode(NK::ArrayRef, id.line, id.col);
        ar->name = id.lexeme;
        ar->a = expr();
        expect(TT::RBRACKET, "after the array index");
        return ar;
    }
    auto v = makeNode(NK::VarRef, id.line, id.col);
    v->name = id.lexeme;
    return v;
}

// if_stmt -> IF ( expr ) stmt if_tail ;  if_tail -> ELSE stmt | eps
// Dangling-else: the parser greedily binds ELSE to the nearest unmatched IF.
NodePtr Parser::ifStmt() {
    TRACE("if_stmt");
    auto n = makeNode(NK::If, cur().line, cur().col);
    expect(TT::KW_IF, "");
    expect(TT::LPAREN, "after IF");
    n->a = expr();
    expect(TT::RPAREN, "after the IF condition");
    n->b = statement();
    if (accept(TT::KW_ELSE)) n->c = statement();
    return n;
}

// switch_stmt -> CHOOSE ( expr ) { case_list default_opt }
NodePtr Parser::switchStmt() {
    TRACE("switch_stmt");
    auto sw = makeNode(NK::Switch, cur().line, cur().col);
    expect(TT::KW_CHOOSE, "");
    expect(TT::LPAREN, "after CHOOSE");
    sw->a = expr();
    expect(TT::RPAREN, "after the CHOOSE selector");
    expect(TT::LBRACE, "to open the CHOOSE body");
    bool seenDefault = false;
    while (check(TT::KW_OPTION) || check(TT::KW_OTHERWISE)) {
        TRACE("case_clause");
        auto cs = makeNode(NK::Case, cur().line, cur().col);
        if (accept(TT::KW_OPTION)) {
            if (seenDefault) diag.error("syntax", cs->line, cs->col, "OPTION after OTHERWISE (OTHERWISE must be last)");
            bool neg = accept(TT::MINUS);
            if (check(TT::NUM_LIT)) { cs->value = cur().value; if (neg) cs->value.i = -cs->value.i; pos++; }
            else if (check(TT::CHAR_LIT) && !neg) { cs->value = cur().value; pos++; }
            else {                                  // local recovery: report, skip to the ':'
                errorCount++;
                diag.error("syntax", cur().line, cur().col,
                           "OPTION label must be a NUM or LETTER constant, found '" + cur().lexeme + "'");
                while (!check(TT::COLON) && !check(TT::RBRACE) && !check(TT::KW_OPTION) && !check(TT::END_OF_FILE)) pos++;
            }
        } else {
            pos++;
            if (seenDefault) diag.error("syntax", cs->line, cs->col, "duplicate OTHERWISE in CHOOSE");
            cs->isDefault = true;
            seenDefault = true;
        }
        expect(TT::COLON, "after the OPTION label");
        while (!check(TT::KW_OPTION) && !check(TT::KW_OTHERWISE) && !check(TT::RBRACE) &&
               !check(TT::END_OF_FILE)) {
            size_t before = pos;
            try { cs->kids.push_back(statement()); }
            catch (SyntaxError&) { syncStatement(); if (pos == before) pos++; }
        }
        sw->kids.push_back(cs);
    }
    if (!check(TT::RBRACE)) fail("expected OPTION, OTHERWISE or '}' in CHOOSE, found '" + cur().lexeme + "'");
    expect(TT::RBRACE, "to close CHOOSE");
    return sw;
}

// while_stmt -> WHILE ( expr ) stmt
NodePtr Parser::whileStmt() {
    TRACE("while_stmt");
    auto n = makeNode(NK::While, cur().line, cur().col);
    expect(TT::KW_WHILE, "");
    expect(TT::LPAREN, "after WHILE");
    n->a = expr();
    expect(TT::RPAREN, "after the WHILE condition");
    n->b = statement();
    return n;
}

// do_stmt -> DO stmt WHILE ( expr ) ;
NodePtr Parser::doStmt() {
    TRACE("do_stmt");
    auto n = makeNode(NK::DoWhile, cur().line, cur().col);
    expect(TT::KW_DO, "");
    n->a = statement();
    expect(TT::KW_WHILE, "after the DO body");
    expect(TT::LPAREN, "after WHILE");
    n->b = expr();
    expect(TT::RPAREN, "after the DO-WHILE condition");
    expect(TT::SEMI, "after DO-WHILE");
    return n;
}

// for_stmt -> FOR ( for_init ; expr ; for_update ) stmt
NodePtr Parser::forStmt() {
    TRACE("for_stmt");
    auto n = makeNode(NK::For, cur().line, cur().col);
    expect(TT::KW_FOR, "");
    expect(TT::LPAREN, "after FOR");
    n->a = forInit();
    expect(TT::SEMI, "after the FOR initialisation");
    n->b = expr();
    expect(TT::SEMI, "after the FOR condition");
    n->c = forUpdate();
    expect(TT::RPAREN, "to close the FOR header");
    n->d = statement();
    return n;
}

// for_init -> type id = expr | id asg_tail | eps
NodePtr Parser::forInit() {
    TRACE("for_init");
    if (check(TT::SEMI)) return nullptr;
    if (isTypeToken(cur().type)) return varDecl(false);
    return assignmentTail(lvalue());
}

// for_update -> id asg_tail | eps
NodePtr Parser::forUpdate() {
    TRACE("for_update");
    if (check(TT::RPAREN)) return nullptr;
    return assignmentTail(lvalue());
}

// return_stmt -> GIVE expr ; | GIVE ;
NodePtr Parser::returnStmt() {
    TRACE("return_stmt");
    auto n = makeNode(NK::Return, cur().line, cur().col);
    expect(TT::KW_GIVE, "");
    if (!check(TT::SEMI)) n->a = expr();
    expect(TT::SEMI, "after GIVE");
    return n;
}

// io_stmt -> SHOW ( arg_list ) ;
NodePtr Parser::showStmt() {
    TRACE("show_stmt");
    auto n = makeNode(NK::Show, cur().line, cur().col);
    expect(TT::KW_SHOW, "");
    expect(TT::LPAREN, "after SHOW");
    if (check(TT::RPAREN)) fail("SHOW needs at least one value to display");
    n->kids = argList(TT::RPAREN);
    expect(TT::RPAREN, "to close SHOW");
    expect(TT::SEMI, "after SHOW(...)");
    return n;
}

// io_stmt -> ASK ( lvalue_list ) ;
NodePtr Parser::askStmt() {
    TRACE("ask_stmt");
    auto n = makeNode(NK::Ask, cur().line, cur().col);
    expect(TT::KW_ASK, "");
    expect(TT::LPAREN, "after ASK");
    do { n->kids.push_back(lvalue()); } while (accept(TT::COMMA));
    expect(TT::RPAREN, "to close ASK");
    expect(TT::SEMI, "after ASK(...)");
    return n;
}

vector<NodePtr> Parser::argList(TT closer) {
    TRACE("arg_list");
    vector<NodePtr> args;
    if (check(closer)) return args;
    do { args.push_back(expr()); } while (accept(TT::COMMA));
    return args;
}

// ---------------------------------------------------------------------------
//  Expressions - one function per precedence level (lowest first)
// ---------------------------------------------------------------------------
static NodePtr bin(const Token& op, NodePtr l, NodePtr r) {
    auto n = makeNode(NK::Binary, op.line, op.col);
    n->op = (op.type == TT::KW_AND) ? "AND" : (op.type == TT::KW_OR) ? "OR" : op.lexeme;
    n->a = l; n->b = r;
    return n;
}

NodePtr Parser::expr() { TRACE("expr"); return orExpr(); }

// or_expr -> or_expr OR and_expr | and_expr        (left associative)
NodePtr Parser::orExpr() {
    TRACE("or_expr");
    NodePtr l = andExpr();
    while (check(TT::KW_OR)) { Token op = toks[pos++]; l = bin(op, l, andExpr()); }
    return l;
}

NodePtr Parser::andExpr() {
    TRACE("and_expr");
    NodePtr l = eqExpr();
    while (check(TT::KW_AND)) { Token op = toks[pos++]; l = bin(op, l, eqExpr()); }
    return l;
}

NodePtr Parser::eqExpr() {
    TRACE("eq_expr");
    NodePtr l = relExpr();
    while (check(TT::EQ) || check(TT::NE)) { Token op = toks[pos++]; l = bin(op, l, relExpr()); }
    return l;
}

// rel_expr -> add_expr rel_tail ; rel_tail -> relop add_expr | eps   (non-associative)
NodePtr Parser::relExpr() {
    TRACE("rel_expr");
    NodePtr l = addExpr();
    auto isRel = [&]() { return check(TT::LT) || check(TT::LE) || check(TT::GT) || check(TT::GE); };
    if (isRel()) {
        Token op = toks[pos++];
        l = bin(op, l, addExpr());
        if (isRel()) fail("relational operators are non-associative: 'a < b < c' is not allowed, use AND");
    }
    return l;
}

NodePtr Parser::addExpr() {
    TRACE("add_expr");
    NodePtr l = mulExpr();
    while (check(TT::PLUS) || check(TT::MINUS)) { Token op = toks[pos++]; l = bin(op, l, mulExpr()); }
    return l;
}

NodePtr Parser::mulExpr() {
    TRACE("mul_expr");
    NodePtr l = unary();
    while (check(TT::STAR) || check(TT::SLASH) || check(TT::PERCENT)) {
        Token op = toks[pos++];
        l = bin(op, l, unary());
    }
    return l;
}

// unary -> - unary | NOT unary | primary          (right associative)
NodePtr Parser::unary() {
    TRACE("unary");
    if (check(TT::MINUS) || check(TT::KW_NOT) || check(TT::PLUS)) {
        Token op = toks[pos++];
        NodePtr operand = unary();
        if (op.type == TT::PLUS) return operand;
        auto n = makeNode(NK::Unary, op.line, op.col);
        n->op = (op.type == TT::KW_NOT) ? "NOT" : "-";
        n->a = operand;
        return n;
    }
    return primary();
}

// primary -> literal | id | id [ expr ] | id ( arg_opt ) | ( expr ) | type ( expr )
NodePtr Parser::primary() {
    TRACE("primary");
    const Token& t = cur();
    switch (t.type) {
        case TT::NUM_LIT: case TT::REAL_LIT: case TT::CHAR_LIT: case TT::STR_LIT:
        case TT::KW_TRUE: case TT::KW_FALSE: {
            NK k = t.type == TT::NUM_LIT ? NK::IntLit : t.type == TT::REAL_LIT ? NK::RealLit
                 : t.type == TT::CHAR_LIT ? NK::CharLit : t.type == TT::STR_LIT ? NK::StrLit : NK::BoolLit;
            auto n = makeNode(k, t.line, t.col);
            n->value = t.value;
            pos++;
            return n;
        }
        case TT::ID: {
            Token id = toks[pos++];
            if (accept(TT::LPAREN)) {
                auto call = makeNode(NK::Call, id.line, id.col);
                call->name = id.lexeme;
                call->kids = argList(TT::RPAREN);
                expect(TT::RPAREN, "to close the argument list");
                return call;
            }
            if (accept(TT::LBRACKET)) {
                auto ar = makeNode(NK::ArrayRef, id.line, id.col);
                ar->name = id.lexeme;
                ar->a = expr();
                expect(TT::RBRACKET, "after the array index");
                return ar;
            }
            auto v = makeNode(NK::VarRef, id.line, id.col);
            v->name = id.lexeme;
            return v;
        }
        case TT::LPAREN: {
            pos++;
            NodePtr e = expr();
            expect(TT::RPAREN, "to close the parenthesised expression");
            return e;
        }
        case TT::KW_NUM: case TT::KW_REAL: case TT::KW_LETTER: case TT::KW_TEXT: case TT::KW_FLAG: {
            auto c = makeNode(NK::Cast, t.line, t.col);       // explicit type conversion
            c->type = Type(tokenToType(t.type));
            pos++;
            expect(TT::LPAREN, "after the type name in a type conversion");
            c->a = expr();
            expect(TT::RPAREN, "to close the type conversion");
            return c;
        }
        default:
            fail("expected an expression, but found " +
                 (t.type == TT::END_OF_FILE ? string("end of file") : "'" + t.lexeme + "'"));
    }
}
