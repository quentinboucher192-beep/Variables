// Formules façon Excel : =CONCAT("ANT"; TEXTE(N()+1;"00")), références A14, $A$14, plages A1:A5,
// et référence par chemin {GW_REQ[1].ESCLAVE}D quand la ligne visée est repliée.
//
// Une formule est gardée sous une forme interne où chaque référence désigne la CELLE visée
// (variable + chemin + colonne), pas un numéro de ligne : replier ou insérer des lignes ne la casse pas.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace xsy {

struct CellRef {
    uint64_t var = 0;
    std::string path;
    int col = 0;
    bool absRow = false, absCol = false;
};

struct Value {
    enum Kind { Num, Str, Bool, Err, Empty } kind = Empty;
    double num = 0;
    std::string str;
    bool b = false;
    static Value number(double d) { Value v; v.kind = Num; v.num = d; return v; }
    static Value text(std::string s) { Value v; v.kind = Str; v.str = std::move(s); return v; }
    static Value boolean(bool x) { Value v; v.kind = Bool; v.b = x; return v; }
    static Value error(std::string e) { Value v; v.kind = Err; v.str = std::move(e); return v; }
    std::string toString() const;
};

// Ce que la formule peut demander à la grille.
struct FormulaHost {
    // conversion des références A1 <-> cellules (lignes affichées, colonnes par lettre)
    std::function<bool(long rowNumber, int colIndex, CellRef& out)> resolveA1;      // ligne 1-basée, colonne 0-basée par lettre
    std::function<bool(const std::string& pathText, int colIndex, CellRef& out)> resolvePath;
    std::function<long(const CellRef&)> rowNumberOf;                               // 0 si la ligne n'est pas affichée
    std::function<int(const CellRef&)> colIndexOf;                                 // index de lettre de la colonne
    std::function<std::string(const CellRef&)> pathTextOf;                         // "GW_REQ[1].ESCLAVE"
    std::function<Value(const CellRef&)> valueOf;                                  // valeur d'une cellule
    std::function<std::vector<CellRef>(const CellRef& a, const CellRef& b)> range; // cellules d'une plage
};

// Contexte de la cellule évaluée.
struct EvalContext {
    CellRef self;
    long n = 0;               // rang dans la série étirée
    long rowNumber = 0;       // LIGNE()
    int colNumber = 0;        // COLONNE() (1-basé)
    std::string name;         // NOM()
    std::string path;         // CHEMIN()
    std::string parent;       // PARENT()
    std::string type;         // TYPE()
    long index = 0;           // INDICE()
    bool hasIndex = false;
};

std::string columnLetters(int index);          // 0 -> A, 25 -> Z, 26 -> AA
int columnIndexFromLetters(const std::string&); // -1 si invalide

// Texte saisi ("=A1&...") -> forme interne. Renvoie false et un message si une référence est invalide.
bool formulaToInternal(const std::string& text, const FormulaHost& host, std::string& internal, std::string& err);
// Forme interne -> texte affiché (références recalculées selon les lignes affichées).
std::string formulaToDisplay(const std::string& internal, const FormulaHost& host);
// Recopie d'une formule décalée de rowDelta lignes affichées (références relatives).
std::string formulaShift(const std::string& internal, long rowDelta, const FormulaHost& host);
// Références de la formule (pour les dépendances).
std::vector<CellRef> formulaRefs(const std::string& internal);
// Évaluation.
Value formulaEval(const std::string& internal, const FormulaHost& host, const EvalContext& ctx);

// Liste des fonctions (nom FR, alias EN, description, exemple) : sert aussi à l'aide.
struct FunctionDoc { const char* name; const char* alias; const char* category; const char* description; const char* example; };
const std::vector<FunctionDoc>& functionDocs();

// Utilitaires partagés avec l'étirement.
std::string incrementLastNumber(const std::string& s, long long delta, bool* found = nullptr);
bool lastNumber(const std::string& s, size_t& pos, size_t& len, long long& value);
std::string formatNumber(double d);
std::string formatDuration(long long ms);

} // namespace xsy
