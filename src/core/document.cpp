#include "document.h"
#include <algorithm>
#include <cctype>
#include <map>
#include "xml.h"

namespace xsy {

void Variable::setElemInit(const std::string& path, const std::string& value) {
    for (auto it = elemInits.begin(); it != elemInits.end(); ++it) {
        if (it->first == path) {
            if (value.empty()) elemInits.erase(it);
            else it->second = value;
            dirty = true;
            return;
        }
    }
    if (!value.empty()) { elemInits.emplace_back(path, value); dirty = true; }
}

void Variable::setElemComment(const std::string& path, const std::string& text) {
    for (auto it = elemComments.begin(); it != elemComments.end(); ++it) {
        if (it->first == path) {
            if (text.empty()) elemComments.erase(it);
            else it->second = text;
            dirty = true;
            return;
        }
    }
    if (!text.empty()) { elemComments.emplace_back(path, text); dirty = true; }
}

void Variable::setAttr(const std::string& n, const std::string& value) {
    for (auto it = attrs.begin(); it != attrs.end(); ++it) {
        if (it->name == n) {
            if (value.empty()) attrs.erase(it);
            else it->value = value;
            dirty = true;
            return;
        }
    }
    if (!value.empty()) { attrs.push_back({n, value}); dirty = true; }
}

std::vector<std::string> splitPath(const std::string& path) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i < path.size()) {
        if (path[i] == '.') { ++i; continue; }
        if (path[i] == '[') {
            size_t e = path.find(']', i);
            if (e == std::string::npos) e = path.size() - 1;
            out.push_back(path.substr(i, e - i + 1));
            i = e + 1;
        } else {
            size_t e = i;
            while (e < path.size() && path[e] != '.' && path[e] != '[') ++e;
            out.push_back(path.substr(i, e - i));
            i = e;
        }
    }
    return out;
}

std::string joinPath(const std::string& parent, const std::string& label) {
    if (!label.empty() && label[0] == '[') return parent + label;
    return parent.empty() ? label : parent + "." + label;
}

// ------------------------------------------------------------------ chargement

static void flattenInits(const XNode& n, const std::string& path, Variable& v) {
    for (auto& k : n.kids) {
        if (k.isText || k.name != "instanceElementDesc") continue;
        const std::string* nm = k.attr("name");
        std::string p = joinPath(path, nm ? *nm : "?");
        if (const XNode* val = k.child("value")) v.elemInits.emplace_back(p, val->text);
        if (const XNode* c = k.child("comment")) if (!c->text.empty()) v.elemComments.emplace_back(p, c->text);
        for (auto& a : k.kids) {
            if (a.isText || a.name != "attribute") continue;
            Attr at;
            if (auto* an = a.attr("name")) at.name = *an;
            if (auto* av = a.attr("value")) at.value = *av;
            v.elemAttrs.emplace_back(p, at);
        }
        flattenInits(k, p, v);
    }
}

static std::vector<Field> readFields(const XNode* parent) {
    std::vector<Field> out;
    if (!parent) return out;
    for (auto& k : parent->kids) {
        if (k.isText || k.name != "variables") continue;
        Field f;
        if (auto* n = k.attr("name")) f.name = *n;
        if (auto* t = k.attr("typeName")) f.type = *t;
        if (auto* c = k.child("comment")) f.comment = c->text;
        out.push_back(f);
    }
    return out;
}

static size_t lineStart(const std::string& s, size_t pos) {
    while (pos > 0 && s[pos - 1] != '\n') {
        char c = s[pos - 1];
        if (c != ' ' && c != '\t') break;
        --pos;
    }
    return pos;
}

static size_t lineEnd(const std::string& s, size_t pos) {
    size_t p = pos;
    while (p < s.size() && (s[p] == ' ' || s[p] == '\t')) ++p;
    if (p < s.size() && s[p] == '\r') ++p;
    if (p < s.size() && s[p] == '\n') return p + 1;
    return pos;
}

