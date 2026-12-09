#include "formula.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <regex>
#include "types.h"

namespace xsy {

// ------------------------------------------------------------------ utilitaires

std::string formatNumber(double d) {
    if (std::isnan(d) || std::isinf(d)) return "#NOMBRE!";
    if (std::fabs(d - std::round(d)) < 1e-9 && std::fabs(d) < 1e15) {
        char b[32];
        std::snprintf(b, sizeof b, "%lld", (long long)std::llround(d));
        return b;
    }
    char b[64];
    std::snprintf(b, sizeof b, "%.10g", d);
    return b;
}

std::string Value::toString() const {
    switch (kind) {
        case Num: return formatNumber(num);
        case Str: return str;
        case Bool: return b ? "TRUE" : "FALSE";
        case Err: return str;
        default: return "";
    }
}

std::string columnLetters(int index) {
    std::string s;
    int n = index + 1;
    while (n > 0) { int r = (n - 1) % 26; s.insert(s.begin(), char('A' + r)); n = (n - 1) / 26; }
    return s;
}

int columnIndexFromLetters(const std::string& l) {
    if (l.empty() || l.size() > 3) return -1;
    int n = 0;
    for (char c : l) {
        if (c < 'A' || c > 'Z') return -1;
        n = n * 26 + (c - 'A' + 1);
    }
    return n - 1;
}

bool lastNumber(const std::string& s, size_t& pos, size_t& len, long long& value) {
    size_t e = s.size();
    while (e > 0 && !std::isdigit((unsigned char)s[e - 1])) --e;
    if (e == 0) return false;
    size_t b = e;
    while (b > 0 && std::isdigit((unsigned char)s[b - 1])) --b;
    if (e - b > 15) b = e - 15;
    pos = b;
    len = e - b;
    value = std::stoll(s.substr(b, len));
    return true;
}

std::string incrementLastNumber(const std::string& s, long long delta, bool* found) {
    size_t p, l;
    long long v;
    if (!lastNumber(s, p, l, v)) { if (found) *found = false; return s; }
    if (found) *found = true;
    long long nv = v + delta;
    bool neg = nv < 0;
    std::string digits = std::to_string(neg ? -nv : nv);
    if (s[p] == '0' || digits.size() < l) while (digits.size() < l) digits.insert(digits.begin(), '0');
    return s.substr(0, p) + (neg ? "-" : "") + digits + s.substr(p + l);
}

std::string formatDuration(long long ms) {
    std::string s = "T#";
    if (ms < 0) { s += "-"; ms = -ms; }
    if (ms == 0) return s + "0S";
    long long d = ms / 86400000; ms %= 86400000;
    long long h = ms / 3600000; ms %= 3600000;
    long long m = ms / 60000; ms %= 60000;
    long long sec = ms / 1000; ms %= 1000;
    if (d) s += std::to_string(d) + "D";
    if (h) s += std::to_string(h) + "H";
    if (m) s += std::to_string(m) + "M";
    if (sec) s += std::to_string(sec) + "S";
    if (ms) s += std::to_string(ms) + "MS";
    return s;
}

// ------------------------------------------------------------------ forme interne

static const char REF_OPEN = '\x01', REF_CLOSE = '\x02';

static std::string encodeRef(const CellRef& r) {
    return std::string(1, REF_OPEN) + std::to_string(r.var) + "|" + r.path + "|" + std::to_string(r.col) + "|" +
           (r.absRow ? "R" : "") + (r.absCol ? "C" : "") + REF_CLOSE;
}

static bool decodeRef(const std::string& s, size_t& i, CellRef& r) {
    if (s[i] != REF_OPEN) return false;
    size_t e = s.find(REF_CLOSE, i);
    if (e == std::string::npos) return false;
    std::string body = s.substr(i + 1, e - i - 1);
    size_t a = body.find('|'), b = body.find('|', a + 1), c = body.find('|', b + 1);
    if (a == std::string::npos || b == std::string::npos || c == std::string::npos) return false;
    r.var = std::stoull(body.substr(0, a));
    r.path = body.substr(a + 1, b - a - 1);
    r.col = std::stoi(body.substr(b + 1, c - b - 1));
    std::string f = body.substr(c + 1);
    r.absRow = f.find('R') != std::string::npos;
    r.absCol = f.find('C') != std::string::npos;
    i = e + 1;
    return true;
}

static bool isIdentChar(char c) { return std::isalnum((unsigned char)c) || c == '_' || (unsigned char)c >= 0x80; }

bool formulaToInternal(const std::string& text, const FormulaHost& host, std::string& out, std::string& err) {
    out.clear();
    size_t i = 0;
    while (i < text.size()) {
        char c = text[i];
        if (c == '"') {  // chaîne
            size_t j = i + 1;
            for (; j < text.size(); ++j) {
                if (text[j] == '"') { if (j + 1 < text.size() && text[j + 1] == '"') { ++j; continue; } break; }
            }
            out += text.substr(i, j - i + 1);
            i = j + 1;
            continue;
        }
        if (c == '{') {  // {chemin}COL
            size_t e = text.find('}', i);
            if (e == std::string::npos) { err = "'}' manquant"; return false; }
            std::string p = text.substr(i + 1, e - i - 1);
            size_t k = e + 1;
            while (k < text.size() && std::isupper((unsigned char)text[k])) ++k;
            int col = columnIndexFromLetters(text.substr(e + 1, k - e - 1));
            CellRef r;
            if (col < 0 || !host.resolvePath || !host.resolvePath(p, col, r)) { err = "référence {" + p + "} introuvable"; return false; }
            r.absRow = true;
            out += encodeRef(r);
            i = k;
            continue;
        }
        bool prevIdent = i > 0 && (isIdentChar(text[i - 1]) || text[i - 1] == '.' );
        if (!prevIdent && (c == '$' || std::isupper((unsigned char)c))) {
            size_t k = i;
            bool absC = false, absR = false;
            if (text[k] == '$') { absC = true; ++k; }
            size_t lb = k;
            while (k < text.size() && std::isupper((unsigned char)text[k])) ++k;
            std::string letters = text.substr(lb, k - lb);
            if (k < text.size() && text[k] == '$') { absR = true; ++k; }
            size_t db = k;
            while (k < text.size() && std::isdigit((unsigned char)text[k])) ++k;
            std::string digits = text.substr(db, k - db);
            bool followedIdent = k < text.size() && (isIdentChar(text[k]) || text[k] == '(');
            if (!letters.empty() && letters.size() <= 3 && !digits.empty() && !followedIdent) {
                int col = columnIndexFromLetters(letters);
                CellRef r;
                if (col < 0 || !host.resolveA1 || !host.resolveA1(std::stol(digits), col, r)) {
                    err = "référence " + letters + digits + " hors de la grille";
                    return false;
                }
                r.absRow = absR;
                r.absCol = absC;
                out += encodeRef(r);
                i = k;
                continue;
            }
            // pas une référence : copier l'identifiant entier
            size_t e2 = i + (c == '$' ? 1 : 0);
            while (e2 < text.size() && isIdentChar(text[e2])) ++e2;
            out += text.substr(i, std::max<size_t>(1, e2 - i));
            i = std::max(e2, i + 1);
            continue;
        }
        out += c;
        ++i;
    }
    return true;
}

std::string formulaToDisplay(const std::string& internal, const FormulaHost& host) {
    std::string out;
    size_t i = 0;
    while (i < internal.size()) {
        if (internal[i] == REF_OPEN) {
            CellRef r;
            if (!decodeRef(internal, i, r)) { out += "#REF!"; ++i; continue; }
            long row = host.rowNumberOf ? host.rowNumberOf(r) : 0;
            int col = host.colIndexOf ? host.colIndexOf(r) : r.col;
            if (row > 0 && col >= 0) {
                out += (r.absCol ? "$" : "") + columnLetters(col) + (r.absRow ? "$" : "") + std::to_string(row);
            } else {
                std::string p = host.pathTextOf ? host.pathTextOf(r) : std::string();
                out += p.empty() ? std::string("#REF!") : "{" + p + "}" + columnLetters(std::max(0, col));
            }
            continue;
        }
        out += internal[i++];
    }
    return out;
}

std::string formulaShift(const std::string& internal, long rowDelta, const FormulaHost& host) {
    std::string out;
    size_t i = 0;
    while (i < internal.size()) {
        if (internal[i] == REF_OPEN) {
            CellRef r;
            size_t save = i;
            if (!decodeRef(internal, i, r)) { out += internal[save]; i = save + 1; continue; }
            if (!r.absRow && rowDelta != 0) {
                long row = host.rowNumberOf ? host.rowNumberOf(r) : 0;
                CellRef nr;
                if (row > 0 && host.resolveA1 && host.resolveA1(row + rowDelta, host.colIndexOf ? host.colIndexOf(r) : r.col, nr)) {
                    nr.absRow = r.absRow;
                    nr.absCol = r.absCol;
                    nr.col = r.col;
                    r = nr;
                }
            }
            out += encodeRef(r);
            continue;
        }
        out += internal[i++];
    }
    return out;
}

std::vector<CellRef> formulaRefs(const std::string& internal) {
    std::vector<CellRef> out;
    size_t i = 0;
    while (i < internal.size()) {
        if (internal[i] == REF_OPEN) {
            CellRef r;
            if (decodeRef(internal, i, r)) { out.push_back(r); continue; }
        }
        ++i;
    }
    return out;
}

// ------------------------------------------------------------------ évaluation

namespace {

struct Tok {
    enum T { Num, Str, Ref, Ident, Op, LPar, RPar, Sep, Colon, End } t = End;
    std::string s;
    double num = 0;
    CellRef ref;
};

struct Lexer {
    std::vector<Tok> toks;
    std::string err;
    bool lex(const std::string& f) {
        bool semi = false;
        { bool inStr = false; for (char c : f) { if (c == '"') inStr = !inStr; if (!inStr && c == ';') semi = true; } }
        size_t i = 0;
        while (i < f.size()) {
            char c = f[i];
            if (std::isspace((unsigned char)c)) { ++i; continue; }
            Tok t;
            if (c == REF_OPEN) {
                if (!decodeRef(f, i, t.ref)) { err = "#REF!"; return false; }
                t.t = Tok::Ref;
                toks.push_back(t);
                continue;
            }
            if (c == '"') {
                std::string s;
                size_t j = i + 1;
                for (; j < f.size(); ++j) {
                    if (f[j] == '"') { if (j + 1 < f.size() && f[j + 1] == '"') { s += '"'; ++j; continue; } break; }
                    s += f[j];
                }
                if (j >= f.size()) { err = "guillemet non fermé"; return false; }
                t.t = Tok::Str; t.s = s; toks.push_back(t); i = j + 1; continue;
            }
            if (std::isdigit((unsigned char)c) || (c == '.' && i + 1 < f.size() && std::isdigit((unsigned char)f[i + 1]))) {
                size_t j = i;
                std::string num;
                while (j < f.size() && (std::isdigit((unsigned char)f[j]) || f[j] == '.' || (semi && f[j] == ','))) { num += f[j] == ',' ? '.' : f[j]; ++j; }
                if (j < f.size() && (f[j] == 'e' || f[j] == 'E') && j + 1 < f.size() && (std::isdigit((unsigned char)f[j + 1]) || f[j + 1] == '-' || f[j + 1] == '+')) {
                    num += f[j++]; num += f[j++];
                    while (j < f.size() && std::isdigit((unsigned char)f[j])) num += f[j++];
                }
                t.t = Tok::Num; t.num = std::strtod(num.c_str(), nullptr); toks.push_back(t); i = j; continue;
            }
            if (isIdentChar(c)) {
                size_t j = i;
                while (j < f.size() && (isIdentChar(f[j]) || f[j] == '.')) ++j;
                t.t = Tok::Ident; t.s = toUpper(f.substr(i, j - i)); toks.push_back(t); i = j; continue;
            }
            if (c == '(') { t.t = Tok::LPar; toks.push_back(t); ++i; continue; }
            if (c == ')') { t.t = Tok::RPar; toks.push_back(t); ++i; continue; }
            if (c == ';' || (c == ',' && !semi)) { t.t = Tok::Sep; toks.push_back(t); ++i; continue; }
            if (c == ':') { t.t = Tok::Colon; toks.push_back(t); ++i; continue; }
            std::string two = f.substr(i, 2);
            if (two == "<=" || two == ">=" || two == "<>") { t.t = Tok::Op; t.s = two; toks.push_back(t); i += 2; continue; }
            if (std::string("+-*/^&=<>%").find(c) != std::string::npos) { t.t = Tok::Op; t.s = std::string(1, c); toks.push_back(t); ++i; continue; }
            err = std::string("caractère inattendu '") + c + "'";
            return false;
        }
        toks.push_back(Tok{});
        return true;
    }
};

struct Node {
    enum K { Num, Str, Ref, Range, Unary, Binary, Call, Pct } k;
    double num = 0;
    std::string s;
    CellRef a, b;
    std::vector<std::unique_ptr<Node>> kids;
};
using NodeP = std::unique_ptr<Node>;

struct Parser {
    std::vector<Tok>& t;
    size_t p = 0;
    std::string err;
    explicit Parser(std::vector<Tok>& toks) : t(toks) {}
    const Tok& peek() const { return t[p]; }
    bool isOp(const char* o) const { return t[p].t == Tok::Op && t[p].s == o; }

