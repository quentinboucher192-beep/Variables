#include "sheet.h"
#include <algorithm>
#include <cctype>
#include <climits>
#include <cmath>
#include <regex>
#include <set>
#include "xml.h"

namespace xsy {

static const int COL_NAME = 0, COL_TYPE = 1, COL_ADDR = 2, COL_INIT = 3, COL_COMMENT = 4;

// ------------------------------------------------------------------ chargement et colonnes

void Sheet::load(Document d, const std::string& path) {
    doc = std::move(d);
    filePath = path;
    expanded.clear();
    extras.clear();
    undoStack.clear();
    redoStack.clear();
    modified = false;
    setupColumns();
    rebuildRows();
    validate();
}

void Sheet::setupColumns() {
    columns.clear();
    columns.push_back({COL_NAME, ColKind::Name, "Nom", "", 280, true});
    columns.push_back({COL_TYPE, ColKind::Type, "Type", "", 210, true});
    columns.push_back({COL_ADDR, ColKind::Address, "Adresse", "", 110, true});
    columns.push_back({COL_INIT, ColKind::Init, "Valeur init.", "", 100, true});
    columns.push_back({COL_COMMENT, ColKind::Comment, "Commentaire", "", 380, true});
    std::vector<std::string> attrs;
    for (auto& v : doc.vars)
        for (auto& a : v.attrs)
            if (std::find(attrs.begin(), attrs.end(), a.name) == attrs.end()) attrs.push_back(a.name);
    if (std::find(attrs.begin(), attrs.end(), "TimeStampSource") == attrs.end()) attrs.push_back("TimeStampSource");
    int id = COL_COMMENT + 1;
    for (auto& a : attrs) columns.push_back({id++, ColKind::Attr, a, a, 120, true});
    columns.push_back({id++, ColKind::Work, "Travail", "", 140, true});
}

const Column* Sheet::column(int id) const {
    for (auto& c : columns) if (c.id == id) return &c;
    return nullptr;
}

int Sheet::columnIndex(int id) const {
    for (size_t i = 0; i < columns.size(); ++i) if (columns[i].id == id) return (int)i;
    return -1;
}

int Sheet::addWorkColumn(const std::string& title) {
    int id = 0;
    for (auto& c : columns) id = std::max(id, c.id + 1);
    int n = 1;
    for (auto& c : columns) if (c.kind == ColKind::Work) ++n;
    columns.push_back({id, ColKind::Work, title.empty() ? "Travail " + std::to_string(n) : title, "", 140, true});
    return id;
}

void Sheet::removeColumn(int colId) {
    const Column* c = column(colId);
    if (!c || c->kind != ColKind::Work) return;
    for (auto it = extras.begin(); it != extras.end();) {
        if (it->first.second == colId) it = extras.erase(it); else ++it;
    }
    columns.erase(columns.begin() + columnIndex(colId));
}

// ------------------------------------------------------------------ lignes

bool Sheet::passesFilter(const Variable& v) const {
    return passesPanelFilter(v) && (colFilters.empty() || passesColumnFilters(v));
}

bool Sheet::passesPanelFilter(const Variable& v) const {
    if (!quickFilter.empty()) {
        std::string q = toUpper(quickFilter);
        if (toUpper(v.name).find(q) == std::string::npos && toUpper(v.type).find(q) == std::string::npos &&
            toUpper(v.address).find(q) == std::string::npos && toUpper(v.comment).find(q) == std::string::npos) return false;
    }
    TypeInfo t = parseType(v.type);
    std::string base = t.kind == TypeInfo::Array ? toUpper(trim(t.elemType)) : toUpper(t.name);
    switch (filter) {
        case Filter::All: return true;
        case Filter::Arrays: return t.kind == TypeInfo::Array;
        case Filter::DdtInstances: return doc.ddts.count(base) > 0;
        case Filter::DfbInstances: return doc.dfbs.count(base) > 0 || isKnownEfb(base);
        case Filter::Addressed: return !v.address.empty();
        case Filter::Errors:
            for (auto& i : issues) if (i.row.var == v.id) return true;
            return false;
    }
    return true;
}

void Sheet::addChildren(const Variable& v, const std::string& path, const std::string& type, int depth) {
    auto kids = doc.children(type);
    long ci = 0;
    for (auto& c : kids) {
        Row r;
        r.key = {v.id, joinPath(path, c.label)};
        r.depth = depth;
        r.label = c.label;
        r.type = c.type;
        r.section = c.section;
        r.container = doc.hasChildren(c.type);
        r.isIndex = c.isIndex;
        r.childIndex = ci++;
        if (c.isIndex) {
            TypeInfo t = parseType(type);
            r.index = t.dims.empty() ? 0 : t.dims[0].first + c.index / std::max<long>(1, t.count() / (t.dims[0].second - t.dims[0].first + 1));
        }
        r.expanded = r.container && expanded.count(r.key.str());
        rows.push_back(r);
        if (r.expanded) addChildren(v, r.key.path, c.type, depth + 1);
    }
}

void Sheet::rebuildRows() {
    rows.clear();
    for (auto& v : doc.vars) {
        if (!passesFilter(v)) continue;
        Row r;
        r.key = {v.id, ""};
        r.label = v.name;
        r.type = v.type;
        r.container = v.type != "#ELEMENT" && doc.hasChildren(v.type);
        r.expanded = r.container && expanded.count(r.key.str());
        rows.push_back(r);
        if (r.expanded) addChildren(v, "", v.type, 1);
    }
}

void Sheet::toggle(int i) {
    if (i < 0 || i >= (int)rows.size() || !rows[i].container) return;
    setExpanded(rows[i].key, !rows[i].expanded);
}

void Sheet::setExpanded(const RowKey& k, bool on) {
    if (on) expanded.insert(k.str()); else expanded.erase(k.str());
    rebuildRows();
}

void Sheet::expandAll(bool on) {
    if (!on) { expanded.clear(); rebuildRows(); return; }
    // déplie un niveau (les variables) — tout déplier récursivement pourrait faire des centaines de milliers de lignes
    for (auto& v : doc.vars) if (doc.hasChildren(v.type)) expanded.insert(RowKey{v.id, ""}.str());
    rebuildRows();
}

int Sheet::rowOf(const RowKey& k) const {
    for (size_t i = 0; i < rows.size(); ++i) if (rows[i].key == k) return (int)i;
    return -1;
}

std::string Sheet::revealRow(const RowKey& k) {
    const Variable* v = doc.find(k.var);
    if (!v) return "ligne introuvable";
    if (!passesFilter(*v)) { filter = Filter::All; quickFilter.clear(); if (activeColumnFilters()) filtersCleared = true; colFilters.clear(); }
    std::string p;
    auto segs = splitPath(k.path);
    expanded.insert(RowKey{k.var, ""}.str());
    for (size_t i = 0; i + 1 < segs.size(); ++i) {
        p = joinPath(p, segs[i]);
        expanded.insert(RowKey{k.var, p}.str());
    }
    if (segs.empty()) expanded.erase(RowKey{k.var, ""}.str()), expanded.insert(RowKey{k.var, ""}.str());
    rebuildRows();
    return "";
}

// ------------------------------------------------------------------ cellules

bool Sheet::editable(const RowKey& k, int colId) const {
    const Column* c = column(colId);
    const Variable* v = doc.find(k.var);
    if (!c || !v || v->type == "#ELEMENT") return false;
    if (c->kind == ColKind::Work) return true;
    if (k.path.empty()) {
        if (c->kind == ColKind::Init) return parseType(v->type).kind == TypeInfo::Elementary;
        return true;
    }
    if (c->kind == ColKind::Init) return parseType(doc.typeAt(*v, k.path)).kind == TypeInfo::Elementary;
    if (c->kind == ColKind::Comment) return !doc.typeAt(*v, k.path).empty();   // commentaire propre à chaque élément
    return false;
}

bool Sheet::inheritedComment(const RowKey& k) const {
    if (k.path.empty()) return false;
    const Variable* v = doc.find(k.var);
    return v && !v->elemComment(k.path);
}

std::string Sheet::value(const RowKey& k, int colId) const {
    auto it = extras.find({k.str(), colId});
    if (it != extras.end() && !it->second.formula.empty()) return it->second.cache;
    const Column* c = column(colId);
    const Variable* v = doc.find(k.var);
    if (!c || !v) return "";
    if (c->kind == ColKind::Work) return it != extras.end() ? it->second.work : "";
    if (k.path.empty()) {
        switch (c->kind) {
            case ColKind::Name: return v->name;
            case ColKind::Type: return v->type == "#ELEMENT" ? "(élément XML conservé)" : v->type;
            case ColKind::Address: return v->address;
            case ColKind::Init: return v->init;
            case ColKind::Comment: return v->comment;
            case ColKind::Attr: { auto* a = v->attr(c->attrName); return a ? *a : ""; }
            default: return "";
        }
    }
    switch (c->kind) {
        case ColKind::Name: { auto segs = splitPath(k.path); return segs.empty() ? "" : segs.back(); }
        case ColKind::Type: return doc.typeAt(*v, k.path);
        case ColKind::Init: { auto* e = v->elemInit(k.path); return e ? *e : ""; }
        case ColKind::Comment: { auto* e = v->elemComment(k.path); return e ? *e : doc.commentAt(*v, k.path); }
        default: return "";
    }
}

bool Sheet::isFormula(const RowKey& k, int colId) const {
    auto it = extras.find({k.str(), colId});
    return it != extras.end() && !it->second.formula.empty();
}

std::string Sheet::internalFormula(const RowKey& k, int colId) const {
    auto it = extras.find({k.str(), colId});
    return it == extras.end() ? "" : it->second.formula;
}

std::string Sheet::raw(const RowKey& k, int colId) const {
    auto it = extras.find({k.str(), colId});
    if (it != extras.end() && !it->second.formula.empty()) return formulaToDisplay(it->second.formula, host());
    return value(k, colId);
}

std::string Sheet::pathText(const RowKey& k) const {
    const Variable* v = doc.find(k.var);
    if (!v) return "";
    if (k.path.empty()) return v->name;
    return v->name + (k.path[0] == '[' ? k.path : "." + k.path);
}

std::string Sheet::setDirect(const RowKey& k, int colId, const std::string& val) {
    const Column* c = column(colId);
    Variable* v = doc.find(k.var);
    if (!c || !v) return "cellule introuvable";
    if (c->kind == ColKind::Work) {
        auto& e = extras[{k.str(), colId}];
        e.work = val;
        if (e.formula.empty() && e.work.empty()) extras.erase({k.str(), colId});
        return "";
    }
    if (k.path.empty()) {
        switch (c->kind) {
            case ColKind::Name: v->name = trim(val); break;
            case ColKind::Type: {
                std::string old = v->type;
                v->type = trim(val);
                if (!iequals(old, v->type)) expanded.erase(RowKey{v->id, ""}.str());
                break;
            }
            case ColKind::Address: v->address = trim(val); break;
            case ColKind::Init: v->init = trim(val); v->hasInit = !v->init.empty(); break;
            case ColKind::Comment: v->comment = val; v->hasComment = !val.empty(); break;
            case ColKind::Attr: v->setAttr(c->attrName, trim(val)); break;
            default: break;
        }
        v->dirty = true;
        return "";
    }
    if (c->kind == ColKind::Init) { v->setElemInit(k.path, trim(val)); v->dirty = true; return ""; }
    if (c->kind == ColKind::Comment) {
        // identique au commentaire du type (ou vide) : l'élément reprend celui du type
        v->setElemComment(k.path, val == doc.commentAt(*v, k.path) ? "" : val);
        v->dirty = true;
        return "";
    }
    return "cellule non modifiable";
}

std::string Sheet::set(const RowKey& k, int colId, const std::string& text, long n, bool doRecalc) {
    if (!editable(k, colId)) return "cette cellule n'est pas modifiable";
    auto key = std::make_pair(k.str(), colId);
    if (text.size() > 1 && text[0] == '=') {
        std::string internal, err;
        if (!formulaToInternal(text, host(), internal, err)) return "formule : " + err;
        return setInternalFormula(k, colId, internal, n);
    }
    auto it = extras.find(key);
    if (it != extras.end()) {
        it->second.formula.clear();
        it->second.cache.clear();
        if (it->second.work.empty()) extras.erase(it);
    }
    std::string r = setDirect(k, colId, text);
    modified = true;
    if (doRecalc) { recalc(); }
    return r;
}

std::string Sheet::setInternalFormula(const RowKey& k, int colId, const std::string& internal, long n) {
    auto& e = extras[{k.str(), colId}];
    e.formula = internal.empty() || internal[0] != '=' ? "=" + internal : internal;
    e.n = n;
    modified = true;
    recalc();
    return "";
}

void Sheet::recalc() {
    FormulaHost h = host();
    bool changed = true;
    int pass = 0;
    for (; changed && pass < 12; ++pass) {
        changed = false;
        for (auto& [key, e] : extras) {
            if (e.formula.empty()) continue;
            size_t bar = key.first.find('|');
            RowKey rk{std::stoull(key.first.substr(0, bar)), key.first.substr(bar + 1)};
            if (!doc.find(rk.var)) continue;
            Value v = formulaEval(e.formula, h, context(rk, key.second));
            std::string s = v.toString();
            if (s != e.cache) {
                e.cache = s;
                changed = true;
                const Column* c = column(key.second);
                if (c && c->kind != ColKind::Work && v.kind != Value::Err) setDirect(rk, key.second, s);
            }
        }
    }
    if (changed) {  // ne se stabilise pas : référence circulaire
        for (auto& [key, e] : extras) if (!e.formula.empty()) e.cache = "#CYCLE!";
    }
}

FormulaHost Sheet::host() const {
    FormulaHost h;
    h.resolveA1 = [this](long row, int col, CellRef& out) {
        if (row < 1 || row > (long)rows.size() || !column(col)) return false;
        out.var = rows[row - 1].key.var;
        out.path = rows[row - 1].key.path;
        out.col = col;
        return true;
    };
    h.resolvePath = [this](const std::string& p, int col, CellRef& out) {
        size_t cut = p.find_first_of(".[");
        std::string name = trim(p.substr(0, cut));
        int vi = doc.indexOfName(name);
        if (vi < 0 || !column(col)) return false;
        std::string rest = cut == std::string::npos ? "" : p.substr(cut);
        if (!rest.empty() && rest[0] == '.') rest = rest.substr(1);
        out.var = doc.vars[vi].id;
        out.path = rest;
        out.col = col;
        return true;
    };
    h.rowNumberOf = [this](const CellRef& r) { return (long)rowOf(RowKey{r.var, r.path}) + 1; };
    h.colIndexOf = [](const CellRef& r) { return r.col; };
    h.pathTextOf = [this](const CellRef& r) { return pathText(RowKey{r.var, r.path}); };
    h.valueOf = [this](const CellRef& r) {
        std::string s = value(RowKey{r.var, r.path}, r.col);
        if (s.empty()) return Value();
        if (s[0] == '#' && (s.rfind("#VALEUR", 0) == 0 || s.rfind("#REF", 0) == 0 || s.rfind("#DIV", 0) == 0 || s.rfind("#NOM", 0) == 0 || s.rfind("#CYCLE", 0) == 0 || s.rfind("#ERREUR", 0) == 0 || s.rfind("#N/A", 0) == 0))
            return Value::error(s);
        std::string t = s;
        for (auto& c : t) if (c == ',') c = '.';
        char* e = nullptr;
        double d = std::strtod(t.c_str(), &e);
        if (*e == 0 && !t.empty() && (std::isdigit((unsigned char)t[0]) || t[0] == '-' || t[0] == '.')) return Value::number(d);
        return Value::text(s);
    };
    h.range = [this](const CellRef& a, const CellRef& b) {
        std::vector<CellRef> out;
        int ra = rowOf(RowKey{a.var, a.path}), rb = rowOf(RowKey{b.var, b.path});
        if (ra < 0 || rb < 0) return out;
        if (ra > rb) std::swap(ra, rb);
        int ca = std::min(a.col, b.col), cb = std::max(a.col, b.col);
        for (int r = ra; r <= rb; ++r)
            for (auto& c : columns)
                if (c.id >= ca && c.id <= cb) out.push_back(CellRef{rows[r].key.var, rows[r].key.path, c.id, false, false});
        return out;
    };
    return h;
}

EvalContext Sheet::context(const RowKey& k, int colId) const {
    EvalContext c;
    c.self = CellRef{k.var, k.path, colId, false, false};
    auto it = extras.find({k.str(), colId});
    c.n = it != extras.end() ? it->second.n : 0;
    c.rowNumber = rowOf(k) + 1;
    c.colNumber = colId + 1;
    c.path = pathText(k);
    const Variable* v = doc.find(k.var);
    if (!v) return c;
    if (k.path.empty()) { c.name = v->name; c.type = v->type; return c; }
    auto segs = splitPath(k.path);
    c.name = segs.back();
    c.type = doc.typeAt(*v, k.path);
    std::string parentPath;
    for (size_t i = 0; i + 1 < segs.size(); ++i) parentPath = joinPath(parentPath, segs[i]);
    c.parent = pathText(RowKey{k.var, parentPath});
    if (segs.back()[0] == '[') {
        c.hasIndex = true;
        c.index = std::strtol(segs.back().c_str() + 1, nullptr, 10);
    }
    return c;
}

// ------------------------------------------------------------------ séries

std::vector<std::string> continueSeries(const std::vector<std::string>& s, int count, bool copyOnly) {
    std::vector<std::string> out;
    if (s.empty() || count <= 0) return out;
    size_t m = s.size();
    auto cycle = [&]() { for (int k = 0; k < count; ++k) out.push_back(s[k % m]); return out; };
    if (copyOnly) return cycle();
    // tous des nombres ?
    std::vector<double> nums;
    bool allNum = true;
    for (auto& x : s) {
        std::string t = trim(x);
        for (auto& c : t) if (c == ',') c = '.';
        char* e = nullptr;
        double d = std::strtod(t.c_str(), &e);
        if (t.empty() || *e) { allNum = false; break; }
        nums.push_back(d);
    }
    if (allNum) {
        double step = m >= 2 ? nums[m - 1] - nums[m - 2] : 1;
        for (int k = 1; k <= count; ++k) out.push_back(formatNumber(nums[m - 1] + step * k));
        return out;
    }
    // deux exemples ou plus avec plusieurs nombres : chaque nombre suit son propre pas
    // (« bit 0 - pompe 1 », « bit 1 - pompe 2 » → « bit 2 - pompe 3 »…)
    if (m >= 2) {
        struct Tok { std::vector<std::string> text; std::vector<long long> num; std::vector<size_t> width; };
        auto split = [](const std::string& x) {
            Tok t;
            std::string cur;
            size_t i = 0;
            while (i < x.size()) {
                if (std::isdigit((unsigned char)x[i])) {
                    size_t j = i;
                    while (j < x.size() && std::isdigit((unsigned char)x[j])) ++j;
                    if (j - i > 18) { cur += x.substr(i, j - i); i = j; continue; }
                    t.text.push_back(cur);
                    cur.clear();
                    t.num.push_back(std::stoll(x.substr(i, j - i)));
                    t.width.push_back(j - i);
                    i = j;
                } else cur += x[i++];
            }
            t.text.push_back(cur);
            return t;
        };
        Tok a = split(s[m - 2]), b = split(s[m - 1]);
        if (b.num.size() >= 2 && a.num.size() == b.num.size() && a.text == b.text) {
            std::vector<long long> d(b.num.size());
            bool moves = false;
            for (size_t i = 0; i < d.size(); ++i) { d[i] = b.num[i] - a.num[i]; if (d[i]) moves = true; }
            if (moves) {
                for (int k = 1; k <= count; ++k) {
                    std::string r;
                    for (size_t i = 0; i < b.num.size(); ++i) {
                        long long v = b.num[i] + d[i] * k;
                        std::string n = std::to_string(v < 0 ? -v : v);
                        bool padded = b.width[i] > 1 && b.width[i] > std::to_string(b.num[i]).size();
                        while (padded && n.size() < b.width[i]) n.insert(n.begin(), '0');
                        r += b.text[i] + (v < 0 ? "-" : "") + n;
                    }
                    out.push_back(r + b.text.back());
                }
                return out;
            }
        }
    }
    // textes numérotés : même texte autour du dernier nombre
    std::string u = toUpper(trim(s.back()));
    if (u == "TRUE" || u == "FALSE") return cycle();
    size_t p, l;
    long long v;
    if (!lastNumber(s.back(), p, l, v)) return cycle();
    long long step = 1;
    if (m >= 2) {
        size_t p2, l2;
        long long v2;
        if (lastNumber(s[m - 2], p2, l2, v2) && s[m - 2].substr(0, p2) == s.back().substr(0, p) && s[m - 2].substr(p2 + l2) == s.back().substr(p + l))
            step = v - v2;
        else return cycle();
        if (step == 0) return cycle();
    }
    for (int k = 1; k <= count; ++k) out.push_back(incrementLastNumber(s.back(), step * k));
    return out;
}

std::string applyPattern(const std::string& pattern, long n) {
    static const std::regex re("\\{n(?::(0+))?\\}");
    std::string out;
    auto begin = std::sregex_iterator(pattern.begin(), pattern.end(), re);
    size_t last = 0;
    for (auto it = begin; it != std::sregex_iterator(); ++it) {
        out += pattern.substr(last, it->position() - last);
        std::string num = std::to_string(n < 0 ? -n : n);
        size_t w = (*it)[1].matched ? (*it)[1].length() : 0;
        while (num.size() < w) num.insert(num.begin(), '0');
        out += (n < 0 ? "-" : "") + num;
        last = it->position() + it->length();
    }
    return out + pattern.substr(last);
}

std::vector<std::string> Sheet::seriesFor(const std::vector<RowKey>& src, int colId, int count, bool copyOnly, std::vector<std::string>* formulas, long* nStart) const {
    std::vector<std::string> samples;
    bool anyFormula = false;
    for (auto& k : src) {
        samples.push_back(value(k, colId));
        if (isFormula(k, colId)) anyFormula = true;
    }
    if (anyFormula && formulas) {
        formulas->clear();
        for (auto& k : src) formulas->push_back(internalFormula(k, colId));
        if (nStart) {
            auto it = extras.find({src.back().str(), colId});
            *nStart = it != extras.end() ? it->second.n : 0;
        }
        return {};
    }
    const Column* c = column(colId);
    if (c && c->kind == ColKind::Type) copyOnly = true;
    return continueSeries(samples, count, copyOnly);
}

// ------------------------------------------------------------------ étirement

Sheet::FillPlan Sheet::planFill(int r0, int r1, const std::vector<int>& colIds, int rTarget, bool copyOnly) const {
    FillPlan p;
    if (r0 > r1) std::swap(r0, r1);
    if (r0 < 0 || r1 >= (int)rows.size() || rTarget <= r1 || colIds.empty()) return p;
    p.count = rTarget - r1;
    bool allVars = true, allElems = true;
    uint64_t var = rows[r0].key.var;
    for (int r = r0; r <= r1; ++r) {
        if (!rows[r].key.path.empty()) allVars = false;
        if (rows[r].key.path.empty() || !rows[r].isIndex || rows[r].depth != 1 || rows[r].key.var != var) allElems = false;
    }
    bool hasName = std::find(colIds.begin(), colIds.end(), COL_NAME) != colIds.end();
    std::vector<RowKey> src;
    for (int r = r0; r <= r1; ++r) src.push_back(rows[r].key);
    if (allVars && hasName) {
        p.mode = FillPlan::NewVariables;
        p.preview = seriesFor(src, COL_NAME, p.count, copyOnly, nullptr, nullptr);
        std::vector<std::string> addr = seriesFor(src, COL_ADDR, p.count, copyOnly, nullptr, nullptr);
        // mêmes noms que ceux réellement créés : suffixe _2, _3… si le nom existe déjà
        std::set<std::string> taken;
        int renamed = 0;
        for (auto& nm : p.preview) {
            auto busy = [&](const std::string& n) { return doc.indexOfName(n) >= 0 || taken.count(toUpper(n)); };
            std::string u = nm;
            for (int k = 2; busy(u); ++k) u = nm + "_" + std::to_string(k);
            if (u != nm) ++renamed;
            taken.insert(toUpper(u));
            nm = u;
        }
        std::string first = p.preview.empty() ? "" : p.preview.front(), last = p.preview.empty() ? "" : p.preview.back();
        p.summary = "+" + std::to_string(p.count) + (p.count > 1 ? " variables · " : " variable · ") + first + (p.count > 1 ? " … " + last : "");
        if (!addr.empty() && !addr.front().empty()) p.summary += " · " + addr.front() + (p.count > 1 ? " … " + addr.back() : "");
        if (renamed) p.summary += " · " + std::to_string(renamed) + (renamed > 1 ? " noms déjà pris → suffixe _2" : " nom déjà pris → suffixe _2");
        return p;
    }
    if (allElems) {
        const Variable* v = doc.find(var);
        TypeInfo t = v ? parseType(v->type) : TypeInfo();
        if (v && t.kind == TypeInfo::Array && t.dims.size() == 1) {
            long lastIdx = rows[r1].index;
            long need = lastIdx + p.count - t.dims[0].second;
            if (need > 0) {
                p.mode = FillPlan::ExtendArray;
                p.summary = "Tableau agrandi : ARRAY[" + std::to_string(t.dims[0].first) + ".." + std::to_string(t.dims[0].second + need) + "] (+" + std::to_string(need) + " éléments)";
                return p;
            }
        }
    }
    p.mode = FillPlan::Overwrite;
    p.summary = "Remplir " + std::to_string(p.count) + " ligne" + (p.count > 1 ? "s" : "");
    return p;
}

void Sheet::applyFill(int r0, int r1, const std::vector<int>& colIds, int rTarget, bool copyOnly) {
    if (r0 > r1) std::swap(r0, r1);
    FillPlan plan = planFill(r0, r1, colIds, rTarget, copyOnly);
    if (plan.mode == FillPlan::None) return;
    checkpoint(plan.mode == FillPlan::NewVariables ? "Étirer (nouvelles variables)" : plan.mode == FillPlan::ExtendArray ? "Étirer (agrandir le tableau)" : "Étirer");
    std::vector<RowKey> src;
    for (int r = r0; r <= r1; ++r) src.push_back(rows[r].key);
    int count = plan.count;
    int m = (int)src.size();

    // valeurs ou formules par colonne
    struct ColSeries { int col; std::vector<std::string> values; std::vector<std::string> formulas; long n0 = 0; };
    std::vector<ColSeries> series;
    std::vector<int> cols = colIds;
    if (plan.mode == FillPlan::NewVariables) {
        for (int c : {COL_ADDR, COL_COMMENT}) if (std::find(cols.begin(), cols.end(), c) == cols.end()) cols.push_back(c);
    }
    for (int c : cols) {
        ColSeries s;
        s.col = c;
        bool selected = std::find(colIds.begin(), colIds.end(), c) != colIds.end();
        std::vector<RowKey> from = selected ? src : std::vector<RowKey>{src.back()};
        s.values = seriesFor(from, c, count, copyOnly, &s.formulas, &s.n0);
        series.push_back(std::move(s));
    }

    std::vector<RowKey> targets;
    if (plan.mode == FillPlan::NewVariables) {
        const Variable* lastV = doc.find(src.back().var);
        int pos = doc.indexOf(src.back().var) + 1;
        auto nameSeries = std::find_if(series.begin(), series.end(), [](const ColSeries& s) { return s.col == COL_NAME; });
        for (int k = 0; k < count; ++k) {
            const Variable* sv = doc.find(src[k % m].var);   // le groupe se répète : chaque copie garde le type de sa ligne
            Variable nv = sv ? *sv : *lastV;
            nv.raw.clear();
            std::string nm = nameSeries != series.end() && k < (int)nameSeries->values.size() ? nameSeries->values[k] : lastV->name + "_" + std::to_string(k + 1);
            nv.name = doc.uniqueName(nm);
            Variable& added = doc.add(nv, pos + k);
            targets.push_back(RowKey{added.id, ""});
        }
        rebuildRows();
    } else if (plan.mode == FillPlan::ExtendArray) {
        Variable* v = doc.find(src.back().var);
        TypeInfo t = parseType(v->type);
        long need = rows[r1].index + count - t.dims[0].second;
        resizeArray(v->id, t.dims[0].first, t.dims[0].second + need, 1);
        expanded.insert(RowKey{v->id, ""}.str());
        rebuildRows();
        for (int k = 1; k <= count; ++k) targets.push_back(RowKey{v->id, "[" + std::to_string(rows[rowOf(src.back())].index + k) + "]"});
    } else {
        for (int r = r1 + 1; r <= rTarget && r < (int)rows.size(); ++r) targets.push_back(rows[r].key);
    }

    FormulaHost h = host();
    for (size_t k = 0; k < targets.size(); ++k) {
        for (auto& s : series) {
            if (!editable(targets[k], s.col)) continue;
            if (!s.formulas.empty()) {
                int si = (int)(k % m);
                int srcRow = rowOf(src[si]);
                int dstRow = rowOf(targets[k]);
                long delta = (srcRow >= 0 && dstRow >= 0) ? dstRow - srcRow : (long)(k + 1);
                std::string f = formulaShift(s.formulas[si], delta, h);
                auto it = extras.find({src[si].str(), s.col});
                long n = (it != extras.end() ? it->second.n : 0) + (long)((k - si) / m + 1) * m;
                if (m == 1) n = s.n0 + (long)k + 1;
                auto& e = extras[{targets[k].str(), s.col}];
                e.formula = f;
                e.n = n;
            } else if (k < s.values.size()) {
                if (s.col == COL_NAME && plan.mode == FillPlan::NewVariables) continue;  // déjà posé (unique)
                setDirect(targets[k], s.col, s.values[k]);
            }
        }
    }
    modified = true;
    recalc();
    validate();
}

// ------------------------------------------------------------------ structure

uint64_t Sheet::insertVariable(int position, const std::string& name, const std::string& type) {
    Variable v;
    v.name = doc.uniqueName(name.empty() ? "NOUVELLE_VAR" : name);
    v.type = type;
    uint64_t id = doc.add(v, position).id;
    modified = true;
    rebuildRows();
    validate();
    return id;
}

void Sheet::deleteVariables(const std::vector<uint64_t>& ids) {
    for (auto id : ids) {
        int i = doc.indexOf(id);
        if (i < 0) continue;
        std::string pre = std::to_string(id) + "|";
        for (auto it = extras.begin(); it != extras.end();) { if (it->first.first.rfind(pre, 0) == 0) it = extras.erase(it); else ++it; }
        doc.vars.erase(doc.vars.begin() + i);
    }
    modified = true;
    rebuildRows();
    recalc();
    validate();
}

std::vector<std::string> Sheet::duplicatePreview(uint64_t id, const DuplicateOptions& o, std::vector<std::string>* addresses,
                                                 std::vector<std::string>* comments, int* conflicts) const {
    std::vector<std::string> names;
    const Variable* v = doc.find(id);
    if (!v) return names;
    int conf = 0;
    for (int i = 0; i < o.count; ++i) {
        long n = o.start + (long)i * o.step;
        std::string nm = o.namePattern.empty() ? incrementLastNumber(v->name, (long long)(i + 1) * o.step) : applyPattern(o.namePattern, n);
        if (o.namePattern.empty() && nm == v->name) nm = v->name + "_" + std::to_string(i + 1);
        if (doc.indexOfName(nm) >= 0 || std::find(names.begin(), names.end(), nm) != names.end()) ++conf;
        names.push_back(nm);
        if (addresses) addresses->push_back(o.addressMode == 0 ? incrementLastNumber(v->address, (long long)(i + 1)) : o.addressMode == 1 ? v->address : "");
        if (comments) comments->push_back(o.commentPattern.empty() ? incrementLastNumber(v->comment, (long long)(i + 1) * o.step) : applyPattern(o.commentPattern, n));
    }
    if (conflicts) *conflicts = conf;
    return names;
}

std::vector<uint64_t> Sheet::duplicate(uint64_t id, const DuplicateOptions& o) {
    std::vector<uint64_t> out;
    const Variable* src = doc.find(id);
    if (!src) return out;
    std::vector<std::string> addr, com;
    auto names = duplicatePreview(id, o, &addr, &com, nullptr);
    Variable base = *src;
    int pos = doc.indexOf(id) + 1;
    std::vector<std::string> used;
    for (size_t i = 0; i < names.size(); ++i) {
        if (doc.indexOfName(names[i]) >= 0 || std::find(used.begin(), used.end(), names[i]) != used.end()) continue;  // existe déjà : ignoré
        Variable nv = base;
        nv.raw.clear();
        nv.name = names[i];
        nv.address = addr[i];
        nv.comment = com[i];
        nv.hasComment = !nv.comment.empty();
        if (!o.copyAttributes) nv.attrs.clear();
        out.push_back(doc.add(nv, pos++).id);
        used.push_back(names[i]);
    }
    modified = true;
    rebuildRows();
    validate();
    return out;
}

// ------------------------------------------------------------------ dupliquer un groupe

std::vector<NumPart> splitNumbers(const std::string& s) {
    std::vector<NumPart> out;
    size_t i = 0;
    while (i < s.size()) {
        if (!std::isdigit((unsigned char)s[i])) { ++i; continue; }
        size_t j = i;
        while (j < s.size() && std::isdigit((unsigned char)s[j])) ++j;
        if (j - i <= 18) out.push_back({i, j - i, std::stoll(s.substr(i, j - i))});
        i = j;
    }
    return out;
}

const char* groupFormulaHelp() {
    return "K = n° de copie (1…N) · I = position dans le groupe (0…M-1) · M = nombre de lignes du groupe · "
           "N = nombre de copies · R = K×M+I (rang global, l'original vaut 0…M-1) · V = valeur d'origine de ce nombre. "
           "Ex. bit : =MOD(R;16) · mot : =10+ENT(R/16) · nom : =V+2*K";
}

// remplace les variables K, I, M, N, R, V (hors guillemets) par leur valeur
static std::string substituteVars(const std::string& f, const std::map<char, long long>& vars) {
    std::string out;
    bool inStr = false;
    size_t i = 0;
    while (i < f.size()) {
        char c = f[i];
        if (c == '"') { inStr = !inStr; out += c; ++i; continue; }
        if (!inStr && (std::isalpha((unsigned char)c) || c == '_')) {
            size_t j = i;
            while (j < f.size() && (std::isalnum((unsigned char)f[j]) || f[j] == '_' || f[j] == '$')) ++j;
            std::string id = f.substr(i, j - i);
            size_t k = j;
            while (k < f.size() && f[k] == ' ') ++k;
            bool call = k < f.size() && f[k] == '(';
            if (id.size() == 1 && !call) {
                auto it = vars.find((char)std::toupper((unsigned char)id[0]));
                if (it != vars.end()) {
                    out += it->second < 0 ? "(" + std::to_string(it->second) + ")" : std::to_string(it->second);
                    i = j;
                    continue;
                }
            }
            out += id;
            i = j;
            continue;
        }
        out += c;
        ++i;
    }
    return out;
}

static bool evalGroupFormula(const std::string& formula, const std::map<char, long long>& vars, std::string& result, std::string& err) {
    std::string f = trim(formula);
    if (f.empty()) { err = "formule vide"; return false; }
    if (f[0] != '=') f = "=" + f;
    f = substituteVars(f, vars);
    FormulaHost h;
    EvalContext ctx;
    std::string internal;
    if (!formulaToInternal(f, h, internal, err)) return false;
    Value v = formulaEval(internal, h, ctx);
    if (v.kind == Value::Err) { err = v.str; return false; }
    if (v.kind == Value::Num) { result = std::to_string((long long)std::llround(v.num)); return true; }
    if (v.kind == Value::Bool || v.kind == Value::Empty) {
        err = "le résultat doit être un nombre (« " + v.toString() + " » : formule mal fermée ou comparaison ?)";
        return false;
    }
    result = v.toString();
    return true;
}

static std::string formatPart(long long v, const NumPart& orig) {
    std::string n = std::to_string(v < 0 ? -v : v);
    bool padded = orig.len > std::to_string(orig.value).size();   // zéros en tête dans l'original (E01)
    while (padded && n.size() < orig.len) n.insert(n.begin(), '0');
    return (v < 0 ? "-" : "") + n;
}

// Applique les règles aux nombres d'un texte. nameMap : valeur d'origine -> nouvelle valeur des nombres du nom (FollowName).
static std::string applyPartRules(const std::string& text, const std::vector<PartRule>& rules, const std::vector<long long>& spans,
                                  std::map<char, long long> vars, const std::map<long long, std::string>* nameMap, std::string& err,
                                  PartRule::Mode fallback) {
    auto parts = splitNumbers(text);
    std::string out;
    size_t last = 0;
    for (size_t p = 0; p < parts.size(); ++p) {
        const NumPart& np = parts[p];
        PartRule r;
        r.mode = fallback;
        if (p < rules.size()) r = rules[p];
        long long K = vars['K'], V = np.value;
        std::string rep;
        switch (r.mode) {
            case PartRule::Keep: rep = text.substr(np.pos, np.len); break;
            case PartRule::Series: rep = formatPart(V + (p < spans.size() ? spans[p] : 1) * K, np); break;
            case PartRule::PerCopy: rep = formatPart(V + r.step * K, np); break;
            case PartRule::FollowName: {
                auto it = nameMap ? nameMap->find(V) : (std::map<long long, std::string>::const_iterator{});
                if (nameMap && it != nameMap->end()) {
                    long long nv = std::atoll(it->second.c_str());
                    rep = formatPart(nv, np);
                } else rep = text.substr(np.pos, np.len);
                break;
            }
            case PartRule::Formula: {
                vars['V'] = V;
                std::string e;
                if (!evalGroupFormula(r.formula, vars, rep, e)) { err = "nombre " + std::to_string(p + 1) + " : " + e; rep = text.substr(np.pos, np.len); }
                else if (!rep.empty() && (std::isdigit((unsigned char)rep[0]) || rep[0] == '-')) {
                    char* end = nullptr;
                    long long x = std::strtoll(rep.c_str(), &end, 10);
                    if (end && !*end) rep = formatPart(x, np);
                }
                break;
            }
        }
        out += text.substr(last, np.pos - last) + rep;
        last = np.pos + np.len;
    }
    return out + text.substr(last);
}

long Sheet::storageUnits(const std::string& type, bool bits) const {
    TypeInfo t = parseType(type);
    if (bits) return t.kind == TypeInfo::Array ? std::max<long>(1, t.count()) : 1;
    return std::max<long>(1, (storageBytes(type) + 1) / 2);
}

// Taille en octets. Les champs de 2 octets ou plus d'un DDT commencent sur un octet pair (alignement 16 bits) ;
// sur M580 l'alignement peut être plus large : la taille d'un DDT est alors une estimation basse.
long Sheet::storageBytes(const std::string& type) const {
    TypeInfo t = parseType(type);
    if (t.kind == TypeInfo::Array) {
        long e = storageBytes(t.elemType);
        if (e > 1 && e % 2) ++e;
        return std::max<long>(1, t.count()) * e;
    }
    if (t.kind == TypeInfo::Elementary) {
        std::string u = toUpper(t.name);
        if (u == "BOOL" || u == "EBOOL" || u == "BYTE" || u == "SINT" || u == "USINT") return 1;
        if (u == "DINT" || u == "UDINT" || u == "DWORD" || u == "REAL" || u == "TIME" || u == "DATE" || u == "TOD" || u == "TIME_OF_DAY") return 4;
        if (u == "DT" || u == "DATE_AND_TIME" || u == "LREAL" || u == "LINT" || u == "ULINT" || u == "LWORD") return 8;
        if (u.rfind("STRING", 0) == 0) return (t.stringLen > 0 ? t.stringLen : 16) + 1;
        return 2;
    }
    auto it = doc.ddts.find(toUpper(t.name));
    if (it != doc.ddts.end()) {
        long off = 0;
        for (auto& f : it->second.fields) {
            long b = storageBytes(f.type);
            if (b >= 2 && off % 2) ++off;
            off += b;
        }
        return std::max<long>(2, off + off % 2);
    }
    return 2;
}

std::vector<long> Sheet::ddtFieldOffsets(const std::string& type) const {
    std::vector<long> out;
    TypeInfo t = parseType(type);
    if (t.kind != TypeInfo::Named) return out;
    auto it = doc.ddts.find(toUpper(t.name));
    if (it == doc.ddts.end()) return out;
    long off = 0;
    for (auto& f : it->second.fields) {   // mêmes règles que storageBytes
        long b = storageBytes(f.type);
        if (b >= 2 && off % 2) ++off;
        out.push_back(off);
        off += b;
    }
    return out;
}

// ------------------------------------------------------------------ carte mémoire

const char* memZoneName(int z) {
    static const char* n[] = {"%M", "%MW", "%KW", "%S", "%SW", "E/S"};
    return z >= 0 && z < ZoneCount ? n[z] : "?";
}

bool memZoneIsWords(int z) { return z == ZoneMW || z == ZoneKW || z == ZoneSW; }

std::string memAddress(int z, long long bit, bool asBit) {
    if (memZoneIsWords(z)) {
        std::string a = memZoneName(z) + std::to_string(bit / 16);
        return asBit ? a + "." + std::to_string(bit % 16) : a;
    }
    return memZoneName(z) + std::to_string(bit);
}

bool Sheet::spanFor(const std::string& address, const std::string& type, MemSpan& out) const {
    static const std::regex wordBit("^%([MKS])W(\\d+)\\.(\\d+)$", std::regex::icase);
    static const std::regex mem("^%([MKS])([WDF]?)(\\d+)$", std::regex::icase);
    static const std::regex topo("^%(I|Q|CH)(W|D|F|B|X)?(\\\\[0-9]+(\\.[0-9]+)*\\\\)?[0-9]+(\\.[0-9]+)*(\\.ERR)?$", std::regex::icase);
    std::string a = trim(address);
    if (a.empty()) return false;
    auto zoneOf = [](char c, bool words) {
        c = (char)std::toupper((unsigned char)c);
        if (c == 'M') return words ? ZoneMW : ZoneM;
        if (c == 'K') return ZoneKW;   // %K seul n'existe pas : rangé avec les mots constants
        return words ? ZoneSW : ZoneS;
    };
    std::smatch m;
    try {
        if (std::regex_match(a, m, wordBit)) {
            long long b = std::stoll(m[3].str());
            if (b > 15) return false;
            out.zone = zoneOf(m[1].str()[0], true);
            out.start = std::stoll(m[2].str()) * 16 + b;
            out.len = storageUnits(type, true);
            out.wordBit = true;
        } else if (std::regex_match(a, m, mem)) {
            std::string w = toUpper(m[2].str());
            long long i = std::stoll(m[3].str());
            if (w.empty() && toUpper(m[1].str()) != "K") {   // %M, %S : un bit par élément
                out.zone = zoneOf(m[1].str()[0], false);
                out.start = i;
                out.len = storageUnits(type, true);
            } else {
                out.zone = zoneOf(m[1].str()[0], true);
                long words = storageUnits(type, false);
                if (w == "D" || w == "F") words = std::max<long>(2, words);
                out.start = i * 16;
                out.len = (long long)words * 16;
            }
            out.wordBit = false;
        } else if (std::regex_match(a, topo)) {
            out.zone = ZoneIO;
            out.start = 0;
            out.len = 1;
            out.wordBit = false;
            out.address = toUpper(a);
        } else
            return false;
    } catch (...) {
        return false;   // nombre trop grand
    }
    return true;
}

std::vector<MemSpan> Sheet::memorySpans() const {
    std::vector<MemSpan> out;
    for (auto& v : doc.vars) {
        if (v.type == "#ELEMENT" || v.address.empty()) continue;
        MemSpan sp;
        if (!spanFor(v.address, v.type, sp)) continue;
        sp.var = v.id;
        out.push_back(sp);
    }
    return out;
}

static bool spansConflict(const MemSpan& x, const MemSpan& y) {
    if (x.zone != y.zone) return false;
    if (x.zone == ZoneIO) return x.address == y.address;
    if (x.wordBit != y.wordBit) return false;   // un mot et ses bits (%MW10 et %MW10.3) : alias voulu
    return x.start < y.end() && y.start < x.end();
}

std::vector<MemOverlap> Sheet::memoryOverlaps(const std::vector<MemSpan>& spans) const {
    std::vector<MemOverlap> out;
    std::vector<size_t> idx(spans.size());
    for (size_t i = 0; i < idx.size(); ++i) idx[i] = i;
    std::sort(idx.begin(), idx.end(), [&](size_t a, size_t b) {
        const MemSpan &x = spans[a], &y = spans[b];
        if (x.zone != y.zone) return x.zone < y.zone;
        if (x.zone == ZoneIO && x.address != y.address) return x.address < y.address;
        return x.start < y.start;
    });
    std::vector<size_t> active;   // même zone, encore ouvertes
    int zone = -1;
    for (size_t i : idx) {
        const MemSpan& s = spans[i];
        if (s.zone != zone) { active.clear(); zone = s.zone; }
        if (s.zone == ZoneIO) {
            if (!active.empty() && spans[active.back()].address != s.address) active.clear();
        } else {
            active.erase(std::remove_if(active.begin(), active.end(), [&](size_t a) { return spans[a].end() <= s.start; }), active.end());
        }
        for (size_t a : active)
            if (spansConflict(spans[a], s)) {
                MemOverlap o;
                o.a = spans[a].var;
                o.b = s.var;
                o.zone = s.zone;
                o.start = std::max(spans[a].start, s.start);
                o.len = std::min(spans[a].end(), s.end()) - o.start;
                out.push_back(o);
            }
        active.push_back(i);
    }
    return out;
}

long long Sheet::firstFree(const std::vector<MemSpan>& spans, int zone, long long lenBits, long long from, long long align) const {
    if (align < 1) align = 1;
    if (lenBits < 1) lenBits = 1;
    std::vector<std::pair<long long, long long>> used;
    for (auto& s : spans) if (s.zone == zone) used.push_back({s.start, s.end()});
    std::sort(used.begin(), used.end());
    long long pos = std::max<long long>(0, from);
    pos = (pos + align - 1) / align * align;
    for (auto& u : used) {
        if (u.second <= pos) continue;
        if (u.first >= pos + lenBits) break;     // le trou avant u suffit
        pos = (u.second + align - 1) / align * align;
    }
    return pos;
}

// zone d'une adresse : clé de famille, et si elle se compte en bits
static std::string addressFamily(const std::string& a, bool& bits) {
    static const std::regex mwBit("^%([MK])W(\\d+)\\.(\\d+)$", std::regex::icase);
    static const std::regex mem("^%([MKS])([WDF]?)(\\d+)$", std::regex::icase);
    std::smatch m;
    if (std::regex_match(a, m, mwBit)) { bits = true; return "%" + toUpper(m[1].str()) + "W.bit"; }
    if (std::regex_match(a, m, mem)) { bits = m[2].str().empty(); return "%" + toUpper(m[1].str()) + toUpper(m[2].str()); }
    bits = true;   // adresse topologique : une voie par variable
    std::string base = a;
    size_t e = toUpper(base).rfind(".ERR");
    if (e != std::string::npos && e + 4 == base.size()) base = base.substr(0, e);
    size_t d = base.rfind('.');
    return toUpper(d == std::string::npos ? base : base.substr(0, d + 1));
}

std::string nextAddress(const std::string& a, long units) {
    static const std::regex mwBit("^(%[MK]W)(\\d+)\\.(\\d+)$", std::regex::icase);
    static const std::regex mem("^(%[MKS][WDF]?)(\\d+)$", std::regex::icase);
    std::smatch m;
    if (units < 1) units = 1;
    if (std::regex_match(a, m, mwBit)) {
        long long w = std::stoll(m[2].str()), b = std::stoll(m[3].str()) + units;
        w += b / 16;
        b %= 16;
        return m[1].str() + std::to_string(w) + "." + std::to_string(b);
    }
    if (std::regex_match(a, m, mem)) {
        std::string z = toUpper(m[1].str());
        long step = units;
        if (z.size() == 3 && (z[2] == 'D' || z[2] == 'F')) step = std::max<long>(2, (units + 1) / 2 * 2);
        return m[1].str() + std::to_string(std::stoll(m[2].str()) + step);
    }
    std::string base = a, suffix;
    size_t e = toUpper(base).rfind(".ERR");
    if (e != std::string::npos && e + 4 == base.size()) { suffix = base.substr(e); base = base.substr(0, e); }
    bool found = false;
    std::string r = incrementLastNumber(base, 1, &found);
    return found ? r + suffix : a;
}

std::string nextAddress(const std::string& address, const std::string& type) {
    Sheet empty;
    bool bits = false;
    addressFamily(address, bits);
    return nextAddress(address, empty.storageUnits(type, bits));
}

static std::vector<const Variable*> groupVars(const Document& doc, const std::vector<uint64_t>& ids) {
    std::vector<const Variable*> g;
    for (auto id : ids) if (const Variable* v = doc.find(id)) if (std::find(g.begin(), g.end(), v) == g.end()) g.push_back(v);
    std::sort(g.begin(), g.end(), [&](const Variable* a, const Variable* b) { return doc.indexOf(a->id) < doc.indexOf(b->id); });
    return g;
}

GroupDupOptions Sheet::groupDefaults(const std::vector<uint64_t>& ids) const {
    GroupDupOptions o;
    auto g = groupVars(doc, ids);
    size_t nName = 0, nCom = 0, nAddr = 0;
    for (auto* v : g) {
        nName = std::max(nName, splitNumbers(v->name).size());
        nCom = std::max(nCom, splitNumbers(v->comment).size());
        nAddr = std::max(nAddr, splitNumbers(v->address).size());
    }
    // nom : un seul nombre change (le dernier pour une variable seule, le premier pour un groupe : ANT13 → ANT14)
    o.nameRules.assign(nName, PartRule{PartRule::Keep, 1, ""});
    if (nName) o.nameRules[g.size() == 1 ? nName - 1 : 0].mode = PartRule::Series;
    o.commentRules.assign(nCom, PartRule{PartRule::FollowName, 1, ""});   // « Antenne 13 » suit ANT13
    o.addressRules.assign(nAddr, PartRule{PartRule::Series, 1, ""});
    // bits de mots (%MW10.0, %MW10.1…) : formules mot/bit prêtes à l'emploi, qui passent au mot suivant après le bit 15
    if (nAddr == 2 && !g.empty()) {
        bool allBits = true;
        for (auto* v : g) {
            auto ps = splitNumbers(v->address);
            std::string up = toUpper(v->address);
            if (ps.size() != 2 || up.rfind("%MW", 0) != 0 || ps[0].pos != 3 || ps[1].pos != ps[0].pos + ps[0].len + 1 || ps[1].pos + ps[1].len != up.size())
                allBits = false;
        }
        if (allBits) {
            auto ps = splitNumbers(g.front()->address);
            std::string w = std::to_string(ps[0].value), b = std::to_string(ps[1].value);
            std::string r = ps[1].value ? "(" + b + "+R)" : "R";
            o.addressRules[0] = PartRule{PartRule::Formula, 1, "=" + w + "+ENT(" + r + "/16)"};
            o.addressRules[1] = PartRule{PartRule::Formula, 1, "=MOD(" + (ps[1].value ? b + "+R" : std::string("R")) + ";16)"};
        }
    }
    return o;
}

namespace {
// Occupation mémoire : intervalles fusionnés par zone (mots entiers et bits de mots séparés, l'un peut recouvrir l'autre).
struct MemOccupancy {
    std::map<std::pair<int, bool>, std::map<long long, long long>> iv;
    std::set<std::string> io;
    bool overlaps(const MemSpan& s) const {
        if (s.zone == ZoneIO) return io.count(s.address) > 0;
        auto z = iv.find({s.zone, s.wordBit});
        if (z == iv.end()) return false;
        auto it = z->second.lower_bound(s.end());   // 1er intervalle qui commence après la fin
        if (it == z->second.begin()) return false;
        --it;
        return it->second > s.start;
    }
    void add(const MemSpan& s) {
        if (s.zone == ZoneIO) { io.insert(s.address); return; }
        auto& m = iv[{s.zone, s.wordBit}];
        long long a = s.start, b = s.end();
        auto it = m.lower_bound(a);
        if (it != m.begin()) { auto p = std::prev(it); if (p->second >= a) { a = p->first; b = std::max(b, p->second); it = p; } }
        while (it != m.end() && it->first <= b) { b = std::max(b, it->second); it = m.erase(it); }
        m[a] = b;
    }
};
}

std::vector<GroupDupRow> Sheet::groupPreview(const std::vector<uint64_t>& ids, const GroupDupOptions& o) const {
    std::vector<GroupDupRow> out;
    auto g = groupVars(doc, ids);
    if (g.empty() || o.copies < 1) return out;
    long long M = (long long)g.size();
    // amplitude de chaque nombre dans le groupe (E1, E2 → 2 : la copie suivante donne E3, E4)
    auto spansOf = [&](auto get) {
        std::vector<long long> lo, hi;
        for (auto* v : g) {
            auto parts = splitNumbers(get(*v));
            for (size_t p = 0; p < parts.size(); ++p) {
                if (p >= lo.size()) { lo.push_back(parts[p].value); hi.push_back(parts[p].value); }
                lo[p] = std::min(lo[p], parts[p].value);
                hi[p] = std::max(hi[p], parts[p].value);
            }
        }
        std::vector<long long> sp(lo.size());
        for (size_t p = 0; p < lo.size(); ++p) sp[p] = hi[p] - lo[p] + 1;
        return sp;
    };
    auto spName = spansOf([](const Variable& v) { return v.name; });
    auto spCom = spansOf([](const Variable& v) { return v.comment; });
    auto spAddr = spansOf([](const Variable& v) { return v.address; });

    // adresses « à la suite » : par zone, on repart de la dernière adresse du groupe
    struct Cursor { std::string addr; long units; };
    std::map<std::string, Cursor> cursors;
    for (auto* v : g) {
        if (v->address.empty()) continue;
        bool bits = false;
        std::string fam = addressFamily(v->address, bits);
        cursors[fam] = {v->address, storageUnits(v->type, bits)};
    }
    std::set<std::string> names;
    for (auto& v : doc.vars) names.insert(toUpper(v.name));
    MemOccupancy occ;
    for (auto& sp : memorySpans()) occ.add(sp);

    for (long long K = 1; K <= o.copies; ++K) {
        for (long long I = 0; I < M; ++I) {
            const Variable& v = *g[I];
            GroupDupRow r;
            r.source = v.id;
            r.copy = (int)K;
            r.index = (int)I;
            r.type = v.type;
            std::map<char, long long> vars{{'K', K}, {'I', I}, {'M', M}, {'N', o.copies}, {'R', K * M + I}, {'V', 0}};
            std::string err;
            r.name = applyPartRules(v.name, o.nameRules, spName, vars, nullptr, err, PartRule::Keep);
            // correspondance des nombres du nom (avant → après) pour les règles « comme le nom »
            std::map<long long, std::string> nameMap;
            {
                auto before = splitNumbers(v.name), after = splitNumbers(r.name);
                if (before.size() == after.size())
                    for (size_t p = 0; p < before.size(); ++p)
                        if (before[p].value != after[p].value && !nameMap.count(before[p].value)) nameMap[before[p].value] = std::to_string(after[p].value);
            }
            r.comment = applyPartRules(v.comment, o.commentRules, spCom, vars, &nameMap, err, PartRule::FollowName);
            switch (o.addressMode) {
                case GroupDupOptions::AddrSame: r.address = v.address; break;
                case GroupDupOptions::AddrEmpty: break;
                case GroupDupOptions::AddrRules: r.address = applyPartRules(v.address, o.addressRules, spAddr, vars, &nameMap, err, PartRule::Series); break;
                case GroupDupOptions::AddrNext:
                    if (!v.address.empty()) {
                        bool bits = false;
                        std::string fam = addressFamily(v.address, bits);
                        Cursor& c = cursors[fam];
                        r.address = nextAddress(c.addr, c.units);
                        c = {r.address, storageUnits(v.type, bits)};
                    }
                    break;
            }
            r.error = err;
            r.nameTaken = !names.insert(toUpper(r.name)).second;
            MemSpan sp;
            if (spanFor(r.address, r.type, sp)) { r.addressTaken = occ.overlaps(sp); occ.add(sp); }
            out.push_back(r);
        }
    }
    return out;
}

std::vector<uint64_t> Sheet::groupDuplicate(const std::vector<uint64_t>& ids, const GroupDupOptions& o, std::string& err) {
    std::vector<uint64_t> made;
    auto rows = groupPreview(ids, o);
    for (auto& r : rows) if (!r.error.empty()) { err = r.name + " : " + r.error; return made; }
    auto g = groupVars(doc, ids);
    if (g.empty()) { err = "aucune variable sélectionnée"; return made; }
    checkpoint("Dupliquer le groupe");
    int pos = o.atEnd ? (int)doc.vars.size() : doc.indexOf(g.back()->id) + 1;
    for (auto& r : rows) {
        const Variable* src = doc.find(r.source);
        if (!src) continue;
        Variable nv = *src;
        nv.raw.clear();
        nv.dirty = true;
        nv.name = r.nameTaken ? doc.uniqueName(r.name) : r.name;
        nv.address = r.address;
        nv.comment = r.comment;
        nv.hasComment = !nv.comment.empty();
        made.push_back(doc.add(nv, pos++).id);
    }
    modified = true;
    rebuildRows();
    validate();
    return made;
}

static long firstIndexOf(const std::string& path, std::string& rest) {
    if (path.empty() || path[0] != '[') return LONG_MIN;
    size_t e = path.find(']');
    std::string inner = path.substr(1, e - 1);
    if (inner.find(',') != std::string::npos) return LONG_MIN;
    rest = path.substr(e + 1);
    return std::strtol(inner.c_str(), nullptr, 10);
}

std::string Sheet::resizeArray(uint64_t id, long lo, long hi, int mode) {
    Variable* v = doc.find(id);
    if (!v) return "variable introuvable";
    TypeInfo t = parseType(v->type);
    if (t.kind != TypeInfo::Array || t.dims.size() != 1) return "seuls les tableaux à une dimension se redimensionnent ici";
    if (hi < lo) return "la borne haute doit être supérieure ou égale à la borne basse";
    if ((hi - lo + 1) * std::max<long>(1, doc.childCount(t.elemType)) > 1000000) return "tableau trop grand";
    long oldHi = t.dims[0].second;
    // éléments supprimés
    std::vector<std::pair<std::string, std::string>> keep;
    for (auto& e : v->elemInits) {
        std::string rest;
        long idx = firstIndexOf(e.first, rest);
        if (idx == LONG_MIN || (idx >= lo && idx <= hi)) keep.push_back(e);
    }
    v->elemInits = keep;
    auto inRange = [&](const std::string& path) { std::string rest; long idx = firstIndexOf(path, rest); return idx == LONG_MIN || (idx >= lo && idx <= hi); };
    v->elemComments.erase(std::remove_if(v->elemComments.begin(), v->elemComments.end(), [&](auto& e) { return !inRange(e.first); }), v->elemComments.end());
    v->elemAttrs.erase(std::remove_if(v->elemAttrs.begin(), v->elemAttrs.end(), [&](auto& e) { return !inRange(e.first); }), v->elemAttrs.end());
    // commentaires des nouveaux éléments : suite des derniers (« Voyant 63 » → « Voyant 64 »…), sauf « vides »
    if (hi > oldHi && mode != 1) {
        std::vector<std::string> cs;
        for (long k = std::max(lo, oldHi - 1); k <= oldHi; ++k) {
            auto* x = v->elemComment("[" + std::to_string(k) + "]");
            if (x) cs.push_back(*x);
            else cs.clear();
        }
        auto nextC = continueSeries(cs, (int)(hi - oldHi), false);
        if (!nextC.empty())
            for (long k = oldHi + 1; k <= hi; ++k) v->elemComments.emplace_back("[" + std::to_string(k) + "]", nextC[k - oldHi - 1]);
        // sous-éléments de la dernière case (champs d'un DDT) : recopiés
        std::vector<std::pair<std::string, std::string>> lastSub;
        for (auto& e : v->elemComments) { std::string rest; if (firstIndexOf(e.first, rest) == oldHi && !rest.empty()) lastSub.emplace_back(rest, e.second); }
        for (long k = oldHi + 1; k <= hi; ++k)
            for (auto& ls : lastSub) v->elemComments.emplace_back("[" + std::to_string(k) + "]" + ls.first, ls.second);
    }
    // nouveaux éléments
    if (hi > oldHi && mode != 1) {
        std::vector<std::pair<std::string, std::string>> lastInits;
        for (auto& e : v->elemInits) {
            std::string rest;
            if (firstIndexOf(e.first, rest) == oldHi) lastInits.emplace_back(rest, e.second);
        }
        std::vector<std::string> samples;
        if (mode == 2) {
            for (long k = std::max(lo, oldHi - 1); k <= oldHi; ++k) {
                auto* x = v->elemInit("[" + std::to_string(k) + "]");
                if (x) samples.push_back(*x);
            }
        }
        auto next = continueSeries(samples, (int)(hi - oldHi), false);
        for (long k = oldHi + 1; k <= hi; ++k) {
            if (mode == 0) for (auto& li : lastInits) v->elemInits.emplace_back("[" + std::to_string(k) + "]" + li.first, li.second);
            else if (mode == 2 && !next.empty()) v->elemInits.emplace_back("[" + std::to_string(k) + "]", next[k - oldHi - 1]);
        }
    }
    v->type = formatArrayType({{lo, hi}}, t.elemType);
    v->dirty = true;
    modified = true;
    rebuildRows();
    validate();
    return "";
}

std::string Sheet::insertArrayElement(uint64_t id, long index, bool after) {
    Variable* v = doc.find(id);
    if (!v) return "variable introuvable";
    TypeInfo t = parseType(v->type);
    if (t.kind != TypeInfo::Array || t.dims.size() != 1) return "tableau à une dimension attendu";
    long at = after ? index + 1 : index;
    auto shift = [&](std::string& path) {
        std::string rest;
        long idx = firstIndexOf(path, rest);
        if (idx != LONG_MIN && idx >= at) path = "[" + std::to_string(idx + 1) + "]" + rest;
    };
    for (auto& e : v->elemInits) shift(e.first);
    for (auto& e : v->elemComments) shift(e.first);
    for (auto& e : v->elemAttrs) shift(e.first);
    v->type = formatArrayType({{t.dims[0].first, t.dims[0].second + 1}}, t.elemType);
    v->dirty = true;
    modified = true;
    rebuildRows();
    validate();
    return "";
}

std::string Sheet::deleteArrayElement(uint64_t id, long index) {
    Variable* v = doc.find(id);
    if (!v) return "variable introuvable";
    TypeInfo t = parseType(v->type);
    if (t.kind != TypeInfo::Array || t.dims.size() != 1) return "tableau à une dimension attendu";
    if (t.dims[0].second == t.dims[0].first) return "un tableau garde au moins un élément";
    std::vector<std::pair<std::string, std::string>> out;
    for (auto& e : v->elemInits) {
        std::string rest;
        long idx = firstIndexOf(e.first, rest);
        if (idx == index) continue;
        if (idx != LONG_MIN && idx > index) out.emplace_back("[" + std::to_string(idx - 1) + "]" + rest, e.second);
        else out.push_back(e);
    }
    v->elemInits = out;
    auto drop = [&](auto& vec) {
        using V = typename std::decay<decltype(vec)>::type;
        V res;
        for (auto& e : vec) {
            std::string rest;
            long idx = firstIndexOf(e.first, rest);
            if (idx == index) continue;
            if (idx != LONG_MIN && idx > index) res.emplace_back("[" + std::to_string(idx - 1) + "]" + rest, e.second);
            else res.push_back(e);
        }
        vec = res;
    };
    drop(v->elemComments);
    drop(v->elemAttrs);
    v->type = formatArrayType({{t.dims[0].first, t.dims[0].second - 1}}, t.elemType);
    v->dirty = true;
    modified = true;
    rebuildRows();
    validate();
    return "";
}

std::string Sheet::convertToArray(uint64_t id, long lo, long hi) {
    Variable* v = doc.find(id);
    if (!v) return "variable introuvable";
    if (hi < lo) return "bornes invalides";
    if (parseType(v->type).kind == TypeInfo::Array) return "c'est déjà un tableau";
    std::string init = v->init;
    v->type = formatArrayType({{lo, hi}}, v->type);
    v->init.clear();
    v->hasInit = false;
    if (!init.empty()) for (long k = lo; k <= hi; ++k) v->elemInits.emplace_back("[" + std::to_string(k) + "]", init);
    v->dirty = true;
    modified = true;
    rebuildRows();
    validate();
    return "";
}

// ------------------------------------------------------------------ presse-papier

std::vector<std::vector<std::string>> parseClipboardTable(const std::string& text) {
    std::vector<std::vector<std::string>> rowsOut;
    std::vector<std::string> row;
    std::string cell;
    bool hasTab = text.find('\t') != std::string::npos;
    char sep = '\t';
    if (!hasTab) {
        // Bloc-notes : une colonne, ou des « ; » réguliers (CSV français) hors formules
        bool formulas = false;
        size_t semis = 0;
        for (size_t i = 0; i < text.size(); ++i) { if (text[i] == ';') ++semis; if (text[i] == '=' && (i == 0 || text[i - 1] == '\n')) formulas = true; }
        if (semis && !formulas) sep = ';';
    }
    bool inQ = false;
    for (size_t i = 0; i < text.size(); ++i) {
        char c = text[i];
        if (inQ) {
            if (c == '"') { if (i + 1 < text.size() && text[i + 1] == '"') { cell += '"'; ++i; } else inQ = false; }
            else cell += c;
            continue;
        }
        if (c == '"' && cell.empty()) { inQ = true; continue; }
        if (c == sep) { row.push_back(cell); cell.clear(); continue; }
        if (c == '\r') continue;
        if (c == '\n') { row.push_back(cell); cell.clear(); rowsOut.push_back(row); row.clear(); continue; }
        cell += c;
    }
    if (!cell.empty() || !row.empty()) { row.push_back(cell); rowsOut.push_back(row); }
    return rowsOut;
}

std::string formatClipboardTable(const std::vector<std::vector<std::string>>& cells) {
    std::string o;
    for (auto& r : cells) {
        for (size_t i = 0; i < r.size(); ++i) {
            if (i) o += '\t';
            const std::string& c = r[i];
            if (c.find_first_of("\t\n\"") != std::string::npos) {
                o += '"';
                for (char ch : c) { if (ch == '"') o += "\"\""; else o += ch; }
                o += '"';
            } else o += c;
        }
        o += "\r\n";
    }
    return o;
}

bool looksLikeXsy(const std::string& t) {
    return t.find("<variables") != std::string::npos && t.find("typeName") != std::string::npos;
}

std::string Sheet::copyText(int r0, int r1, const std::vector<int>& colIds) const {
    if (r0 > r1) std::swap(r0, r1);
    std::vector<std::vector<std::string>> cells;
    for (int r = r0; r <= r1 && r < (int)rows.size(); ++r) {
        std::vector<std::string> line;
        for (int c : colIds) line.push_back(value(rows[r].key, c));
        cells.push_back(line);
    }
    return formatClipboardTable(cells);
}

std::string Sheet::paste(int row, const std::vector<int>& colIds, const std::vector<std::vector<std::string>>& cells, bool valuesOnly) {
    if (cells.empty() || colIds.empty()) return "rien à coller";
    checkpoint("Coller");
    int skipped = 0;
    int t = row;
    for (auto& line : cells) {
        if (t >= (int)rows.size()) {
            if (colIds[0] != COL_NAME) break;
            insertVariable((int)doc.vars.size(), line.empty() ? "" : trim(line[0]), "INT");
            t = (int)rows.size() - 1;
        }
        for (size_t j = 0; j < line.size() && j < colIds.size(); ++j) {
            std::string v = line[j];
            if (valuesOnly && !v.empty() && v[0] == '=') v = "'" + v;
            if (!editable(rows[t].key, colIds[j])) { if (!v.empty()) ++skipped; continue; }
            std::string err = set(rows[t].key, colIds[j], v, 0, false);
            if (!err.empty()) ++skipped;
        }
        ++t;
    }
    recalc();
    rebuildRows();
    validate();
    return skipped ? std::to_string(skipped) + " cellule(s) non modifiable(s) ignorée(s)" : "";
}

std::string Sheet::pasteAsNewVariables(int afterRow, const std::vector<ColKind>& mapping, const std::vector<std::vector<std::string>>& cells, bool header) {
    checkpoint("Coller comme nouvelles variables");
    int pos = afterRow >= 0 && afterRow < (int)rows.size() ? doc.indexOf(rows[afterRow].key.var) + 1 : (int)doc.vars.size();
    int made = 0;
    for (size_t i = header ? 1 : 0; i < cells.size(); ++i) {
        Variable v;
        v.type = "INT";
        bool named = false;
        for (size_t j = 0; j < cells[i].size() && j < mapping.size(); ++j) {
            std::string x = cells[i][j];
            switch (mapping[j]) {
                case ColKind::Name: v.name = trim(x); named = !v.name.empty(); break;
                case ColKind::Type: if (!trim(x).empty()) v.type = trim(x); break;
                case ColKind::Address: v.address = trim(x); break;
                case ColKind::Init: v.init = trim(x); break;
                case ColKind::Comment: v.comment = x; break;
                default: break;
            }
        }
        if (!named) continue;
        v.name = doc.uniqueName(v.name);
        doc.add(v, pos++);
        ++made;
    }
    modified = true;
    rebuildRows();
    validate();
    return std::to_string(made) + " variable(s) ajoutée(s)";
}

std::string Sheet::pasteXml(const std::string& xml, int afterRow) {
    std::string text = xml;
    if (text.find("<VariablesExchangeFile") == std::string::npos)
        text = "<VariablesExchangeFile><dataBlock>\n" + xml + "\n</dataBlock></VariablesExchangeFile>";
    Document d;
    std::string err;
    if (!Document::load(text, d, err)) return "XML illisible : " + err;
    checkpoint("Coller du XSY");
    int pos = afterRow >= 0 && afterRow < (int)rows.size() ? doc.indexOf(rows[afterRow].key.var) + 1 : (int)doc.vars.size();
    int renamed = 0;
    for (auto& v : d.vars) {
        if (v.type == "#ELEMENT") continue;
        Variable nv = v;
        nv.raw.clear();
        std::string u = doc.uniqueName(nv.name);
        if (u != nv.name) ++renamed;
        nv.name = u;
        doc.add(nv, pos++);
    }
    modified = true;
    rebuildRows();
    validate();
    return std::to_string(d.vars.size()) + " variable(s) collée(s)" + (renamed ? ", " + std::to_string(renamed) + " renommée(s) (nom déjà pris)" : "");
}

std::string Sheet::selectionXsy(const std::vector<uint64_t>& ids) const {
    std::string out = doc.prefix;
    for (auto& v : doc.vars)
        if (std::find(ids.begin(), ids.end(), v.id) != ids.end()) out += v.dirty ? doc.variableXml(v) : v.raw;
    return out + doc.suffix;
}

// ------------------------------------------------------------------ recherche

static bool matchText(const std::string& text, const std::string& what, const Sheet::FindOptions& o) {
    if (what.empty()) return false;
    if (o.regex) {
        try {
            std::regex re(what, o.matchCase ? std::regex::ECMAScript : std::regex::ECMAScript | std::regex::icase);
            return std::regex_search(text, re);
        } catch (...) { return false; }
    }
    std::string t = o.matchCase ? text : toUpper(text), w = o.matchCase ? what : toUpper(what);
    size_t p = t.find(w);
    while (p != std::string::npos) {
        if (!o.wholeWord) return true;
        auto word = [](char c) { return std::isalnum((unsigned char)c) || c == '_'; };
        bool l = p == 0 || !word(t[p - 1]), r = p + w.size() >= t.size() || !word(t[p + w.size()]);
        if (l && r) return true;
        p = t.find(w, p + 1);
    }
    return false;
}

bool Sheet::inScope(const RowKey& k, int col, const FindOptions& o) const {
    if (!o.selectionOnly) return true;
    if (!o.scopeCols.count(col)) return false;
    if (o.scopeRows.count(k.str())) return true;
    // élément replié d'une variable sélectionnée : compris dans la sélection
    if (!k.path.empty()) {
        RowKey vk{k.var, ""};
        if (o.scopeRows.count(vk.str()) && !expanded.count(vk.str())) return true;
    }
    return false;
}

std::vector<Sheet::Match> Sheet::find(const std::string& what, const FindOptions& o) const {
    std::vector<Match> out;
    auto test = [&](const RowKey& k, int col) {
        if (o.colId >= 0 && col != o.colId) return;
        if (!inScope(k, col, o)) return;
        std::string v = value(k, col);
        if (matchText(v, what, o)) out.push_back({k, col, v});
    };
    for (auto& v : doc.vars) {
        if (o.visibleOnly && !passesFilter(v)) continue;
        RowKey vk{v.id, ""};
        for (auto& c : columns) {
            if (c.kind == ColKind::Work) continue;
            test(vk, c.id);
        }
        if (o.includeCollapsed || expanded.count(vk.str()))
            for (auto& e : v.elemInits) test(RowKey{v.id, e.first}, COL_INIT);
        if (o.includeCollapsed || expanded.count(vk.str()))
            for (auto& e : v.elemComments) test(RowKey{v.id, e.first}, COL_COMMENT);
    }
    for (auto& [key, e] : extras) {
        const Column* c = column(key.second);
        if (!c || c->kind != ColKind::Work) continue;
        size_t bar = key.first.find('|');
        RowKey rk{std::stoull(key.first.substr(0, bar)), key.first.substr(bar + 1)};
        if (o.visibleOnly) { const Variable* pv = doc.find(rk.var); if (!pv || !passesFilter(*pv)) continue; }
        test(rk, key.second);
    }
    return out;
}

static std::string replaceText(const std::string& text, const std::string& what, const std::string& with, const Sheet::FindOptions& o) {
    if (o.regex) {
        try {
            std::regex re(what, o.matchCase ? std::regex::ECMAScript : std::regex::ECMAScript | std::regex::icase);
            return std::regex_replace(text, re, with);
        } catch (...) { return text; }
    }
    std::string out;
    std::string t = o.matchCase ? text : toUpper(text), w = o.matchCase ? what : toUpper(what);
    size_t pos = 0;
    auto word = [](char c) { return std::isalnum((unsigned char)c) || c == '_'; };
    for (;;) {
        size_t p = t.find(w, pos);
        if (p == std::string::npos || w.empty()) { out += text.substr(pos); break; }
        bool ok = !o.wholeWord || ((p == 0 || !word(t[p - 1])) && (p + w.size() >= t.size() || !word(t[p + w.size()])));
        out += text.substr(pos, p - pos);
        out += ok ? with : text.substr(p, w.size());
        pos = p + w.size();
    }
    return out;
}

bool Sheet::replaceOne(const Match& m, const std::string& what, const std::string& with, const FindOptions& o) {
    if (!editable(m.row, m.col) || isFormula(m.row, m.col)) return false;
    std::string nv = replaceText(value(m.row, m.col), what, with, o);
    if (nv == value(m.row, m.col)) return false;
    checkpoint("Remplacer");
    set(m.row, m.col, nv);
    validate();
    return true;
}

int Sheet::replaceAll(const std::string& what, const std::string& with, const FindOptions& o) {
    auto ms = find(what, o);
    if (ms.empty()) return 0;
    checkpoint("Remplacer tout");
    int n = 0;
    for (auto& m : ms) {
        if (!editable(m.row, m.col) || isFormula(m.row, m.col)) continue;
        std::string nv = replaceText(value(m.row, m.col), what, with, o);
        if (nv != value(m.row, m.col)) { set(m.row, m.col, nv, 0, false); ++n; }
    }
    recalc();
    rebuildRows();
    validate();
    return n;
}

// ------------------------------------------------------------------ tri

// Comparaison naturelle sans casse : E2 < E10, %MW10.2 < %MW10.10
static int naturalCompare(const std::string& a, const std::string& b) {
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        unsigned char x = (unsigned char)a[i], y = (unsigned char)b[j];
        if (std::isdigit(x) && std::isdigit(y)) {
            size_t i2 = i, j2 = j;
            while (i2 < a.size() && a[i2] == '0') ++i2;
            while (j2 < b.size() && b[j2] == '0') ++j2;
            size_t ie = i2, je = j2;
            while (ie < a.size() && std::isdigit((unsigned char)a[ie])) ++ie;
            while (je < b.size() && std::isdigit((unsigned char)b[je])) ++je;
            if (ie - i2 != je - j2) return ie - i2 < je - j2 ? -1 : 1;   // plus de chiffres = plus grand
            int c = a.compare(i2, ie - i2, b, j2, je - j2);
            if (c) return c < 0 ? -1 : 1;
            i = ie; j = je;
        } else {
            int cx = std::toupper(x), cy = std::toupper(y);
            if (cx != cy) return cx < cy ? -1 : 1;
            ++i; ++j;
        }
    }
    if (i < a.size()) return 1;
    if (j < b.size()) return -1;
    return 0;
}

