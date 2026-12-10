// La grille : variables + éléments dépliés en lignes, colonnes (Nom, Type, Adresse, Init., Commentaire,
// attributs, colonnes de travail), formules, étirement, presse-papier, recherche, validation, annuler.
#pragma once
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "document.h"
#include "formula.h"

namespace xsy {

enum class ColKind { Name, Type, Address, Init, Comment, Attr, Work };

struct Column {
    int id = 0;               // identifiant stable (sert de lettre : A = 0…)
    ColKind kind = ColKind::Work;
    std::string title;        // titre affiché
    std::string attrName;     // pour ColKind::Attr
    float width = 120;
    bool visible = true;
};

struct RowKey {
    uint64_t var = 0;
    std::string path;         // "" = la variable, sinon "[1].ESCLAVE"
    bool operator<(const RowKey& o) const { return var != o.var ? var < o.var : path < o.path; }
    bool operator==(const RowKey& o) const { return var == o.var && path == o.path; }
    std::string str() const { return std::to_string(var) + "|" + path; }
};

struct Row {
    RowKey key;
    int depth = 0;
    std::string label;        // nom de la variable ou "[3]" / "ESCLAVE"
    std::string type;
    std::string section;      // "entrée" / "sortie" / "public" pour un DFB
    bool container = false;   // a des enfants
    bool expanded = false;
    bool isIndex = false;
    long index = 0;           // indice de l'élément (1re dimension)
    long childIndex = 0;      // position parmi les frères
};

enum class Severity { Warning, Error };
struct Issue {
    RowKey row;
    int col = 0;
    Severity sev = Severity::Error;
    std::string message;
};

struct CellExtra {
    std::string formula;      // forme interne ("=…"), vide si aucune
    std::string work;         // valeur saisie dans une colonne de travail
    std::string cache;        // dernier résultat de la formule
    long n = 0;               // rang dans une série étirée (N())
};

// ---- Dupliquer un groupe de variables : chaque nombre du nom, de l'adresse et du commentaire suit une règle.
struct NumPart { size_t pos = 0, len = 0; long long value = 0; };
std::vector<NumPart> splitNumbers(const std::string& s);   // suites de chiffres d'un texte

struct PartRule {
    enum Mode { Series, PerCopy, Keep, Formula, FollowName } mode = Series;   // FollowName : même nombre que dans le nom
    long long step = 1;          // PerCopy : +step à chaque copie
    std::string formula;         // Formula : variables K, I, M, N, R, V (voir groupFormulaHelp)
};

struct GroupDupOptions {
    int copies = 1;
    bool atEnd = false;                          // sinon : à la suite du groupe
    std::vector<PartRule> nameRules, commentRules, addressRules;   // une règle par n° de nombre (de gauche à droite)
    enum AddrMode { AddrNext, AddrRules, AddrSame, AddrEmpty } addressMode = AddrNext;
};

struct GroupDupRow {
    uint64_t source = 0;
    int copy = 0, index = 0;     // n° de copie (1..N), position dans le groupe (0..M-1)
    std::string name, type, address, comment;
    bool nameTaken = false, addressTaken = false;
    std::string error;           // formule invalide…
};

// Adresse suivante selon la zone et le type : %MW10.15 → %MW11.0, %MW10 (DINT) → %MW12, %MD4 → %MD6, %I0.3.44 → %I0.3.45
std::string nextAddress(const std::string& address, const std::string& type);
std::string nextAddress(const std::string& address, long units);   // units : bits ou mots occupés par la variable précédente
const char* groupFormulaHelp();

// ---- Carte mémoire : où chaque variable adressée est rangée, chevauchements, zones libres.
// Les zones mot (%MW/%MD/%MF, %KW…, %SW…) se comptent en bits (16 par mot) pour placer aussi les %MWi.j.
enum MemZone { ZoneM, ZoneMW, ZoneKW, ZoneS, ZoneSW, ZoneIO, ZoneCount };
const char* memZoneName(int zone);           // "%M", "%MW", …
bool memZoneIsWords(int zone);
std::string memAddress(int zone, long long bit, bool asBit = false);   // 16*10+3 → "%MW10" (ou "%MW10.3")

struct MemSpan {
    uint64_t var = 0;
    int zone = ZoneM;
    long long start = 0, len = 0;   // en bits
    bool wordBit = false;           // %MWi.j (bit d'un mot) : un mot et ses bits peuvent se superposer sans conflit
    std::string address;            // ZoneIO : adresse topologique normalisée
    long long end() const { return start + len; }
};

struct MemOverlap {
    uint64_t a = 0, b = 0;          // a est rangée avant b
    int zone = ZoneM;
    long long start = 0, len = 0;   // partie commune (bits)
};

// Filtre d'une colonne (comme le filtre automatique d'Excel) : valeurs cochées et/ou une ou deux conditions.
struct ColumnFilter {
    bool useValues = false;              // sinon toutes les valeurs passent
    std::set<std::string> values;        // valeurs retenues (texte affiché ; "" = cellules vides)
    enum Op { None, Contains, NotContains, StartsWith, EndsWith, Equals, NotEquals, Greater, GreaterEq, Less, LessEq, Regex, Empty, NotEmpty };
    Op op1 = None, op2 = None;
    std::string text1, text2;
    bool both = true;                    // ET (sinon OU) entre les deux conditions
    bool active() const { return useValues || op1 != None || op2 != None; }
};
const char* filterOpName(int op);

enum class Filter { All, Arrays, DdtInstances, DfbInstances, Addressed, Errors };

struct DuplicateOptions {
    int count = 1;
    std::string namePattern;      // "DI_ANT{n:00}_DEF_DISJ" ; vide = incrément du dernier nombre
    long start = 1, step = 1;
    int addressMode = 0;          // 0 = +pas sur le dernier champ, 1 = identique, 2 = vide
    std::string commentPattern;   // "Défaut… {n}" ; vide = incrément du dernier nombre
    bool copyAttributes = true;
};

class Sheet {
public:
    Document doc;
    std::vector<Column> columns;
    std::vector<Row> rows;                    // lignes affichées
    std::set<std::string> expanded;           // RowKey::str() des nœuds dépliés
    std::map<std::pair<std::string, int>, CellExtra> extras;
    Filter filter = Filter::All;
    std::string quickFilter;                  // filtre texte de la liste
    std::map<int, ColumnFilter> colFilters;   // filtres par colonne (id de colonne)
    bool filtersCleared = false;              // revealRow a dû effacer des filtres pour montrer une ligne
    std::vector<Issue> issues;
    std::map<std::pair<std::string, int>, size_t> issueAt;
    std::string filePath;
    bool modified = false;

