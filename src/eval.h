// ============================================================================
//  OBLION Compiler - operation semantics shared by the optimizer (constant
//  folding) and the virtual machine, so both always agree.
// ============================================================================
#pragma once
#include "tac.h"
using namespace std;

inline long long wrap32(long long v) { return (long long)(int32_t)(uint32_t)(uint64_t)v; }

// convert v to type 'to'
inline Value convertValue(const Value& v, BaseType to) {
    switch (to) {
        case BaseType::Num:
            if (v.t == BaseType::Real) return Value::num(wrap32((long long)v.r));
            if (v.t == BaseType::Text) return Value::num(0);
            return Value::num(v.i);
        case BaseType::Real: return Value::real(v.asReal());
        case BaseType::Letter: return Value::letter((char)v.asInt());
        case BaseType::Flag: return Value::flag(v.truthy());
        case BaseType::Text: return Value::text(v.str());
        default: return v;
    }
}

inline int compareValues(const Value& a, const Value& b) {
    if (a.t == BaseType::Text || b.t == BaseType::Text) return a.s < b.s ? -1 : (a.s > b.s ? 1 : 0);
    if (a.t == BaseType::Real || b.t == BaseType::Real) {
        double x = a.asReal(), y = b.asReal();
        return x < y ? -1 : (x > y ? 1 : 0);
    }
    return a.i < b.i ? -1 : (a.i > b.i ? 1 : 0);
}

inline bool relHolds(Op rel, int cmp) {
    switch (rel) {
        case Op::Lt: return cmp < 0;
        case Op::Le: return cmp <= 0;
        case Op::Gt: return cmp > 0;
        case Op::Ge: return cmp >= 0;
        case Op::Eq: return cmp == 0;
        default: return cmp != 0;
    }
}

// evaluate a binary operation; returns false if it cannot be evaluated (e.g. x / 0)
inline bool evalBinary(Op op, const Value& a, const Value& b, Value& out, string* err = nullptr) {
    if (isRelOp(op)) { out = Value::flag(relHolds(op, compareValues(a, b))); return true; }
    if (op == Op::Concat) { out = Value::text(a.str() + b.str()); return true; }
    bool real = a.t == BaseType::Real || b.t == BaseType::Real;
    if (real) {
        double x = a.asReal(), y = b.asReal();
        switch (op) {
            case Op::Add: out = Value::real(x + y); return true;
            case Op::Sub: out = Value::real(x - y); return true;
            case Op::Mul: out = Value::real(x * y); return true;
            case Op::Div:
                if (y == 0.0) { if (err) *err = "division by zero"; return false; }
                out = Value::real(x / y); return true;
            default: if (err) *err = "invalid REAL operation"; return false;
        }
    }
    long long x = a.i, y = b.i;
    switch (op) {
        case Op::Add: out = Value::num(wrap32(x + y)); return true;
        case Op::Sub: out = Value::num(wrap32(x - y)); return true;
        case Op::Mul: out = Value::num(wrap32(x * y)); return true;
        case Op::Div:
            if (y == 0) { if (err) *err = "division by zero"; return false; }
            out = Value::num(wrap32(x / y)); return true;
        case Op::Mod:
            if (y == 0) { if (err) *err = "modulo by zero"; return false; }
            out = Value::num(x % y); return true;
        default: if (err) *err = "invalid operation"; return false;
    }
}

inline bool evalUnary(Op op, const Value& a, BaseType resType, Value& out) {
    switch (op) {
        case Op::Neg: out = a.t == BaseType::Real ? Value::real(-a.r) : Value::num(wrap32(-a.i)); return true;
        case Op::Not: out = Value::flag(!a.truthy()); return true;
        case Op::Conv: out = convertValue(a, resType); return true;
        default: return false;
    }
}
