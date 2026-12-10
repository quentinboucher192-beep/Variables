#include "ladder.h"
#include "xml.h"
#include <algorithm>
#include <cstdlib>
#include <functional>
#include <regex>

namespace xsy {

static int intAttr(const XNode& n, const char* a, int def) {
    auto* v = n.attr(a);
    return v ? std::atoi(v->c_str()) : def;
}

static std::string tabs(int n) { return std::string(std::max(0, n), '\t'); }

void LdGrid::ensureRows(int n) {
    while ((int)rows.size() < n) rows.emplace_back(cols);
}

void LdGrid::insertRow(int at) {
    at = std::clamp(at, 0, (int)rows.size());
    rows.insert(rows.begin() + at, std::vector<LdCell>(cols));
    for (auto& e : extras) if (e.y >= at) ++e.y;
    recomputeCover();
}

void LdGrid::deleteRow(int at) {
    if (at < 0 || at >= (int)rows.size()) return;
    rows.erase(rows.begin() + at);
    for (auto& e : extras) if (e.y > at) --e.y;
    recomputeCover();
}

void LdGrid::clearCell(int r, int c) {
    if (r < 0 || r >= (int)rows.size() || c < 0 || c >= cols) return;
    rows[r][c] = LdCell();
    recomputeCover();
}

void LdGrid::recomputeCover() {
    for (auto& row : rows) for (auto& c : row) c.covered = 0;
    for (size_t r = 0; r < rows.size(); ++r)
        for (int c = 0; c < cols; ++c) {
            const LdCell& b = rows[r][c];
            if (b.k != LdCell::Block) continue;
            ensureRows((int)r + b.height);
            for (int cc = c + 1; cc < std::min(cols, c + b.span); ++cc) rows[r][cc].covered = 1;
            for (size_t rr = r + 1; rr < r + b.height && rr < rows.size(); ++rr)
                for (int cc = c; cc < std::min(cols, c + b.span); ++cc) rows[rr][cc].covered = 2;
        }
}

const char* ldContactLabel(const std::string& t) {
    if (t == "openContact") return "Contact NO (ouvert au repos)";
    if (t == "closedContact") return "Contact NF (fermé au repos)";
    if (t == "PContact") return "Front montant (P)";
    if (t == "NContact") return "Front descendant (N)";
    return "Contact";
}

const char* ldCoilLabel(const std::string& t) {
    if (t == "coil") return "Bobine";
    if (t == "setCoil") return "Bobine S (mise à 1)";
    if (t == "resetCoil") return "Bobine R (mise à 0)";
    return "Bobine";
}

std::vector<std::string> LdGrid::problems() const {
    std::vector<std::string> out;
    for (size_t r = 0; r < rows.size(); ++r)
        for (int c = 0; c < cols; ++c) {
            const LdCell& x = rows[r][c];
            std::string where = "ligne " + std::to_string(r + 1) + ", colonne " + std::to_string(c + 1);
            if ((x.k == LdCell::Contact || x.k == LdCell::Coil) && x.var.empty())
                out.push_back(where + " : " + (x.k == LdCell::Contact ? "contact" : "bobine") + " sans variable");
            if (x.k == LdCell::Coil && c > 0 && rows[r][c - 1].k == LdCell::Empty && !rows[r][c - 1].covered)
                out.push_back(where + " : la bobine n'est reliée à rien sur sa gauche");
            if (x.vlink && r + 1 >= rows.size())
                out.push_back(where + " : liaison verticale vers une ligne qui n'existe pas");
        }
    return out;
}

std::vector<LdPin> ldPins(const std::string& raw) {
    std::vector<LdPin> out;
    XNode root;
    XmlError e;
    if (!parseXml(raw, root, e)) return out;
    const XNode* d = root.child("descriptionFFB");
    if (!d) return out;
    for (auto& k : d->kids) {
        if (k.isText || (k.name != "inputVariable" && k.name != "outputVariable")) continue;
        LdPin p;
        p.input = k.name == "inputVariable";
        if (auto* a = k.attr("formalParameter")) p.formal = *a;
        if (auto* a = k.attr("effectiveParameter")) p.value = *a;
        out.push_back(p);
    }
    return out;
}

std::string ldSetPin(const std::string& raw, const std::string& formal, bool input, const std::string& value) {
    std::string tag = input ? "<inputVariable" : "<outputVariable";
    std::string key = "formalParameter=\"" + xmlEscapeAttr(formal) + "\"";
    size_t p = 0;
    while ((p = raw.find(tag, p)) != std::string::npos) {
        size_t e = raw.find('>', p);
        if (e == std::string::npos) break;
        std::string t = raw.substr(p, e - p);
        size_t f = t.find(key);
        if (f != std::string::npos) {
            static const std::regex eff("\\s+effectiveParameter=\"[^\"]*\"");
            t = std::regex_replace(t, eff, "");
            f = t.find(key);
            if (!value.empty()) t.insert(f + key.size(), " effectiveParameter=\"" + xmlEscapeAttr(value) + "\"");
            return raw.substr(0, p) + t + raw.substr(e);
        }
        p = e;
    }
    return raw;
}

// ------------------------------------------------------------------ lecture

LdGrid parseLd(const std::string& xml) {
    LdGrid g;
    XNode root;
    XmlError e;
    if (!parseXml(xml, root, e)) { g.editable = false; g.why = "XML illisible : " + e.message; return g; }
    const XNode* src = root.name == "LDSource" ? &root : root.child("LDSource");
    if (!src) for (auto& k : root.kids) if (!k.isText && (src = k.child("LDSource"))) break;
    if (!src) { g.editable = false; g.why = "pas de schéma LD"; return g; }
    g.cols = std::max(1, intAttr(*src, "nbColumns", 11));
    const XNode* net = nullptr;
    int nets = 0;
    for (auto& k : src->kids) if (!k.isText && k.name == "networkLD") { if (!net) net = &k; ++nets; }
    if (!net) return g;
    auto refuse = [&](const std::string& why) { if (g.editable) { g.editable = false; g.why = why; } };
    if (nets > 1) refuse("la section contient plusieurs réseaux");

    for (auto& tl : net->kids) {
        if (tl.isText) continue;
        if (tl.name != "typeLine") {
            LdExtra x;
            x.raw = xml.substr(tl.start, tl.end - tl.start);
            if (auto* p = tl.child("objPosition")) { x.x = intAttr(*p, "posX", 0); x.y = intAttr(*p, "posY", 0); }
            else refuse("élément <" + tl.name + "> sans position");
            g.extras.push_back(x);
            continue;
        }
        if (auto* el = tl.child("emptyLine")) {
            int n = std::max(1, intAttr(*el, "nbRows", 1));
            for (int i = 0; i < n; ++i) g.rows.emplace_back(g.cols);
            continue;
        }
        // éléments de la ligne et leur largeur (-1 : bloc, largeur déduite)
        struct El { LdCell cell; int w; };
        std::vector<El> els;
        int used = 0, blocks = 0;
        std::function<bool(const XNode&, bool)> one = [&](const XNode& c, bool vl) -> bool {
            LdCell cell;
            cell.vlink = vl;
            int w = 1;
            if (c.name == "emptyCell") { w = std::max(1, intAttr(c, "nbCells", 1)); }
            else if (c.name == "HLink") { cell.k = LdCell::HLink; w = std::max(1, intAttr(c, "nbCells", 1)); }
            else if (c.name == "contact") {
                cell.k = LdCell::Contact;
                if (auto* a = c.attr("typeContact")) cell.type = *a;
                if (auto* a = c.attr("contactVariableName")) cell.var = *a;
            } else if (c.name == "coil") {
                cell.k = LdCell::Coil;
                if (auto* a = c.attr("typeCoil")) cell.type = *a;
                if (auto* a = c.attr("coilVariableName")) cell.var = *a;
            } else if (c.name == "FFBBlock") {
                cell.k = LdCell::Block;
                cell.raw = xml.substr(c.start, c.end - c.start);
                if (auto* a = c.attr("typeName")) cell.blockType = *a;
                if (auto* a = c.attr("instanceName")) cell.var = *a;
                cell.height = std::max(1, intAttr(c, "height", 1));
                w = -1;
                ++blocks;
            } else { refuse("élément <" + c.name + "> pas encore pris en charge par l'éditeur"); return false; }
            if (vl && w > 1) {
                // liaison verticale au bout d'une suite : on éclate la suite
                for (int i = 0; i < w - 1; ++i) { LdCell c2 = cell; c2.vlink = false; els.push_back({c2, 1}); used += 1; }
                w = 1;
            }
            els.push_back({cell, w});
            if (w > 0) used += w;
            return true;
        };
        for (auto& c : tl.kids) {
            if (c.isText) continue;
            if (c.name == "shortCircuit") {
                const XNode* inner = nullptr;
                int n = 0;
                bool v = false;
                for (auto& k : c.kids) {
                    if (k.isText) continue;
                    if (k.name == "VLink") v = true;
                    else { inner = &k; ++n; }
                }
                if (n > 1 || !v) { refuse("court-circuit LD inhabituel"); continue; }
                if (!inner) { LdCell cell; cell.vlink = true; els.push_back({cell, 1}); used += 1; continue; }
                one(*inner, true);
            } else if (c.name == "VLink") {
                refuse("liaison verticale isolée");
            } else one(c, false);
        }
        if (blocks > 1) refuse("plusieurs blocs sur la même ligne");
        std::vector<LdCell> row(g.cols);
        int col = 0;
        for (auto& el : els) {
            int w = el.w < 0 ? std::max(1, g.cols - used) : el.w;
            if (col + w > g.cols) { refuse("ligne plus large que le schéma"); break; }
            if (el.cell.k == LdCell::Block) { el.cell.span = w; row[col] = el.cell; }
            else for (int i = 0; i < w; ++i) { row[col + i] = el.cell; if (i < w - 1) row[col + i].vlink = false; }
            col += w;
        }
        g.rows.push_back(row);
    }
    g.recomputeCover();
    return g;
}

// ------------------------------------------------------------------ écriture

static std::string withPos(const std::string& raw, int x, int y) {
    static const std::regex re("<objPosition\\s+posX=\"-?\\d+\"\\s+posY=\"-?\\d+\"");
    return std::regex_replace(raw, re, "<objPosition posX=\"" + std::to_string(x) + "\" posY=\"" + std::to_string(y) + "\"",
                              std::regex_constants::format_first_only);
}

static std::string cellXml(const LdCell& c, int w) {
    switch (c.k) {
        case LdCell::Empty: return "<emptyCell nbCells=\"" + std::to_string(w) + "\"></emptyCell>";
        case LdCell::HLink: return "<HLink nbCells=\"" + std::to_string(w) + "\"></HLink>";
        case LdCell::Contact:
            return "<contact typeContact=\"" + xmlEscapeAttr(c.type.empty() ? "openContact" : c.type) + "\" contactVariableName=\"" + xmlEscapeAttr(c.var) +
                   "\"></contact>";
        case LdCell::Coil:
            return "<coil typeCoil=\"" + xmlEscapeAttr(c.type.empty() ? "coil" : c.type) + "\" coilVariableName=\"" + xmlEscapeAttr(c.var) + "\"></coil>";
        case LdCell::Block: return c.raw;
    }
    return "";
}

std::string ldNetworkXml(const LdGrid& g, const std::string& eol, int b) {
    std::string o = tabs(b) + "<networkLD>" + eol;
    auto blankRow = [&](size_t r) {
        for (auto& c : g.rows[r]) if (c.k != LdCell::Empty || c.vlink || c.covered == 1) return false;
        return true;
    };
    size_t r = 0;
    while (r < g.rows.size()) {
        o += tabs(b + 1) + "<typeLine>" + eol;
        if (blankRow(r)) {
            size_t n = 0;
            while (r < g.rows.size() && blankRow(r)) { ++n; ++r; }
            o += tabs(b + 2) + "<emptyLine nbRows=\"" + std::to_string(n) + "\"></emptyLine>" + eol;
            o += tabs(b + 1) + "</typeLine>" + eol;
            continue;
        }
        const auto& row = g.rows[r];
        int c = 0;
        while (c < g.cols) {
            const LdCell& x = row[c];
            if (x.covered == 1) { ++c; continue; }
            if ((x.k == LdCell::Empty || x.k == LdCell::HLink) && !x.vlink) {
                int n = 0;
                while (c + n < g.cols && row[c + n].k == x.k && !row[c + n].vlink && row[c + n].covered != 1) ++n;
                o += tabs(b + 2) + cellXml(x, n) + eol;
                c += n;
                continue;
            }
            std::string el = x.k == LdCell::Block ? withPos(x.raw, c, (int)r) : cellXml(x, 1);
            if (x.vlink) {
                o += tabs(b + 2) + "<shortCircuit>" + eol + tabs(b + 3) + "<VLink></VLink>" + eol;
                if (x.k != LdCell::Empty) o += tabs(b + 3) + el + eol;
                o += tabs(b + 2) + "</shortCircuit>" + eol;
            } else o += tabs(b + 2) + el + eol;
            ++c;
        }
        o += tabs(b + 1) + "</typeLine>" + eol;
        ++r;
    }
    for (auto& e : g.extras) o += tabs(b + 1) + withPos(e.raw, e.x, e.y) + eol;
    o += tabs(b) + "</networkLD>";
    return o;
}

} // namespace xsy
