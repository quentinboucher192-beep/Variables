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

    // unités de programmation : <programUnit name=…> est découpé en un segment d'en-tête (tag
    // "programUnit", balise ouvrante seule), un segment par enfant (unit = nom de l'unité) et un
    // segment de fin (tag "programUnitEnd", « </programUnit> ») ; la tâche et l'ordre de l'unité
    // viennent de <programUnitDesc> dans logicConf.
    std::string unit;

    bool isSection() const { return tag == "program" || tag == "SFCProgram"; }
    bool isUnit() const { return tag == "programUnit"; }
    bool isUnitEnd() const { return tag == "programUnitEnd"; }
    bool isVarGroup() const { return !unit.empty() && (tag == "publicLocalVariables" || tag == "privateLocalVariables" || tag == "inputParameters" || tag == "outputParameters" || tag == "inOutParameters"); }
};

// substitution simultanée de fragments (copies de code avec des variables différentes) ;
// insensible à la casse ; wholeWord : seulement des identifiants entiers
// indices d'un tableau recalculés dans chaque copie : formule de la grille avec INDICE() (indice
// d'origine) et N() (numéro de la copie), ex. =INDICE()+10*N()
// paramètres d'une copie : $NOM -> valeur déjà calculée pour cette copie (utilisables dans toutes les formules)
using CopyParams = std::vector<std::pair<std::string, std::string>>;
// réglage d'un indice : formule (INDICE(), N(), $…), constante, à la suite (+ N() × étendue), pas (+ N() × pas),
// inchangé ; IX_DEFAULT (réglage propre d'un indice) = comme le réglage du tableau
enum IndexMode { IX_FORMULA, IX_CONST, IX_NEXT, IX_STEP, IX_KEEP, IX_DEFAULT };
struct IndexSpec {
    int mode = IX_DEFAULT;
    std::string value;
};
struct IndexRule {
    std::string var;        // WCOMM, UNITE.WCOMM, MOTEUR.TAB
    std::string formula;    // valeur du réglage du tableau (formule, constante ou pas)
    int mode = IX_FORMULA;
    std::map<std::string, IndexSpec> per;   // réglage propre d'un indice d'origine (clé : indexKey)
    // indices littéraux du code d'origine (indexStats) : $MIN, $MAX, $NB, $ETENDUE, $RANG
    std::vector<long> literals;
};
// remplacement brut : texte exact (sensible à la casse) ou expression régulière, appliqué en dernier
struct RawRepl {
    std::string find, to;
    bool regex = false;
};
struct Subst {
    std::vector<std::string> from, to;
    bool wholeWord = false;
    std::vector<IndexRule> index;           // appliqué avant les fragments
    long n = 1;                             // numéro de la copie
    std::vector<std::string> units;         // noms d'unités (UNITE.VAR)
    std::vector<std::string>* warn = nullptr;   // indices non recalculés
    CopyParams params;                      // $NOM de cette copie
    std::vector<RawRepl> raw;               // remplacements bruts de cette copie (après les fragments)
};
// applique les remplacements bruts ; err reçoit la première expression régulière invalide
std::string rawReplace(const std::string& t, const std::vector<RawRepl>& r, std::string* err = nullptr);
// « 1,3-5 » : la copie n est-elle dans la liste ? (vide = toutes)
bool copyInList(const std::string& spec, long n, std::string* err = nullptr);
std::string substText(const std::string& t, const Subst& s);
std::string substXml(const std::string& xml, const Subst& s);    // textes et valeurs d'attributs seulement
std::string seriesNext(const std::string& v, int step);          // ANT01 +1 → ANT02 ; E64A +1 → E64B
std::vector<std::string> proposeFragments(const std::string& text, size_t max = 6);
// insère add (complété d'une fin de ligne) avant la ligne line (0 = début) ; au-delà de la fin : à la fin
std::string insertLines(const std::string& text, int line, const std::string& add);
// plusieurs insertions (ligne d'origine, texte) en une fois : chaque ligne se rapporte au texte d'origine
std::string insertLinesAt(const std::string& text, std::vector<std::pair<int, std::string>> ins);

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
    // insensible à la casse ; unit = unité de programmation (vide = hors unité ; ignoré pour les types)
    int find(const std::string& tag, const std::string& name, const std::string& unit = std::string()) const;
    std::vector<int> units() const;                  // en-têtes d'unités, dans l'ordre d'exécution
    std::vector<int> topItems(const std::string& task) const;   // sections hors unité + unités d'une tâche, triées
    std::vector<int> unitChildren(int header) const; // segments d'une unité (sans en-tête ni fin), ordre du fichier
    std::vector<int> unitSections(const std::string& unit) const;   // triées par ordre
    int unitHeader(const std::string& unit) const;
    int unitEnd(int header) const;
    std::string taskOf(const Segment& s) const;      // tâche effective (celle de l'unité pour ses sections)
    std::vector<Module> modules() const;

    // ---- sections
    // section (dans son unité, ou hors unité), étape / action / transition SFC, DDT, DFB, unité
    bool nameTaken(const std::string& name, const std::string& unit = std::string()) const;
    int addSection(const std::string& name, Lang lang, const std::string& task, int afterSeg = -1, const std::string& unit = std::string());
    int duplicateSection(int seg, const std::string& newName, std::string& err);
    // copie d'une section (ST, LD, SFC…) avec substitution, dans une unité (ou hors unité, tâche task),
    // juste après afterSeg si c'est la même unité / tâche
    int copySectionSubst(int seg, const std::string& newName, const std::string& unit, const std::string& task, int afterSeg,
                         const Subst& sb, std::string& err);
    // déplace une section dans une unité, ou hors unité (unit vide : dans la tâche de son unité) ; à la fin
    int moveSectionTo(int seg, const std::string& unit, std::string& err);
    void deleteSegment(int seg);
    bool renameSection(int seg, const std::string& newName, std::string& err);
    void moveSection(int seg, int delta);            // ±1 dans l'ordre d'exécution (section ou unité)
    // ---- unités de programmation
    int addUnit(const std::string& name, const std::string& task, int afterSeg = -1);   // avec une section ST
    bool renameUnit(int header, const std::string& newName, std::string& err);
    int unitVars(const std::string& unit, const std::string& tag, bool create);
    // variables d'une unité sous forme de Document (même grille que la table des variables) ; aller-retour fidèle
    bool varGroupDoc(int seg, Document& d, std::string& err) const;
    bool setVarGroupDoc(int seg, const Document& d);                // false si rien n'a changé         // publicLocalVariables…
    void setCode(int seg, int block, const std::string& text);
    bool setLd(int seg, const LdGrid& g);            // remplace le réseau LD de la section
    // remplace le graphe SFC ; les sections d'action / de condition nouvelles prennent le texte de newCode
    // (ou un texte par défaut), celles qui ne sont plus utilisées disparaissent
    bool setSfc(int seg, const SfcChart& c, std::string& err);
    std::string uniqueName(const std::string& base, const std::string& unit = std::string()) const;   // nom libre (32 car. au plus)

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
    int depth(const Segment& s) const { return s.unit.empty() ? 1 : 2; }   // indentation de l'élément
    void renumber();
private:
    std::string logicXml(const Segment& lc) const;
    void readUnitDescs();
    bool inBox(const Segment& x, const std::string& task, const std::string& unit) const;
    int blockEndPos() const;                         // après la dernière section / unité hors unité
};

std::string stripDfbTypeName(const std::string& t);
bool validIdent(const std::string& s);

} // namespace xsy