static bool parseNumber(const std::string& s, double& v) {
    std::string t = trim(s);
    if (t.empty()) return false;
    char* end = nullptr;
    v = std::strtod(t.c_str(), &end);
    return end && *end == 0;
}

int Sheet::compareForSort(const RowKey& a, const RowKey& b, int colId) const {
    if (colId == SORT_IMPORT) return a.var < b.var ? -1 : a.var > b.var ? 1 : 0;
    const Variable* va = doc.find(a.var);
    const Variable* vb = doc.find(b.var);
    return compareText(value(a, colId), va ? va->type : "INT", value(b, colId), vb ? vb->type : "INT", colId);
}

int Sheet::compareText(const std::string& x, const std::string& typeX, const std::string& y, const std::string& typeY, int colId) const {
    if (colId == COL_ADDR) {   // adresses : zone puis position réelle (%MD4 entre %MW3 et %MW5)
        MemSpan sa, sb;
        if (spanFor(x, typeX, sa) && spanFor(y, typeY, sb) && sa.zone == sb.zone && sa.zone != ZoneIO) {
            if (sa.start != sb.start) return sa.start < sb.start ? -1 : 1;
            if (sa.wordBit != sb.wordBit) return sa.wordBit ? 1 : -1;
            return 0;
        }
    }
    double nx, ny;
    if (parseNumber(x, nx) && parseNumber(y, ny)) return nx < ny ? -1 : nx > ny ? 1 : 0;
    return naturalCompare(x, y);
}