bool Document::load(const std::string& text, Document& d, std::string& err) {
    XNode root;
    XmlError xe;
    if (!parseXml(text, root, xe)) {
        err = "XML invalide ligne " + std::to_string(xe.line) + " : " + xe.message;
        return false;
    }
    if (root.name != "VariablesExchangeFile" && root.name != "FEFExchangeFile" && root.name != "ZEFExchangeFile") {
        err = "ce n'est pas un fichier d'échange de variables Control Expert (racine <" + root.name + ">)";
        return false;
    }
    d = Document();
    d.eol = text.find("\r\n") != std::string::npos ? "\r\n" : "\n";
    if (auto* fh = root.child("fileHeader")) {
        if (auto* p = fh->attr("product")) d.product = *p;
        if (auto* t = fh->attr("dateTime")) d.fileDate = *t;
    }
    for (auto& k : root.kids) {
        if (k.isText) continue;
        if (k.name == "DDTSource") {
            DdtDef def;
            if (auto* n = k.attr("DDTName")) def.name = *n;
            def.fields = readFields(k.child("structure"));
            d.ddts[toUpper(def.name)] = def;
        } else if (k.name == "FBSource") {
            DfbDef def;
            if (auto* n = k.attr("nameOfFBType")) def.name = *n;
            def.inputs = readFields(k.child("inputParameters"));
            def.outputs = readFields(k.child("outputParameters"));
            def.inouts = readFields(k.child("inOutParameters"));
            def.publics = readFields(k.child("publicLocalVariables"));
            def.privates = readFields(k.child("privateLocalVariables"));
            d.dfbs[toUpper(def.name)] = def;
        }
    }
    const XNode* db = root.child("dataBlock");
    if (!db) {
        // pas de dataBlock : on en crée un vide avant la fin du fichier
        size_t close = text.rfind("</VariablesExchangeFile>");
        if (close == std::string::npos) { err = "fin du fichier introuvable"; return false; }
        size_t ls = lineStart(text, close);
        d.prefix = text.substr(0, ls) + "\t<dataBlock>" + d.eol;
        d.suffix = "\t</dataBlock>" + d.eol + text.substr(ls);
        return true;
    }
    std::vector<const XNode*> items;
    for (auto& k : db->kids) if (!k.isText) items.push_back(&k);
    if (items.empty()) {
        size_t closeTag = text.rfind("</dataBlock>", db->end);
        size_t ls = lineStart(text, closeTag);
        d.prefix = text.substr(0, ls);
        d.suffix = text.substr(ls);
        return true;
    }
    size_t firstStart = lineStart(text, items.front()->start);
    d.prefix = text.substr(0, firstStart);
    d.indent = text.substr(firstStart, items.front()->start - firstStart);
    size_t cursor = firstStart;
    for (size_t idx = 0; idx < items.size(); ++idx) {
        const XNode& n = *items[idx];
        size_t s0 = idx == 0 ? lineStart(text, n.start) : cursor;  // le texte entre deux variables reste attaché
        size_t e0 = lineEnd(text, n.end);
        Variable v;
        v.id = d.nextId++;
        v.raw = text.substr(s0, e0 - s0);
        v.dirty = false;
        if (n.name != "variables") {
            v.name = "<" + n.name + ">";
            v.otherChildren.push_back(v.raw);
            v.type = "#ELEMENT";
        } else {
            for (auto& a : n.attrs) {
                if (a.first == "name") v.name = a.second;
                else if (a.first == "typeName") v.type = a.second;
                else if (a.first == "topologicalAddress") v.address = a.second;
                else v.xmlAttrs.push_back(a);
            }
            for (auto& k : n.kids) {
                if (k.isText) continue;
                if (k.name == "comment") { v.comment = k.text; v.hasComment = true; }
                else if (k.name == "attribute") {
                    Attr a;
                    if (auto* an = k.attr("name")) a.name = *an;
                    if (auto* av = k.attr("value")) a.value = *av;
                    v.attrs.push_back(a);
                } else if (k.name == "variableInit") {
                    if (auto* iv = k.attr("value")) { v.init = *iv; v.hasInit = true; }
                } else if (k.name == "instanceElementDesc") {
                    // aplatit l'arbre des valeurs initiales
                    XNode wrap;
                    wrap.kids.push_back(k);
                    flattenInits(wrap, "", v);
                } else {
                    v.otherChildren.push_back(text.substr(k.start, k.end - k.start));
                }
            }
        }
        // texte entre deux variables (commentaires XML…) : rattaché au raw de la variable
        cursor = e0;
        d.vars.push_back(std::move(v));
    }
    d.suffix = text.substr(cursor);
    return true;
}

Document Document::empty() {
    Document d;
    d.prefix =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\r\n"
        "<VariablesExchangeFile>\r\n"
        "\t<fileHeader company=\"Schneider Automation\" product=\"Control Expert V15.3 - 230214C\" dateTime=\"date_and_time#2026-1-1-0:0:0\" content=\"Fichier source variables\" DTDVersion=\"41\"></fileHeader>\r\n"
        "\t<contentHeader name=\"Projet\" version=\"0.0.000\"></contentHeader>\r\n"
        "\t<dataBlock>\r\n";
    d.suffix = "\t</dataBlock>\r\n</VariablesExchangeFile>\r\n";
    return d;
}

// ------------------------------------------------------------------ écriture

struct InitTree {
    std::string name;
    std::string value, comment;
    bool hasValue = false;
    std::vector<Attr> attrs;
    std::vector<InitTree> kids;
    InitTree& kid(const std::string& n) {
        for (auto& k : kids) if (k.name == n) return k;
        InitTree t; t.name = n; kids.push_back(t);
        return kids.back();
    }
};

