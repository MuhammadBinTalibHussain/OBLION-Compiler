// ============================================================================
//  OBLION Compiler - Phase 4 demonstrations: syntax-directed definitions (SDD),
//  translation schemes (SDT), S-attributed and L-attributed evaluation,
//  AST and DAG construction for expressions.
// ============================================================================
#pragma once
#include "ast.h"
#include "token.h"
using namespace std;

void printSDDTables(ostream& os);
void sAttributedDemo(ostream& os, const NodePtr& program);
void lAttributedDemo(ostream& os, const NodePtr& program, const vector<string>& declLog);
void expressionDAGDemo(ostream& os, const NodePtr& program);
// collect "interesting" expressions (>= minOps operators) from the program
vector<NodePtr> collectExpressions(const NodePtr& program, int minOps);
string exprToString(const NodePtr& e);
