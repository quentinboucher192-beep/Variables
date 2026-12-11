#include "codesearch.h"
#include "ladder.h"
#include "formula.h"
#include "types.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <map>

namespace xsy {

static bool idStart(char c) { return std::isalpha((unsigned char)c) || c == '_' || c == '%' || (unsigned char)c >= 0x80; }
static bool idChar(char c) { return std::isalnum((unsigned char)c) || c == '_' || (unsigned char)c >= 0x80; }
static bool isWs(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

static bool isKeyword(const std::string& w) {
    static const char* kw[] = {"IF", "THEN", "ELSE", "ELSIF", "END_IF", "FOR", "TO", "BY", "DO", "END_FOR", "WHILE", "END_WHILE", "REPEAT", "UNTIL",
                               "END_REPEAT", "CASE", "OF", "END_CASE", "EXIT", "RETURN", "AND", "OR", "XOR", "NOT", "MOD", "TRUE", "FALSE", "JUMP"};
    for (auto* k : kw) if (iequals(w, k)) return true;
    return false;
}

static std::string noWs(const std::string& s) {
    std::string o;
    for (char c : s) if (!isWs(c)) o += c;
    return o;
}

std::string CodePath::text() const {
    std::string t;
    for (auto& c : comps) t += c.text;
    return t;
}

static void scan(const std::string& code, size_t a, size_t b, std::vector<CodePath>& out) {
    size_t i = a;
    int paren = 0;
    while (i < b) {
        char c = code[i];
        if (c == '(' && i + 1 < b && code[i + 1] == '*') {
            size_t e = code.find("*)", i + 2);
            i = e == std::string::npos || e + 2 > b ? b : e + 2;
            continue;
        }
        if (c == '/' && i + 1 < b && code[i + 1] == '/') {
            while (i < b && code[i] != '\n') ++i;
            continue;
        }
        if (c == '\'' || c == '"') {
            char q = c;
            ++i;
            while (i < b && code[i] != q) { if (code[i] == '$') ++i; ++i; }
            ++i;
            continue;
        }
        if (c == '(') { ++paren; ++i; continue; }
        if (c == ')') { if (paren) --paren; ++i; continue; }
        if (std::isdigit((unsigned char)c)) {   // nombre, 16#FF, 1.5E3
            while (i < b && (idChar(code[i]) || code[i] == '#' || (code[i] == '.' && i + 1 < b && std::isdigit((unsigned char)code[i + 1])))) ++i;
            continue;
        }
        if (!idStart(c)) { ++i; continue; }
        size_t s = i++;
        while (i < b && idChar(code[i])) ++i;
        if (i < b && code[i] == '#') {           // littéral typé : T#5S, INT#3, TOD#12:00:00
            ++i;
            while (i < b && (idChar(code[i]) || code[i] == '.' || code[i] == ':' || code[i] == '-')) ++i;
            continue;
        }
        std::string root = code.substr(s, i - s);
        if (root == "%" || isKeyword(root)) continue;
        CodePath p;
        p.comps.push_back({root, s, i - s});
        std::vector<std::pair<size_t, size_t>> inner;
        while (i < b) {
            if (code[i] == '.' && i + 1 < b && idChar(code[i + 1])) {
                size_t ms = i++;
                while (i < b && idChar(code[i])) ++i;
                p.comps.push_back({"." + code.substr(ms + 1, i - ms - 1), ms, i - ms});
                continue;
            }
            if (code[i] == '[') {
                int d = 0;
                size_t j = i;
                for (; j < b; ++j) {
                    if (code[j] == '[') ++d;
                    else if (code[j] == ']' && --d == 0) break;
                }
                if (j >= b) break;
                p.comps.push_back({"[" + noWs(code.substr(i + 1, j - i - 1)) + "]", i, j + 1 - i});
                inner.push_back({i + 1, j});
                i = j + 1;
                continue;
            }
            break;
        }
        // nom de paramètre formel dans un appel : IN := …, Q => …
        size_t k = i;
        while (k < b && isWs(code[k])) ++k;
        bool formal = paren > 0 && p.comps.size() == 1 && k + 1 < b && ((code[k] == ':' && code[k + 1] == '=') || (code[k] == '=' && code[k + 1] == '>'));
        if (!formal) {
            p.pos = s;
            p.len = i - s;
            out.push_back(std::move(p));
        }
        for (auto& r : inner) scan(code, r.first, r.second, out);
    }
}

std::vector<CodePath> stPaths(const std::string& code) {
    std::vector<CodePath> v;
    scan(code, 0, code.size(), v);
    std::stable_sort(v.begin(), v.end(), [](const CodePath& a, const CodePath& b) { return a.pos < b.pos; });
    return v;
}

PathQuery parsePathQuery(const std::string& q0) {
    PathQuery q;
    std::string s = trim(q0);
    if (s.empty()) return q;
    if (s[0] == '.') { q.member = true; s = "X" + s; }
    auto ps = stPaths(s);
    if (ps.empty() || ps[0].pos != 0 || ps[0].len != s.size()) return q;
    for (auto& c : ps[0].comps) q.comps.push_back(c.text);
    if (q.member) q.comps.erase(q.comps.begin());
    if (q.comps.empty()) q.member = false;
    return q;
}

static bool compEq(const std::string& qc, const std::string& pc) {
    if (qc == "[*]" || qc == "[]") return pc.size() >= 2 && pc[0] == '[';
    return iequals(qc, pc);
}

bool matchPath(const CodePath& p, const PathQuery& q, const std::vector<std::string>& unitNames, size_t& first, size_t& count) {
    if (!q.valid()) return false;
    const size_t n = p.comps.size(), m = q.comps.size();
    for (size_t k = 0; k + m <= n; ++k) {
        if (q.member) {
            if (k == 0) continue;
        } else if (k == 1) {
            bool unitRoot = std::any_of(unitNames.begin(), unitNames.end(), [&](const std::string& u) { return iequals(u, p.comps[0].text); });
            if (!unitRoot) continue;
        } else if (k > 1) break;
        bool ok = true;
        for (size_t j = 0; j < m && ok; ++j) {
            std::string pc = p.comps[k + j].text;
            if (j == 0 && k == 1 && !q.member) {
                if (pc.empty() || pc[0] != '.') { ok = false; break; }
                pc = pc.substr(1);
            }
            ok = compEq(q.comps[j], pc);
        }
        if (ok) { first = k; count = m; return true; }
    }
    return false;
}

// ------------------------------------------------------------------ recherche

static void lineCol(const std::string& t, size_t pos, int& line, int& col, std::string& ctx) {
    line = (int)std::count(t.begin(), t.begin() + pos, '\n');
    size_t ls = pos == 0 ? std::string::npos : t.rfind('\n', pos - 1);
    ls = ls == std::string::npos ? 0 : ls + 1;
    col = (int)(pos - ls);
    size_t le = t.find('\n', pos);
    if (le == std::string::npos) le = t.size();
    ctx = t.substr(ls, le - ls);
    if (!ctx.empty() && ctx.back() == '\r') ctx.pop_back();
    for (auto& c : ctx) if (c == '\t') c = ' ';
}

// occurrences dans un texte : (début, longueur) de la partie remplaçable, chemin trouvé
struct Found { size_t pos, len; std::string path; };

static std::vector<Found> findIn(const std::string& t, const std::string& query, const PathQuery& pq, const SearchOpts& o, const std::vector<std::string>& units) {
    std::vector<Found> r;
    if (o.text) {
        if (query.empty()) return r;
        std::string hay = o.matchCase ? t : toUpper(t), nd = o.matchCase ? query : toUpper(query);
        for (size_t p = hay.find(nd); p != std::string::npos; p = hay.find(nd, p + nd.size())) r.push_back({p, nd.size(), t.substr(p, nd.size())});
        return r;
    }
    for (auto& p : stPaths(t)) {
        size_t f, c;
        if (!matchPath(p, pq, units, f, c)) continue;
        const PathComp& a = p.comps[f];
        const PathComp& z = p.comps[f + c - 1];
        size_t s = a.pos + (a.text[0] == '.' ? 1 : 0);
        r.push_back({s, z.pos + z.len - s, p.text()});
    }
    return r;
}

std::vector<CodeHit> searchCode(const Project& p, const std::string& query, const SearchOpts& o) {
    std::vector<CodeHit> hits;
    PathQuery pq = parsePathQuery(query);
    if (!o.text && !pq.valid()) return hits;
    std::vector<std::string> units;
    for (auto& s : p.segs) if (s.isUnit()) units.push_back(s.name);
    // ordre : sections dans l'ordre d'exécution, puis DFB
    std::vector<int> order = p.sections();
    for (size_t i = 0; i < p.segs.size(); ++i) if (p.segs[i].tag == "FBSource") order.push_back((int)i);
    for (int si : order) {
        const Segment& s = p.segs[si];
        for (size_t b = 0; b < s.code.size(); ++b) {
            const std::string& t = s.code[b].text;
            for (auto& f : findIn(t, query, pq, o, units)) {
                CodeHit h;
                h.seg = si;
                h.block = (int)b;
                h.pos = f.pos;
                h.len = f.len;
                h.found = f.path;
                lineCol(t, f.pos, h.line, h.col, h.context);
                hits.push_back(std::move(h));
            }
        }
        if (s.lang != Lang::LD) continue;
        LdGrid g = parseLd(s.raw);
        for (size_t r = 0; r < g.rows.size(); ++r)
            for (size_t c = 0; c < g.rows[r].size(); ++c) {
                const LdCell& cell = g.rows[r][c];
                if (cell.covered) continue;
                auto add = [&](const std::string& v, const std::string& pin, bool in, const std::string& desc) {
                    for (auto& f : findIn(v, query, pq, o, units)) {
                        CodeHit h;
                        h.seg = si;
                        h.block = -1;
                        h.pos = f.pos;
                        h.len = f.len;
                        h.line = (int)r;
                        h.col = (int)c;
                        h.pin = pin;
                        h.pinInput = in;
                        h.found = f.path;
                        h.context = desc;
                        hits.push_back(std::move(h));
                    }
                };
                if (cell.k == LdCell::Contact) add(cell.var, "", true, std::string("contact ") + ldContactLabel(cell.type) + "  " + cell.var);
                else if (cell.k == LdCell::Coil) add(cell.var, "", true, std::string("bobine ") + ldCoilLabel(cell.type) + "  " + cell.var);
                else if (cell.k == LdCell::Block) {
                    add(cell.var, "", true, "bloc " + cell.blockType + "  " + cell.var);
                    for (auto& pn : ldPins(cell.raw))
                        add(pn.value, pn.formal, pn.input, "bloc " + cell.blockType + " " + cell.var + " · " + pn.formal + (pn.input ? " := " : " => ") + pn.value);
                }
            }
    }
    return hits;
}

// ------------------------------------------------------------------ remplacement

static bool setInstanceName(std::string& raw, const std::string& v) {
    size_t a = raw.find("instanceName=\"");
    size_t e = raw.find('>');
    if (a == std::string::npos || a > e) return false;
    a += std::strlen("instanceName=\"");
    size_t b = raw.find('"', a);
    raw.replace(a, b - a, v);
    return true;
}

int replaceHits(Project& p, const std::vector<CodeHit>& hits, const std::string& repl, std::string& err) {
    int n = 0;
    std::map<std::pair<int, int>, std::vector<const CodeHit*>> st;
    std::map<int, std::vector<const CodeHit*>> ld;
    for (auto& h : hits) {
        if (h.seg < 0 || h.seg >= (int)p.segs.size()) continue;
        if (h.block >= 0) st[{h.seg, h.block}].push_back(&h);
        else ld[h.seg].push_back(&h);
    }
    for (auto& [k, v] : st) {
        Segment& s = p.segs[k.first];
        if (k.second >= (int)s.code.size()) continue;
        std::string t = s.code[k.second].text;
        std::sort(v.begin(), v.end(), [](const CodeHit* a, const CodeHit* b) { return a->pos > b->pos; });
        size_t last = std::string::npos;
        for (auto* h : v) {
            if (h->pos + h->len > t.size() || h->pos + h->len > last) continue;   // chevauchement : ignoré
            t.replace(h->pos, h->len, repl);
            last = h->pos;
            ++n;
        }
        p.setCode(k.first, k.second, t);
    }
    for (auto& [si, v] : ld) {
        LdGrid g = parseLd(p.segs[si].raw);
        if (!g.editable) { err = "schéma LD " + p.segs[si].name + " non modifiable ici (" + g.why + ")"; continue; }
        std::sort(v.begin(), v.end(), [](const CodeHit* a, const CodeHit* b) { return a->pos > b->pos; });
        int done = 0;
        for (auto* h : v) {
            if (h->line >= (int)g.rows.size() || h->col >= (int)g.rows[h->line].size()) continue;
            LdCell& c = g.rows[h->line][h->col];
            if (h->pin.empty()) {
                if (h->pos + h->len > c.var.size()) continue;
                c.var.replace(h->pos, h->len, repl);
                if (c.k == LdCell::Block && !setInstanceName(c.raw, c.var)) continue;
            } else {
                std::string val;
                for (auto& pn : ldPins(c.raw)) if (pn.formal == h->pin && pn.input == h->pinInput) val = pn.value;
                if (h->pos + h->len > val.size()) continue;
                val.replace(h->pos, h->len, repl);
                c.raw = ldSetPin(c.raw, h->pin, h->pinInput, val);
            }
            ++done;
        }
        if (done && p.setLd(si, g)) n += done;
    }
    return n;
}

// ------------------------------------------------------------------ formules des copies

bool copyFormula(const std::string& cell, long n, std::string& out, std::string& err, long index, bool hasIndex) {
    std::string f = trim(cell);
    if (f.empty() || f[0] != '=') { out = cell; return true; }
    FormulaHost h;
    h.resolveA1 = [](long, int, CellRef&) { return false; };
    h.resolvePath = [](const std::string&, int, CellRef&) { return false; };
    h.rowNumberOf = [](const CellRef&) { return 0L; };
    h.colIndexOf = [](const CellRef&) { return 0; };
    h.pathTextOf = [](const CellRef&) { return std::string(); };
    h.valueOf = [](const CellRef&) { return Value(); };
    h.range = [](const CellRef&, const CellRef&) { return std::vector<CellRef>(); };
    std::string internal;
    if (!formulaToInternal(f, h, internal, err)) return false;
    EvalContext ctx;
    ctx.n = n;
    ctx.index = index;
    ctx.hasIndex = hasIndex;
    ctx.rowNumber = n;
    Value v = formulaEval(internal, h, ctx);
    if (v.kind == Value::Err) { err = v.str; return false; }
    out = v.toString();
    return true;
}

static bool intLiteral(const std::string& s, long& v) {
    std::string t = trim(s);
    if (t.empty()) return false;
    size_t i = (t[0] == '-' || t[0] == '+') ? 1 : 0;
    if (i >= t.size()) return false;
    for (size_t k = i; k < t.size(); ++k) if (!std::isdigit((unsigned char)t[k])) return false;
    v = std::atol(t.c_str());
    return true;
}

std::string shiftIndices(const std::string& code, const std::vector<IndexRule>& rules, long n, const std::vector<std::string>& units,
                         std::vector<std::string>* warn) {
    if (rules.empty()) return code;
    struct Rep { size_t a, b; std::string t; };
    std::vector<Rep> reps;
    std::vector<PathQuery> qs;
    for (auto& r : rules) qs.push_back(parsePathQuery(r.var));
    auto note = [&](const std::string& w) { if (warn && std::find(warn->begin(), warn->end(), w) == warn->end()) warn->push_back(w); };
    for (auto& p : stPaths(code)) {
        for (size_t ri = 0; ri < rules.size(); ++ri) {
            size_t f, c;
            if (!qs[ri].valid() || !matchPath(p, qs[ri], units, f, c)) continue;
            if (f + c >= p.comps.size() || p.comps[f + c].text[0] != '[') continue;
            const PathComp& ix = p.comps[f + c];
            size_t a = ix.pos + 1, b = ix.pos + ix.len - 1;
            std::string inner = code.substr(a, b - a);
            // plusieurs dimensions : la première seulement
            int d = 0;
            size_t comma = std::string::npos;
            for (size_t k = 0; k < inner.size(); ++k) {
                if (inner[k] == '[' || inner[k] == '(') ++d;
                else if (inner[k] == ']' || inner[k] == ')') --d;
                else if (inner[k] == ',' && d == 0) { comma = k; break; }
            }
            std::string first = comma == std::string::npos ? inner : inner.substr(0, comma);
            long i0;
            std::string out, e;
            if (intLiteral(first, i0)) {
                long chk;
                if (!copyFormula(rules[ri].formula, n, out, e, i0, true)) { note(rules[ri].var + " : formule " + rules[ri].formula + " : " + e); break; }
                if (!intLiteral(out, chk)) { note(rules[ri].var + " : la formule " + rules[ri].formula + " ne donne pas un entier (" + out + ")"); break; }
            } else {
                // indice calculé : seulement si la formule ajoute une constante (INDICE() + k)
                std::string o0, o1;
                long v0, v1;
                if (!copyFormula(rules[ri].formula, n, o0, e, 0, true) || !copyFormula(rules[ri].formula, n, o1, e, 1, true) || !intLiteral(o0, v0) ||
                    !intLiteral(o1, v1) || v1 - v0 != 1) {
                    note(p.text() + " : indice calculé, laissé tel quel");
                    break;
                }
                std::string t = trim(first);
                out = v0 == 0 ? first : t + (v0 > 0 ? " + " : " - ") + std::to_string(v0 > 0 ? v0 : -v0);
            }
            reps.push_back({a, a + first.size(), out});
            break;
        }
    }
    // pas de chevauchement (indice dans un indice) : le premier gagne
    std::sort(reps.begin(), reps.end(), [](const Rep& x, const Rep& y) { return x.a < y.a; });
    std::vector<Rep> keep;
    for (auto& r : reps) if (keep.empty() || r.a >= keep.back().b) keep.push_back(r);
    std::string o = code;
    for (auto it = keep.rbegin(); it != keep.rend(); ++it) o.replace(it->a, it->b - it->a, it->t);
    return o;
}

} // namespace xsy
