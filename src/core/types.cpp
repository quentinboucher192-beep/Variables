#include "types.h"
#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <regex>

namespace xsy {

std::string toUpper(std::string s) {
    for (auto& c : s) c = (char)std::toupper((unsigned char)c);
    return s;
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace((unsigned char)s[a])) ++a;
    while (b > a && std::isspace((unsigned char)s[b - 1])) --b;
    return s.substr(a, b - a);
}

bool iequals(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::toupper((unsigned char)a[i]) != std::toupper((unsigned char)b[i])) return false;
    return true;
}

static const char* kElementary[] = {
    "BOOL", "EBOOL", "BYTE", "WORD", "DWORD", "LWORD", "SINT", "INT", "DINT", "LINT", "USINT", "UINT", "UDINT", "ULINT",
    "REAL", "LREAL", "TIME", "DATE", "TOD", "TIME_OF_DAY", "DT", "DATE_AND_TIME", "STRING", "ANY",
};

bool isElementaryName(const std::string& u) {
    for (auto* e : kElementary) if (u == e) return true;
    return false;
}

static const char* kEfb[] = {
    "TON", "TOF", "TP", "TP_P", "R_TRIG", "F_TRIG", "CTU", "CTD", "CTUD", "SR", "RS", "CTU_INT", "CTD_INT", "CTUD_INT",
    "CTU_DINT", "CTD_DINT", "CTUD_DINT", "CTU_UINT", "CTU_UDINT", "TOF_P", "TON_P", "SAH", "LAG1", "PID", "PIDFF", "SCALING",
    "READ_VAR", "WRITE_VAR", "DATA_EXCH", "SEND_REQ", "ADDM", "ADDR",
};

bool isKnownEfb(const std::string& u) {
    for (auto* e : kEfb) if (u == e) return true;
    return false;
}

std::string formatArrayType(const std::vector<std::pair<long, long>>& dims, const std::string& elemType) {
    std::string s = "ARRAY[";
    for (size_t i = 0; i < dims.size(); ++i) {
        if (i) s += ",";
        s += std::to_string(dims[i].first) + ".." + std::to_string(dims[i].second);
    }
    return s + "] OF " + elemType;
}

TypeInfo parseType(const std::string& text) {
    TypeInfo t;
    std::string s = trim(text);
    if (s.empty()) { t.error = "type vide"; return t; }
    std::string u = toUpper(s);
    if (u.rfind("ARRAY", 0) == 0) {
        // ARRAY [a..b, c..d] OF T
        size_t lb = s.find('['), rb = s.find(']');
        if (lb == std::string::npos || rb == std::string::npos || rb < lb) { t.error = "tableau : crochets attendus"; return t; }
        std::string between = trim(s.substr(5, lb - 5));
        if (!between.empty()) { t.error = "tableau : '[' attendu après ARRAY"; return t; }
        std::string inner = s.substr(lb + 1, rb - lb - 1);
        size_t p = 0;
        while (p <= inner.size()) {
            size_t comma = inner.find(',', p);
            std::string part = trim(inner.substr(p, comma == std::string::npos ? std::string::npos : comma - p));
            size_t dd = part.find("..");
            if (dd == std::string::npos) { t.error = "tableau : bornes a..b attendues"; return t; }
            std::string a = trim(part.substr(0, dd)), b = trim(part.substr(dd + 2));
            char* e1 = nullptr; char* e2 = nullptr;
            errno = 0;
            long la = std::strtol(a.c_str(), &e1, 10), lb2 = std::strtol(b.c_str(), &e2, 10);
            if (a.empty() || b.empty() || *e1 || *e2 || errno) { t.error = "tableau : bornes entières attendues"; return t; }
            if (lb2 < la) { t.error = "tableau : borne haute inférieure à la borne basse"; return t; }
            t.dims.emplace_back(la, lb2);
            if (comma == std::string::npos) break;
            p = comma + 1;
        }
        std::string rest = trim(s.substr(rb + 1));
        if (toUpper(rest).rfind("OF", 0) != 0 || rest.size() < 3 || !std::isspace((unsigned char)rest[2])) { t.error = "tableau : 'OF type' attendu"; return t; }
        t.elemType = trim(rest.substr(2));
        if (t.elemType.empty()) { t.error = "tableau : type des éléments manquant"; return t; }
        TypeInfo inner2 = parseType(t.elemType);
        if (inner2.kind == TypeInfo::Invalid) { t.error = "tableau : " + inner2.error; return t; }
        long total = t.count();
        if (total > 1000000) { t.error = "tableau trop grand"; return t; }
        t.kind = TypeInfo::Array;
        t.name = "ARRAY";
        return t;
    }
    if (u.rfind("STRING", 0) == 0 && (u.size() == 6 || u[6] == '[')) {
        t.kind = TypeInfo::Elementary;
        t.name = "STRING";
        if (u.size() > 6) {
            size_t rb = u.find(']');
            if (rb == std::string::npos || rb != u.size() - 1) { t.kind = TypeInfo::Invalid; t.error = "STRING[n] attendu"; return t; }
            std::string n = u.substr(7, rb - 7);
            char* e = nullptr;
            long v = std::strtol(n.c_str(), &e, 10);
            if (n.empty() || *e || v <= 0 || v > 65534) { t.kind = TypeInfo::Invalid; t.error = "STRING[n] : longueur invalide"; return t; }
            t.stringLen = (int)v;
        }
        return t;
    }
    static const std::regex ident("^[A-Za-z_][A-Za-z0-9_]*$");
    if (!std::regex_match(s, ident)) { t.error = "nom de type invalide"; return t; }
    if (isElementaryName(u)) { t.kind = TypeInfo::Elementary; t.name = u; return t; }
    t.kind = TypeInfo::Named;
    t.name = s;
    return t;
}

