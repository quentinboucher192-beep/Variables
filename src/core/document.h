// Le document XSY : variables du dataBlock (éditables) + tout le reste conservé tel quel.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>
#include "types.h"

namespace xsy {

struct Field {            // champ de DDT ou paramètre de DFB
    std::string name, type, comment;
};

struct DdtDef {
    std::string name;
    std::vector<Field> fields;
};

struct DfbDef {
    std::string name;
    std::vector<Field> inputs, outputs, inouts, publics, privates;
};

struct Attr {
    std::string name, value;
};

struct Variable {
    uint64_t id = 0;
    std::string name, type, address, comment, init;
    bool hasComment = false;
    bool hasInit = false;
    std::vector<Attr> attrs;                                    // <attribute name=… value=…>
    std::vector<std::pair<std::string, std::string>> xmlAttrs;  // autres attributs de <variables> (conservés)
    std::vector<std::pair<std::string, std::string>> elemInits; // chemin "[1].ESCLAVE" -> valeur
    std::vector<std::pair<std::string, std::string>> elemComments; // chemin -> commentaire propre à l'élément
    std::vector<std::pair<std::string, Attr>> elemAttrs;          // chemin -> attribut d'élément (conservé)
    std::vector<std::string> otherChildren;                     // éléments inconnus, texte brut
    std::string raw;                                            // texte d'origine (ligne complète)
    bool dirty = true;                                          // à régénérer à l'export

    const std::string* elemInit(const std::string& path) const {
        for (auto& e : elemInits) if (e.first == path) return &e.second;
        return nullptr;
    }
    void setElemInit(const std::string& path, const std::string& value);
    const std::string* elemComment(const std::string& path) const {
        for (auto& e : elemComments) if (e.first == path) return &e.second;
        return nullptr;
    }
    void setElemComment(const std::string& path, const std::string& text);   // "" = reprend celui du type
    const std::string* attr(const std::string& n) const {
        for (auto& a : attrs) if (a.name == n) return &a.value;
        return nullptr;
    }
    void setAttr(const std::string& n, const std::string& value);
};

// Un enfant affichable d'un nœud (élément de tableau, champ de DDT, paramètre de DFB).
struct Child {
    std::string label;      // "[3]" ou "ESCLAVE"
    std::string type;
    std::string comment;    // commentaire de la définition (lecture seule)
    std::string section;    // "entrée", "sortie", "public" pour un DFB
    long index = 0;         // indice linéaire pour un tableau
    bool isIndex = false;
};

class Document {
public:
    std::string prefix;     // tout jusqu'au début de la 1re variable du dataBlock
    std::string suffix;     // tout après la dernière variable
    std::string eol = "\r\n";
    std::string indent = "\t\t";   // indentation d'une variable du dataBlock
    std::vector<Variable> vars;
    std::map<std::string, DdtDef> ddts;   // clé en majuscules
    std::map<std::string, DfbDef> dfbs;
    std::string product, fileDate;
    uint64_t nextId = 1;

    static bool load(const std::string& text, Document& out, std::string& err);
    static Document empty();
    std::string save() const;

    // Texte XSY d'une variable (regénéré).
    std::string variableXml(const Variable& v) const;

    // Enfants d'un type : tableau -> éléments, DDT -> champs, DFB -> paramètres visibles.
    std::vector<Child> children(const std::string& typeName, size_t limit = (size_t)-1) const;
    bool hasChildren(const std::string& typeName) const;
    long childCount(const std::string& typeName) const;
    // Type d'un nœud désigné par un chemin depuis une variable ("" = la variable elle-même).
    std::string typeAt(const Variable& v, const std::string& path) const;
    std::string commentAt(const Variable& v, const std::string& path) const;
    bool isKnownType(const std::string& typeName) const;

    int indexOf(uint64_t id) const;
    Variable* find(uint64_t id);
    const Variable* find(uint64_t id) const;
    int indexOfName(const std::string& name, uint64_t exceptId = 0) const;
    std::string uniqueName(const std::string& base) const;
    Variable& add(Variable v, int position = -1);
};

// Découpe un chemin "[1].ESCLAVE[2].X" en segments "[1]", "ESCLAVE", "[2]", "X".
std::vector<std::string> splitPath(const std::string& path);
std::string joinPath(const std::string& parent, const std::string& label);

} // namespace xsy