int Sheet::sortVariables(const std::vector<SortKey>& keys, const std::vector<uint64_t>& ids) {
    if (keys.empty()) return 0;
    std::set<uint64_t> want(ids.begin(), ids.end());
    std::vector<size_t> slots;
    for (size_t i = 0; i < doc.vars.size(); ++i) {
        const Variable& v = doc.vars[i];
        if (v.type == "#ELEMENT") continue;
        if (!want.empty() && !want.count(v.id)) continue;
        slots.push_back(i);
    }
    if (slots.size() < 2) return 0;
    std::vector<Variable> items;
    items.reserve(slots.size());
    for (size_t i : slots) items.push_back(doc.vars[i]);
    // valeurs lues une fois (les formules et les colonnes de travail passent par value())
    std::vector<size_t> order(items.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](size_t p, size_t q) {
        RowKey a{items[p].id, ""}, b{items[q].id, ""};
        for (auto& k : keys) {
            if (k.colId != SORT_IMPORT) {   // cellules vides toujours en dernier
                bool ea = trim(value(a, k.colId)).empty(), eb = trim(value(b, k.colId)).empty();
                if (ea != eb) return eb;
                if (ea) continue;
            }
            int c = compareForSort(a, b, k.colId);
            if (c) return k.ascending ? c < 0 : c > 0;
        }
        return false;
    });
    bool same = true;
    for (size_t i = 0; i < order.size(); ++i) if (order[i] != i) { same = false; break; }
    if (same) return 0;
    checkpoint("Trier");
    for (size_t i = 0; i < slots.size(); ++i) doc.vars[slots[i]] = std::move(items[order[i]]);
    modified = true;
    rebuildRows();
    validate();
    return (int)slots.size();
}