    NodeP mk(Node::K k) { auto n = std::make_unique<Node>(); n->k = k; return n; }

    NodeP parseCompare() {
        NodeP l = parseConcat();
        while (l && t[p].t == Tok::Op && (t[p].s == "=" || t[p].s == "<>" || t[p].s == "<" || t[p].s == ">" || t[p].s == "<=" || t[p].s == ">=")) {
            std::string op = t[p++].s;
            NodeP r = parseConcat();
            if (!r) return nullptr;
            auto n = mk(Node::Binary); n->s = op; n->kids.push_back(std::move(l)); n->kids.push_back(std::move(r)); l = std::move(n);
        }
        return l;
    }
    NodeP parseConcat() {
        NodeP l = parseAdd();
        while (l && isOp("&")) {
            ++p;
            NodeP r = parseAdd();
            if (!r) return nullptr;
            auto n = mk(Node::Binary); n->s = "&"; n->kids.push_back(std::move(l)); n->kids.push_back(std::move(r)); l = std::move(n);
        }
        return l;
    }
    NodeP parseAdd() {
        NodeP l = parseMul();
        while (l && (isOp("+") || isOp("-"))) {
            std::string op = t[p++].s;
            NodeP r = parseMul();
            if (!r) return nullptr;
            auto n = mk(Node::Binary); n->s = op; n->kids.push_back(std::move(l)); n->kids.push_back(std::move(r)); l = std::move(n);
        }
        return l;
    }
    NodeP parseMul() {
        NodeP l = parsePow();
        while (l && (isOp("*") || isOp("/"))) {
            std::string op = t[p++].s;
            NodeP r = parsePow();
            if (!r) return nullptr;
            auto n = mk(Node::Binary); n->s = op; n->kids.push_back(std::move(l)); n->kids.push_back(std::move(r)); l = std::move(n);
        }
        return l;
    }
    NodeP parsePow() {
        NodeP l = parseUnary();
        while (l && isOp("^")) {
            ++p;
            NodeP r = parseUnary();
            if (!r) return nullptr;
            auto n = mk(Node::Binary); n->s = "^"; n->kids.push_back(std::move(l)); n->kids.push_back(std::move(r)); l = std::move(n);
        }
        return l;
    }
    NodeP parseUnary() {
        if (isOp("-") || isOp("+")) {
            std::string op = t[p++].s;
            NodeP x = parseUnary();
            if (!x) return nullptr;
            auto n = mk(Node::Unary); n->s = op; n->kids.push_back(std::move(x)); return n;
        }
        NodeP x = parsePrimary();
        while (x && isOp("%")) { ++p; auto n = mk(Node::Pct); n->kids.push_back(std::move(x)); x = std::move(n); }
        return x;
    }
    NodeP parsePrimary() {
        const Tok& k = t[p];
        switch (k.t) {
            case Tok::Num: { auto n = mk(Node::Num); n->num = k.num; ++p; return n; }
            case Tok::Str: { auto n = mk(Node::Str); n->s = k.s; ++p; return n; }
            case Tok::Ref: {
                CellRef a = k.ref;
                ++p;
                if (t[p].t == Tok::Colon) {
                    ++p;
                    if (t[p].t != Tok::Ref) { err = "plage invalide"; return nullptr; }
                    auto n = mk(Node::Range); n->a = a; n->b = t[p].ref; ++p; return n;
                }
                auto n = mk(Node::Ref); n->a = a; return n;
            }
            case Tok::LPar: {
                ++p;
                NodeP x = parseCompare();
                if (!x) return nullptr;
                if (t[p].t != Tok::RPar) { err = "')' attendue"; return nullptr; }
                ++p;
                return x;
            }
            case Tok::Ident: {
                std::string name = k.s;
                ++p;
                if (t[p].t != Tok::LPar) {
                    if (name == "VRAI" || name == "TRUE") { auto n = mk(Node::Num); n->k = Node::Call; n->s = "VRAI"; return n; }
                    if (name == "FAUX" || name == "FALSE") { auto n = mk(Node::Call); n->s = "FAUX"; return n; }
                    err = "nom inconnu : " + name;
                    return nullptr;
                }
                ++p;
                auto n = mk(Node::Call);
                n->s = name;
                if (t[p].t == Tok::RPar) { ++p; return n; }
                for (;;) {
                    if (t[p].t == Tok::Sep || t[p].t == Tok::RPar) { n->kids.push_back(mk(Node::Str)); n->kids.back()->k = Node::Str; n->kids.back()->s = ""; }
                    else {
                        NodeP a = parseCompare();
                        if (!a) return nullptr;
                        n->kids.push_back(std::move(a));
                    }
                    if (t[p].t == Tok::Sep) { ++p; continue; }
                    if (t[p].t == Tok::RPar) { ++p; break; }
                    err = "';' ou ')' attendu dans " + name;
                    return nullptr;
                }
                return n;
            }
            default:
                err = "expression attendue";
                return nullptr;
        }
    }
};

const char* kAliases[][2] = {
    {"CONCATENER", "CONCAT"}, {"CONCATENATE", "CONCAT"}, {"TEXT", "TEXTE"}, {"LEFT", "GAUCHE"}, {"RIGHT", "DROITE"},
    {"MID", "STXT"}, {"LEN", "NBCAR"}, {"UPPER", "MAJUSCULE"}, {"LOWER", "MINUSCULE"}, {"TRIM", "SUPPRESPACE"},
    {"SUBSTITUTE", "SUBSTITUE"}, {"REPLACE", "REMPLACER"}, {"FIND", "TROUVE"}, {"SEARCH", "CHERCHE"}, {"SUM", "SOMME"},
    {"ROUND", "ARRONDI"}, {"INT", "ENT"}, {"POWER", "PUISSANCE"}, {"IF", "SI"}, {"AND", "ET"}, {"OR", "OU"}, {"NOT", "NON"},
    {"IFERROR", "SIERREUR"}, {"ISBLANK", "ESTVIDE"}, {"ROW", "LIGNE"}, {"COLUMN", "COLONNE"}, {"INDEX", "INDICE"},
    {"IDX", "INDICE"}, {"NAME", "NOM"}, {"PATH", "CHEMIN"}, {"ARRAY", "TABLEAU"}, {"SIZE", "TAILLE"}, {"DURATION", "DUREE"},
    {"BOOL", "BOOLEEN"}, {"VALUE", "VALEUR"}, {"CNUM", "VALEUR"}, {"LAST_NUMBER", "NOMBRE_FIN"}, {"ADDR_INC", "ADR_INC"},
    {"TRUE", "VRAI"}, {"FALSE", "FAUX"}, {"REPT", "REPT"},
};

std::string canonical(const std::string& n) {
    for (auto& a : kAliases) if (n == a[0]) return a[1];
    return n;
}

struct Eval {
    const FormulaHost& h;
    const EvalContext& c;