    void load(Document d, const std::string& path);
    void setupColumns();
    void rebuildRows();
    void toggle(int rowIndex);
    void setExpanded(const RowKey& k, bool on);
    void expandAll(bool on);
    int rowOf(const RowKey& k) const;         // -1 si non affichée

    // cellules
    const Column* column(int id) const;
    int columnIndex(int id) const;            // position dans columns
    int letterIndex(int colId) const { return colId; }
    bool editable(const RowKey& k, int colId) const;
    std::string value(const RowKey& k, int colId) const;   // valeur affichée
    std::string raw(const RowKey& k, int colId) const;     // formule (affichée) ou valeur
    bool isFormula(const RowKey& k, int colId) const;
    bool inheritedComment(const RowKey& k) const;   // élément sans commentaire propre (affiche celui du type)
    // Saisie : texte (une formule si commence par '='). Renvoie "" ou un message.
    std::string set(const RowKey& k, int colId, const std::string& text, long n = 0, bool recalc = true);
    std::string setInternalFormula(const RowKey& k, int colId, const std::string& internal, long n);
    void recalc();

    // formules
    FormulaHost host() const;
    EvalContext context(const RowKey& k, int colId) const;
    std::string pathText(const RowKey& k) const;
    std::string internalFormula(const RowKey& k, int colId) const;