static void writeInitTree(std::string& out, const InitTree& t, const std::string& ind, const std::string& eol) {
    out += ind + "<instanceElementDesc name=\"" + xmlEscapeAttr(t.name) + "\">" + eol;
    // même ordre que pour une variable : comment, attribute*, value, instanceElementDesc*
    if (!t.comment.empty()) out += ind + "\t<comment>" + xmlEscapeText(t.comment) + "</comment>" + eol;
    for (auto& a : t.attrs) out += ind + "\t<attribute name=\"" + xmlEscapeAttr(a.name) + "\" value=\"" + xmlEscapeAttr(a.value) + "\"></attribute>" + eol;
    if (t.hasValue) out += ind + "\t<value>" + xmlEscapeText(t.value) + "</value>" + eol;
    for (auto& k : t.kids) writeInitTree(out, k, ind + "\t", eol);
    out += ind + "</instanceElementDesc>" + eol;
}

std::string Document::variableXml(const Variable& v) const {
    if (v.type == "#ELEMENT") return v.raw;
    const std::string& in = indent;
    std::string o = in + "<variables name=\"" + xmlEscapeAttr(v.name) + "\" typeName=\"" + xmlEscapeAttr(v.type) + "\"";
    if (!v.address.empty()) o += " topologicalAddress=\"" + xmlEscapeAttr(v.address) + "\"";
    for (auto& a : v.xmlAttrs) o += " " + a.first + "=\"" + xmlEscapeAttr(a.second) + "\"";
    o += ">";
    std::string body;
    std::string ci = in + "\t";
    // Ordre des enfants : comment, attribute*, variableInit, instanceElementDesc* (voir README)
    if (!v.comment.empty()) body += ci + "<comment>" + xmlEscapeText(v.comment) + "</comment>" + eol;
    for (auto& a : v.attrs) body += ci + "<attribute name=\"" + xmlEscapeAttr(a.name) + "\" value=\"" + xmlEscapeAttr(a.value) + "\"></attribute>" + eol;
    if (!v.init.empty()) body += ci + "<variableInit value=\"" + xmlEscapeAttr(v.init) + "\"></variableInit>" + eol;
    if (!v.elemInits.empty() || !v.elemComments.empty() || !v.elemAttrs.empty()) {
        // arbre des éléments décrits, dans l'ordre des chemins rencontrés (commentaires d'abord, comme Control Expert les liste)
        InitTree root;
        auto node = [&](const std::string& path) {
            InitTree* cur = &root;
            for (auto& seg : splitPath(path)) cur = &cur->kid(seg);
            return cur;
        };
        // ordre naturel : indices croissants, champs dans l'ordre de leur type
        std::vector<std::string> paths;
        for (auto& e : v.elemComments) paths.push_back(e.first);
        for (auto& e : v.elemAttrs) paths.push_back(e.first);
        for (auto& e : v.elemInits) paths.push_back(e.first);
        std::map<std::string, std::vector<long>> keys;
        for (auto& p : paths) {
            if (keys.count(p)) continue;
            std::vector<long> key;
            std::string parent;
            for (auto& seg : splitPath(p)) {
                if (seg[0] == '[') {
                    long a = 0;
                    for (char ch : seg) { if (ch >= '0' && ch <= '9') a = a * 10 + (ch - '0'); else if (ch == ',') { key.push_back(a); a = 0; } }
                    key.push_back(a);
                } else {
                    long pos = 1000000;
                    auto kids = children(typeAt(v, parent));
                    for (size_t i = 0; i < kids.size(); ++i) if (!kids[i].isIndex && iequals(kids[i].label, seg)) { pos = (long)i; break; }
                    key.push_back(pos);
                }
                parent = joinPath(parent, seg);
            }
            keys[p] = key;
        }
        std::stable_sort(paths.begin(), paths.end(), [&](const std::string& a, const std::string& b) { return keys[a] < keys[b]; });
        for (auto& p : paths) node(p);
        for (auto& e : v.elemComments) node(e.first)->comment = e.second;
        for (auto& e : v.elemAttrs) node(e.first)->attrs.push_back(e.second);
        for (auto& e : v.elemInits) { InitTree* n = node(e.first); n->value = e.second; n->hasValue = true; }
        for (auto& k : root.kids) writeInitTree(body, k, ci, eol);
    }
    for (auto& oc : v.otherChildren) body += ci + oc + eol;
    if (body.empty()) return o + "</variables>" + eol;
    return o + eol + body + in + "</variables>" + eol;
}

std::string Document::save() const {
    std::string out = prefix;
    for (auto& v : vars) out += v.dirty ? variableXml(v) : v.raw;
    out += suffix;
    return out;
}

