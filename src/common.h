// ============================================================================
//  OBLION Compiler - common definitions shared by every phase
// ============================================================================
#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <functional>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>
using namespace std;

// ---------------------------------------------------------------------------
//  Data types of the OBLION language
// ---------------------------------------------------------------------------
enum class BaseType { Num, Real, Letter, Text, Flag, Void, Error };

inline string typeName(BaseType t) {
    switch (t) {
        case BaseType::Num:    return "NUM";
        case BaseType::Real:   return "REAL";
        case BaseType::Letter: return "LETTER";
        case BaseType::Text:   return "TEXT";
        case BaseType::Flag:   return "FLAG";
        case BaseType::Void:   return "VOID";
        default:               return "<error>";
    }
}

// storage width in bytes (used for array offsets and activation-record layout)
inline int typeWidth(BaseType t) {
    switch (t) {
        case BaseType::Num:    return 4;
        case BaseType::Real:   return 8;
        case BaseType::Letter: return 1;
        case BaseType::Flag:   return 1;
        case BaseType::Text:   return 8;   // pointer to string storage
        default:               return 0;
    }
}

struct Type {
    BaseType base = BaseType::Void;
    bool isArray = false;
    int size = 0;          // number of elements for arrays (0 = unsized parameter)
    Type() = default;
    Type(BaseType b) : base(b) {}
    Type(BaseType b, bool arr, int n) : base(b), isArray(arr), size(n) {}
    bool isError() const { return base == BaseType::Error; }
    bool isNumeric() const {
        return !isArray && (base == BaseType::Num || base == BaseType::Real || base == BaseType::Letter);
    }
    string str() const {
        if (!isArray) return typeName(base);
        return typeName(base) + "[" + (size > 0 ? to_string(size) : "") + "]";
    }
    int width() const { return isArray ? typeWidth(base) * max(size, 1) : typeWidth(base); }
    // structural equivalence for arrays, name equivalence for scalars
    bool operator==(const Type& o) const {
        if (base != o.base || isArray != o.isArray) return false;
        if (isArray && size && o.size) return size == o.size;
        return true;
    }
    bool operator!=(const Type& o) const { return !(*this == o); }
};

// ---------------------------------------------------------------------------
//  Runtime / constant value (used by constant folding, TAC constants and VM)
// ---------------------------------------------------------------------------
struct Value {
    BaseType t = BaseType::Void;
    long long i = 0;      // NUM, LETTER (char code), FLAG (0/1)
    double r = 0.0;       // REAL
    string s;        // TEXT
    bool isRef = false;   // reference to an array (frame id + address)
    int frame = -1, addr = 0;
    int bound = 0, width = 1;   // array size in bytes and element width (references only)

    static Value num(long long v) { Value x; x.t = BaseType::Num; x.i = v; return x; }
    static Value real(double v) { Value x; x.t = BaseType::Real; x.r = v; return x; }
    static Value letter(char c) { Value x; x.t = BaseType::Letter; x.i = (unsigned char)c; return x; }
    static Value flag(bool b) { Value x; x.t = BaseType::Flag; x.i = b ? 1 : 0; return x; }
    static Value text(const string& s) { Value x; x.t = BaseType::Text; x.s = s; return x; }
    static Value ref(int frame, int addr) {
        Value x; x.isRef = true; x.frame = frame; x.addr = addr; return x;
    }
    static Value defaultOf(BaseType b) {
        switch (b) {
            case BaseType::Num: return num(0);
            case BaseType::Real: return real(0.0);
            case BaseType::Letter: return letter('\0');
            case BaseType::Flag: return flag(false);
            case BaseType::Text: return text("");
            default: return Value();
        }
    }
    double asReal() const { return t == BaseType::Real ? r : (double)i; }
    long long asInt() const { return t == BaseType::Real ? (long long)r : i; }
    bool truthy() const {
        if (t == BaseType::Real) return r != 0.0;
        if (t == BaseType::Text) return !s.empty();
        return i != 0;
    }

