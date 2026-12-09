#include "xml.h"
#include <cctype>
#include <cstring>

namespace xsy {

static void appendUtf8(std::string& out, unsigned long cp) {
    if (cp < 0x80) out += char(cp);
    else if (cp < 0x800) { out += char(0xC0 | (cp >> 6)); out += char(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { out += char(0xE0 | (cp >> 12)); out += char(0x80 | ((cp >> 6) & 0x3F)); out += char(0x80 | (cp & 0x3F)); }
    else { out += char(0xF0 | (cp >> 18)); out += char(0x80 | ((cp >> 12) & 0x3F)); out += char(0x80 | ((cp >> 6) & 0x3F)); out += char(0x80 | (cp & 0x3F)); }
}

std::string xmlDecode(const std::string& s) {
    if (s.find('&') == std::string::npos) return s;
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '&') { out += s[i]; continue; }
        size_t semi = s.find(';', i);
        if (semi == std::string::npos || semi - i > 12) { out += s[i]; continue; }
        std::string ent = s.substr(i + 1, semi - i - 1);
        if (ent == "lt") out += '<';
        else if (ent == "gt") out += '>';
        else if (ent == "amp") out += '&';
        else if (ent == "quot") out += '"';
        else if (ent == "apos") out += '\'';
        else if (!ent.empty() && ent[0] == '#') {
            unsigned long cp = 0;
            try { cp = (ent.size() > 1 && (ent[1] == 'x' || ent[1] == 'X')) ? std::stoul(ent.substr(2), nullptr, 16) : std::stoul(ent.substr(1)); }
            catch (...) { out += s.substr(i, semi - i + 1); i = semi; continue; }
            appendUtf8(out, cp);
        } else { out += s.substr(i, semi - i + 1); }
        i = semi;
    }
    return out;
}

std::string xmlEscapeText(const std::string& s) {
    std::string o;
    o.reserve(s.size() + 8);
    for (char c : s) {
        if (c == '&') o += "&amp;";
        else if (c == '<') o += "&lt;";
        else if (c == '>') o += "&gt;";
        else o += c;
    }
    return o;
}

std::string xmlEscapeAttr(const std::string& s) {
    std::string o;
    o.reserve(s.size() + 8);
    for (char c : s) {
        if (c == '&') o += "&amp;";
        else if (c == '<') o += "&lt;";
        else if (c == '>') o += "&gt;";
        else if (c == '"') o += "&quot;";
        else o += c;
    }
    return o;
}

namespace {
struct Parser {
    const std::string& s;
    size_t i = 0;
    XmlError& err;
    Parser(const std::string& src, XmlError& e) : s(src), err(e) {}

    bool fail(const std::string& m) {
        err.message = m;
        err.offset = i;
        err.line = 1;
        for (size_t k = 0; k < i && k < s.size(); ++k) if (s[k] == '\n') err.line++;
        return false;
    }
    bool starts(const char* p) const { return s.compare(i, std::strlen(p), p) == 0; }
    static bool isNameChar(char c) { return std::isalnum((unsigned char)c) || c == '_' || c == '-' || c == '.' || c == ':' || (unsigned char)c >= 0x80; }
    void skipWs() { while (i < s.size() && std::isspace((unsigned char)s[i])) ++i; }

    bool skipMisc() {
        for (;;) {
            skipWs();
            if (starts("<?")) { size_t e = s.find("?>", i); if (e == std::string::npos) return fail("instruction <? non fermée"); i = e + 2; }
            else if (starts("<!--")) { size_t e = s.find("-->", i); if (e == std::string::npos) return fail("commentaire non fermé"); i = e + 3; }
            else if (starts("<!DOCTYPE")) { size_t e = s.find('>', i); if (e == std::string::npos) return fail("DOCTYPE non fermé"); i = e + 1; }
            else return true;
        }
    }

    bool element(XNode& n, int depth) {
        if (depth > 200) return fail("imbrication trop profonde");
        n.start = i;
        if (s[i] != '<') return fail("'<' attendu");
        ++i;
        size_t b = i;
        while (i < s.size() && isNameChar(s[i])) ++i;
        n.name = s.substr(b, i - b);
        if (n.name.empty()) return fail("nom d'élément attendu");
        for (;;) {
            skipWs();
            if (i >= s.size()) return fail("fin de fichier dans une balise");
            if (s[i] == '/') {
                if (i + 1 < s.size() && s[i + 1] == '>') { i += 2; n.end = i; return true; }
                return fail("'/>' attendu");
            }
            if (s[i] == '>') { ++i; break; }
            size_t ab = i;
            while (i < s.size() && isNameChar(s[i])) ++i;
            std::string an = s.substr(ab, i - ab);
            if (an.empty()) return fail("nom d'attribut attendu");
            skipWs();
            if (i >= s.size() || s[i] != '=') return fail("'=' attendu après l'attribut " + an);
            ++i;
            skipWs();
            if (i >= s.size() || (s[i] != '"' && s[i] != '\'')) return fail("guillemet attendu pour l'attribut " + an);
            char q = s[i++];
            size_t ve = s.find(q, i);
            if (ve == std::string::npos) return fail("valeur d'attribut non fermée");
            n.attrs.emplace_back(an, xmlDecode(s.substr(i, ve - i)));
            i = ve + 1;
        }
        // contenu
        for (;;) {
            if (i >= s.size()) return fail("élément <" + n.name + "> non fermé");
            if (starts("</")) {
                i += 2;
                size_t b2 = i;
                while (i < s.size() && isNameChar(s[i])) ++i;
                if (s.compare(b2, i - b2, n.name) != 0) return fail("balise fermante </" + s.substr(b2, i - b2) + "> au lieu de </" + n.name + ">");
                skipWs();
                if (i >= s.size() || s[i] != '>') return fail("'>' attendu");
                ++i;
                n.end = i;
                return true;
            }
            if (starts("<!--")) { size_t e = s.find("-->", i); if (e == std::string::npos) return fail("commentaire non fermé"); i = e + 3; continue; }
            if (starts("<![CDATA[")) {
                size_t e = s.find("]]>", i);
                if (e == std::string::npos) return fail("CDATA non fermé");
                n.text += s.substr(i + 9, e - i - 9);
                i = e + 3;
                continue;
            }
            if (s[i] == '<') {
                XNode k;
                if (!element(k, depth + 1)) return false;
                n.kids.push_back(std::move(k));
                continue;
            }
            size_t e = s.find('<', i);
            if (e == std::string::npos) e = s.size();
            n.text += xmlDecode(s.substr(i, e - i));
            i = e;
        }
    }
};
} // namespace

bool parseXml(const std::string& src, XNode& root, XmlError& err) {
    Parser p(src, err);
    if (src.size() >= 3 && (unsigned char)src[0] == 0xEF && (unsigned char)src[1] == 0xBB && (unsigned char)src[2] == 0xBF) p.i = 3;
    if (!p.skipMisc()) return false;
    if (p.i >= src.size() || src[p.i] != '<') return p.fail("élément racine attendu");
    if (!p.element(root, 0)) return false;
    return true;
}

} // namespace xsy