// ------------------------------------------------------------------ filtres par colonne

const char* filterOpName(int op) {
    static const char* n[] = {"(aucune condition)", "contient", "ne contient pas", "commence par", "se termine par", "est égal à", "est différent de",
                              "est supérieur à", "est supérieur ou égal à", "est inférieur à", "est inférieur ou égal à", "correspond à l'expression régulière",
                              "est vide", "n'est pas vide"};
    return op >= 0 && op <= ColumnFilter::NotEmpty ? n[op] : "?";
}

static bool condMatch(const Sheet& sh, const std::string& val, const std::string& type, int colId, ColumnFilter::Op op, const std::string& arg) {
    std::string v = toUpper(val), a = toUpper(arg);
    switch (op) {
        case ColumnFilter::None: return true;
        case ColumnFilter::Contains: return v.find(a) != std::string::npos;
        case ColumnFilter::NotContains: return v.find(a) == std::string::npos;
        case ColumnFilter::StartsWith: return v.compare(0, a.size(), a) == 0;
        case ColumnFilter::EndsWith: return v.size() >= a.size() && v.compare(v.size() - a.size(), a.size(), a) == 0;
        case ColumnFilter::Equals: return trim(v) == trim(a);
        case ColumnFilter::NotEquals: return trim(v) != trim(a);
        case ColumnFilter::Empty: return trim(v).empty();
        case ColumnFilter::NotEmpty: return !trim(v).empty();
        case ColumnFilter::Regex:
            try { return std::regex_search(val, std::regex(arg, std::regex::ECMAScript | std::regex::icase)); } catch (...) { return false; }
        default: break;
    }
    if (trim(val).empty()) return false;   // comparaisons : les vides ne passent pas
    int c = sh.compareText(val, type, arg, "INT", colId);
    switch (op) {
        case ColumnFilter::Greater: return c > 0;
        case ColumnFilter::GreaterEq: return c >= 0;
        case ColumnFilter::Less: return c < 0;
        case ColumnFilter::LessEq: return c <= 0;
        default: return true;
    }
}