    static bool toNum(const Value& v, double& out) {
        switch (v.kind) {
            case Value::Num: out = v.num; return true;
            case Value::Bool: out = v.b ? 1 : 0; return true;
            case Value::Empty: out = 0; return true;
            case Value::Str: {
                std::string s = trim(v.str);
                if (s.empty()) { out = 0; return true; }
                for (auto& ch : s) if (ch == ',') ch = '.';
                char* e = nullptr;
                out = std::strtod(s.c_str(), &e);
                if (*e == 0) return true;
                std::string u = toUpper(s);
                if (u == "TRUE" || u == "VRAI") { out = 1; return true; }
                if (u == "FALSE" || u == "FAUX") { out = 0; return true; }
                return false;
            }
            default: return false;
        }
    }
    static bool truthy(const Value& v) {
        double d;
        if (v.kind == Value::Str) { std::string u = toUpper(trim(v.str)); if (u == "TRUE" || u == "VRAI") return true; if (u == "FALSE" || u == "FAUX" || u.empty()) return false; }
        return toNum(v, d) && d != 0;
    }

    Value cell(const CellRef& r) const {
        if (!h.valueOf) return Value::error("#REF!");
        return h.valueOf(r);
    }

    void flatten(const Node& n, std::vector<Value>& out) {
        if (n.k == Node::Range) {
            if (!h.range) { out.push_back(Value::error("#REF!")); return; }
            for (auto& r : h.range(n.a, n.b)) out.push_back(cell(r));
        } else out.push_back(eval(n));
    }

