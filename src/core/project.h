// Projet Control Expert complet (export .XEF, ou .ZEF = XEF zippé) : configuration, types, variables, sections.
// Principe : chaque élément de premier niveau est gardé tel quel (texte d'origine) ; seuls les éléments modifiés
// sont réécrits. Un projet ouvert puis exporté sans modification est identique octet par octet.
#pragma once
#include <map>
#include <string>
#include <vector>
#include "document.h"
#include "ladder.h"
#include "sfc.h"

namespace xsy {

enum class Lang { ST, LD, FBD, SFC, IL, Other };
const char* langName(Lang l);

struct CodeBlock {          // un texte ST (section, action ou transition SFC, section de DFB)
    std::string name;
    std::string text;       // fins de ligne \n
    bool crlf = false;      // fins de ligne d'origine
    bool dirty = false;
};

struct PField {             // champ de DDT ou paramètre / variable de DFB
    std::string name, type, comment, init;
    std::string raw;        // texte d'origine (sans indentation de tête ni fin de ligne)
    int pin = 0;            // PositionPin d'origine (0 = aucun)
    bool dirty = false;
};

enum DfbGroup { G_IN, G_OUT, G_INOUT, G_PUBLIC, G_PRIVATE, G_COUNT };
const char* dfbGroupTag(int g);     // "inputParameters"…
const char* dfbGroupName(int g);    // « Entrées »…

struct Segment {
    std::string tag;        // program, SFCProgram, DDTSource, FBSource, EFSource, IOConf, dataBlock, logicConf…
    std::string lead;       // texte (blancs) avant l'élément
    std::string raw;        // texte de l'élément
    bool dirty = false;
    std::string name;       // section, DDT, DFB, EF…
    // sections
    std::string task, secType;
    int order = 0;
    Lang lang = Lang::Other;
    std::vector<CodeBlock> code;      // les STSource du segment, dans l'ordre du texte
    // DDT
    std::vector<PField> fields;
    bool structDirty = false;
    // DFB
    std::vector<PField> params[G_COUNT];
    bool groupDirty[G_COUNT] = {};

    bool isSection() const { return tag == "program" || tag == "SFCProgram"; }
};

struct Module {             // configuration matérielle (lecture)
    std::string partNumber, family, version, topo, bus;
    int depth = 0;
};

struct ZipEntry { std::string name, data; };

class Project {
public:
    std::string head, tail;             // avant le 1er élément / après le dernier
    std::vector<Segment> segs;
    std::string eol = "\r\n";
    std::string product, cpu;
    bool logicDirty = false;
    // variables : le Document (chargé depuis le même texte) est édité par la grille ; on garde ici
    // ce qui entoure ses variables pour reconstruire le dataBlock.
    std::string dbHead, dbTail;
    size_t docPrefixLen = 0, docSuffixLen = 0;
    // ZEF : les autres fichiers de l'archive, conservés
    bool zipped = false;
    std::vector<ZipEntry> zip;
    int zipMain = -1;

    static bool load(const std::string& bytes, Project& p, Document& vars, std::string& err);
    std::string saveXef(const Document& vars) const;
    bool save(const Document& vars, std::string& out, std::string& err) const;   // XEF ou ZEF selon l'origine

    // ---- consultation
    std::vector<int> sections() const;               // indices de segs, triés par tâche puis ordre
    std::vector<std::string> tasks() const;
    std::vector<int> ofTag(const std::string& tag) const;
    int find(const std::string& tag, const std::string& name) const;   // insensible à la casse
    std::vector<Module> modules() const;

    // ---- sections
    bool nameTaken(const std::string& name) const;   // section, action/transition SFC, DDT, DFB
    int addSection(const std::string& name, Lang lang, const std::string& task, int afterSeg = -1);
    int duplicateSection(int seg, const std::string& newName, std::string& err);
    void deleteSegment(int seg);
    bool renameSection(int seg, const std::string& newName, std::string& err);
    void moveSection(int seg, int delta);            // ±1 dans l'ordre d'exécution
    void setCode(int seg, int block, const std::string& text);
    bool setLd(int seg, const LdGrid& g);            // remplace le réseau LD de la section
    // remplace le graphe SFC ; les sections d'action / de condition nouvelles prennent le texte de newCode
    // (ou un texte par défaut), celles qui ne sont plus utilisées disparaissent
    bool setSfc(int seg, const SfcChart& c, std::string& err);
    std::string uniqueName(const std::string& base) const;   // nom libre dans tout le projet (32 car. au plus)

    // ---- DDT / DFB
    int addDdt(const std::string& name);
    int addDfb(const std::string& name);
    bool renameType(int seg, const std::string& newName, std::string& err);
    void touchFields(int seg);                       // après modification de fields / params
    // import : tous les DDTSource / FBSource d'un fichier Control Expert (XEF, XSY, XDD, XDB…)
    int importTypes(const std::string& text, bool replace, std::vector<std::string>& added, std::string& err);
    std::string exportType(int seg) const;           // fichier .XDD (DDT) ou .XDB (DFB, avec ses DDT)
    std::vector<std::string> typeDeps(int seg) const;  // DDT utilisés (récursif)

    void syncTypes(Document& vars) const;            // DDT/DFB du projet -> types connus de la grille
    void regen(Segment& s) const;                    // réécrit le texte d'un segment modifié
    bool setRaw(int seg, const std::string& xml, std::string& err);   // XML brut d'un élément (mode expert)
    std::string ind(int level) const { return std::string(level, '\t'); }
    void renumber();
private:
    std::string logicXml(const Segment& lc) const;
};

std::string stripDfbTypeName(const std::string& t);
bool validIdent(const std::string& s);

} // namespace xsy