// ------------------------------------------------------------------ types et enfants

bool Document::isKnownType(const std::string& typeName) const {
    TypeInfo t = parseType(typeName);
    if (t.kind == TypeInfo::Invalid) return false;
    if (t.kind == TypeInfo::Elementary) return true;
    if (t.kind == TypeInfo::Array) return isKnownType(t.elemType);
    std::string u = toUpper(t.name);
    return ddts.count(u) || dfbs.count(u) || isKnownEfb(u);
}

std::vector<Child> Document::children(const std::string& typeName, size_t limit) const {
    std::vector<Child> out;
    TypeInfo t = parseType(typeName);
    if (t.kind == TypeInfo::Array) {
        long n = t.count();
        for (long k = 0; k < n && (size_t)k < limit; ++k) {
            Child c;
            c.label = arrayElementLabel(t, k);
            c.type = t.elemType;
            c.index = k;
            c.isIndex = true;
            out.push_back(std::move(c));
        }
        return out;
    }
    if (t.kind != TypeInfo::Named) return out;
    std::string u = toUpper(t.name);
    auto d = ddts.find(u);
    if (d != ddts.end()) {
        for (auto& f : d->second.fields) out.push_back(Child{f.name, f.type, f.comment, "", 0, false});
        return out;
    }
    auto f = dfbs.find(u);
    if (f != dfbs.end()) {
        for (auto& p : f->second.inputs) out.push_back(Child{p.name, p.type, p.comment, "entrée", 0, false});
        for (auto& p : f->second.outputs) out.push_back(Child{p.name, p.type, p.comment, "sortie", 0, false});
        for (auto& p : f->second.publics) out.push_back(Child{p.name, p.type, p.comment, "public", 0, false});
    }
    return out;
}

bool Document::hasChildren(const std::string& typeName) const {
    TypeInfo t = parseType(typeName);
    if (t.kind == TypeInfo::Array) return true;
    if (t.kind != TypeInfo::Named) return false;
    std::string u = toUpper(t.name);
    if (ddts.count(u)) return !ddts.at(u).fields.empty();
    if (dfbs.count(u)) { auto& f = dfbs.at(u); return !(f.inputs.empty() && f.outputs.empty() && f.publics.empty()); }
    return false;
}

long Document::childCount(const std::string& typeName) const {
    TypeInfo t = parseType(typeName);
    if (t.kind == TypeInfo::Array) return t.count();
    return (long)children(typeName).size();
}

std::string Document::typeAt(const Variable& v, const std::string& path) const {
    std::string type = v.type;
    for (auto& seg : splitPath(path)) {
        TypeInfo t = parseType(type);
        if (seg[0] == '[') {
            if (t.kind != TypeInfo::Array) return "";
            type = t.elemType;
        } else {
            bool found = false;
            for (auto& c : children(type)) if (!c.isIndex && iequals(c.label, seg)) { type = c.type; found = true; break; }
            if (!found) return "";
        }
    }
    return type;
}

std::string Document::commentAt(const Variable& v, const std::string& path) const {
    if (path.empty()) return v.comment;
    auto segs = splitPath(path);
    std::string type = v.type;
    std::string comment;
    for (auto& seg : segs) {
        TypeInfo t = parseType(type);
        if (seg[0] == '[') { type = t.elemType; comment.clear(); continue; }
        comment.clear();
        for (auto& c : children(type)) if (!c.isIndex && iequals(c.label, seg)) { type = c.type; comment = c.comment; break; }
    }
    return comment;
}

int Document::indexOf(uint64_t id) const {
    for (size_t i = 0; i < vars.size(); ++i) if (vars[i].id == id) return (int)i;
    return -1;
}
Variable* Document::find(uint64_t id) { int i = indexOf(id); return i < 0 ? nullptr : &vars[i]; }
const Variable* Document::find(uint64_t id) const { int i = indexOf(id); return i < 0 ? nullptr : &vars[i]; }

int Document::indexOfName(const std::string& name, uint64_t exceptId) const {
    for (size_t i = 0; i < vars.size(); ++i)
        if (vars[i].id != exceptId && iequals(vars[i].name, name)) return (int)i;
    return -1;
}

std::string Document::uniqueName(const std::string& base) const {
    if (indexOfName(base) < 0) return base;
    for (int k = 2;; ++k) {
        std::string n = base + "_" + std::to_string(k);
        if (indexOfName(n) < 0) return n;
    }
}

Variable& Document::add(Variable v, int position) {
    v.id = nextId++;
    v.dirty = true;
    if (position < 0 || position >= (int)vars.size()) { vars.push_back(std::move(v)); return vars.back(); }
    vars.insert(vars.begin() + position, std::move(v));
    return vars[position];
}

} // namespace xsy
