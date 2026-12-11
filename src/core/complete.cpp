#include "complete.h"
#include <algorithm>
#include <cctype>

namespace xsy {

namespace {

bool idc(char c) { return std::isalnum((unsigned char)c) || c == '_'; }

bool startsWithI(const std::string& s, const std::string& p) {
    if (p.size() > s.size()) return false;
    for (size_t i = 0; i < p.size(); ++i)
        if (std::toupper((unsigned char)s[i]) != std::toupper((unsigned char)p[i])) return false;
    return true;
}

bool containsI(const std::string& s, const std::string& p) {
    return p.empty() || toUpper(s).find(toUpper(p)) != std::string::npos;
}

// blocs de bibliothèque courants : broches accessibles par l'instance (INSTANCE.Q…)
struct EfbPin { const char* name; const char* type; const char* group; };
struct EfbDef { const char* names; std::vector<EfbPin> pins; };

const std::vector<EfbDef>& efbDefs() {
    static const std::vector<EfbDef> d = {
        {" TON TOF TP TON_P TOF_P TP_P ", {{"IN", "BOOL", "entrée"}, {"PT", "TIME", "entrée"}, {"Q", "BOOL", "sortie"}, {"ET", "TIME", "sortie"}}},
        {" R_TRIG F_TRIG ", {{"CLK", "BOOL", "entrée"}, {"Q", "BOOL", "sortie"}}},
        {" CTU CTU_INT CTU_DINT CTU_UINT CTU_UDINT ", {{"CU", "BOOL", "entrée"}, {"R", "BOOL", "entrée"}, {"PV", "INT", "entrée"}, {"Q", "BOOL", "sortie"}, {"CV", "INT", "sortie"}}},
        {" CTD CTD_INT CTD_DINT ", {{"CD", "BOOL", "entrée"}, {"LD", "BOOL", "entrée"}, {"PV", "INT", "entrée"}, {"Q", "BOOL", "sortie"}, {"CV", "INT", "sortie"}}},
        {" CTUD CTUD_INT CTUD_DINT ", {{"CU", "BOOL", "entrée"}, {"CD", "BOOL", "entrée"}, {"R", "BOOL", "entrée"}, {"LD", "BOOL", "entrée"}, {"PV", "INT", "entrée"},
                                     {"QU", "BOOL", "sortie"}, {"QD", "BOOL", "sortie"}, {"CV", "INT", "sortie"}}},
        {" SR ", {{"S1", "BOOL", "entrée"}, {"R", "BOOL", "entrée"}, {"Q1", "BOOL", "sortie"}}},
        {" RS ", {{"S", "BOOL", "entrée"}, {"R1", "BOOL", "entrée"}, {"Q1", "BOOL", "sortie"}}},
    };
    return d;
}

int bitCount(const std::string& u) {
    if (u == "BYTE") return 8;
    if (u == "INT" || u == "UINT" || u == "WORD") return 16;
    if (u == "DINT" || u == "UDINT" || u == "DWORD") return 32;
    return 0;
}

const char* kKeywords[] = {"IF", "THEN", "ELSIF", "ELSE", "END_IF", "CASE", "OF", "END_CASE", "FOR", "TO", "BY", "DO", "END_FOR",
                           "WHILE", "END_WHILE", "REPEAT", "UNTIL", "END_REPEAT", "AND", "OR", "XOR", "NOT", "MOD", "TRUE", "FALSE",
                           "RETURN", "EXIT"};
const char* kFunctions[] = {"ABS", "SQRT", "LN", "LOG", "EXP", "SIN", "COS", "TAN", "EXPT", "MOVE", "MIN", "MAX", "LIMIT", "SEL", "MUX",
                            "TRUNC", "LEN", "LEFT", "RIGHT", "MID", "CONCAT", "INSERT", "DELETE", "REPLACE", "FIND", "SHL", "SHR", "ROL",
                            "ROR", "INT_TO_REAL", "REAL_TO_INT", "DINT_TO_REAL", "REAL_TO_DINT", "INT_TO_DINT", "DINT_TO_INT",
                            "UINT_TO_INT", "INT_TO_UINT", "WORD_TO_INT", "INT_TO_WORD", "BOOL_TO_INT", "INT_TO_BOOL", "TIME_TO_DINT",
                            "DINT_TO_TIME", "REAL_TO_TIME", "TIME_TO_REAL", "INT_TO_STRING", "STRING_TO_INT", "REAL_TO_STRING"};

const CompVar* findVar(const std::vector<CompVar>& vs, const std::string& n) {
    for (auto& v : vs) if (iequals(v.name, n)) return &v;
    return nullptr;
}

const std::vector<CompVar>* unitOf(const CompScope& sc, const std::string& n) {
    for (auto& [u, vs] : sc.unitPublics) if (iequals(u, n)) return &vs;
    return nullptr;
}

// découpe « A.B[3].C » : identifiants et indices « [..] »
bool splitPathTokens(const std::string& p, std::vector<std::string>& out) {
    size_t i = 0;
    while (i < p.size()) {
        char c = p[i];
        if (c == '.') { ++i; continue; }
        if (c == '[') {
            int d = 0;
            size_t j = i;
            for (; j < p.size(); ++j) {
                if (p[j] == '[') ++d;
                else if (p[j] == ']' && --d == 0) break;
            }
            if (j >= p.size()) return false;
            out.push_back(p.substr(i, j + 1 - i));
            i = j + 1;
            continue;
        }
        if (!idc(c)) return false;
        size_t j = i;
        while (j < p.size() && idc(p[j])) ++j;
        out.push_back(p.substr(i, j - i));
        i = j;
    }
    return true;
}

} // namespace

std::vector<CompVar> typeMembers(const CompScope& sc, const std::string& type) {
    std::vector<CompVar> out;
    TypeInfo t = parseType(type);
    if (t.kind == TypeInfo::Elementary) {
        int n = bitCount(toUpper(t.name));
        for (int b = 0; b < n; ++b) out.push_back({std::to_string(b), "BOOL", "bit " + std::to_string(b), "bit"});
        return out;
    }
    if (t.kind != TypeInfo::Named) return out;
    std::string u = toUpper(t.name);
    if (sc.doc) {
        auto d = sc.doc->ddts.find(u);
        if (d != sc.doc->ddts.end()) {
            for (auto& f : d->second.fields) out.push_back({f.name, f.type, f.comment, "champ"});
            return out;
        }
        auto f = sc.doc->dfbs.find(u);
        if (f != sc.doc->dfbs.end()) {
            for (auto& p : f->second.inputs) out.push_back({p.name, p.type, p.comment, "entrée"});
            for (auto& p : f->second.outputs) out.push_back({p.name, p.type, p.comment, "sortie"});
            for (auto& p : f->second.publics) out.push_back({p.name, p.type, p.comment, "publique"});
            return out;
        }
    }
    for (auto& e : efbDefs())
        if (std::string(e.names).find(" " + u + " ") != std::string::npos) {
            for (auto& p : e.pins) out.push_back({p.name, p.type, "", p.group});
            break;
        }
    return out;
}

std::string pathType(const CompScope& sc, const std::string& path) {
    std::vector<std::string> tk;
    if (!splitPathTokens(path, tk) || tk.empty() || tk[0][0] == '[') return "";
    std::string type;
    size_t k = 1;
    int gi = sc.globals && sc.doc ? sc.doc->indexOfName(tk[0]) : -1;
    if (const CompVar* v = findVar(sc.locals, tk[0])) type = v->type;
    else if (gi >= 0) type = sc.doc->vars[gi].type;
    else if (const auto* u = unitOf(sc, tk[0])) {
        if (tk.size() < 2 || tk[1][0] == '[') return "";
        const CompVar* v = findVar(*u, tk[1]);
        if (!v) return "";
        type = v->type;
        k = 2;
    } else return "";
    for (; k < tk.size(); ++k) {
        if (tk[k][0] == '[') {
            TypeInfo t = parseType(type);
            if (t.kind != TypeInfo::Array) return "";
            type = t.elemType;
            continue;
        }
        bool found = false;
        for (auto& m : typeMembers(sc, type))
            if (iequals(m.name, tk[k])) { type = m.type; found = true; break; }
        if (!found) return "";
    }
    return type;
}

bool inCommentOrString(const std::string& c) {
    enum { N, BLOCK, LINE, SQ, DQ } st = N;
    for (size_t i = 0; i < c.size(); ++i) {
        char ch = c[i];
        switch (st) {
            case N:
                if (ch == '(' && i + 1 < c.size() && c[i + 1] == '*') { st = BLOCK; ++i; }
                else if (ch == '/' && i + 1 < c.size() && c[i + 1] == '/') { st = LINE; ++i; }
                else if (ch == '\'') st = SQ;
                else if (ch == '"') st = DQ;
                break;
            case BLOCK: if (ch == '*' && i + 1 < c.size() && c[i + 1] == ')') { st = N; ++i; } break;
            case LINE: if (ch == '\n') st = N; break;
            case SQ: if (ch == '\'') st = N; break;
            case DQ: if (ch == '"') st = N; break;
        }
    }
    return st != N;
}

CompResult complete(const CompScope& sc, const std::string& before, bool force, size_t limit) {
    CompResult r;
    // remonte le chemin qui se termine au curseur : identifiants, points, indices [..]
    size_t i = before.size();
    int depth = 0;
    while (i > 0) {
        char c = before[i - 1];
        if (c == ']') { ++depth; --i; continue; }
        if (c == '[') {
            if (depth == 0) break;
            --depth;
            --i;
            continue;
        }
        if (depth > 0) {
            if (c == '\n') return r;
            --i;
            continue;
        }
        if (idc(c) || c == '.') { --i; continue; }
        break;
    }
    if (depth > 0) return r;
    std::string expr = before.substr(i);
    if (!expr.empty() && (std::isdigit((unsigned char)expr[0]) || expr[0] == '.')) return r;   // nombre, ou « .. »
    if (i > 0 && (before[i - 1] == '%' || before[i - 1] == '#')) return r;                    // adresse, littéral T#…
    size_t j = expr.size();
    while (j > 0 && idc(expr[j - 1])) --j;
    r.prefix = expr.substr(j);
    r.start = i + j;
    std::string path = expr.substr(0, j);
    auto add = [&](const std::string& text, const std::string& type, const std::string& detail, int kind) {
        int score;
        if (startsWithI(text, r.prefix)) score = 0;
        else if (r.prefix.size() >= 2 && containsI(text, r.prefix)) score = 1;
        else return;
        r.items.push_back({text, type, detail, kind, score});
    };
    if (path.empty()) {
        if (r.prefix.empty() && !force) return r;
        r.active = true;
        for (auto& v : sc.locals) add(v.name, v.type, v.group.empty() ? v.comment : v.group + (v.comment.empty() ? "" : " · " + v.comment), CK_LOCAL);
        if (sc.globals && sc.doc)
            for (auto& v : sc.doc->vars) add(v.name, v.type, v.comment, CK_VAR);
        for (auto& [u, vs] : sc.unitPublics) add(u, "unité", std::to_string(vs.size()) + " variable(s) publique(s)", CK_UNIT);
        if (sc.keywords) {
            for (auto* f : kFunctions) add(f, "fonction", "", CK_FUNC);
            for (auto& f : sc.functions) add(f, "fonction", "projet", CK_FUNC);
            if (!r.prefix.empty())
                for (auto* k : kKeywords) add(k, "", "mot-clé", CK_KEYWORD);
        }
        std::stable_sort(r.items.begin(), r.items.end(), [](const CompItem& a, const CompItem& b) {
            if (a.score != b.score) return a.score < b.score;
            if (a.kind != b.kind) return a.kind < b.kind;
            return toUpper(a.text) < toUpper(b.text);
        });
    } else {
        if (path.back() != '.') return r;
        r.owner = path.substr(0, path.size() - 1);
        r.active = true;
        std::vector<CompVar> ms;
        const auto* u = r.owner.find_first_of(".[") == std::string::npos ? unitOf(sc, r.owner) : nullptr;
        bool isVar = findVar(sc.locals, r.owner) || (sc.globals && sc.doc && sc.doc->indexOfName(r.owner) >= 0);
        if (u && !isVar) {
            r.ownerType = "unité";
            ms = *u;
        } else {
            r.ownerType = pathType(sc, r.owner);
            if (r.ownerType.empty()) return r;
            ms = typeMembers(sc, r.ownerType);
        }
        for (auto& m : ms) add(m.name, m.type, m.group + (m.comment.empty() ? "" : " · " + m.comment), m.group == "bit" ? CK_BIT : CK_MEMBER);
        std::stable_sort(r.items.begin(), r.items.end(), [](const CompItem& a, const CompItem& b) { return a.score < b.score; });
    }
    if (r.items.size() > limit) r.items.resize(limit);
    return r;
}

} // namespace xsy
