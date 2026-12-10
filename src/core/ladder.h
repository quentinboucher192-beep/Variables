// Ladder (LD) Control Expert : grille de cellules, lecture et écriture du XML <networkLD>.
//
// Le format d'échange décrit chaque ligne du schéma (<typeLine>) comme une suite de cellules :
//   emptyCell nbCells, HLink nbCells, contact, coil, shortCircuit { VLink + élément }, FFBBlock…
// et les lignes vides comme <emptyLine nbRows>. Les commentaires (<textBox>) sont placés en absolu.
// On édite les contacts, bobines et liaisons ; les blocs (FFB) et commentaires existants sont
// conservés tels quels et repositionnés si des lignes sont insérées au-dessus d'eux.
#pragma once
#include <string>
#include <vector>

namespace xsy {

struct LdCell {
    enum K { Empty, HLink, Contact, Coil, Block } k = Empty;
    std::string type;     // contact : openContact closedContact PContact NContact ; bobine : coil setCoil resetCoil
    std::string var;      // variable du contact ou de la bobine ; bloc : nom d'instance
    bool vlink = false;   // liaison verticale sur le bord droit de la cellule, vers la ligne du dessous
    // bloc (FFB) : XML d'origine, largeur en cellules, hauteur en lignes, type
    std::string raw, blockType;
    int span = 1, height = 1;
    int covered = 0;      // 1 : couverte par un bloc de la même ligne ; 2 : sous un bloc (lignes suivantes)
};

struct LdExtra {          // élément conservé tel quel (commentaire…), positionné en absolu
    std::string raw;
    int x = 0, y = 0;
};

struct LdGrid {
    int cols = 11;
    std::vector<std::vector<LdCell>> rows;
    std::vector<LdExtra> extras;
    bool editable = true;
    std::string why;      // si non modifiable : pourquoi

    void ensureRows(int n);
    void insertRow(int at);
    void deleteRow(int at);
    void clearCell(int r, int c);
    void recomputeCover();
    std::vector<std::string> problems() const;   // contrôles avant export
};

// Lit le premier <networkLD> du texte d'une section LD.
LdGrid parseLd(const std::string& sectionXml);
// Contenu de <networkLD>…</networkLD> (balises comprises), indenté à partir de baseIndent tabulations.
std::string ldNetworkXml(const LdGrid& g, const std::string& eol, int baseIndent);

// broches d'un bloc FFB (XML <FFBBlock>)
struct LdPin { std::string formal, value; bool input = true; };
std::vector<LdPin> ldPins(const std::string& blockXml);
std::string ldSetPin(const std::string& blockXml, const std::string& formal, bool input, const std::string& value);

const char* ldContactLabel(const std::string& type);
const char* ldCoilLabel(const std::string& type);

} // namespace xsy