bool Sheet::matchesColumnFilter(const Variable& v, int colId, const ColumnFilter& f) const {
    if (!f.active()) return true;
    std::string val = value(RowKey{v.id, ""}, colId);
    if (f.useValues && !f.values.count(trim(val))) return false;
    bool has1 = f.op1 != ColumnFilter::None, has2 = f.op2 != ColumnFilter::None;
    if (!has1 && !has2) return true;
    bool m1 = has1 ? condMatch(*this, val, v.type, colId, f.op1, f.text1) : f.both;
    bool m2 = has2 ? condMatch(*this, val, v.type, colId, f.op2, f.text2) : f.both;
    if (!has1) return m2;
    if (!has2) return m1;
    return f.both ? (m1 && m2) : (m1 || m2);
}

bool Sheet::passesColumnFilters(const Variable& v, int exceptCol) const {
    for (auto& [col, f] : colFilters) {
        if (col == exceptCol || !f.active() || !column(col)) continue;
        if (!matchesColumnFilter(v, col, f)) return false;
    }
    return true;
}

std::vector<std::pair<std::string, int>> Sheet::distinctValues(int colId) const {
    std::map<std::string, int> count;
    std::map<std::string, std::string> typeOf;
    // les autres filtres s'appliquent (comme Excel), pas celui de cette colonne
    for (auto& v : doc.vars) {
        if (v.type == "#ELEMENT") continue;
        if (!passesColumnFilters(v, colId) || !passesPanelFilter(v)) continue;
        std::string val = trim(value(RowKey{v.id, ""}, colId));
        if (!count[val]++) typeOf[val] = v.type;
    }
    std::vector<std::pair<std::string, int>> out(count.begin(), count.end());
    std::stable_sort(out.begin(), out.end(), [&](const auto& a, const auto& b) {
        if (a.first.empty() != b.first.empty()) return b.first.empty();   // (vides) en dernier
        return compareText(a.first, typeOf[a.first], b.first, typeOf[b.first], colId) < 0;
    });
    return out;
}