    Value eval(const Node& n) {
        switch (n.k) {
            case Node::Num: return Value::number(n.num);
            case Node::Str: return Value::text(n.s);
            case Node::Ref: return cell(n.a);
            case Node::Range: return Value::error("#VALEUR!");
            case Node::Pct: { Value x = eval(*n.kids[0]); double d; if (x.kind == Value::Err) return x; if (!toNum(x, d)) return Value::error("#VALEUR!"); return Value::number(d / 100); }
            case Node::Unary: {
                Value x = eval(*n.kids[0]);
                if (x.kind == Value::Err) return x;
                double d;
                if (!toNum(x, d)) return Value::error("#VALEUR!");
                return Value::number(n.s == "-" ? -d : d);
            }
            case Node::Binary: {
                Value a = eval(*n.kids[0]), b = eval(*n.kids[1]);
                if (a.kind == Value::Err) return a;
                if (b.kind == Value::Err) return b;
                if (n.s == "&") return Value::text(a.toString() + b.toString());
                double x, y;
                bool nx = toNum(a, x), ny = toNum(b, y);
                if (n.s == "=" || n.s == "<>" || n.s == "<" || n.s == ">" || n.s == "<=" || n.s == ">=") {
                    int cmp;
                    if (nx && ny && a.kind != Value::Str && b.kind != Value::Str) cmp = x < y ? -1 : (x > y ? 1 : 0);
                    else if (nx && ny && !trim(a.toString()).empty() && !trim(b.toString()).empty()) cmp = x < y ? -1 : (x > y ? 1 : 0);
                    else { std::string sa = toUpper(a.toString()), sb = toUpper(b.toString()); cmp = sa < sb ? -1 : (sa > sb ? 1 : 0); }
                    bool r = n.s == "=" ? cmp == 0 : n.s == "<>" ? cmp != 0 : n.s == "<" ? cmp < 0 : n.s == ">" ? cmp > 0 : n.s == "<=" ? cmp <= 0 : cmp >= 0;
                    return Value::boolean(r);
                }
                if (!nx || !ny) return Value::error("#VALEUR!");
                if (n.s == "+") return Value::number(x + y);
                if (n.s == "-") return Value::number(x - y);
                if (n.s == "*") return Value::number(x * y);
                if (n.s == "/") return y == 0 ? Value::error("#DIV/0!") : Value::number(x / y);
                if (n.s == "^") return Value::number(std::pow(x, y));
                return Value::error("#VALEUR!");
            }
            case Node::Call: return call(n);
        }
        return Value::error("#VALEUR!");
    }

