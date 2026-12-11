// Aide à la saisie dans le code (ST, variables LD) : propositions selon ce qui précède le curseur.
// Le chemin est suivi à n'importe quelle profondeur : VAR, VAR.MEMBRE, TAB[i].MEMBRE[2].X, UNITE.VAR,
// instance de DFB (entrées, sorties, publiques), blocs de bibliothèque (TON.Q, CTU.CV…), bits d'un entier (.0…).
#pragma once
#include <map>
#include <string>
#include <vector>
#include "document.h"

namespace xsy {

struct CompVar {
    std::string name, type, comment, group;   // group : « entrée », « publique »… (affichage)
};

struct CompScope {
    const Document* doc = nullptr;            // types (DDT, DFB) et, si globals, variables globales
    bool globals = true;                      // variables globales visibles (pas dans le code d'un DFB)
    std::vector<CompVar> locals;              // variables de l'unité, ou paramètres / variables du DFB
    std::map<std::string, std::vector<CompVar>> unitPublics;   // UNITE (nom d'origine) -> variables publiques
    bool keywords = true;                     // mots-clés et fonctions ST
    std::vector<std::string> functions;       // fonctions du projet (EF), en plus des fonctions standard
};

enum CompKind { CK_LOCAL, CK_VAR, CK_UNIT, CK_MEMBER, CK_BIT, CK_FUNC, CK_KEYWORD };

struct CompItem {
    std::string text;       // texte inséré
    std::string type;       // type affiché
    std::string detail;     // commentaire, groupe
    int kind = CK_VAR;
    int score = 0;          // 0 : commence par le préfixe, 1 : le contient
};

struct CompResult {
    bool active = false;     // un contexte de complétion a été reconnu
    size_t start = 0;        // position (dans before) du préfixe à remplacer
    std::string prefix;      // texte tapé du dernier élément
    std::string owner;       // chemin résolu avant le dernier élément (« ANT01.Q » …), vide à la racine
    std::string ownerType;   // type de ce chemin
    std::vector<CompItem> items;
};

// before : texte avant le curseur (au moins la ligne courante). force : Ctrl+Espace (propose même sans préfixe).
CompResult complete(const CompScope& sc, const std::string& before, bool force = false, size_t limit = 300);

// type d'un chemin « A.B[3].C » (vide si inconnu)
std::string pathType(const CompScope& sc, const std::string& path);

// membres accessibles d'un type : champs de DDT, entrées / sorties / publiques de DFB, broches des blocs
// de bibliothèque, bits d'un entier
std::vector<CompVar> typeMembers(const CompScope& sc, const std::string& type);

// le curseur (fin de code) est-il dans un commentaire (* *) / // ou une chaîne ?
bool inCommentOrString(const std::string& code);

} // namespace xsy
