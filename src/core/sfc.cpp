#include "sfc.h"
#include "types.h"
#include "xml.h"
#include <algorithm>
#include <cstdlib>
#include <map>
#include <regex>

namespace xsy {

static std::string tabs(int n) { return std::string(std::max(0, n), '\t'); }

static int pos(const XNode& n, const char* a) {
    const XNode* p = n.child("objPosition");
    if (!p) return -1;
    auto* v = p->attr(a);
    return v ? std::atoi(v->c_str()) : -1;
}

static std::string withPos(const std::string& raw, int x, int y) {
    static const std::regex re("<objPosition\\s+posX=\"-?\\d+\"\\s+posY=\"-?\\d+\"");
    return std::regex_replace(raw, re, "<objPosition posX=\"" + std::to_string(x) + "\" posY=\"" + std::to_string(y) + "\"",
                              std::regex_constants::format_first_only);
}

int SfcChart::find(const std::string& step) const {
    for (size_t i = 0; i < steps.size(); ++i) if (iequals(steps[i].name, step)) return (int)i;
    return -1;
}

std::vector<std::string> SfcChart::problems() const {
    std::vector<std::string> out;
    int init = 0;
    for (auto& s : steps) init += s.initial;
    if (init != 1) out.push_back(init ? "plusieurs étapes initiales" : "aucune étape initiale");
    if (find(jump) < 0) out.push_back("le renvoi final vise une étape inexistante (" + jump + ")");
    for (size_t i = 0; i < steps.size(); ++i)
        for (size_t j = i + 1; j < steps.size(); ++j)
            if (iequals(steps[i].name, steps[j].name)) out.push_back("étape " + steps[i].name + " en double");
    return out;
}

SfcChart parseSfc(const std::string& xml) {
    SfcChart c;
    auto refuse = [&](const std::string& why) { if (c.editable) { c.editable = false; c.why = why; } };
    XNode root;
    XmlError e;
    if (!parseXml(xml, root, e)) { refuse("XML illisible : " + e.message); return c; }
    const XNode* cs = root.child("chartSource");
    const XNode* net = cs ? cs->child("networkSFC") : nullptr;
    if (!net) { refuse("pas de graphe"); return c; }
    struct P { int y; const XNode* n; };
    std::vector<P> steps, trans, jumps;
    int xs = -1;
    for (auto& k : net->kids) {
        if (k.isText) continue;
        int x = pos(k, "posX"), y = pos(k, "posY");
        if (k.name == "step") steps.push_back({y, &k});
        else if (k.name == "transition") trans.push_back({y, &k});
        else if (k.name == "jumpSFC") jumps.push_back({y, &k});
        else { refuse("élément <" + k.name + "> (divergence, liaison…) : graphe non séquentiel"); continue; }
        if (xs < 0) xs = x;
        else if (x != xs) refuse("graphe sur plusieurs colonnes (divergences)");
    }
    auto byY = [](const P& a, const P& b) { return a.y < b.y; };
    std::sort(steps.begin(), steps.end(), byY);
    std::sort(trans.begin(), trans.end(), byY);
    if (steps.empty()) { refuse("aucune étape"); return c; }
    c.x = std::max(0, xs);
    c.y0 = steps[0].y;
    if (trans.size() != steps.size()) refuse("le nombre de transitions ne suit pas celui des étapes");
    if (jumps.size() != 1) refuse(jumps.empty() ? "pas de renvoi final" : "plusieurs renvois");
    for (size_t i = 0; i < steps.size(); ++i) {
        const XNode& n = *steps[i].n;
        if (steps[i].y != c.y0 + 2 * (int)i) refuse("étapes non alignées");
        SfcStep s;
        if (auto* a = n.attr("stepName")) s.name = *a;
        s.initial = n.attr("stepType") && *n.attr("stepType") == "initialStep";
        s.raw = xml.substr(n.start, n.end - n.start);
        s.dirty = false;
        for (auto& k : n.kids) {
            if (k.isText) continue;
            if (k.name == "literals") s.literals = xml.substr(k.start, k.end - k.start);
            if (k.name != "action") continue;
            SfcAction a;
            if (auto* q = k.attr("qualifier")) a.qualifier = *q;
            const XNode* an = k.child("actionName");
            const XNode* sn = an ? an->child("sectionName") : nullptr;
            if (!sn) refuse("action qui n'est pas une section");
            else a.name = trim(sn->text);
            a.raw = xml.substr(k.start, k.end - k.start);
            s.actions.push_back(a);
        }
        c.steps.push_back(s);
    }
    for (size_t i = 0; i < trans.size(); ++i) {
        const XNode& n = *trans[i].n;
        if (trans[i].y != c.y0 + 2 * (int)i + 1) refuse("transitions non alignées");
        SfcTrans t;
        const XNode* tc = n.child("transitionCondition");
        const XNode* sn = tc ? tc->child("sectionName") : nullptr;
        if (!sn) refuse("condition de transition qui n'est pas une section");
        else t.name = trim(sn->text);
        t.invert = tc && tc->attr("invertLogic") && *tc->attr("invertLogic") == "true";
        t.raw = xml.substr(n.start, n.end - n.start);
        t.dirty = false;
        c.trans.push_back(t);
    }
    if (!jumps.empty()) {
        if (auto* a = jumps[0].n->attr("stepName")) c.jump = *a;
        if (jumps[0].y != c.y0 + 2 * (int)steps.size()) refuse("renvoi mal placé");
    }
    return c;
}

std::string sfcNetworkXml(const SfcChart& c, const std::string& eol, int b) {
    std::string o = tabs(b) + "<networkSFC>" + eol;
    int y = c.y0;
    for (auto& s : c.steps) {
        if (!s.dirty && !s.raw.empty()) o += tabs(b + 1) + withPos(s.raw, c.x, y) + eol;
        else {
            o += tabs(b + 1) + "<step stepType=\"" + std::string(s.initial ? "initialStep" : "step") + "\" stepName=\"" + xmlEscapeAttr(s.name) + "\">" + eol;
            o += tabs(b + 2) + "<objPosition posX=\"" + std::to_string(c.x) + "\" posY=\"" + std::to_string(y) + "\"></objPosition>" + eol;
            for (auto& a : s.actions) {
                if (!a.raw.empty()) { o += tabs(b + 2) + a.raw + eol; continue; }
                o += tabs(b + 2) + "<action qualifier=\"" + xmlEscapeAttr(a.qualifier) + "\">" + eol;
                o += tabs(b + 3) + "<actionName>" + eol + tabs(b + 4) + "<sectionName>" + xmlEscapeText(a.name) + "</sectionName>" + eol + tabs(b + 3) + "</actionName>" + eol;
                o += tabs(b + 3) + "<tValue>" + eol + tabs(b + 4) + "<tLiteral></tLiteral>" + eol + tabs(b + 3) + "</tValue>" + eol;
                o += tabs(b + 2) + "</action>" + eol;
            }
            o += tabs(b + 2) + (s.literals.empty() ? std::string("<literals max=\"\" min=\"\" delay=\"\"></literals>") : s.literals) + eol;
            o += tabs(b + 1) + "</step>" + eol;
        }
        y += 2;
    }
    y = c.y0 + 1;
    for (auto& t : c.trans) {
        if (!t.dirty && !t.raw.empty()) o += tabs(b + 1) + withPos(t.raw, c.x, y) + eol;
        else {
            o += tabs(b + 1) + "<transition>" + eol;
            o += tabs(b + 2) + "<objPosition posX=\"" + std::to_string(c.x) + "\" posY=\"" + std::to_string(y) + "\"></objPosition>" + eol;
            o += tabs(b + 2) + "<transitionCondition invertLogic=\"" + std::string(t.invert ? "true" : "false") + "\">" + eol;
            o += tabs(b + 3) + "<sectionName>" + xmlEscapeText(t.name) + "</sectionName>" + eol;
            o += tabs(b + 2) + "</transitionCondition>" + eol;
            o += tabs(b + 1) + "</transition>" + eol;
        }
        y += 2;
    }
    o += tabs(b + 1) + "<jumpSFC stepName=\"" + xmlEscapeAttr(c.jump) + "\">" + eol;
    o += tabs(b + 2) + "<objPosition posX=\"" + std::to_string(c.x) + "\" posY=\"" + std::to_string(c.y0 + 2 * (int)c.steps.size()) + "\"></objPosition>" + eol;
    o += tabs(b + 1) + "</jumpSFC>" + eol;
    o += tabs(b) + "</networkSFC>";
    return o;
}

} // namespace xsy