int Sheet::activeColumnFilters() const {
    int n = 0;
    for (auto& [c, f] : colFilters) if (f.active() && column(c)) ++n;
    return n;
}

void Sheet::clearColumnFilters() {
    colFilters.clear();
    rebuildRows();
}

// ------------------------------------------------------------------ validation

void Sheet::validate() {
    ++revision;
    issues.clear();
    issueAt.clear();
    static const std::regex nameRe("^[A-Za-z_][A-Za-z0-9_]*$");
    static const std::regex addrRe("^%(I|Q|M|S|K|CH)(W|D|F|B|X)?(\\\\[0-9]+(\\.[0-9]+)*\\\\)?[0-9]+(\\.[0-9]+)*(\\.ERR)?$", std::regex::icase);
    std::map<std::string, int> seen;
    for (auto& v : doc.vars) if (v.type != "#ELEMENT") seen[toUpper(v.name)]++;
    auto add = [&](const RowKey& k, int col, Severity s, const std::string& m) {
        issues.push_back({k, col, s, m});
        issueAt[{k.str(), col}] = issues.size() - 1;
    };
    for (auto& v : doc.vars) {
        if (v.type == "#ELEMENT") continue;
        RowKey k{v.id, ""};
        if (v.name.empty()) add(k, COL_NAME, Severity::Error, "nom vide");
        else if (!std::regex_match(v.name, nameRe)) add(k, COL_NAME, Severity::Error, "nom : lettres, chiffres et _ seulement, sans commencer par un chiffre");
        else if (seen[toUpper(v.name)] > 1) add(k, COL_NAME, Severity::Error, "nom en double (Control Expert ne distingue pas les majuscules)");
        else if (v.name.size() > 32) add(k, COL_NAME, Severity::Warning, "nom de plus de 32 caractères");
        TypeInfo t = parseType(v.type);
        if (t.kind == TypeInfo::Invalid) add(k, COL_TYPE, Severity::Error, "type : " + t.error);
        else if (!doc.isKnownType(v.type)) add(k, COL_TYPE, Severity::Warning, "type absent du fichier (DDT/DFB d'une bibliothèque ?)");
        if (!v.address.empty() && !std::regex_match(v.address, addrRe)) add(k, COL_ADDR, Severity::Error, "adresse invalide (ex. %MW100, %I0.2.7, %QW1.6.5.0)");
        if (!v.init.empty()) {
            if (t.kind == TypeInfo::Elementary) { std::string m = checkInitValue(t, v.init); if (!m.empty()) add(k, COL_INIT, Severity::Error, m); }
            else add(k, COL_INIT, Severity::Warning, "valeur initiale ignorée pour ce type");
        }
        for (auto& e : v.elemInits) {
            RowKey ek{v.id, e.first};
            std::string et = doc.typeAt(v, e.first);
            if (et.empty()) { add(ek, COL_INIT, Severity::Warning, "élément inexistant (tableau réduit ?) : " + e.first); continue; }
            TypeInfo ti = parseType(et);
            std::string m = checkInitValue(ti, e.second);
            if (!m.empty()) add(ek, COL_INIT, Severity::Error, m);
        }
        for (auto& e : v.elemComments)
            if (doc.typeAt(v, e.first).empty()) add(RowKey{v.id, e.first}, COL_COMMENT, Severity::Warning, "élément inexistant (tableau réduit ?) : " + e.first);
    }
    // adresses qui se chevauchent (un mot et ses bits %MW10 / %MW10.3 ne sont pas signalés)
    {
        auto spans = memorySpans();
        std::map<uint64_t, std::pair<uint64_t, int>> partner;   // variable -> (1re autre variable, nombre de chevauchements)
        std::map<uint64_t, MemOverlap> first;
        for (auto& o : memoryOverlaps(spans)) {
            for (int side = 0; side < 2; ++side) {
                uint64_t me = side ? o.b : o.a, other = side ? o.a : o.b;
                auto& p = partner[me];
                if (p.second++ == 0) { p.first = other; first[me] = o; }
            }
        }
        for (auto& [id, p] : partner) {
            const Variable* v = doc.find(id);
            const Variable* w = doc.find(p.first);
            if (!v || !w) continue;
            const MemOverlap& o = first[id];
            std::string where;
            if (o.zone != ZoneIO) {
                bool bit = memZoneIsWords(o.zone) && (o.start % 16 || o.len % 16);
                where = memAddress(o.zone, o.start, bit);
                long long last = o.start + o.len - 1;
                if (o.len > (bit ? 1 : (memZoneIsWords(o.zone) ? 16 : 1))) where += "…" + memAddress(o.zone, last, bit);
                where = " (" + where + ")";
            }
            std::string m = (o.zone == ZoneIO ? "adresse déjà utilisée par " : "chevauche ") + w->name + where;
            if (p.second > 1) m += " et " + std::to_string(p.second - 1) + " autre(s)";
            add(RowKey{id, ""}, COL_ADDR, Severity::Warning, m + " — voir Affichage › Carte mémoire");
        }
    }
    for (auto& [key, e] : extras) {
        if (e.formula.empty() || e.cache.empty() || e.cache[0] != '#') continue;
        size_t bar = key.first.find('|');
        RowKey rk{std::stoull(key.first.substr(0, bar)), key.first.substr(bar + 1)};
        if (!issueAt.count({rk.str(), key.second})) add(rk, key.second, Severity::Error, "formule : " + e.cache);
    }
}