    // human readable form used by SHOW
    string str() const {
        if (isRef) return "&[" + to_string(frame) + ":" + to_string(addr) + "]";
        switch (t) {
            case BaseType::Num: return to_string(i);
            case BaseType::Real: {
                ostringstream o; o << setprecision(10) << r;
                string s2 = o.str();
                if (s2.find_first_of(".eEn") == string::npos) s2 += ".0";
                return s2;
            }
            case BaseType::Letter: return string(1, (char)i);
            case BaseType::Flag: return i ? "TRUE" : "FALSE";
            case BaseType::Text: return s;
            default: return "<void>";
        }
    }
    // source-like literal form used in listings (TAC, assembly)
    string literal() const {
        switch (t) {
            case BaseType::Text: {
                string o = "\"";
                for (char c : s) {
                    if (c == '\n') o += "\\n"; else if (c == '\t') o += "\\t";
                    else if (c == '"') o += "\\\""; else if (c == '\\') o += "\\\\";
                    else o += c;
                }
                return o + "\"";
            }
            case BaseType::Letter: {
                if (i == '\n') return "'\\n'";
                if (i == '\t') return "'\\t'";
                if (i == 0) return "'\\0'";
                return string("'") + (char)i + "'";
            }
            default: return str();
        }
    }
    bool sameAs(const Value& o) const {
        if (t != o.t || isRef != o.isRef) return false;
        if (t == BaseType::Real) return r == o.r;
        if (t == BaseType::Text) return s == o.s;
        return i == o.i;
    }
};

// ---------------------------------------------------------------------------
//  Diagnostics (errors / warnings collected by each phase)
// ---------------------------------------------------------------------------
struct Diagnostic {
    string phase;
    int line = 0, col = 0;
    string msg;
    bool warning = false;
};

class Diagnostics {
public:
    vector<Diagnostic> list;
    void error(const string& phase, int line, int col, const string& msg) {
        list.push_back({phase, line, col, msg, false});
    }
    void warn(const string& phase, int line, int col, const string& msg) {
        list.push_back({phase, line, col, msg, true});
    }
    int errors(const string& phase = "") const {
        int n = 0;
        for (auto& d : list) if (!d.warning && (phase.empty() || d.phase == phase)) n++;
        return n;
    }
    int warnings(const string& phase = "") const {
        int n = 0;
        for (auto& d : list) if (d.warning && (phase.empty() || d.phase == phase)) n++;
        return n;
    }
    void print(ostream& os, const string& phase = "") const {
        for (auto& d : list) {
            if (!phase.empty() && d.phase != phase) continue;
            os << "  [" << d.phase << (d.warning ? " warning" : " error") << "] line "
               << d.line << ", col " << d.col << ": " << d.msg << "\n";
        }
    }
};

// ---------------------------------------------------------------------------
//  Small text helpers for the phase reports
// ---------------------------------------------------------------------------
inline string padRight(const string& s, size_t n) {
    return s.size() >= n ? s : s + string(n - s.size(), ' ');
}
inline string padLeft(const string& s, size_t n) {
    return s.size() >= n ? s : string(n - s.size(), ' ') + s;
}
inline string banner(const string& title) {
    string line(78, '=');
    return line + "\n  " + title + "\n" + line + "\n";
}
inline string subBanner(const string& title) {
    return "\n--- " + title + " " + string(title.size() < 70 ? 72 - title.size() : 2, '-') + "\n";
}

// Simple fixed-width table printer
class TextTable {
public:
    explicit TextTable(vector<string> headers) : head(move(headers)) {}
    void add(vector<string> row) { rows.push_back(move(row)); }
    void print(ostream& os) const {
        vector<size_t> w(head.size(), 0);
        for (size_t i = 0; i < head.size(); i++) w[i] = head[i].size();
        for (auto& r : rows)
            for (size_t i = 0; i < r.size() && i < w.size(); i++) w[i] = max(w[i], r[i].size());
        auto sep = [&]() {
            os << "+";
            for (auto x : w) os << string(x + 2, '-') << "+";
            os << "\n";
        };
        auto line = [&](const vector<string>& r) {
            os << "|";
            for (size_t i = 0; i < w.size(); i++)
                os << " " << padRight(i < r.size() ? r[i] : "", w[i]) << " |";
            os << "\n";
        };
        sep(); line(head); sep();
        for (auto& r : rows) line(r);
        sep();
    }
    size_t size() const { return rows.size(); }
private:
    vector<string> head;
    vector<vector<string>> rows;
};
