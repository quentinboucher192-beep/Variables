// Lecteur XML minimal, suffisant pour les fichiers d'échange Control Expert (.XSY).
// Garde la position de chaque élément dans le texte source pour pouvoir le réécrire à l'identique.
#pragma once
#include <string>
#include <vector>
#include <utility>

namespace xsy {

struct XNode {
    std::string name;                                        // nom de l'élément ("" pour un nœud texte)
    std::vector<std::pair<std::string, std::string>> attrs;  // attributs décodés, dans l'ordre
    std::vector<XNode> kids;                                 // enfants éléments (et textes significatifs)
    std::string text;                                        // texte décodé (concaténé) de l'élément
    size_t start = 0;                                        // position de '<'
    size_t end = 0;                                          // position juste après la balise fermante
    bool isText = false;

    const std::string* attr(const std::string& n) const {
        for (auto& a : attrs) if (a.first == n) return &a.second;
        return nullptr;
    }
    const XNode* child(const std::string& n) const {
        for (auto& k : kids) if (!k.isText && k.name == n) return &k;
        return nullptr;
    }
};

struct XmlError {
    std::string message;
    size_t offset = 0;
    int line = 0;
};

// Analyse un document complet. Renvoie false et remplit err en cas d'erreur.
bool parseXml(const std::string& src, XNode& root, XmlError& err);

std::string xmlDecode(const std::string& s);
std::string xmlEscapeText(const std::string& s);   // & < >
std::string xmlEscapeAttr(const std::string& s);   // & < > "

} // namespace xsy
