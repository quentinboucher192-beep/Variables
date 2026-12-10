#include "project.h"
#include <algorithm>
#include <cstring>
#include <ctime>
#include <functional>
#include <regex>
#include <set>
#include "miniz.h"
#include "types.h"
#include "xml.h"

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
            if (d.substr(0, 4096).find("<FEFExchangeFile") != std::string::npos) { p.zipMain = (int)i; break; }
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
    if (root.name != "FEFExchangeFile") { err = "ce n'est pas un projet Control Expert exporté (racine <" + root.name + ">, attendu <FEFExchangeFile>)"; return false; }
    p.eol = text.find("\r\n") != std::string::npos ? "\r\n" : "\n";
    if (auto* fh = root.child("fileHeader")) if (auto* a = fh->attr("product")) p.product = *a;
    size_t prev = text.find('>', root.start) + 1;
    p.head = text.substr(0, prev);
    size_t dbLead = std::string::npos, dbEnd = 0;
    for (auto& k : root.kids) {
        if (k.isText) continue;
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
    p.syncTypes(vars);
    return true;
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
    std::stable_sort(v.begin(), v.end(), [&](int a, int b) {
        auto ta = std::find(ts.begin(), ts.end(), segs[a].task) - ts.begin();
        auto tb = std::find(ts.begin(), ts.end(), segs[b].task) - ts.begin();
        if (ta != tb) return ta < tb;
        return segs[a].order < segs[b].order;
    });
    return v;
}

std::vector<int> Project::ofTag(const std::string& tag) const {
    std::vector<int> v;
    for (size_t i = 0; i < segs.size(); ++i) if (segs[i].tag == tag) v.push_back((int)i);
    return v;
}