    // structure
    int addWorkColumn(const std::string& title = "");
    void removeColumn(int colId);
    uint64_t insertVariable(int position, const std::string& name = "", const std::string& type = "INT");
    void deleteVariables(const std::vector<uint64_t>& ids);
    std::vector<uint64_t> duplicate(uint64_t id, const DuplicateOptions& o);
    GroupDupOptions groupDefaults(const std::vector<uint64_t>& ids) const;
    std::vector<GroupDupRow> groupPreview(const std::vector<uint64_t>& ids, const GroupDupOptions& o) const;
    std::vector<uint64_t> groupDuplicate(const std::vector<uint64_t>& ids, const GroupDupOptions& o, std::string& err);
    long storageUnits(const std::string& type, bool bits) const;   // taille en bits (zones bit) ou en mots
    long storageBytes(const std::string& type) const;               // octets (DDT : champs alignés sur 16 bits)
    std::vector<long> ddtFieldOffsets(const std::string& type) const;   // décalage en octets de chaque champ d'un DDT (vide sinon)

    // carte mémoire
    bool spanFor(const std::string& address, const std::string& type, MemSpan& out) const;
    std::vector<MemSpan> memorySpans() const;
    std::vector<MemOverlap> memoryOverlaps(const std::vector<MemSpan>& spans) const;
    // 1re zone libre d'au moins lenBits bits dans la zone, à partir de « from », départ multiple de « align » (bits)
    long long firstFree(const std::vector<MemSpan>& spans, int zone, long long lenBits, long long from, long long align) const;
    std::vector<std::string> duplicatePreview(uint64_t id, const DuplicateOptions& o, std::vector<std::string>* addresses = nullptr,
                                              std::vector<std::string>* comments = nullptr, int* conflicts = nullptr) const;
    std::string resizeArray(uint64_t id, long lo, long hi, int newMode /*0 copie dernier, 1 vides, 2 étirer*/);
    std::string insertArrayElement(uint64_t id, long index, bool after);
    std::string deleteArrayElement(uint64_t id, long index);
    std::string convertToArray(uint64_t id, long lo, long hi);

    // étirement (poignée) : de la sélection [r0..r1]×[c0..c1] (lignes affichées) jusqu'à la ligne rTarget
    struct FillPlan {
        enum Mode { None, Overwrite, NewVariables, ExtendArray } mode = None;
        int count = 0;            // lignes ajoutées / remplies
        std::string summary;      // texte de l'infobulle
        std::vector<std::string> preview;   // aperçu des nouvelles valeurs (1re colonne)
    };
    FillPlan planFill(int r0, int r1, const std::vector<int>& colIds, int rTarget, bool copyOnly) const;
    void applyFill(int r0, int r1, const std::vector<int>& colIds, int rTarget, bool copyOnly);

    // presse-papier
    std::string copyText(int r0, int r1, const std::vector<int>& colIds) const;
    // Colle un tableau de texte à partir de (row, colId). Crée des variables si on dépasse la fin (colonne Nom).
    std::string paste(int row, const std::vector<int>& colIds, const std::vector<std::vector<std::string>>& cells, bool valuesOnly = false);
    std::string pasteAsNewVariables(int afterRow, const std::vector<ColKind>& mapping, const std::vector<std::vector<std::string>>& cells, bool header);
    std::string pasteXml(const std::string& xml, int afterRow);
    std::string selectionXsy(const std::vector<uint64_t>& ids) const;

