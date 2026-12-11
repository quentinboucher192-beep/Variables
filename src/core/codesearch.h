// Recherche (et remplacement) de variables dans le code du projet : sections ST, actions et
// transitions SFC, code des DFB, sections des unités, contacts / bobines / blocs des schémas LD.
//
// Le code ST est découpé en chemins d'accès : NOM, NOM.MEMBRE, NOM[INDEX], UNITE.NOM[i].CHAMP.0…
// Les commentaires (* … *) et // …, les chaînes, les littéraux (16#FF, T#5S) et les noms de
// paramètres formels d'un appel (IN := …, Q => …) sont ignorés.
//
// Requête (mode « variable ») :
//   WCOMM            la variable WCOMM, avec ou sans indice / membre, et UNITE.WCOMM
//   WCOMM[3]         seulement l'élément 3 (WCOMM[*] : n'importe quel indice)
//   MOTEUR.ETAT      le membre ETAT de MOTEUR
//   .ETAT            le membre ETAT de n'importe quelle variable (membres de DDT)
// Mode « texte » : recherche littérale, commentaires compris.
#pragma once
#include "project.h"
#include <string>
#include <vector>

namespace xsy {

struct PathComp {
    std::string text;       // normalisé : "NOM", ".MEMBRE", "[INDEX]" (sans blancs)
    size_t pos = 0, len = 0; // dans le texte d'origine (le point compris pour ".MEMBRE")
};

struct CodePath {
    std::vector<PathComp> comps;
    size_t pos = 0, len = 0;
    std::string text() const;   // chemin normalisé complet
};

// chemins d'accès d'un code ST
std::vector<CodePath> stPaths(const std::string& code);

struct PathQuery {
    std::vector<std::string> comps;
    bool member = false;    // commence par « . »
    bool valid() const { return !comps.empty(); }
};
PathQuery parsePathQuery(const std::string& q);

// la requête correspond-elle au chemin ? first/count : composants concernés
bool matchPath(const CodePath& p, const PathQuery& q, const std::vector<std::string>& unitNames, size_t& first, size_t& count);

struct CodeHit {
    int seg = -1;
    int block = -1;         // index dans Segment::code ; -1 : schéma LD
    size_t pos = 0, len = 0;// ST : partie remplaçable, dans code[block].text
    int line = 0, col = 0;  // ST : ligne / colonne (à partir de 0) ; LD : ligne / colonne de la cellule
    std::string pin;        // LD, bloc : broche ; vide = contact / bobine / nom d'instance
    bool pinInput = true;
    std::string found;      // chemin complet trouvé
    std::string context;    // ligne de code, ou description de l'élément LD
};

struct SearchOpts {
    bool text = false;      // recherche littérale
    bool matchCase = false; // mode texte
};

std::vector<CodeHit> searchCode(const Project& p, const std::string& query, const SearchOpts& o);

// remplace la partie trouvée de chaque occurrence par repl ; renvoie le nombre de remplacements
// (les occurrences doivent venir d'une recherche sur ce même état du projet)
int replaceHits(Project& p, const std::vector<CodeHit>& hits, const std::string& repl, std::string& err);

// formule d'une copie : un texte qui commence par « = » est évalué comme dans la grille
// (N() = n, INDICE() = index si hasIndex, $NOM = paramètre) ; sinon le texte est rendu tel quel
bool copyFormula(const std::string& cell, long n, std::string& out, std::string& err, long index = 0, bool hasIndex = false,
                 const CopyParams* params = nullptr);

// indices (première dimension) d'un tableau dans un code ST, distincts : littéraux triés, puis calculés
struct IndexUse {
    std::string text;       // tel qu'écrit (sans espaces autour)
    bool literal = false;
    long value = 0;
    int count = 0;
};
std::vector<IndexUse> arrayIndexUses(const std::string& code, const std::string& var, const std::vector<std::string>& units);
void indexStats(IndexRule& r, const std::vector<IndexUse>& uses);   // remplit r.literals
std::string indexKey(const std::string& indexText);                // majuscules, sans espaces

// nouvel indice d'une copie (n = 1, 2…) pour un indice d'origine
bool newIndex(const IndexRule& r, const std::string& orig, long n, const CopyParams& params, std::string& out, std::string& err);

// recalcule les indices des tableaux désignés par les règles, dans un code ST
std::string shiftIndices(const std::string& code, const std::vector<IndexRule>& rules, long n, const std::vector<std::string>& units,
                         std::vector<std::string>* warn, const CopyParams& params = CopyParams());

} // namespace xsy