const Issue* Sheet::issue(const RowKey& k, int colId) const {
    auto it = issueAt.find({k.str(), colId});
    return it == issueAt.end() ? nullptr : &issues[it->second];
}

int Sheet::errorCount() const { int n = 0; for (auto& i : issues) if (i.sev == Severity::Error) ++n; return n; }
int Sheet::warningCount() const { int n = 0; for (auto& i : issues) if (i.sev == Severity::Warning) ++n; return n; }

// ------------------------------------------------------------------ annuler

Sheet::Snapshot Sheet::snap(const std::string& label) const { return Snapshot{label, doc.vars, extras, columns, doc.nextId}; }

void Sheet::restore(const Snapshot& s) {
    doc.vars = s.vars;
    extras = s.extras;
    columns = s.columns;
    doc.nextId = s.nextId;
    modified = true;
    rebuildRows();
    validate();
}

void Sheet::checkpoint(const std::string& label) {
    undoStack.push_back(snap(label));
    if (undoStack.size() > 300) undoStack.erase(undoStack.begin());
    redoStack.clear();
}

bool Sheet::undo() {
    if (undoStack.empty()) return false;
    redoStack.push_back(snap(undoStack.back().label));
    restore(undoStack.back());
    undoStack.pop_back();
    return true;
}

bool Sheet::redo() {
    if (redoStack.empty()) return false;
    undoStack.push_back(snap(redoStack.back().label));
    restore(redoStack.back());
    redoStack.pop_back();
    return true;
}

// ------------------------------------------------------------------ statistiques

int Sheet::countArrays() const { int n = 0; for (auto& v : doc.vars) if (parseType(v.type).kind == TypeInfo::Array) ++n; return n; }
int Sheet::countDdt() const {
    int n = 0;
    for (auto& v : doc.vars) { TypeInfo t = parseType(v.type); std::string b = toUpper(t.kind == TypeInfo::Array ? trim(t.elemType) : t.name); if (doc.ddts.count(b)) ++n; }
    return n;
}
int Sheet::countDfb() const {
    int n = 0;
    for (auto& v : doc.vars) { TypeInfo t = parseType(v.type); std::string b = toUpper(t.kind == TypeInfo::Array ? trim(t.elemType) : t.name); if (doc.dfbs.count(b) || isKnownEfb(b)) ++n; }
    return n;
}
int Sheet::countAddressed() const { int n = 0; for (auto& v : doc.vars) if (!v.address.empty()) ++n; return n; }

} // namespace xsy
