#include "project.h"
#include <algorithm>
#include <cstring>
#include <ctime>
#include <functional>
#include <map>
#include <cctype>
#include <regex>
#include <set>
#include "miniz.h"
#include "types.h"
#include "xml.h"
#include "codesearch.h"

namespace xsy {

const char* langName(Lang l) {
    switch (l) {
        case Lang::ST: return "ST";
        case Lang::LD: return "LD";
        case Lang::FBD: return "FBD";
        case Lang::SFC: return "SFC";
        case Lang::IL: return "IL";
        default: return "?";
    }
}

const char* dfbGroupTag(int g) {
    static const char* t[] = {"inputParameters", "outputParameters", "inOutParameters", "publicLocalVariables", "privateLocalVariables"};
    return t[g];
}
const char* dfbGroupName(int g) {
    static const char* t[] = {"Entrées", "Sorties", "Entrées/sorties", "Publiques", "Privées"};
    return t[g];
}

bool validIdent(const std::string& s) {
    static const std::regex re("^[A-Za-z_][A-Za-z0-9_]{0,31}$");
    return std::regex_match(s, re);
}

std::string stripDfbTypeName(const std::string& t) { return trim(t); }

// ------------------------------------------------------------------ outils texte

static std::string nowDt(const char* prefix) {
    std::time_t t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char b[64];
    std::snprintf(b, sizeof b, "%s%04d-%02d-%02d-%02d:%02d:%02d", prefix, tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
    return b;
}

static size_t lineStartOf(const std::string& s, size_t pos) {
    while (pos > 0 && s[pos - 1] != '\n') --pos;
    return pos;
}
static size_t lineEndOf(const std::string& s, size_t pos) {   // après la fin de ligne
    size_t e = s.find('\n', pos);
    return e == std::string::npos ? s.size() : e + 1;
}

static std::string toEol(const std::string& s, const std::string& eol) {
    std::string o;
    o.reserve(s.size() + s.size() / 16);
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\r') { if (i + 1 < s.size() && s[i + 1] == '\n') ++i; o += eol; }
        else if (s[i] == '\n') o += eol;
        else o += s[i];
    }
    return o;
}
static std::string toLf(const std::string& s) { return toEol(s, "\n"); }

// remplace la valeur d'un attribut dans la 1re balise <tag …> du texte
static bool setTagAttr(std::string& raw, const std::string& tag, const std::string& attr, const std::string& value) {
    size_t p = raw.find("<" + tag);
    while (p != std::string::npos) {
        char c = p + 1 + tag.size() < raw.size() ? raw[p + 1 + tag.size()] : '>';
        if (c == ' ' || c == '>' || c == '\t' || c == '\r' || c == '\n' || c == '/') break;
        p = raw.find("<" + tag, p + 1);
    }
    if (p == std::string::npos) return false;
    size_t e = raw.find('>', p);
    std::string open = raw.substr(p, e - p);
    std::string key = " " + attr + "=\"";
    size_t a = open.find(key);
    std::string v = xmlEscapeAttr(value);
    if (a == std::string::npos) {
        open += key + v + "\"";
    } else {
        size_t vs = a + key.size(), ve = open.find('"', vs);
        open.replace(vs, ve - vs, v);
    }
    raw.replace(p, e - p, open);
    return true;
}

static void collectST(const XNode& n, const std::string& name, std::vector<const XNode*>& nodes, std::vector<std::string>& names) {
    for (auto& k : n.kids) {
        if (k.isText) continue;
        if (k.name == "STSource") { nodes.push_back(&k); names.push_back(name); continue; }
        std::string nm = name;
        if (k.name == "actionSource" || k.name == "transitionSource" || k.name == "FBProgram")
            if (auto* a = k.attr("name")) nm = *a;
        collectST(k, nm, nodes, names);
    }
}

static PField readField(const XNode& v, const std::string& src) {
    PField f;
    if (auto* a = v.attr("name")) f.name = *a;
    if (auto* a = v.attr("typeName")) f.type = *a;
    for (auto& k : v.kids) {
        if (k.isText) continue;
        if (k.name == "comment") f.comment = k.text;
        else if (k.name == "variableInit") { if (auto* a = k.attr("value")) f.init = *a; }
        else if (k.name == "attribute") {
            auto* an = k.attr("name");
            auto* av = k.attr("value");
            if (an && *an == "PositionPin" && av) f.pin = std::atoi(av->c_str());
        }
    }
    f.raw = src.substr(v.start, v.end - v.start);
    return f;
}

static void parseSegment(Segment& s) {
    XNode root;
    XmlError e;
    if (!parseXml(s.raw, root, e)) return;
    if (s.tag == "program" || s.tag == "SFCProgram") {
        if (auto* id = root.child("identProgram")) {
            if (auto* a = id->attr("name")) s.name = *a;
            if (auto* a = id->attr("task")) s.task = *a;
            if (auto* a = id->attr("type")) s.secType = *a;
            if (auto* a = id->attr("SectionOrder")) s.order = std::atoi(a->c_str());
        }
        if (s.tag == "SFCProgram") s.lang = Lang::SFC;
        else if (root.child("STSource")) s.lang = Lang::ST;
        else if (root.child("LDSource")) s.lang = Lang::LD;
        else if (root.child("FBDSource")) s.lang = Lang::FBD;
        else if (root.child("ILSource")) s.lang = Lang::IL;
    } else if (s.tag == "DDTSource") {
        if (auto* a = root.attr("DDTName")) s.name = *a;
        if (auto* st = root.child("structure"))
            for (auto& v : st->kids) if (!v.isText && v.name == "variables") s.fields.push_back(readField(v, s.raw));
    } else if (s.tag == "FBSource") {
        if (auto* a = root.attr("nameOfFBType")) s.name = *a;
        for (int g = 0; g < G_COUNT; ++g)
            if (auto* grp = root.child(dfbGroupTag(g)))
                for (auto& v : grp->kids) if (!v.isText && v.name == "variables") s.params[g].push_back(readField(v, s.raw));
    } else if (s.tag == "publicLocalVariables" || s.tag == "privateLocalVariables" || s.tag == "inputParameters" || s.tag == "outputParameters" || s.tag == "inOutParameters") {
        for (auto& v : root.kids) if (!v.isText && v.name == "variables") s.fields.push_back(readField(v, s.raw));
    } else if (s.tag == "EFSource") {
        if (auto* a = root.attr("nameOfEFType")) s.name = *a;
    } else if (s.tag == "EFBSource") {
        if (auto* a = root.attr("nameOfEFBType")) s.name = *a;
    }
    std::vector<const XNode*> nodes;
    std::vector<std::string> names;
    collectST(root, s.tag == "program" ? s.name : "", nodes, names);
    for (size_t i = 0; i < nodes.size(); ++i) {
        CodeBlock b;
        b.name = names[i];
        b.crlf = nodes[i]->text.find("\r\n") != std::string::npos;
        b.text = toLf(nodes[i]->text);
        s.code.push_back(b);
    }
}

// ------------------------------------------------------------------ ZIP (ZEF)

static bool unzipAll(const std::string& bytes, std::vector<ZipEntry>& out, std::string& err) {
    mz_zip_archive z;
    std::memset(&z, 0, sizeof z);
    if (!mz_zip_reader_init_mem(&z, bytes.data(), bytes.size(), 0)) { err = "archive ZIP illisible"; return false; }
    mz_uint n = mz_zip_reader_get_num_files(&z);
    for (mz_uint i = 0; i < n; ++i) {
        mz_zip_archive_file_stat fs;
        if (!mz_zip_reader_file_stat(&z, i, &fs)) continue;
        ZipEntry e;
        e.name = fs.m_filename;
        if (!fs.m_is_directory) {
            size_t sz = 0;
            void* p = mz_zip_reader_extract_to_heap(&z, i, &sz, 0);
            if (!p) { mz_zip_reader_end(&z); err = "impossible d'extraire " + e.name; return false; }
            e.data.assign((const char*)p, sz);
            mz_free(p);
        }
        out.push_back(std::move(e));
    }
    mz_zip_reader_end(&z);
    return true;
}

static bool zipAll(const std::vector<ZipEntry>& in, std::string& out, std::string& err) {
    mz_zip_archive z;
    std::memset(&z, 0, sizeof z);
    if (!mz_zip_writer_init_heap(&z, 0, 0)) { err = "création ZIP impossible"; return false; }
    for (auto& e : in) {
        bool dir = !e.name.empty() && e.name.back() == '/';
        if (!mz_zip_writer_add_mem(&z, e.name.c_str(), dir ? nullptr : e.data.data(), dir ? 0 : e.data.size(), MZ_DEFAULT_COMPRESSION)) {
            mz_zip_writer_end(&z);
            err = "écriture ZIP impossible (" + e.name + ")";
            return false;
        }
    }
    void* buf = nullptr;
    size_t sz = 0;
    if (!mz_zip_writer_finalize_heap_archive(&z, &buf, &sz)) { mz_zip_writer_end(&z); err = "finalisation ZIP impossible"; return false; }
    out.assign((const char*)buf, sz);
    mz_free(buf);   // le tampon final appartient à l'appelant
    mz_zip_writer_end(&z);
    return true;
}

// ------------------------------------------------------------------ chargement / enregistrement

bool Project::load(const std::string& bytes, Project& p, Document& vars, std::string& err) {
    p = Project();
    std::string text;
    if (bytes.size() > 4 && bytes.compare(0, 4, "PK\x03\x04") == 0) {
        if (!unzipAll(bytes, p.zip, err)) return false;
        for (size_t i = 0; i < p.zip.size(); ++i) {
            const std::string& d = p.zip[i].data;
            std::string h = d.substr(0, 4096);
            if (h.find("<FEFExchangeFile") != std::string::npos || h.find("<ZEFExchangeFile") != std::string::npos) { p.zipMain = (int)i; break; }
        }
        if (p.zipMain < 0) { err = "aucun fichier projet (FEFExchangeFile) dans l'archive"; return false; }
        p.zipped = true;
        text = p.zip[p.zipMain].data;
    } else {
        text = bytes;
    }
    XNode root;
    XmlError xe;
    if (!parseXml(text, root, xe)) { err = "XML invalide ligne " + std::to_string(xe.line) + " : " + xe.message; return false; }
    if (root.name != "FEFExchangeFile" && root.name != "ZEFExchangeFile") { err = "ce n'est pas un projet Control Expert exporté (racine <" + root.name + ">, attendu <FEFExchangeFile> ou <ZEFExchangeFile>)"; return false; }
    p.eol = text.find("\r\n") != std::string::npos ? "\r\n" : "\n";
    if (auto* fh = root.child("fileHeader")) if (auto* a = fh->attr("product")) p.product = *a;
    size_t prev = text.find('>', root.start) + 1;
    p.head = text.substr(0, prev);
    size_t dbLead = std::string::npos, dbEnd = 0;
    for (auto& k : root.kids) {
        if (k.isText) continue;
        static const std::string closeUnit = "</programUnit>";
        if (k.name == "programUnit" && k.end - k.start > closeUnit.size() && text.compare(k.end - closeUnit.size(), closeUnit.size(), closeUnit) == 0) {
            // unité de programmation : en-tête, enfants, fin
            Segment h;
            h.tag = "programUnit";
            h.lead = text.substr(prev, k.start - prev);
            size_t openEnd = text.find('>', k.start) + 1;
            h.raw = text.substr(k.start, openEnd - k.start);
            if (auto* a = k.attr("name")) h.name = *a;
            h.unit = h.name;
            p.segs.push_back(h);
            size_t pin = openEnd;
            for (auto& c : k.kids) {
                if (c.isText) continue;
                Segment s;
                s.tag = c.name;
                s.lead = text.substr(pin, c.start - pin);
                s.raw = text.substr(c.start, c.end - c.start);
                parseSegment(s);
                s.unit = h.name;
                p.segs.push_back(std::move(s));
                pin = c.end;
            }
            Segment e;
            e.tag = "programUnitEnd";
            size_t cs = k.end - closeUnit.size();
            e.lead = text.substr(pin, cs - pin);
            e.raw = closeUnit;
            e.unit = h.name;
            p.segs.push_back(e);
            prev = k.end;
            continue;
        }
        Segment s;
        s.tag = k.name;
        s.lead = text.substr(prev, k.start - prev);
        s.raw = text.substr(k.start, k.end - k.start);
        if (k.name == "dataBlock") { dbLead = prev; dbEnd = k.end; }
        parseSegment(s);
        p.segs.push_back(std::move(s));
        prev = k.end;
    }
    p.tail = text.substr(prev);
    if (dbLead == std::string::npos) { err = "le projet n'a pas de bloc de variables (dataBlock)"; return false; }
    if (!Document::load(text, vars, err)) return false;
    size_t sufStart = text.size() - vars.suffix.size();
    if (dbLead > vars.prefix.size() || dbEnd < sufStart) { err = "structure du bloc de variables inattendue"; return false; }
    p.dbHead = vars.prefix.substr(dbLead);
    p.dbTail = text.substr(sufStart, dbEnd - sufStart);
    // CPU
    for (auto& m : p.modules()) if (m.family.find("Micro") != std::string::npos || m.family.find("Quantum") != std::string::npos || m.family.find("M580") != std::string::npos) { p.cpu = m.partNumber + " " + m.version; break; }
    p.readUnitDescs();
    p.syncTypes(vars);
    return true;
}

void Project::readUnitDescs() {
    int lc = -1;
    for (size_t i = 0; i < segs.size(); ++i) if (segs[i].tag == "logicConf") lc = (int)i;
    if (lc < 0) return;
    XNode root;
    XmlError e;
    if (!parseXml(segs[lc].raw, root, e)) return;
    std::function<void(const XNode&)> walk = [&](const XNode& n) {
        for (auto& k : n.kids) {
            if (k.isText) continue;
            if (k.name != "taskDesc") { walk(k); continue; }
            std::string task = k.attr("task") ? *k.attr("task") : "";
            for (auto& d : k.kids) {
                if (d.isText || d.name != "programUnitDesc" || !d.attr("name")) continue;
                int h = unitHeader(*d.attr("name"));
                if (h < 0) continue;
                segs[h].task = task;
                if (auto* o = d.attr("SectionOrder")) segs[h].order = std::atoi(o->c_str());
            }
        }
    };
    walk(root);
}

std::string Project::saveXef(const Document& vars) const {
    std::string out = head;
    std::string varsText = vars.save();
    std::string body = varsText.substr(vars.prefix.size(), varsText.size() - vars.prefix.size() - vars.suffix.size());
    for (size_t k = 0; k < segs.size(); ++k) {
        const Segment& s = segs[k];
        const std::string& lead = s.lead;
        if (s.tag == "dataBlock") { out += dbHead + body + dbTail; continue; }
        if (s.tag == "logicConf" && logicDirty) { out += lead + logicXml(s); continue; }
        out += lead + s.raw;
    }
    out += tail;
    return out;
}

bool Project::save(const Document& vars, std::string& out, std::string& err) const {
    std::string x = saveXef(vars);
    if (!zipped) { out = std::move(x); return true; }
    std::vector<ZipEntry> z = zip;
    z[zipMain].data = std::move(x);
    return zipAll(z, out, err);
}

// ------------------------------------------------------------------ consultation

std::vector<std::string> Project::tasks() const {
    std::vector<std::string> t;
    int lc = -1;
    for (size_t i = 0; i < segs.size(); ++i) if (segs[i].tag == "logicConf") lc = (int)i;
    if (lc >= 0) {
        static const std::regex re("<taskDesc[^>]*\\btask=\"([^\"]+)\"");
        const std::string& r = segs[lc].raw;
        for (std::sregex_iterator it(r.begin(), r.end(), re), end; it != end; ++it) t.push_back((*it)[1]);
    }
    for (auto& s : segs)
        if (s.isSection() && !s.task.empty() && std::find(t.begin(), t.end(), s.task) == t.end()) t.push_back(s.task);
    if (t.empty()) t.push_back("MAST");
    return t;
}

std::vector<int> Project::sections() const {
    auto ts = tasks();
    std::vector<int> v;
    for (size_t i = 0; i < segs.size(); ++i) if (segs[i].isSection()) v.push_back((int)i);
    // clé : (tâche, ordre de l'élément de premier niveau, ordre dans l'unité)
    auto key = [&](int i) {
        const Segment& s = segs[i];
        int h = s.unit.empty() ? -1 : unitHeader(s.unit);
        const Segment& top = h >= 0 ? segs[h] : s;
        long t = std::find(ts.begin(), ts.end(), top.task) - ts.begin();
        return std::make_tuple(t, top.order, h >= 0 ? s.order : -1);
    };
    std::stable_sort(v.begin(), v.end(), [&](int a, int b) { return key(a) < key(b); });
    return v;
}

std::string Project::taskOf(const Segment& s) const {
    if (s.unit.empty() || s.isUnit()) return s.task;
    int h = unitHeader(s.unit);
    return h >= 0 ? segs[h].task : std::string();
}

int Project::unitHeader(const std::string& unit) const {
    for (size_t i = 0; i < segs.size(); ++i) if (segs[i].isUnit() && iequals(segs[i].name, unit)) return (int)i;
    return -1;
}

int Project::unitEnd(int header) const {
    for (size_t i = header + 1; i < segs.size(); ++i) if (segs[i].isUnitEnd()) return (int)i;
    return (int)segs.size() - 1;
}

std::vector<int> Project::unitChildren(int header) const {
    std::vector<int> v;
    if (header < 0) return v;
    int e = unitEnd(header);
    for (int i = header + 1; i < e; ++i) v.push_back(i);
    return v;
}

std::vector<int> Project::unitSections(const std::string& unit) const {
    std::vector<int> v;
    for (size_t i = 0; i < segs.size(); ++i) if (segs[i].isSection() && !unit.empty() && iequals(segs[i].unit, unit)) v.push_back((int)i);
    std::stable_sort(v.begin(), v.end(), [&](int a, int b) { return segs[a].order < segs[b].order; });
    return v;
}

std::vector<int> Project::topItems(const std::string& task) const {
    std::vector<int> v;
    for (size_t i = 0; i < segs.size(); ++i) {
        const Segment& s = segs[i];
        if (((s.isSection() && s.unit.empty()) || s.isUnit()) && s.task == task) v.push_back((int)i);
    }
    std::stable_sort(v.begin(), v.end(), [&](int a, int b) { return segs[a].order < segs[b].order; });
    return v;
}

std::vector<int> Project::units() const {
    auto ts = tasks();
    std::vector<int> v;
    for (size_t i = 0; i < segs.size(); ++i) if (segs[i].isUnit()) v.push_back((int)i);
    std::stable_sort(v.begin(), v.end(), [&](int a, int b) {
        long ta = std::find(ts.begin(), ts.end(), segs[a].task) - ts.begin(), tb = std::find(ts.begin(), ts.end(), segs[b].task) - ts.begin();
        return ta != tb ? ta < tb : segs[a].order < segs[b].order;
    });
    return v;
}

std::vector<int> Project::ofTag(const std::string& tag) const {
    std::vector<int> v;
    for (size_t i = 0; i < segs.size(); ++i) if (segs[i].tag == tag) v.push_back((int)i);
    return v;
}

int Project::find(const std::string& tag, const std::string& name, const std::string& unit) const {
    for (size_t i = 0; i < segs.size(); ++i) {
        const Segment& s = segs[i];
        if (!(tag.empty() || s.tag == tag || (tag == "section" && s.isSection()))) continue;
        if (!iequals(s.name, name)) continue;
        if (s.isSection() && !iequals(s.unit, unit)) continue;
        return (int)i;
    }
    return -1;
}

std::vector<Module> Project::modules() const {
    std::vector<Module> out;
    for (auto& s : segs) {
        if (s.tag != "IOConf") continue;
        XNode root;
        XmlError e;
        if (!parseXml(s.raw, root, e)) return out;
        std::function<void(const XNode&, int, const std::string&)> walk = [&](const XNode& n, int depth, const std::string& bus) {
            std::string b = bus;
            if (n.name.find("bus") == 0 || n.name.find("Bus") != std::string::npos) if (auto* a = n.attr("name")) b = *a;
            if (auto* pi = n.child("partItem")) {
                Module m;
                if (auto* a = pi->attr("partNumber")) m.partNumber = *a;
                if (auto* a = pi->attr("family")) m.family = *a;
                if (auto* a = pi->attr("version")) m.version = *a;
                if (auto* ei = n.child("equipInfo")) if (auto* a = ei->attr("topoAddress")) m.topo = *a;
                m.bus = b;
                m.depth = depth;
                out.push_back(m);
            }
            for (auto& k : n.kids) if (!k.isText && k.name != "partItem" && k.name != "equipInfo") walk(k, depth + (n.child("partItem") ? 1 : 0), b);
        };
        walk(root, 0, "");
    }
    return out;
}

// ------------------------------------------------------------------ régénération

static std::string escST(const std::string& s) { return xmlEscapeText(s); }

static std::string fieldXml(const PField& f, int pin, const std::string& in, const std::string& eol) {
    std::vector<std::string> others;
    if (!f.raw.empty()) {
        XNode r;
        XmlError e;
        if (parseXml(f.raw, r, e))
            for (auto& k : r.kids) {
                if (k.isText || k.name == "comment" || k.name == "variableInit") continue;
                if (k.name == "attribute") { auto* an = k.attr("name"); if (an && *an == "PositionPin") continue; }
                others.push_back(f.raw.substr(k.start, k.end - k.start));
            }
    }
    std::string o = in + "<variables name=\"" + xmlEscapeAttr(f.name) + "\" typeName=\"" + xmlEscapeAttr(f.type) + "\">";
    std::string body, ci = in + "\t";
    if (!f.comment.empty()) body += ci + "<comment>" + xmlEscapeText(f.comment) + "</comment>" + eol;
    if (pin > 0) body += ci + "<attribute name=\"PositionPin\" value=\"" + std::to_string(pin) + "\"></attribute>" + eol;
    for (auto& oc : others) body += ci + oc + eol;
    if (!f.init.empty()) body += ci + "<variableInit value=\"" + xmlEscapeAttr(f.init) + "\"></variableInit>" + eol;
    if (body.empty()) return o + "</variables>";
    return o + eol + body + in + "</variables>";
}

static std::string fieldsBlock(const std::vector<PField>& fs, bool pins, const std::string& in, const std::string& eol) {
    std::string o;
    int pin = 0;
    for (auto& f : fs) {
        ++pin;
        if (!f.dirty && !f.raw.empty() && (!pins || f.pin == pin)) o += in + f.raw + eol;
        else o += fieldXml(f, pins ? pin : 0, in, eol) + eol;
    }
    return o;
}

void Project::regen(Segment& s) const {
    XNode root;
    XmlError e;
    if (!parseXml(s.raw, root, e)) return;
    struct Rep { size_t a, b; std::string t; };
    std::vector<Rep> reps;
    // codes ST
    std::vector<const XNode*> nodes;
    std::vector<std::string> names;
    collectST(root, s.name, nodes, names);
    for (size_t i = 0; i < nodes.size() && i < s.code.size(); ++i) {
        if (!s.code[i].dirty) continue;
        size_t a = s.raw.find('>', nodes[i]->start) + 1;
        size_t b = nodes[i]->end - std::strlen("</STSource>");
        if (s.raw.compare(b, 11, "</STSource>") != 0) b = a;   // balise auto-fermée improbable
        reps.push_back({a, b, escST(toEol(s.code[i].text, s.code[i].crlf || eol == "\r\n" ? "\r\n" : "\n"))});
    }
    // champs de DDT
    if (s.tag == "DDTSource" && s.structDirty) {
        const XNode* st = root.child("structure");
        std::string block = fieldsBlock(s.fields, false, ind(3), eol);
        if (st) {
            size_t a = s.raw.find('>', st->start) + 1;
            size_t b = st->end - std::strlen("</structure>");
            reps.push_back({a, b, eol + block + ind(2)});
        }
    }
    // variables d'une unité de programmation
    if (s.isVarGroup() && s.structDirty) {
        bool pins = s.tag.find("Parameters") != std::string::npos;
        size_t a = s.raw.find('>') + 1;
        size_t b = s.raw.rfind("</" + s.tag + ">");
        if (b != std::string::npos && b >= a) reps.push_back({a, b, eol + fieldsBlock(s.fields, pins, ind(3), eol) + ind(2)});
    }
    // paramètres de DFB
    if (s.tag == "FBSource") {
        for (int g = 0; g < G_COUNT; ++g) {
            if (!s.groupDirty[g]) continue;
            const XNode* grp = root.child(dfbGroupTag(g));
            bool pins = g <= G_INOUT;
            std::string block = fieldsBlock(s.params[g], pins, ind(3), eol);
            std::string tag = dfbGroupTag(g);
            if (grp) {
                size_t ls = lineStartOf(s.raw, grp->start), le = lineEndOf(s.raw, grp->end);
                if (s.params[g].empty()) reps.push_back({ls, le, ""});
                else reps.push_back({ls, le, ind(2) + "<" + tag + ">" + eol + block + ind(2) + "</" + tag + ">" + eol});
            } else if (!s.params[g].empty()) {
                // avant le groupe suivant présent, ou avant le 1er FBProgram
                size_t at = std::string::npos;
                for (int h = g + 1; h < G_COUNT && at == std::string::npos; ++h)
                    if (auto* n = root.child(dfbGroupTag(h))) at = lineStartOf(s.raw, n->start);
                if (at == std::string::npos) if (auto* n = root.child("FBProgram")) at = lineStartOf(s.raw, n->start);
                if (at == std::string::npos) at = lineStartOf(s.raw, s.raw.rfind("</FBSource>"));
                reps.push_back({at, at, ind(2) + "<" + tag + ">" + eol + block + ind(2) + "</" + tag + ">" + eol});
            }
        }
    }
    std::stable_sort(reps.begin(), reps.end(), [](const Rep& x, const Rep& y) { return x.a > y.a; });
    for (auto& r : reps) s.raw.replace(r.a, r.b - r.a, r.t);
    // l'état « propre » correspond désormais au texte : on relit
    Segment fresh;
    fresh.tag = s.tag;
    fresh.raw = s.raw;
    parseSegment(fresh);
    for (auto& c : fresh.code) c.crlf = c.crlf || eol == "\r\n";
    s.code = fresh.code;
    if (!fresh.name.empty() && s.isSection()) s.name = fresh.name;
    s.fields = fresh.fields;
    for (int g = 0; g < G_COUNT; ++g) { s.params[g] = fresh.params[g]; s.groupDirty[g] = false; }
    s.structDirty = false;
    s.dirty = true;
}

std::string Project::logicXml(const Segment& lc) const {
    std::string raw = lc.raw;
    XNode root;
    XmlError e;
    if (!parseXml(raw, root, e)) return raw;
    std::vector<const XNode*> tds;
    std::function<void(const XNode&)> walk = [&](const XNode& n) {
        for (auto& k : n.kids) {
            if (k.isText) continue;
            if (k.name == "taskDesc") tds.push_back(&k);
            else walk(k);
        }
    };
    walk(root);
    struct Rep { size_t a, b; std::string t; };
    std::vector<Rep> reps;
    for (auto* td : tds) {
        std::string task = td->attr("task") ? *td->attr("task") : "";
        std::map<std::string, std::string> oldLine;
        std::string indent;
        size_t first = std::string::npos;
        for (auto& k : td->kids) {
            if (k.isText || (k.name != "sectionDesc" && k.name != "programUnitDesc")) continue;
            size_t ls = lineStartOf(raw, k.start), le = lineEndOf(raw, k.end);
            if (first == std::string::npos) { first = ls; indent = raw.substr(ls, k.start - ls); }
            if (auto* n = k.attr("name")) oldLine[(k.name == "sectionDesc" ? "S:" : "U:") + toUpper(*n)] = raw.substr(k.start, k.end - k.start);
            reps.push_back({ls, le, ""});
        }
        size_t closeTag = td->end - std::strlen("</taskDesc>");
        size_t at = first;
        bool sameLine = false;
        if (at == std::string::npos) {
            at = lineStartOf(raw, closeTag);
            sameLine = at <= td->start;
            if (sameLine) at = closeTag;
            size_t tls = lineStartOf(raw, td->start);
            indent = raw.substr(tls, td->start - tls) + "\t";
        }
        std::string block;
        for (int i : topItems(task)) {
            const Segment& s = segs[i];
            if (s.isSection() && s.secType != "section") continue;
            const char* tg = s.isUnit() ? "programUnitDesc" : "sectionDesc";
            auto it = oldLine.find((s.isUnit() ? "U:" : "S:") + toUpper(s.name));
            std::string line;
            if (it != oldLine.end()) {
                line = it->second;
                setTagAttr(line, tg, "SectionOrder", std::to_string(s.order));
            } else {
                line = std::string("<") + tg + " name=\"" + xmlEscapeAttr(s.name) + "\" SectionOrder=\"" + std::to_string(s.order) + "\"></" + tg + ">";
            }
            block += indent + line + eol;
        }
        if (block.empty() && first == std::string::npos) continue;   // tâche vide, restée vide
        if (sameLine) {
            size_t tls = lineStartOf(raw, td->start);
            block = eol + block + raw.substr(tls, td->start - tls);
        }
        reps.push_back({at, at, block});
    }
    std::stable_sort(reps.begin(), reps.end(), [](const Rep& x, const Rep& y) { return x.a != y.a ? x.a > y.a : x.t.empty() > y.t.empty(); });
    for (auto& r : reps) raw.replace(r.a, r.b - r.a, r.t);
    return raw;
}

static int lastIndexOf(const std::vector<Segment>& segs, std::function<bool(const Segment&)> pred) {
    int r = -1;
    for (size_t i = 0; i < segs.size(); ++i) if (pred(segs[i])) r = (int)i;
    return r;
}

bool Project::inBox(const Segment& x, const std::string& task, const std::string& unit) const {
    if (!unit.empty()) return x.isSection() && iequals(x.unit, unit);
    return ((x.isSection() && x.unit.empty()) || x.isUnit()) && x.task == task;
}

int Project::blockEndPos() const {
    int r = lastIndexOf(segs, [](const Segment& x) { return (x.isSection() && x.unit.empty()) || x.isUnitEnd(); });
    if (r < 0) r = lastIndexOf(segs, [](const Segment& x) { return x.tag == "logicConf"; });
    return r + 1;
}

void Project::renumber() {
    auto ts = tasks();
    // l'ordre écrit dans <identProgram> est contrôlé même quand s.order est déjà juste
    // (un échange d'ordre par moveSection ne touche que s.order)
    auto setOrder = [&](Segment& s, int n) {
        s.order = n;
        if (!s.isSection()) return;
        std::string r = s.raw;
        setTagAttr(r, "identProgram", "SectionOrder", std::to_string(n));
        if (r != s.raw) { s.raw = std::move(r); s.dirty = true; }
    };
    for (auto& t : ts) {
        std::vector<Segment*> v;
        for (auto& s : segs) if (inBox(s, t, "") && (s.isUnit() || s.secType == "section")) v.push_back(&s);
        std::stable_sort(v.begin(), v.end(), [](const Segment* a, const Segment* b) { return a->order < b->order; });
        int n = 0;
        for (auto* s : v) setOrder(*s, ++n);
    }
    for (auto& h : segs) {
        if (!h.isUnit()) continue;
        std::vector<Segment*> v;
        for (auto& s : segs) if (inBox(s, "", h.name)) v.push_back(&s);
        std::stable_sort(v.begin(), v.end(), [](const Segment* a, const Segment* b) { return a->order < b->order; });
        int n = 0;
        for (auto* s : v) setOrder(*s, ++n);
    }
    // ordre physique = ordre d'exécution. Les blocs (section hors unité, ou unité entière) prennent
    // la place des blocs d'origine ; à l'intérieur d'une unité, les sections prennent la place des
    // sections. Le blanc qui précède reste à sa place.
    auto sortSlots = [&](std::vector<size_t> slots, auto less) {
        std::vector<Segment> v;
        for (size_t i : slots) v.push_back(segs[i]);
        std::stable_sort(v.begin(), v.end(), less);
        for (size_t k = 0; k < slots.size(); ++k) {
            std::string lead = segs[slots[k]].lead;
            segs[slots[k]] = v[k];
            segs[slots[k]].lead = lead;
        }
    };
    for (size_t i = 0; i < segs.size(); ++i) {
        if (!segs[i].isUnit()) continue;
        std::vector<size_t> slots;
        int e = unitEnd((int)i);
        for (int j = (int)i + 1; j < e; ++j) if (segs[j].isSection()) slots.push_back(j);
        sortSlots(slots, [](const Segment& a, const Segment& b) { return a.order < b.order; });
    }
    struct Blk { size_t a, b; };
    std::vector<Blk> blks;
    for (size_t i = 0; i < segs.size(); ++i) {
        if (segs[i].isSection() && segs[i].unit.empty()) blks.push_back({i, i + 1});
        else if (segs[i].isUnit()) { size_t e = unitEnd((int)i); blks.push_back({i, e + 1}); i = e; }
    }
    std::vector<Blk> sorted = blks;
    std::stable_sort(sorted.begin(), sorted.end(), [&](const Blk& x, const Blk& y) {
        const Segment& a = segs[x.a];
        const Segment& b = segs[y.a];
        long ta = std::find(ts.begin(), ts.end(), a.task) - ts.begin(), tb = std::find(ts.begin(), ts.end(), b.task) - ts.begin();
        return ta != tb ? ta < tb : a.order < b.order;
    });
    std::vector<Segment> out;
    out.reserve(segs.size());
    size_t k = 0;
    for (size_t i = 0; i < segs.size();) {
        if (k < blks.size() && i == blks[k].a) {
            const Blk& src = sorted[k];
            for (size_t j = src.a; j < src.b; ++j) {
                out.push_back(segs[j]);
                if (j == src.a) out.back().lead = segs[i].lead;
            }
            i = blks[k].b;
            ++k;
        } else out.push_back(segs[i++]);
    }
    segs = std::move(out);
    logicDirty = true;
}

// ------------------------------------------------------------------ sections

bool Project::nameTaken(const std::string& name, const std::string& unit) const {
    for (auto& s : segs) {
        if (!s.name.empty() && iequals(s.name, name)) {
            if (!s.isSection()) return true;                  // types, unités : nom global
            if (iequals(s.unit, unit)) return true;           // section : unique dans son unité (ou hors unité)
        }
        if (s.tag == "SFCProgram") {
            for (auto& c : s.code) if (iequals(c.name, name)) return true;
            if (s.raw.find("stepName=\"" + name + "\"") != std::string::npos) return true;
        }
    }
    return false;
}

int Project::addSection(const std::string& name, Lang lang, const std::string& task0, int afterSeg, const std::string& unit) {
    Segment s;
    s.unit = unit;
    const std::string task = unit.empty() ? task0 : std::string();
    const int d = depth(s);
    s.tag = "program";
    s.lead = eol + ind(d);
    s.name = name;
    s.task = task;
    s.secType = "section";
    s.lang = lang;
    std::string id = ind(d + 1) + "<identProgram name=\"" + xmlEscapeAttr(name) + "\" type=\"section\"" + (unit.empty() ? " task=\"" + xmlEscapeAttr(task) + "\"" : std::string()) + " SectionOrder=\"1\"></identProgram>" + eol;
    if (lang == Lang::SFC) {
        s.tag = "SFCProgram";
        std::string st = uniqueName(name + "_INIT", unit), tr = uniqueName(st + "_T", unit);
        s.raw = "<SFCProgram areaNum=\"0\" operatorCtrl=\"0\">" + eol + id + ind(d + 1) + "<chartSource name=\"Chart\">" + eol + ind(d + 2) + "<networkSFC>" + eol +
                ind(d + 2) + "</networkSFC>" + eol + ind(d + 1) + "</chartSource>" + eol + ind(d) + "</SFCProgram>";
        SfcChart c;
        SfcStep a;
        a.name = st;
        a.initial = true;
        c.steps.push_back(a);
        SfcTrans t;
        t.name = tr;
        c.trans.push_back(t);
        c.jump = st;
        std::string net = sfcNetworkXml(c, eol, d + 2);
        size_t p0 = s.raw.find(ind(d + 2) + "<networkSFC>"), p1 = s.raw.find("</networkSFC>") + std::strlen("</networkSFC>");
        s.raw.replace(p0, p1 - p0, net);
        size_t cl = s.raw.rfind(ind(d) + "</SFCProgram>");
        s.raw.insert(cl, ind(d + 1) + "<transitionSource name=\"" + tr + "\">" + eol + ind(d + 2) + "<STSource>" +
                             escST(toEol("(* Condition pour quitter l'étape " + st + " *)\nFALSE\n", eol)) + "</STSource>" + eol + ind(d + 1) +
                             "</transitionSource>" + eol);
        parseSegment(s);
        s.name = name;
        s.task = task;
        s.unit = unit;
    } else if (lang == Lang::LD) {
        s.raw = "<program>" + eol + id + ind(d + 1) + "<LDSource nbColumns=\"11\">" + eol + ind(d + 2) + "<networkLD>" + eol + ind(d + 3) + "<typeLine>" + eol + ind(d + 4) +
                "<emptyLine nbRows=\"1\"></emptyLine>" + eol + ind(d + 3) + "</typeLine>" + eol + ind(d + 2) + "</networkLD>" + eol + ind(d + 1) + "</LDSource>" + eol + ind(d) + "</program>";
    } else {
        s.lang = Lang::ST;
        s.raw = "<program>" + eol + id + ind(d + 1) + "<STSource>(* " + name + " *)" + eol + "</STSource>" + eol + ind(d) + "</program>";
        CodeBlock b;
        b.name = name;
        b.text = "(* " + name + " *)\n";
        b.crlf = eol == "\r\n";
        s.code.push_back(b);
    }
    s.dirty = true;
    // ordre : juste après afterSeg (même tâche / même unité), sinon à la fin
    long ord = 1000000;
    if (afterSeg >= 0 && afterSeg < (int)segs.size() && inBox(segs[afterSeg], task, unit)) ord = segs[afterSeg].order * 2L + 1;
    for (auto& x : segs) if (inBox(x, task, unit)) x.order *= 2;
    s.order = (int)ord;
    int pos;
    if (!unit.empty()) {
        int h = unitHeader(unit);
        pos = h < 0 ? (int)segs.size() : unitEnd(h);
    } else pos = blockEndPos();
    segs.insert(segs.begin() + pos, s);
    renumber();
    return find("section", name, unit);
}

int Project::duplicateSection(int seg, const std::string& newName, std::string& err) {
    const Segment& o = segs[seg];
    if (o.lang == Lang::SFC) { err = "un SFC ne peut pas être dupliqué tel quel : ses étapes, actions et transitions ont des noms uniques dans tout le projet"; return -1; }
    if (!validIdent(newName)) { err = "nom invalide : lettres, chiffres et _ ; 32 caractères au plus ; pas de chiffre au début"; return -1; }
    if (nameTaken(newName, o.unit)) { err = "le nom " + newName + " est déjà utilisé"; return -1; }
    Segment s = o;
    s.name = newName;
    setTagAttr(s.raw, "identProgram", "name", newName);
    for (auto& c : s.code) c.name = newName;
    s.order = o.order;
    s.dirty = true;
    std::string task = o.task, unit = o.unit;
    int ord = o.order;
    for (auto& x : segs) if (inBox(x, task, unit)) x.order *= 2;
    s.order = ord * 2 + 1;
    segs.insert(segs.begin() + seg + 1, s);
    renumber();
    return find("section", newName, unit);
}

void Project::deleteSegment(int seg) {
    bool sec = segs[seg].isSection() || segs[seg].isUnit();
    int last = segs[seg].isUnit() ? unitEnd(seg) : seg;
    segs.erase(segs.begin() + seg, segs.begin() + last + 1);
    if (sec) renumber();
}

bool Project::renameSection(int seg, const std::string& newName, std::string& err) {
    if (!validIdent(newName)) { err = "nom invalide : lettres, chiffres et _ ; 32 caractères au plus ; pas de chiffre au début"; return false; }
    if (segs[seg].isUnit()) return renameUnit(seg, newName, err);
    if (!iequals(newName, segs[seg].name) && nameTaken(newName, segs[seg].unit)) { err = "le nom " + newName + " est déjà utilisé"; return false; }
    Segment& s = segs[seg];
    s.name = newName;
    setTagAttr(s.raw, "identProgram", "name", newName);
    if (s.tag == "program") for (auto& c : s.code) c.name = newName;
    s.dirty = true;
    logicDirty = true;
    return true;
}

void Project::moveSection(int seg, int delta) {
    const Segment& s = segs[seg];
    if (!s.isSection() && !s.isUnit()) return;
    std::string unit = s.isUnit() ? std::string() : s.unit;
    auto v = unit.empty() ? topItems(s.task) : unitSections(unit);
    auto it = std::find(v.begin(), v.end(), seg);
    if (it == v.end()) return;
    int k = (int)(it - v.begin()), j = k + delta;
    if (j < 0 || j >= (int)v.size()) return;
    std::swap(segs[v[k]].order, segs[v[j]].order);
    renumber();
}

int Project::addUnit(const std::string& name, const std::string& task, int afterSeg) {
    long ord = 1000000;
    if (afterSeg >= 0 && afterSeg < (int)segs.size()) {
        int a = afterSeg;
        if (!segs[a].unit.empty() && !segs[a].isUnit()) a = unitHeader(segs[a].unit);
        if (a >= 0 && inBox(segs[a], task, "")) ord = segs[a].order * 2L + 1;
    }
    for (auto& x : segs) if (inBox(x, task, "")) x.order *= 2;
    Segment h;
    h.tag = "programUnit";
    h.lead = eol + ind(1);
    h.raw = "<programUnit name=\"" + xmlEscapeAttr(name) + "\">";
    h.name = h.unit = name;
    h.task = task;
    h.order = (int)ord;
    h.dirty = true;
    Segment e;
    e.tag = "programUnitEnd";
    e.lead = eol + ind(1);
    e.raw = "</programUnit>";
    e.unit = name;
    int pos = blockEndPos();
    segs.insert(segs.begin() + pos, e);
    segs.insert(segs.begin() + pos, h);
    addSection("Principal", Lang::ST, task, -1, name);
    return unitHeader(name);
}

bool Project::renameUnit(int header, const std::string& newName, std::string& err) {
    if (!validIdent(newName)) { err = "nom invalide : lettres, chiffres et _ ; 32 caractères au plus ; pas de chiffre au début"; return false; }
    Segment& h = segs[header];
    if (!iequals(newName, h.name) && nameTaken(newName)) { err = "le nom " + newName + " est déjà utilisé"; return false; }
    std::string old = h.name;
    int e = unitEnd(header);
    for (int i = header; i <= e; ++i) segs[i].unit = newName;
    h.name = newName;
    setTagAttr(h.raw, "programUnit", "name", newName);
    h.dirty = true;
    logicDirty = true;
    return true;
}

int Project::unitVars(const std::string& unit, const std::string& tag, bool create) {
    int h = unitHeader(unit);
    if (h < 0) return -1;
    for (int i : unitChildren(h)) if (segs[i].tag == tag) return i;
    if (!create) return -1;
    // ordre de Control Expert : paramètres, publiques, privées, sections
    static const char* order[] = {"inputParameters", "inOutParameters", "outputParameters", "publicLocalVariables", "privateLocalVariables"};
    int rank = 0;
    for (int r = 0; r < 5; ++r) if (tag == order[r]) rank = r;
    int pos = h + 1;
    for (int i : unitChildren(h)) {
        int ri = -1;
        for (int r = 0; r < 5; ++r) if (segs[i].tag == order[r]) ri = r;
        if (ri >= 0 && ri < rank) pos = i + 1;
    }
    Segment s;
    s.tag = tag;
    s.unit = segs[h].name;
    s.lead = eol + ind(2);
    s.raw = "<" + tag + ">" + eol + ind(2) + "</" + tag + ">";
    s.dirty = true;
    segs.insert(segs.begin() + pos, s);
    return pos;
}

// partie intérieure d'un groupe de variables : [a, b) dans raw (vide pour une balise auto-fermée)
static bool groupInner(const Segment& s, size_t& a, size_t& b) {
    a = s.raw.find('>');
    if (a == std::string::npos) return false;
    if (a > 0 && s.raw[a - 1] == '/') { b = a = std::string::npos; return true; }
    ++a;
    b = s.raw.rfind("</" + s.tag + ">");
    return b != std::string::npos && b >= a;
}

bool Project::varGroupDoc(int seg, Document& d, std::string& err) const {
    if (seg < 0 || seg >= (int)segs.size() || !segs[seg].isVarGroup()) { err = "pas un groupe de variables"; return false; }
    const Segment& s = segs[seg];
    size_t a, b;
    if (!groupInner(s, a, b)) { err = "groupe de variables illisible"; return false; }
    std::string inner = a == std::string::npos ? eol + ind(2) : s.raw.substr(a, b - a);
    std::string text = "<VariablesExchangeFile>" + eol + "<dataBlock>" + inner + "</dataBlock>" + eol + "</VariablesExchangeFile>" + eol;
    d = Document();
    if (!Document::load(text, d, err)) return false;
    d.eol = eol;
    if (d.vars.empty()) d.indent = ind(3);
    syncTypes(d);
    return true;
}

bool Project::setVarGroupDoc(int seg, const Document& d) {
    if (seg < 0 || seg >= (int)segs.size() || !segs[seg].isVarGroup()) return false;
    Segment& s = segs[seg];
    std::string t = d.save();
    size_t ta = t.find("<dataBlock>"), tb = t.rfind("</dataBlock>");
    if (ta == std::string::npos || tb == std::string::npos) return false;
    ta += 11;
    std::string inner = t.substr(ta, tb - ta);
    size_t a, b;
    if (!groupInner(s, a, b)) return false;
    std::string nraw = a == std::string::npos ? "<" + s.tag + ">" + inner + "</" + s.tag + ">" : s.raw.substr(0, a) + inner + s.raw.substr(b);
    if (nraw == s.raw) return false;
    Segment n;
    n.tag = s.tag;
    n.raw = nraw;
    parseSegment(n);
    s.raw = nraw;
    s.fields = n.fields;
    s.structDirty = false;
    s.dirty = true;
    return true;
}

void Project::setCode(int seg, int block, const std::string& text) {
    Segment& s = segs[seg];
    if (block < 0 || block >= (int)s.code.size() || s.code[block].text == text) return;
    s.code[block].text = text;
    s.code[block].dirty = true;
    regen(s);
}

std::string Project::uniqueName(const std::string& base, const std::string& unit) const {
    std::string b = base.substr(0, 32);
    if (!nameTaken(b, unit)) return b;
    for (int n = 2;; ++n) {
        std::string suf = "_" + std::to_string(n);
        std::string c = b.substr(0, 32 - suf.size()) + suf;
        if (!nameTaken(c, unit)) return c;
    }
}

bool Project::setSfc(int seg, const SfcChart& c, std::string& err) {
    if (seg < 0 || seg >= (int)segs.size() || segs[seg].tag != "SFCProgram") { err = "pas une section SFC"; return false; }
    Segment& s = segs[seg];
    XNode root;
    XmlError e;
    if (!parseXml(s.raw, root, e)) { err = e.message; return false; }
    const XNode* cs = root.child("chartSource");
    const XNode* net = cs ? cs->child("networkSFC") : nullptr;
    if (!net) { err = "graphe introuvable"; return false; }
    // sections existantes (texte d'origine, ligne entière)
    struct Src { std::string name, raw; bool action; };
    std::vector<Src> srcs;
    size_t a0 = std::string::npos, a1 = 0;
    for (auto& k : root.kids) {
        if (k.isText) continue;
        bool act = k.name == "actionSource", tra = k.name == "transitionSource";
        if (!act && !tra) {
            if (a0 != std::string::npos && k.start > a0) { err = "élément <" + k.name + "> au milieu des sections d'actions"; return false; }
            continue;
        }
        size_t ls = lineStartOf(s.raw, k.start), le = lineEndOf(s.raw, k.end);
        if (a0 == std::string::npos) a0 = ls;
        a1 = le;
        srcs.push_back({k.attr("name") ? *k.attr("name") : "", s.raw.substr(ls, le - ls), act});
    }
    auto codeOf = [&](const std::string& n) -> const CodeBlock* {
        for (auto& b : s.code) if (iequals(b.name, n)) return &b;
        return nullptr;
    };
    auto block = [&](const std::string& tag, const std::string& n, const std::string& text) {
        const int d = depth(s);
        return ind(d + 1) + "<" + tag + " name=\"" + xmlEscapeAttr(n) + "\">" + eol + ind(d + 2) + "<STSource>" + escST(toEol(text, eol)) + "</STSource>" + eol +
               ind(d + 1) + "</" + tag + ">" + eol;
    };
    std::vector<std::string> acts, trs;
    for (auto& st : c.steps) for (auto& a : st.actions) if (std::find(acts.begin(), acts.end(), a.name) == acts.end()) acts.push_back(a.name);
    for (auto& t : c.trans) trs.push_back(t.name);
    std::string out;
    for (int pass = 0; pass < 2; ++pass) {
        bool act = pass == 0;
        const auto& want = act ? acts : trs;
        std::vector<std::string> done;
        for (auto& x : srcs)
            if (x.action == act && std::find(want.begin(), want.end(), x.name) != want.end()) { out += x.raw; done.push_back(x.name); }
        for (auto& n : want) {
            if (std::find(done.begin(), done.end(), n) != done.end()) continue;
            const CodeBlock* cb = codeOf(n);
            std::string text = cb ? cb->text : act ? "(* Action " + n + " *)\n" : "(* Condition " + n + " *)\nFALSE\n";
            out += block(act ? "actionSource" : "transitionSource", n, text);
            done.push_back(n);
        }
    }
    if (a0 == std::string::npos) {
        a0 = a1 = lineStartOf(s.raw, s.raw.rfind("</SFCProgram>"));
    }
    s.raw.replace(a0, a1 - a0, out);
    size_t ls = lineStartOf(s.raw, net->start);
    int base = 0;
    while (ls + base < net->start && s.raw[ls + base] == '\t') ++base;
    s.raw.replace(ls, net->end - ls, sfcNetworkXml(c, eol, base));
    Segment fresh;
    fresh.tag = s.tag;
    fresh.raw = s.raw;
    parseSegment(fresh);
    for (auto& b : fresh.code) b.crlf = b.crlf || eol == "\r\n";
    s.code = fresh.code;
    s.dirty = true;
    return true;
}

bool Project::setLd(int seg, const LdGrid& g) {
    if (seg < 0 || seg >= (int)segs.size()) return false;
    Segment& s = segs[seg];
    XNode root;
    XmlError e;
    if (!parseXml(s.raw, root, e)) return false;
    const XNode* src = root.child("LDSource");
    const XNode* net = src ? src->child("networkLD") : nullptr;
    std::string ne;
    if (net) {
        size_t ls = lineStartOf(s.raw, net->start);
        int base = 0;
        while (ls + base < net->start && s.raw[ls + base] == '\t') ++base;
        ne = ldNetworkXml(g, eol, base);
        s.raw.replace(ls, net->end - ls, ne);
    } else if (src) {
        size_t close = s.raw.rfind("</LDSource>");
        if (close == std::string::npos) return false;
        size_t ls = lineStartOf(s.raw, close);
        ne = ldNetworkXml(g, eol, depth(s) + 2) + eol;
        s.raw.insert(ls, ne);
    } else return false;
    s.dirty = true;
    return true;
}


// ------------------------------------------------------------------ substitution

static bool idc(char c) { return std::isalnum((unsigned char)c) || c == '_'; }

static std::string substImpl(const std::string& t, const Subst& sb, bool xmlText) {
    std::vector<size_t> ord;
    for (size_t k = 0; k < sb.from.size() && k < sb.to.size(); ++k) if (!sb.from[k].empty()) ord.push_back(k);
    std::stable_sort(ord.begin(), ord.end(), [&](size_t a, size_t b) { return sb.from[a].size() > sb.from[b].size(); });
    if (ord.empty()) return t;
    std::string o;
    o.reserve(t.size());
    for (size_t i = 0; i < t.size();) {
        if (xmlText && t[i] == '&') {           // entité : recopiée telle quelle
            size_t e = t.find(';', i);
            if (e != std::string::npos && e - i < 10) { o.append(t, i, e + 1 - i); i = e + 1; continue; }
        }
        bool done = false;
        for (size_t k : ord) {
            const std::string& f = sb.from[k];
            if (i + f.size() > t.size()) continue;
            bool eq = true;
            for (size_t j = 0; j < f.size() && eq; ++j) eq = std::toupper((unsigned char)t[i + j]) == std::toupper((unsigned char)f[j]);
            if (!eq) continue;
            if (sb.wholeWord && ((i > 0 && idc(t[i - 1])) || (i + f.size() < t.size() && idc(t[i + f.size()])))) continue;
            o += sb.to[k];
            i += f.size();
            done = true;
            break;
        }
        if (!done) o += t[i++];
    }
    return o;
}

std::string rawReplace(const std::string& t, const std::vector<RawRepl>& rr, std::string* err) {
    std::string o = t;
    for (auto& r : rr) {
        if (r.find.empty()) continue;
        if (r.regex) {
            try {
                o = std::regex_replace(o, std::regex(r.find), r.to);
            } catch (const std::regex_error&) {
                if (err && err->empty()) *err = "expression régulière invalide : " + r.find;
            }
            continue;
        }
        std::string n;
        n.reserve(o.size());
        size_t i = 0;
        for (size_t f; (f = o.find(r.find, i)) != std::string::npos; i = f + r.find.size()) n.append(o, i, f - i).append(r.to);
        n.append(o, i, std::string::npos);
        o.swap(n);
    }
    return o;
}

bool copyInList(const std::string& spec, long n, std::string* err) {
    bool any = false, in = false;
    size_t i = 0;
    while (i <= spec.size()) {
        size_t e = spec.find_first_of(",;", i);
        if (e == std::string::npos) e = spec.size();
        std::string p = spec.substr(i, e - i);
        p.erase(std::remove_if(p.begin(), p.end(), [](unsigned char c) { return std::isspace(c); }), p.end());
        i = e + 1;
        if (p.empty()) continue;
        any = true;
        size_t d = p.find('-', 1);
        char* end = nullptr;
        long a = std::strtol(p.c_str(), &end, 10), b = a;
        bool ok = end && end != p.c_str() && (d == std::string::npos ? *end == 0 : end == p.c_str() + d);
        if (ok && d != std::string::npos) {
            const char* q = p.c_str() + d + 1;
            b = std::strtol(q, &end, 10);
            ok = end != q && *end == 0;
        }
        if (!ok) { if (err && err->empty()) *err = "liste de copies invalide : " + p + " (ex. 1,3-5)"; continue; }
        if (n >= std::min(a, b) && n <= std::max(a, b)) in = true;
    }
    return !any || in;
}

std::string substText(const std::string& t, const Subst& s) {
    std::string o = substImpl(s.index.empty() ? t : shiftIndices(t, s.index, s.n, s.units, s.warn, s.params), s, false);
    return s.raw.empty() ? o : rawReplace(o, s.raw);
}

std::string substXml(const std::string& x, const Subst& sb) {
    std::string o;
    o.reserve(x.size());
    size_t i = 0;
    while (i < x.size()) {
        if (x[i] != '<') {
            size_t e = x.find('<', i);
            if (e == std::string::npos) e = x.size();
            std::string chunk = x.substr(i, e - i);
            if (!sb.index.empty()) chunk = shiftIndices(chunk, sb.index, sb.n, sb.units, sb.warn, sb.params);
            o += sb.raw.empty() ? substImpl(chunk, sb, true) : rawReplace(substImpl(chunk, sb, true), sb.raw);
            i = e;
            continue;
        }
        size_t e = i;
        char q = 0;
        for (; e < x.size(); ++e) {
            char c = x[e];
            if (q) { if (c == q) q = 0; }
            else if (c == '"' || c == '\'') q = c;
            else if (c == '>') break;
        }
        // dans la balise : seules les valeurs d'attributs changent
        for (size_t j = i; j <= e && j < x.size();) {
            char c = x[j];
            if (c == '"' || c == '\'') {
                size_t z = x.find(c, j + 1);
                if (z == std::string::npos || z > e) z = e;
                o += c;
                std::string val = x.substr(j + 1, z - j - 1);
                if (!sb.index.empty()) val = shiftIndices(val, sb.index, sb.n, sb.units, sb.warn, sb.params);
                o += sb.raw.empty() ? substImpl(val, sb, true) : rawReplace(substImpl(val, sb, true), sb.raw);
                if (z < x.size()) o += x[z];
                j = z + 1;
                continue;
            }
            o += c;
            ++j;
        }
        i = e + 1;
    }
    return o;
}

std::string seriesNext(const std::string& v, int step) {
    if (v.empty()) return v;
    size_t n = v.size();
    // lettre finale seule après un chiffre ou « _ » : E64A → E64B
    if (std::isalpha((unsigned char)v[n - 1]) && n >= 2 && (std::isdigit((unsigned char)v[n - 2]) || v[n - 2] == '_')) {
        char base = std::isupper((unsigned char)v[n - 1]) ? 'A' : 'a';
        int k = v[n - 1] - base + step;
        if (k >= 0 && k < 26) return v.substr(0, n - 1) + (char)(base + k);
    }
    size_t e = v.find_last_of("0123456789");
    if (e == std::string::npos) return v;
    size_t b = e;
    while (b > 0 && std::isdigit((unsigned char)v[b - 1])) --b;
    std::string num = v.substr(b, e + 1 - b);
    long long x = std::atoll(num.c_str()) + step;
    if (x < 0) x = 0;
    std::string r = std::to_string(x);
    if (r.size() < num.size()) r = std::string(num.size() - r.size(), '0') + r;
    return v.substr(0, b) + r + v.substr(e + 1);
}

std::vector<std::string> proposeFragments(const std::string& text, size_t max) {
    // morceaux d'identifiants (séparés par _ ou .) qui contiennent un chiffre : MESD6, E64A, ANT01…
    std::map<std::string, int> cnt;
    std::map<std::string, std::string> spelled;
    size_t i = 0;
    bool inComment = false;
    while (i < text.size()) {
        if (!inComment && text.compare(i, 2, "(*") == 0) { inComment = true; i += 2; continue; }
        if (inComment) { if (text.compare(i, 2, "*)") == 0) { inComment = false; i += 2; } else ++i; continue; }
        if (!std::isalpha((unsigned char)text[i])) {
            if (std::isdigit((unsigned char)text[i])) while (i < text.size() && idc(text[i])) ++i;   // nombre
            else ++i;
            continue;
        }
        size_t s0 = i;
        while (i < text.size() && idc(text[i])) ++i;
        std::string id = text.substr(s0, i - s0);
        size_t a = 0;
        while (a <= id.size()) {
            size_t b = id.find('_', a);
            if (b == std::string::npos) b = id.size();
            std::string part = id.substr(a, b - a);
            bool dig = part.find_first_of("0123456789") != std::string::npos, alpha = part.find_first_not_of("0123456789") != std::string::npos;
            if (part.size() >= 2 && dig && alpha) { cnt[toUpper(part)]++; spelled.emplace(toUpper(part), part); }
            a = b + 1;
        }
    }
    std::vector<std::pair<std::string, int>> v(cnt.begin(), cnt.end());
    std::stable_sort(v.begin(), v.end(), [](const auto& x, const auto& y) { return x.second > y.second; });
    std::vector<std::string> r;
    for (auto& [k, n] : v) { if (r.size() >= max) break; r.push_back(spelled[k]); }
    return r;
}

std::string insertLines(const std::string& text, int line, const std::string& add) {
    std::string a = add;
    if (!a.empty() && a.back() != '\n') a += '\n';
    size_t at = 0;
    for (int l = 0; l < line && at != std::string::npos; ++l) {
        at = text.find('\n', at);
        if (at != std::string::npos) ++at;
    }
    if (line <= 0) at = 0;
    if (at == std::string::npos || at >= text.size()) {
        std::string t = text;
        if (!t.empty() && t.back() != '\n') t += '\n';
        return t + a;
    }
    return text.substr(0, at) + a + text.substr(at);
}

std::string insertLinesAt(const std::string& text, std::vector<std::pair<int, std::string>> ins) {
    std::vector<size_t> starts;
    if (!text.empty()) starts.push_back(0);
    for (size_t i = 0; i + 1 < text.size(); ++i) if (text[i] == '\n') starts.push_back(i + 1);
    int n = (int)starts.size();
    for (auto& x : ins) x.first = std::clamp(x.first, 0, n);
    // à ligne égale, l'ordre de la liste est gardé
    std::stable_sort(ins.begin(), ins.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::string out;
    out.reserve(text.size());
    size_t pos = 0;
    for (auto& [line, add] : ins) {
        if (add.empty()) continue;
        size_t at = line >= n ? text.size() : starts[line];
        out.append(text, pos, at - pos);
        pos = at;
        if (!out.empty() && out.back() != '\n') out += '\n';
        out += add;
        if (out.back() != '\n') out += '\n';
    }
    out.append(text, pos, std::string::npos);
    return out;
}

int Project::moveSectionTo(int seg, const std::string& unit, std::string& err) {
    if (seg < 0 || seg >= (int)segs.size() || !segs[seg].isSection()) { err = "pas une section"; return -1; }
    if (iequals(segs[seg].unit, unit)) return seg;
    if (!unit.empty() && unitHeader(unit) < 0) { err = "unité inconnue : " + unit; return -1; }
    Segment s = segs[seg];
    if (nameTaken(s.name, unit) && find("section", s.name, unit) >= 0) {
        err = "une section " + s.name + " existe déjà " + (unit.empty() ? std::string("hors unité") : "dans " + unit);
        return -1;
    }
    std::string task = unit.empty() ? taskOf(s) : std::string();
    if (unit.empty() && task.empty()) task = tasks()[0];
    segs.erase(segs.begin() + seg);
    if (unit.empty()) setTagAttr(s.raw, "identProgram", "task", task);
    else {
        static const std::regex taskAttr("(<identProgram\\b[^>]*?) task=\"[^\"]*\"");
        s.raw = std::regex_replace(s.raw, taskAttr, "$1", std::regex_constants::format_first_only);
    }
    s.unit = unit;
    s.task = task;
    s.lead = eol + ind(depth(s));
    s.order = 1000000;
    s.dirty = true;
    int pos = unit.empty() ? blockEndPos() : unitEnd(unitHeader(unit));
    segs.insert(segs.begin() + pos, s);
    renumber();
    logicDirty = true;
    return find("section", s.name, unit);
}

int Project::copySectionSubst(int seg, const std::string& newName, const std::string& unit, const std::string& task0, int afterSeg, const Subst& sb, std::string& err) {
    if (seg < 0 || seg >= (int)segs.size() || !segs[seg].isSection()) { err = "pas une section"; return -1; }
    if (!validIdent(newName)) { err = "nom invalide : " + newName; return -1; }
    if (!unit.empty() && unitHeader(unit) < 0) { err = "unité inconnue : " + unit; return -1; }
    if (nameTaken(newName, unit)) { err = "le nom " + newName + " est déjà utilisé" + (unit.empty() ? std::string() : " dans l'unité " + unit); return -1; }
    const std::string task = unit.empty() ? task0 : std::string();
    Segment s;
    s.tag = segs[seg].tag;
    s.raw = substXml(segs[seg].raw, sb);
    setTagAttr(s.raw, "identProgram", "name", newName);
    if (unit.empty()) setTagAttr(s.raw, "identProgram", "task", task);
    else {
        static const std::regex taskAttr("(<identProgram\\b[^>]*?) task=\"[^\"]*\"");
        s.raw = std::regex_replace(s.raw, taskAttr, "$1", std::regex_constants::format_first_only);
    }
    parseSegment(s);
    s.name = newName;
    s.unit = unit;
    s.task = task;
    s.lead = eol + ind(depth(s));
    s.dirty = true;
    for (auto& c : s.code) c.crlf = c.crlf || eol == "\r\n";
    if (s.tag == "SFCProgram") {
        // étapes, actions et transitions : noms uniques
        std::set<std::string> names;
        static const std::regex re("(?:stepName|actionSource name|transitionSource name)=\"([^\"]+)\"");
        for (std::sregex_iterator it(s.raw.begin(), s.raw.end(), re), end; it != end; ++it) names.insert((*it)[1]);
        for (auto& n : names)
            if (nameTaken(n, unit)) { err = "le Grafcet copié réutilise le nom " + n + " (étape, action ou transition) : ajoutez une substitution qui le change"; return -1; }
    }
    long ord = 1000000;
    if (afterSeg >= 0 && afterSeg < (int)segs.size() && inBox(segs[afterSeg], task, unit)) ord = segs[afterSeg].order * 2L + 1;
    for (auto& x : segs) if (inBox(x, task, unit)) x.order *= 2;
    s.order = (int)ord;
    int pos;
    if (!unit.empty()) pos = unitEnd(unitHeader(unit));
    else pos = blockEndPos();
    segs.insert(segs.begin() + pos, s);
    renumber();
    return find("section", newName, unit);
}

// ------------------------------------------------------------------ DDT / DFB

static int typeInsertPos(const std::vector<Segment>& segs) {
    int db = lastIndexOf(segs, [](const Segment& x) { return x.tag == "dataBlock"; });
    return db < 0 ? (int)segs.size() : db;
}

int Project::addDdt(const std::string& name) {
    Segment s;
    s.tag = "DDTSource";
    s.lead = eol + ind(1);
    s.name = name;
    s.raw = "<DDTSource DDTName=\"" + xmlEscapeAttr(name) + "\" version=\"0.01\" dateTime=\"" + nowDt("dt#") + "\">" + eol + ind(2) + "<structure>" + eol + ind(2) + "</structure>" + eol + ind(1) + "</DDTSource>";
    PField f;
    f.name = "CHAMP1";
    f.type = "INT";
    f.dirty = true;
    s.fields.push_back(f);
    s.structDirty = true;
    int pos = typeInsertPos(segs);
    segs.insert(segs.begin() + pos, s);
    regen(segs[pos]);
    return pos;
}

int Project::addDfb(const std::string& name) {
    Segment s;
    s.tag = "FBSource";
    s.lead = eol + ind(1);
    s.name = name;
    s.raw = "<FBSource nameOfFBType=\"" + xmlEscapeAttr(name) + "\" version=\"0.01\" dateTime=\"" + nowDt("dt#") + "\">" + eol + ind(2) + "<FBProgram name=\"Main\">" + eol + ind(3) +
            "<STSource></STSource>" + eol + ind(2) + "</FBProgram>" + eol + ind(1) + "</FBSource>";
    PField in, out;
    in.name = "I_ENTREE"; in.type = "BOOL"; in.dirty = true;
    out.name = "Q_SORTIE"; out.type = "BOOL"; out.dirty = true;
    s.params[G_IN].push_back(in);
    s.params[G_OUT].push_back(out);
    s.groupDirty[G_IN] = s.groupDirty[G_OUT] = true;
    CodeBlock b;
    b.name = "Main";
    b.text = "(* " + name + " *)\nQ_SORTIE := I_ENTREE;\n";
    b.dirty = true;
    b.crlf = eol == "\r\n";
    s.code.push_back(b);
    int pos = typeInsertPos(segs);
    segs.insert(segs.begin() + pos, s);
    regen(segs[pos]);
    return pos;
}

static bool replaceTypeWord(std::string& t, const std::string& from, const std::string& to) {
    std::regex re("\\b" + from + "\\b", std::regex::icase);
    std::string r = std::regex_replace(t, re, to);
    if (r == t) return false;
    t = r;
    return true;
}

bool Project::renameType(int seg, const std::string& newName, std::string& err) {
    if (!validIdent(newName)) { err = "nom invalide : lettres, chiffres et _ ; 32 caractères au plus ; pas de chiffre au début"; return false; }
    Segment& s = segs[seg];
    if (!iequals(newName, s.name) && nameTaken(newName)) { err = "le nom " + newName + " est déjà utilisé"; return false; }
    std::string old = s.name;
    s.name = newName;
    setTagAttr(s.raw, s.tag, s.tag == "DDTSource" ? "DDTName" : "nameOfFBType", newName);
    s.dirty = true;
    for (auto& o : segs) {
        bool ch = false;
        for (auto& f : o.fields) if (replaceTypeWord(f.type, old, newName)) { f.dirty = true; ch = true; o.structDirty = true; }
        for (int g = 0; g < G_COUNT; ++g)
            for (auto& f : o.params[g]) if (replaceTypeWord(f.type, old, newName)) { f.dirty = true; ch = true; o.groupDirty[g] = true; }
        if (ch) regen(o);
    }
    return true;
}

void Project::touchFields(int seg) {
    Segment& s = segs[seg];
    if (s.tag == "DDTSource" || s.isVarGroup()) s.structDirty = true;
    regen(s);
}

int Project::importTypes(const std::string& text0, bool replace, std::vector<std::string>& added, std::string& err) {
    std::string text = text0;
    if (text.size() > 4 && text.compare(0, 4, "PK\x03\x04") == 0) {
        std::vector<ZipEntry> z;
        if (!unzipAll(text, z, err)) return -1;
        text.clear();
        for (auto& e : z) if (e.data.find("<DDTSource") != std::string::npos || e.data.find("<FBSource") != std::string::npos) { text = e.data; break; }
    }
    XNode root;
    XmlError xe;
    if (!parseXml(text, root, xe)) { err = "XML invalide ligne " + std::to_string(xe.line) + " : " + xe.message; return -1; }
    int n = 0;
    for (auto& k : root.kids) {
        if (k.isText || (k.name != "DDTSource" && k.name != "FBSource")) continue;
        Segment s;
        s.tag = k.name;
        s.lead = eol + ind(1);
        s.raw = toEol(text.substr(k.start, k.end - k.start), eol);
        parseSegment(s);
        s.dirty = true;
        int ex = find("", s.name);
        if (ex >= 0) {
            if (segs[ex].tag != s.tag || !replace) { added.push_back(s.name + " (déjà présent, ignoré)"); continue; }
            s.lead = segs[ex].lead;
            segs[ex] = s;
            added.push_back(s.name + " (remplacé)");
        } else {
            int pos = typeInsertPos(segs);
            segs.insert(segs.begin() + pos, s);
            added.push_back(s.name);
        }
        ++n;
    }
    if (n == 0 && added.empty()) err = "aucun DDT ni DFB dans ce fichier";
    return n;
}

std::vector<std::string> Project::typeDeps(int seg) const {
    std::vector<std::string> out;
    std::set<std::string> seen;
    std::function<void(int)> walk = [&](int i) {
        auto look = [&](const std::vector<PField>& fs) {
            static const std::regex word("[A-Za-z_][A-Za-z0-9_]*");
            for (auto& f : fs)
                for (std::sregex_iterator it(f.type.begin(), f.type.end(), word), end; it != end; ++it) {
                    std::string w = toUpper(it->str());
                    int d = -1;
                    for (size_t j = 0; j < segs.size(); ++j)
                        if ((segs[j].tag == "DDTSource" || segs[j].tag == "FBSource") && toUpper(segs[j].name) == w) d = (int)j;
                    if (d < 0 || d == i || seen.count(w)) continue;
                    seen.insert(w);
                    walk(d);
                    out.push_back(segs[d].name);
                }
        };
        look(segs[i].fields);
        for (int g = 0; g < G_COUNT; ++g) look(segs[i].params[g]);
    };
    walk(seg);
    return out;
}

std::string Project::exportType(int seg) const {
    const Segment& s = segs[seg];
    bool dfb = s.tag == "FBSource";
    std::string root = dfb ? "FBExchangeFile" : "DDTExchangeFile";
    std::string o = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>" + eol + "<" + root + ">" + eol;
    o += ind(1) + "<fileHeader company=\"Schneider Automation\" product=\"" + xmlEscapeAttr(product.empty() ? "Control Expert" : product) + "\" dateTime=\"" + nowDt("date_and_time#") +
         "\" content=\"" + (dfb ? "Fichier source de bloc fonction" : "Fichier source de type de données") + "\" DTDVersion=\"41\"></fileHeader>" + eol;
    o += ind(1) + "<contentHeader name=\"" + xmlEscapeAttr(s.name) + "\" version=\"0.0.000\" dateTime=\"" + nowDt("date_and_time#") + "\"></contentHeader>" + eol;
    for (auto& d : typeDeps(seg)) {
        int i = find("", d);
        if (i >= 0) o += ind(1) + segs[i].raw + eol;
    }
    o += ind(1) + s.raw + eol + "</" + root + ">" + eol;
    return o;
}

void Project::syncTypes(Document& vars) const {
    for (auto& s : segs) {
        auto conv = [](const std::vector<PField>& v) {
            std::vector<Field> r;
            for (auto& f : v) r.push_back(Field{f.name, f.type, f.comment});
            return r;
        };
        if (s.tag == "DDTSource") {
            DdtDef d;
            d.name = s.name;
            d.fields = conv(s.fields);
            vars.ddts[toUpper(s.name)] = d;
        } else if (s.tag == "FBSource") {
            DfbDef d;
            d.name = s.name;
            d.inputs = conv(s.params[G_IN]);
            d.outputs = conv(s.params[G_OUT]);
            d.inouts = conv(s.params[G_INOUT]);
            d.publics = conv(s.params[G_PUBLIC]);
            d.privates = conv(s.params[G_PRIVATE]);
            vars.dfbs[toUpper(s.name)] = d;
        }
    }
    // types supprimés
    for (auto it = vars.ddts.begin(); it != vars.ddts.end();) it = find("DDTSource", it->second.name) < 0 ? vars.ddts.erase(it) : std::next(it);
    for (auto it = vars.dfbs.begin(); it != vars.dfbs.end();) it = find("FBSource", it->second.name) < 0 ? vars.dfbs.erase(it) : std::next(it);
}

bool Project::setRaw(int seg, const std::string& xml0, std::string& err) {
    std::string xml = toEol(xml0, eol);
    while (!xml.empty() && (xml.back() == '\n' || xml.back() == '\r' || xml.back() == ' ' || xml.back() == '\t')) xml.pop_back();
    size_t b = xml.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) { err = "texte vide"; return false; }
    xml = xml.substr(b);
    XNode root;
    XmlError xe;
    if (!parseXml(xml, root, xe)) { err = "XML invalide ligne " + std::to_string(xe.line) + " : " + xe.message; return false; }
    Segment& s = segs[seg];
    if (root.name != s.tag) { err = "l'élément doit rester <" + s.tag + "> (trouvé <" + root.name + ">)"; return false; }
    Segment n;
    n.tag = s.tag;
    n.lead = s.lead;
    n.raw = xml;
    parseSegment(n);
    n.unit = s.unit;
    n.dirty = true;
    bool sec = s.isSection();
    s = n;
    if (sec) { logicDirty = true; renumber(); }
    return true;
}

} // namespace xsy
