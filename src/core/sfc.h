// Grafcet (SFC) Control Expert : séquence linéaire d'étapes et de transitions, terminée par un renvoi.
//
// <networkSFC> place chaque objet sur une grille (objPosition). Une séquence simple a ses étapes en
// posY = y0, y0+2, …, ses transitions entre deux, et un renvoi (jumpSFC) en dessous de la dernière.
// Les actions et conditions sont des sections ST (actionSource / transitionSource) nommées.
// Les divergences (ET / OU) ne sont pas éditées ici : le graphe reste alors modifiable en XML.
#pragma once
#include <string>
#include <vector>

namespace xsy {

struct SfcAction {
    std::string qualifier;   // N, P1, P0, S, R…
    std::string name;        // section ST de l'action
    std::string raw;         // XML d'origine (conservé : durées des actions L / D…)
};

struct SfcStep {
    std::string name;
    bool initial = false;
    std::vector<SfcAction> actions;
    std::string raw, literals;   // XML d'origine de l'étape et de <literals>
    bool dirty = true;           // à régénérer (sinon : XML d'origine, position mise à jour)
};

struct SfcTrans {
    std::string name;            // section ST de la condition
    bool invert = false;
    std::string raw;
    bool dirty = true;
};

struct SfcChart {
    int x = 1, y0 = 1;
    std::vector<SfcStep> steps;
    std::vector<SfcTrans> trans;   // trans[i] suit steps[i]
    std::string jump;              // étape visée par le renvoi final
    bool editable = true;
    std::string why;

    int find(const std::string& step) const;
    std::vector<std::string> problems() const;
};

SfcChart parseSfc(const std::string& sectionXml);
std::string sfcNetworkXml(const SfcChart& c, const std::string& eol, int baseIndent);

} // namespace xsy