int Project::find(const std::string& tag, const std::string& name) const {
    for (size_t i = 0; i < segs.size(); ++i)
        if ((tag.empty() || segs[i].tag == tag || (tag == "section" && segs[i].isSection())) && iequals(segs[i].name, name)) return (int)i;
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
    auto secs = sections();
    for (auto* td : tds) {
        std::string task = td->attr("task") ? *td->attr("task") : "";
        std::map<std::string, std::string> oldLine;
        std::string indent;
        size_t first = std::string::npos;
        for (auto& k : td->kids) {
            if (k.isText || k.name != "sectionDesc") continue;
            size_t ls = lineStartOf(raw, k.start), le = lineEndOf(raw, k.end);
            if (first == std::string::npos) { first = ls; indent = raw.substr(ls, k.start - ls); }
            if (auto* n = k.attr("name")) oldLine[toUpper(*n)] = raw.substr(k.start, k.end - k.start);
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
        for (int i : secs) {
            const Segment& s = segs[i];
            if (s.task != task || s.secType != "section") continue;
            auto it = oldLine.find(toUpper(s.name));
            std::string line;
            if (it != oldLine.end()) {
                line = it->second;
                setTagAttr(line, "sectionDesc", "SectionOrder", std::to_string(s.order));
            } else {
                line = "<sectionDesc name=\"" + xmlEscapeAttr(s.name) + "\" SectionOrder=\"" + std::to_string(s.order) + "\"></sectionDesc>";
            }
            block += indent + line + eol;
        }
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

void Project::renumber() {
    auto ts = tasks();
    for (auto& t : ts) {
        std::vector<Segment*> v;
        for (auto& s : segs) if (s.isSection() && s.task == t && s.secType == "section") v.push_back(&s);
        std::stable_sort(v.begin(), v.end(), [](const Segment* a, const Segment* b) { return a->order < b->order; });
        int n = 0;
        for (auto* s : v) {
            ++n;
            if (s->order != n) { s->order = n; setTagAttr(s->raw, "identProgram", "SectionOrder", std::to_string(n)); s->dirty = true; }
        }
    }
    // ordre physique des sections = ordre d'exécution
    std::vector<size_t> slots;
    std::vector<Segment> secs;
    for (size_t i = 0; i < segs.size(); ++i) if (segs[i].isSection()) { slots.push_back(i); secs.push_back(segs[i]); }
    std::stable_sort(secs.begin(), secs.end(), [&](const Segment& a, const Segment& b) {
        auto ta = std::find(ts.begin(), ts.end(), a.task) - ts.begin();
        auto tb = std::find(ts.begin(), ts.end(), b.task) - ts.begin();
        if (ta != tb) return ta < tb;
        return a.order < b.order;
    });
    for (size_t k = 0; k < slots.size(); ++k) {
        std::string lead = segs[slots[k]].lead;
        segs[slots[k]] = secs[k];
        segs[slots[k]].lead = lead;
    }
    logicDirty = true;
}

// ------------------------------------------------------------------ sections

bool Project::nameTaken(const std::string& name) const {
    for (auto& s : segs) {
        if (iequals(s.name, name) && !s.name.empty()) return true;
        if (s.tag == "SFCProgram") {
            for (auto& c : s.code) if (iequals(c.name, name)) return true;
            if (s.raw.find("stepName=\"" + name + "\"") != std::string::npos) return true;
        }
    }
    return false;
}

static int lastIndexOf(const std::vector<Segment>& segs, std::function<bool(const Segment&)> pred) {
    int r = -1;
    for (size_t i = 0; i < segs.size(); ++i) if (pred(segs[i])) r = (int)i;
    return r;
}

int Project::addSection(const std::string& name, Lang lang, const std::string& task, int afterSeg) {
    Segment s;
    s.tag = "program";
    s.lead = eol + ind(1);
    s.name = name;
    s.task = task;
    s.secType = "section";
    s.lang = lang;
    std::string id = ind(2) + "<identProgram name=\"" + xmlEscapeAttr(name) + "\" type=\"section\" task=\"" + xmlEscapeAttr(task) + "\" SectionOrder=\"1\"></identProgram>" + eol;
    if (lang == Lang::SFC) {
        s.tag = "SFCProgram";
        std::string st = uniqueName(name + "_INIT"), tr = uniqueName(st + "_T");
        s.raw = "<SFCProgram areaNum=\"0\" operatorCtrl=\"0\">" + eol + id + ind(2) + "<chartSource name=\"Chart\">" + eol + ind(3) + "<networkSFC>" + eol +
                ind(3) + "</networkSFC>" + eol + ind(2) + "</chartSource>" + eol + ind(1) + "</SFCProgram>";
        SfcChart c;
        SfcStep a;
        a.name = st;
        a.initial = true;
        c.steps.push_back(a);
        SfcTrans t;
        t.name = tr;
        c.trans.push_back(t);
        c.jump = st;
        std::string net = sfcNetworkXml(c, eol, 3);
        size_t p0 = s.raw.find(ind(3) + "<networkSFC>"), p1 = s.raw.find("</networkSFC>") + std::strlen("</networkSFC>");
        s.raw.replace(p0, p1 - p0, net);
        size_t cl = s.raw.rfind(ind(1) + "</SFCProgram>");
        s.raw.insert(cl, ind(2) + "<transitionSource name=\"" + tr + "\">" + eol + ind(3) + "<STSource>" +
                             escST(toEol("(* Condition pour quitter l'étape " + st + " *)\nFALSE\n", eol)) + "</STSource>" + eol + ind(2) +
                             "</transitionSource>" + eol);
        parseSegment(s);
        s.name = name;
        s.task = task;
    } else if (lang == Lang::LD) {
        s.raw = "<program>" + eol + id + ind(2) + "<LDSource nbColumns=\"11\">" + eol + ind(3) + "<networkLD>" + eol + ind(4) + "<typeLine>" + eol + ind(5) +
                "<emptyLine nbRows=\"1\"></emptyLine>" + eol + ind(4) + "</typeLine>" + eol + ind(3) + "</networkLD>" + eol + ind(2) + "</LDSource>" + eol + ind(1) + "</program>";
    } else {
        s.lang = Lang::ST;
        s.raw = "<program>" + eol + id + ind(2) + "<STSource>(* " + name + " *)" + eol + "</STSource>" + eol + ind(1) + "</program>";
        CodeBlock b;
        b.name = name;
        b.text = "(* " + name + " *)\n";
        b.crlf = eol == "\r\n";
        s.code.push_back(b);
    }
    s.dirty = true;
    // ordre : juste après afterSeg (ou à la fin de la tâche)
    double ord = 1e9;
    if (afterSeg >= 0 && afterSeg < (int)segs.size() && segs[afterSeg].isSection() && segs[afterSeg].task == task) ord = segs[afterSeg].order + 0.5;
    int pos = lastIndexOf(segs, [](const Segment& x) { return x.isSection(); });
    if (pos < 0) pos = lastIndexOf(segs, [](const Segment& x) { return x.tag == "logicConf"; });
    segs.insert(segs.begin() + (pos + 1), s);
    // ordre provisoire : on décale les suivants
    for (auto& x : segs) if (x.isSection() && x.task == task && &x != &segs[pos + 1]) x.order *= 2;
    segs[pos + 1].order = ord >= 1e9 ? 1000000 : (int)(ord * 2);
    renumber();
    return find("section", name);
}

int Project::duplicateSection(int seg, const std::string& newName, std::string& err) {
    const Segment& o = segs[seg];
    if (o.lang == Lang::SFC) { err = "un SFC ne peut pas être dupliqué tel quel : ses étapes, actions et transitions ont des noms uniques dans tout le projet"; return -1; }
    if (!validIdent(newName)) { err = "nom invalide : lettres, chiffres et _ ; 32 caractères au plus ; pas de chiffre au début"; return -1; }
    if (nameTaken(newName)) { err = "le nom " + newName + " est déjà utilisé"; return -1; }
    Segment s = o;
    s.name = newName;
    setTagAttr(s.raw, "identProgram", "name", newName);
    for (auto& c : s.code) c.name = newName;
    s.order = o.order;
    s.dirty = true;
    std::string task = o.task;
    int ord = o.order;
    for (auto& x : segs) if (x.isSection() && x.task == task) x.order *= 2;
    s.order = ord * 2 + 1;
    segs.insert(segs.begin() + seg + 1, s);
    renumber();
    return find("section", newName);
}

void Project::deleteSegment(int seg) {
    bool sec = segs[seg].isSection();
    segs.erase(segs.begin() + seg);
    if (sec) renumber();
}

bool Project::renameSection(int seg, const std::string& newName, std::string& err) {
    if (!validIdent(newName)) { err = "nom invalide : lettres, chiffres et _ ; 32 caractères au plus ; pas de chiffre au début"; return false; }
    if (!iequals(newName, segs[seg].name) && nameTaken(newName)) { err = "le nom " + newName + " est déjà utilisé"; return false; }
    Segment& s = segs[seg];
    s.name = newName;
    setTagAttr(s.raw, "identProgram", "name", newName);
    if (s.tag == "program") for (auto& c : s.code) c.name = newName;
    s.dirty = true;
    logicDirty = true;
    return true;
}

void Project::moveSection(int seg, int delta) {
    auto v = sections();
    auto it = std::find(v.begin(), v.end(), seg);
    if (it == v.end()) return;
    int k = (int)(it - v.begin()), j = k + delta;
    if (j < 0 || j >= (int)v.size() || segs[v[j]].task != segs[seg].task) return;
    std::swap(segs[v[k]].order, segs[v[j]].order);
    renumber();
}

void Project::setCode(int seg, int block, const std::string& text) {
    Segment& s = segs[seg];
    if (block < 0 || block >= (int)s.code.size() || s.code[block].text == text) return;
    s.code[block].text = text;
    s.code[block].dirty = true;
    regen(s);
}

std::string Project::uniqueName(const std::string& base) const {
    std::string b = base.substr(0, 32);
    if (!nameTaken(b)) return b;
    for (int n = 2;; ++n) {
        std::string suf = "_" + std::to_string(n);
        std::string c = b.substr(0, 32 - suf.size()) + suf;
        if (!nameTaken(c)) return c;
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
        return ind(2) + "<" + tag + " name=\"" + xmlEscapeAttr(n) + "\">" + eol + ind(3) + "<STSource>" + escST(toEol(text, eol)) + "</STSource>" + eol +
               ind(2) + "</" + tag + ">" + eol;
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
        ne = ldNetworkXml(g, eol, 3) + eol;
        s.raw.insert(ls, ne);
    } else return false;
    s.dirty = true;
    return true;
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
    if (s.tag == "DDTSource") s.structDirty = true;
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
    n.dirty = true;
    bool sec = s.isSection();
    s = n;
    if (sec) { logicDirty = true; renumber(); }
    return true;
}

} // namespace xsy