    // recherche
    struct Match { RowKey row; int col; std::string text; };
    struct FindOptions {
        bool matchCase = false, wholeWord = false, regex = false, includeCollapsed = true;
        int colId = -1;
        bool visibleOnly = false;            // seulement les variables affichées (filtres)
        bool selectionOnly = false;          // seulement dans scopeRows × scopeCols (sélection figée à l'ouverture)
        std::set<std::string> scopeRows;     // RowKey::str() des lignes sélectionnées
        std::set<int> scopeCols;             // colonnes sélectionnées
    };
    bool inScope(const RowKey& k, int col, const FindOptions& o) const;
    std::vector<Match> find(const std::string& what, const FindOptions& o) const;
    int replaceAll(const std::string& what, const std::string& with, const FindOptions& o);
    bool replaceOne(const Match& m, const std::string& what, const std::string& with, const FindOptions& o);
    std::string revealRow(const RowKey& k);   // déplie les parents pour afficher la ligne

    // tri des variables (l'ordre du fichier change ; Ctrl+Z l'annule). Clés : (colonne, croissant) ;
    // colonne SORT_IMPORT = ordre d'import. ids vides = toutes les variables, sinon seulement celles-ci, dans leurs places.
    static constexpr int SORT_IMPORT = -100;
    struct SortKey { int colId = 0; bool ascending = true; };
    int sortVariables(const std::vector<SortKey>& keys, const std::vector<uint64_t>& ids = {});
    int compareForSort(const RowKey& a, const RowKey& b, int colId) const;
    int compareText(const std::string& x, const std::string& typeX, const std::string& y, const std::string& typeY, int colId) const;

    // filtres par colonne
    bool passesColumnFilters(const Variable& v, int exceptCol = -1) const;
    bool matchesColumnFilter(const Variable& v, int colId, const ColumnFilter& f) const;
    // valeurs distinctes d'une colonne parmi les variables qui passent les AUTRES filtres : (valeur, nombre), triées
    std::vector<std::pair<std::string, int>> distinctValues(int colId) const;
    int activeColumnFilters() const;
    bool passesFilter(const Variable& v) const;        // filtre du panneau + filtre texte + filtres de colonnes
    bool passesPanelFilter(const Variable& v) const;   // filtre du panneau + filtre texte seulement
    void clearColumnFilters();
    bool isVisible(const Variable& v) const { return passesFilter(v); }   // <0, 0, >0 (vides en dernier : géré par l'appelant)

    // validation
    uint64_t revision = 0;   // +1 à chaque validation (donc après chaque modification)
    void validate();
    const Issue* issue(const RowKey& k, int colId) const;
    int errorCount() const, warningCount() const;

    // annuler / rétablir
    void checkpoint(const std::string& label);
    bool undo(); bool redo();
    bool canUndo() const { return !undoStack.empty(); }
    bool canRedo() const { return !redoStack.empty(); }
    std::string undoLabel() const { return undoStack.empty() ? "" : undoStack.back().label; }

    // statistiques
    int countArrays() const, countDdt() const, countDfb() const, countAddressed() const;
    std::string save() const { return doc.save(); }

private:
    struct Snapshot { std::string label; std::vector<Variable> vars; std::map<std::pair<std::string, int>, CellExtra> extras; std::vector<Column> columns; uint64_t nextId; };
    std::vector<Snapshot> undoStack, redoStack;
    Snapshot snap(const std::string& label) const;
    void restore(const Snapshot& s);
    void addChildren(const Variable& v, const std::string& path, const std::string& type, int depth);
    std::string setDirect(const RowKey& k, int colId, const std::string& v);
    std::vector<std::string> seriesFor(const std::vector<RowKey>& src, int colId, int count, bool copyOnly, std::vector<std::string>* formulas, long* nStart) const;
};

// Séries d'étirement : continue une suite de valeurs (nombres, textes numérotés, adresses).
std::vector<std::string> continueSeries(const std::vector<std::string>& samples, int count, bool copyOnly);
// Motif {n} / {n:00}
std::string applyPattern(const std::string& pattern, long n);
// Tableau de texte (Excel / Bloc-notes) <-> cellules.
std::vector<std::vector<std::string>> parseClipboardTable(const std::string& text);
std::string formatClipboardTable(const std::vector<std::vector<std::string>>& cells);
bool looksLikeXsy(const std::string& text);

} // namespace xsy