    Value arg(const Node& n, size_t i) { return i < n.kids.size() ? eval(*n.kids[i]) : Value(); }
    std::string sarg(const Node& n, size_t i) { return arg(n, i).toString(); }

    Value call(const Node& n) {
        std::string f = canonical(n.s);
        size_t argc = n.kids.size();
        auto need = [&](size_t lo, size_t hi) { return argc >= lo && argc <= hi; };
        auto numArg = [&](size_t i, double& d) -> bool { Value v = arg(n, i); return v.kind != Value::Err && toNum(v, d); };
        // arguments en erreur : propagés (sauf SI / SIERREUR / ESTVIDE)
        if (f != "SI" && f != "SIERREUR" && f != "ESTVIDE") {
            for (auto& k : n.kids) if (k->k != Node::Range) { Value v = eval(*k); if (v.kind == Value::Err) return v; }
        }
        if (f == "VRAI") return Value::boolean(true);
        if (f == "FAUX") return Value::boolean(false);
        if (f == "CONCAT") {
            std::string s;
            for (auto& k : n.kids) { std::vector<Value> vs; flatten(*k, vs); for (auto& v : vs) s += v.toString(); }
            return Value::text(s);
        }
        if (f == "SOMME" || f == "MIN" || f == "MAX") {
            std::vector<Value> vs;
            for (auto& k : n.kids) flatten(*k, vs);
            double acc = f == "SOMME" ? 0 : (f == "MIN" ? 1e308 : -1e308);
            bool any = false;
            for (auto& v : vs) {
                double d;
                if (v.kind == Value::Err) return v;
                if (v.kind == Value::Empty || (v.kind == Value::Str && trim(v.str).empty())) continue;
                if (!toNum(v, d)) continue;
                any = true;
                acc = f == "SOMME" ? acc + d : (f == "MIN" ? std::min(acc, d) : std::max(acc, d));
            }
            return Value::number(any ? acc : 0);
        }
        if (f == "TEXTE") {
            if (!need(1, 2)) return Value::error("#NB_ARG!");
            double d;
            if (!numArg(0, d)) return Value::text(sarg(n, 0));
            std::string fmt = argc > 1 ? sarg(n, 1) : "0";
            size_t sep = fmt.find_first_of(".,");
            std::string ip = fmt.substr(0, sep), dp = sep == std::string::npos ? "" : fmt.substr(sep + 1);
            int minInt = (int)std::count(ip.begin(), ip.end(), '0');
            int dec = (int)std::count_if(dp.begin(), dp.end(), [](char ch) { return ch == '0' || ch == '#'; });
            char buf[64];
            std::snprintf(buf, sizeof buf, "%.*f", dec, std::fabs(d));
            std::string s = buf;
            size_t dot = s.find('.');
            std::string intPart = s.substr(0, dot), decPart = dot == std::string::npos ? "" : s.substr(dot + 1);
            while ((int)intPart.size() < minInt) intPart.insert(intPart.begin(), '0');
            if (minInt == 0 && intPart == "0" && !decPart.empty()) intPart = "";
            std::string r = (d < 0 ? "-" : "") + intPart + (decPart.empty() ? "" : std::string(1, sep != std::string::npos ? fmt[sep] : '.') + decPart);
            return Value::text(r);
        }
        if (f == "GAUCHE" || f == "DROITE") {
            std::string s = sarg(n, 0);
            double k = 1;
            if (argc > 1 && !numArg(1, k)) return Value::error("#VALEUR!");
            size_t kk = (size_t)std::max(0.0, k);
            if (kk > s.size()) kk = s.size();
            return Value::text(f == "GAUCHE" ? s.substr(0, kk) : s.substr(s.size() - kk));
        }
        if (f == "STXT") {
            std::string s = sarg(n, 0);
            double st, ln;
            if (!numArg(1, st) || !numArg(2, ln) || st < 1) return Value::error("#VALEUR!");
            size_t b = (size_t)st - 1;
            if (b >= s.size()) return Value::text("");
            return Value::text(s.substr(b, (size_t)std::max(0.0, ln)));
        }
        if (f == "NBCAR") return Value::number((double)sarg(n, 0).size());
        if (f == "MAJUSCULE") return Value::text(toUpper(sarg(n, 0)));
        if (f == "MINUSCULE") { std::string s = sarg(n, 0); for (auto& ch : s) ch = (char)std::tolower((unsigned char)ch); return Value::text(s); }
        if (f == "SUPPRESPACE") {
            std::string s = trim(sarg(n, 0)), o;
            for (char ch : s) { if (ch == ' ' && !o.empty() && o.back() == ' ') continue; o += ch; }
            return Value::text(o);
        }
        if (f == "SUBSTITUE") {
            std::string s = sarg(n, 0), a = sarg(n, 1), b = sarg(n, 2);
            if (a.empty()) return Value::text(s);
            double which = 0;
            if (argc > 3 && !numArg(3, which)) return Value::error("#VALEUR!");
            std::string o;
            size_t pos = 0;
            int k = 0;
            for (;;) {
                size_t q = s.find(a, pos);
                if (q == std::string::npos) { o += s.substr(pos); break; }
                ++k;
                o += s.substr(pos, q - pos);
                o += (which == 0 || k == (int)which) ? b : a;
                pos = q + a.size();
            }
            return Value::text(o);
        }
        if (f == "REMPLACER") {
            std::string s = sarg(n, 0);
            double st, ln;
            if (!numArg(1, st) || !numArg(2, ln) || st < 1) return Value::error("#VALEUR!");
            size_t b = std::min(s.size(), (size_t)st - 1);
            return Value::text(s.substr(0, b) + sarg(n, 3) + s.substr(std::min(s.size(), b + (size_t)ln)));
        }
        if (f == "TROUVE" || f == "CHERCHE") {
            std::string what = sarg(n, 0), in = sarg(n, 1);
            double st = 1;
            if (argc > 2 && !numArg(2, st)) return Value::error("#VALEUR!");
            if (f == "CHERCHE") { what = toUpper(what); in = toUpper(in); }
            size_t q = in.find(what, (size_t)std::max(0.0, st - 1));
            if (q == std::string::npos) return Value::error("#VALEUR!");
            return Value::number((double)q + 1);
        }
        if (f == "REPT") {
            double k;
            if (!numArg(1, k)) return Value::error("#VALEUR!");
            std::string s = sarg(n, 0), o;
            for (int i = 0; i < (int)k && i < 10000; ++i) o += s;
            return Value::text(o);
        }
        if (f == "NOMBRE_FIN") {
            size_t p, l;
            long long v;
            if (!lastNumber(sarg(n, 0), p, l, v)) return Value::error("#VALEUR!");
            return Value::number((double)v);
        }
        if (f == "VALEUR") { double d; if (!toNum(arg(n, 0), d)) return Value::error("#VALEUR!"); return Value::number(d); }
        if (f == "ARRONDI") {
            double d, k = 0;
            if (!numArg(0, d) || (argc > 1 && !numArg(1, k))) return Value::error("#VALEUR!");
            double m = std::pow(10.0, k);
            return Value::number(std::round(d * m) / m);
        }
        if (f == "ENT") { double d; if (!numArg(0, d)) return Value::error("#VALEUR!"); return Value::number(std::floor(d)); }
        if (f == "ABS") { double d; if (!numArg(0, d)) return Value::error("#VALEUR!"); return Value::number(std::fabs(d)); }
        if (f == "MOD") {
            double a, b;
            if (!numArg(0, a) || !numArg(1, b)) return Value::error("#VALEUR!");
            if (b == 0) return Value::error("#DIV/0!");
            return Value::number(a - b * std::floor(a / b));
        }
        if (f == "PUISSANCE") { double a, b; if (!numArg(0, a) || !numArg(1, b)) return Value::error("#VALEUR!"); return Value::number(std::pow(a, b)); }
        if (f == "SI") {
            if (!need(2, 3)) return Value::error("#NB_ARG!");
            Value cnd = eval(*n.kids[0]);
            if (cnd.kind == Value::Err) return cnd;
            if (truthy(cnd)) return eval(*n.kids[1]);
            return argc > 2 ? eval(*n.kids[2]) : Value::boolean(false);
        }
        if (f == "SIERREUR") {
            Value v = arg(n, 0);
            return v.kind == Value::Err ? arg(n, 1) : v;
        }
        if (f == "ESTVIDE") { Value v = arg(n, 0); return Value::boolean(v.kind == Value::Empty || (v.kind == Value::Str && v.str.empty())); }
        if (f == "ET" || f == "OU") {
            bool acc = f == "ET";
            for (auto& k : n.kids) { std::vector<Value> vs; flatten(*k, vs); for (auto& v : vs) { bool t = truthy(v); acc = f == "ET" ? (acc && t) : (acc || t); } }
            return Value::boolean(acc);
        }
        if (f == "NON") return Value::boolean(!truthy(arg(n, 0)));
        if (f == "LIGNE") {
            if (argc == 1 && n.kids[0]->k == Node::Ref) return Value::number((double)(h.rowNumberOf ? h.rowNumberOf(n.kids[0]->a) : 0));
            return Value::number((double)c.rowNumber);
        }
        if (f == "COLONNE") return Value::number((double)c.colNumber);
        if (f == "N") return Value::number((double)c.n);
        if (f == "INDICE") return c.hasIndex ? Value::number((double)c.index) : Value::error("#N/A");
        if (f == "NOM") return Value::text(c.name);
        if (f == "CHEMIN") return Value::text(c.path);
        if (f == "PARENT") return Value::text(c.parent);
        if (f == "TYPE") return Value::text(c.type);
        if (f == "ADR_INC") {
            double k = 1;
            if (argc > 1 && !numArg(1, k)) return Value::error("#VALEUR!");
            bool found;
            std::string r = incrementLastNumber(sarg(n, 0), (long long)std::llround(k), &found);
            return found ? Value::text(r) : Value::error("#VALEUR!");
        }
        if (f == "TABLEAU") {
            double a, b;
            if (!numArg(1, a) || !numArg(2, b)) return Value::error("#VALEUR!");
            return Value::text(formatArrayType({{(long)a, (long)b}}, sarg(n, 0)));
        }
        if (f == "BORNE_MIN" || f == "BORNE_MAX" || f == "TAILLE" || f == "TYPE_ELEM") {
            TypeInfo t = parseType(sarg(n, 0));
            if (t.kind != TypeInfo::Array) return Value::error("#VALEUR!");
            if (f == "BORNE_MIN") return Value::number((double)t.dims[0].first);
            if (f == "BORNE_MAX") return Value::number((double)t.dims[0].second);
            if (f == "TAILLE") return Value::number((double)t.count());
            return Value::text(t.elemType);
        }
        if (f == "DUREE") { double d; if (!numArg(0, d)) return Value::error("#VALEUR!"); return Value::text(formatDuration(std::llround(d))); }
        if (f == "BOOLEEN") return Value::text(truthy(arg(n, 0)) ? "TRUE" : "FALSE");
        return Value::error("#NOM? (" + n.s + ")");
    }
};

} // namespace

Value formulaEval(const std::string& internal, const FormulaHost& host, const EvalContext& ctx) {
    std::string body = internal;
    if (!body.empty() && body[0] == '=') body = body.substr(1);
    Lexer lx;
    if (!lx.lex(body)) return Value::error("#ERREUR! " + lx.err);
    Parser ps(lx.toks);
    NodeP root = ps.parseCompare();
    if (!root) return Value::error("#ERREUR! " + ps.err);
    if (ps.peek().t != Tok::End) return Value::error("#ERREUR! texte en trop après l'expression");
    Eval ev{host, ctx};
    return ev.eval(*root);
}

const std::vector<FunctionDoc>& functionDocs() {
    static const std::vector<FunctionDoc> d = {
        {"&", "", "Texte", "Colle deux textes", "=\"ANT\"&\"05\" → ANT05"},
        {"CONCAT(a; b; …)", "CONCATENER, CONCATENATE", "Texte", "Colle des textes ou une plage", "=CONCAT(\"DI_\"; A2) → DI_ANT05"},
        {"TEXTE(n; \"00\")", "TEXT", "Texte", "Nombre mis en forme (zéros, décimales)", "=TEXTE(7;\"00\") → 07"},
        {"GAUCHE(t; n)", "LEFT", "Texte", "n premiers caractères", "=GAUCHE(\"ANT05\";3) → ANT"},
        {"DROITE(t; n)", "RIGHT", "Texte", "n derniers caractères", "=DROITE(\"ANT05\";2) → 05"},
        {"STXT(t; début; n)", "MID", "Texte", "Extrait au milieu", "=STXT(\"DI_ANT05\";4;3) → ANT"},
        {"NBCAR(t)", "LEN", "Texte", "Longueur", "=NBCAR(\"ANT05\") → 5"},
        {"MAJUSCULE(t)", "UPPER", "Texte", "En majuscules", "=MAJUSCULE(\"ant\") → ANT"},
        {"MINUSCULE(t)", "LOWER", "Texte", "En minuscules", "=MINUSCULE(\"ANT\") → ant"},
        {"SUPPRESPACE(t)", "TRIM", "Texte", "Retire les espaces en trop", "=SUPPRESPACE(\" a  b \") → a b"},
        {"SUBSTITUE(t; ancien; nouveau)", "SUBSTITUTE", "Texte", "Remplace un texte par un autre", "=SUBSTITUE(A2;\"ANT05\";\"ANT22\")"},
        {"REMPLACER(t; début; n; nouveau)", "REPLACE", "Texte", "Remplace n caractères", "=REMPLACER(\"ANT05\";4;2;\"22\") → ANT22"},
        {"TROUVE(quoi; dans)", "FIND", "Texte", "Position (sensible à la casse)", "=TROUVE(\"_\";\"DI_ANT\") → 3"},
        {"CHERCHE(quoi; dans)", "SEARCH", "Texte", "Position (sans casse)", "=CHERCHE(\"ant\";\"DI_ANT\") → 4"},
        {"REPT(t; n)", "", "Texte", "Répète un texte", "=REPT(\"0\";3) → 000"},
        {"NOMBRE_FIN(t)", "LAST_NUMBER", "Texte", "Dernier nombre d'un texte", "=NOMBRE_FIN(\"ANT05_PDT\") → 5"},
        {"VALEUR(t)", "VALUE, CNUM", "Texte", "Texte → nombre", "=VALEUR(\"12\")+1 → 13"},
        {"+ - * / ^ %", "", "Calcul", "Opérations", "=2*(3+4) → 14"},
        {"SOMME(…)", "SUM", "Calcul", "Somme d'une plage", "=SOMME(D2:D10)"},
        {"MIN(…) / MAX(…)", "", "Calcul", "Plus petit / plus grand", "=MAX(D2:D10)"},
        {"ARRONDI(x; n)", "ROUND", "Calcul", "Arrondi à n décimales", "=ARRONDI(1.256;2) → 1.26"},
        {"ENT(x)", "INT", "Calcul", "Partie entière", "=ENT(7.9) → 7"},
        {"MOD(a; b)", "", "Calcul", "Reste de la division", "=MOD(N();4) → 0,1,2,3,0…"},
        {"ABS(x)", "", "Calcul", "Valeur absolue", "=ABS(-3) → 3"},
        {"PUISSANCE(a; b)", "POWER", "Calcul", "a puissance b", "=PUISSANCE(2;10) → 1024"},
        {"SI(cond; si_vrai; si_faux)", "IF", "Logique", "Condition", "=SI(N()<3;\"A\";\"B\")"},
        {"ET(…) / OU(…) / NON(x)", "AND, OR, NOT", "Logique", "Opérateurs logiques", "=ET(N()>0;N()<5)"},
        {"SIERREUR(x; sinon)", "IFERROR", "Logique", "Valeur de secours", "=SIERREUR(VALEUR(A2);0)"},
        {"ESTVIDE(x)", "ISBLANK", "Logique", "Cellule vide ?", "=ESTVIDE(D2)"},
        {"= <> < > <= >=", "", "Logique", "Comparaisons", "=D2>=10"},
        {"LIGNE() / COLONNE()", "ROW, COLUMN", "Position", "Numéro de ligne / colonne", "=LIGNE() → 14"},
        {"N()", "", "Position", "Rang dans la série étirée (0, 1, 2…)", "=\"ANT\"&TEXTE(N()+5;\"00\")"},
        {"INDICE()", "IDX", "Position", "Indice de l'élément de tableau de la ligne", "[7] → 7"},
        {"NOM()", "NAME", "Position", "Nom de la ligne", "=NOM() → ESCLAVE"},
        {"CHEMIN()", "PATH", "Position", "Chemin complet", "=CHEMIN() → GW_REQ[1].ESCLAVE"},
        {"PARENT()", "", "Position", "Nom du parent", "=PARENT() → GW_REQ[1]"},
        {"TYPE()", "", "Position", "Type de la ligne", "=TYPE() → INT"},
        {"ADR_INC(adr; n)", "ADDR_INC", "Automate", "Incrémente le dernier champ d'une adresse", "=ADR_INC(\"%MW100\";5) → %MW105"},
        {"TABLEAU(type; a; b)", "ARRAY", "Automate", "Écrit un type tableau", "=TABLEAU(\"INT\";1;22) → ARRAY[1..22] OF INT"},
        {"BORNE_MIN(t) / BORNE_MAX(t)", "", "Automate", "Bornes d'un type tableau", "=BORNE_MAX(B2) → 22"},
        {"TAILLE(t)", "SIZE", "Automate", "Nombre d'éléments", "=TAILLE(B2) → 22"},
        {"TYPE_ELEM(t)", "", "Automate", "Type des éléments", "=TYPE_ELEM(B2) → INT"},
        {"DUREE(ms)", "DURATION", "Automate", "Valeur TIME", "=DUREE(1500) → T#1S500MS"},
        {"BOOLEEN(x)", "BOOL", "Automate", "TRUE ou FALSE", "=BOOLEEN(1) → TRUE"},
    };
    return d;
}

} // namespace xsy