std::string arrayElementLabel(const TypeInfo& t, long k) {
    std::vector<long> idx(t.dims.size());
    for (size_t d = t.dims.size(); d-- > 0;) {
        long span = t.dims[d].second - t.dims[d].first + 1;
        idx[d] = t.dims[d].first + (k % span);
        k /= span;
    }
    std::string s = "[";
    for (size_t d = 0; d < idx.size(); ++d) { if (d) s += ","; s += std::to_string(idx[d]); }
    return s + "]";
}

static bool parseIntLiteral(const std::string& v, long long& out) {
    std::string s = toUpper(trim(v));
    for (size_t i = 0; i < s.size(); ++i) if (s[i] == '_') s.erase(i--, 1);
    int base = 10;
    size_t hash = s.find('#');
    std::string body = s;
    bool neg = false;
    if (hash != std::string::npos) {
        std::string b = s.substr(0, hash);
        if (b == "16") base = 16; else if (b == "2") base = 2; else if (b == "8") base = 8; else if (b == "10") base = 10; else return false;
        body = s.substr(hash + 1);
    }
    if (!body.empty() && (body[0] == '-' || body[0] == '+')) { neg = body[0] == '-'; body = body.substr(1); }
    if (body.empty()) return false;
    char* e = nullptr;
    errno = 0;
    unsigned long long u = std::strtoull(body.c_str(), &e, base);
    if (*e || errno) return false;
    out = neg ? -(long long)u : (long long)u;
    return true;
}

static bool parseRealLiteral(const std::string& v, double& out) {
    std::string s = trim(v);
    for (auto& c : s) if (c == ',') c = '.';
    if (s.empty()) return false;
    char* e = nullptr;
    out = std::strtod(s.c_str(), &e);
    return *e == 0 && std::isfinite(out);
}

static bool isTimeLiteral(const std::string& v) {
    static const std::regex re("^(T|TIME)#-?([0-9]+(\\.[0-9]+)?(D|H|MS|M|S))+$", std::regex::icase);
    std::string s = trim(v);
    for (size_t i = 0; i < s.size(); ++i) if (s[i] == '_') s.erase(i--, 1);
    return std::regex_match(s, re);
}

std::string checkInitValue(const TypeInfo& t, const std::string& value) {
    std::string v = trim(value);
    if (v.empty() || t.kind != TypeInfo::Elementary) return "";
    const std::string& n = t.name;
    long long iv;
    double dv;
    auto range = [&](long long lo, long long hi, const char* nm) -> std::string {
        if (!parseIntLiteral(v, iv)) return std::string("entier attendu pour ") + nm;
        if (iv < lo || iv > hi) return std::string("valeur hors limites pour ") + nm + " (" + std::to_string(lo) + " .. " + std::to_string(hi) + ")";
        return "";
    };
    if (n == "BOOL" || n == "EBOOL") {
        std::string u = toUpper(v);
        if (u == "TRUE" || u == "FALSE" || u == "0" || u == "1") return "";
        return "TRUE ou FALSE attendu";
    }
    if (n == "SINT") return range(-128, 127, "SINT");
    if (n == "INT") return range(-32768, 32767, "INT");
    if (n == "DINT") return range(-2147483648LL, 2147483647LL, "DINT");
    if (n == "USINT" || n == "BYTE") return range(0, 255, n.c_str());
    if (n == "UINT" || n == "WORD") return range(0, 65535, n.c_str());
    if (n == "UDINT" || n == "DWORD") return range(0, 4294967295LL, n.c_str());
    if (n == "LINT" || n == "ULINT" || n == "LWORD") return parseIntLiteral(v, iv) ? "" : "entier attendu";
    if (n == "REAL" || n == "LREAL") return parseRealLiteral(v, dv) ? "" : "nombre réel attendu (ex. 1.5)";
    if (n == "TIME") return isTimeLiteral(v) ? "" : "durée attendue (ex. T#1S500MS)";
    if (n == "STRING") {
        std::string body = v;
        if (body.size() >= 2 && body.front() == '\'' && body.back() == '\'') body = body.substr(1, body.size() - 2);
        size_t len = 0;
        for (unsigned char c : body) if ((c & 0xC0) != 0x80) ++len;
        int max = t.stringLen ? t.stringLen : 16;
        if ((int)len > max) return "texte trop long (" + std::to_string(max) + " caractères au plus)";
        return "";
    }
    return "";
}

} // namespace xsy
