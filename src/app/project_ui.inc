// Onglet « Projet » : projet Control Expert complet (XEF / ZEF). Inclus dans app.cpp (espace de noms anonyme).

// ------------------------------------------------------------------ état

struct ProjUI {
    bool has = false;
    Project p;
    std::string path;
    bool modified = false;
    // sélection dans l'arbre
    enum Node { N_NONE, N_CONFIG, N_VARS, N_SEG, N_LIB } node = N_NONE;
    std::string selTag, selName, selUnit;   // selUnit : unité de la section choisie
    int selBlock = 0;              // bloc de code choisi (SFC, DFB)
    int view = 0;                  // 0 vue normale, 1 XML
    bool reveal = false;           // déplier l'arbre jusqu'à la sélection
    std::vector<Project> undo, redo;
    std::vector<std::string> undoLbl, redoLbl;
    // éditeurs de code
    struct Ed {
        std::unique_ptr<TextEditor> te;
        std::string loaded;
        std::vector<std::pair<int, int>> packs;   // paquets (Ctrl + sélection) : lignes l0..l1, triés
        std::string packsText;                    // texte sur lequel les paquets ont été pris
        bool ctrlDown = false;
        ImVec2 clickPos;
    };
    std::map<std::string, Ed> eds;
    // XML brut
    std::unique_ptr<TextEditor> xml;
    std::string xmlFor, xmlErr;
    // dialogues
    enum Ask { A_NONE, A_NEW_ST, A_NEW_LD, A_NEW_SFC, A_DUP, A_RENAME, A_NEW_DDT, A_NEW_DFB, A_RENAME_TYPE, A_NEW_UNIT, A_DELETE } ask = A_NONE;
    bool openAsk = false;
    char nameBuf[64] = {0};
    std::string askErr, askTarget;
    // DFB : groupe affiché
    int dfbGroup = 0;
    bool newDfbCodeAsk = false;
    float lastCodeChange = 0;
} P;

struct TabSlot { bool hasSheet = false; Sheet sheet; Pos anchor, cur; std::string quick; };
TabSlot gOther;

// Variables d'une unité : la grille de l'onglet XSY (st.sheet) affiche le groupe de variables de l'unité
// le temps de sa vue ; la table des variables du projet attend dans UG.held. Chaque modification de la
// grille est reportée dans le XML de l'unité (une seule étape d'annulation du projet par visite).
struct UnitGridSlot {
    Sheet sheet;
    Pos anchor, cur;
    std::string unit, tag, syncedRaw, quick;
    uint64_t rev = 0;
    bool built = false, snap = false;
};
struct UnitGrid {
    std::map<std::string, UnitGridSlot> slots;   // « UNITÉ|tag »
    std::string active;                          // clé de la grille affichée, vide = table du projet
    Sheet held;
    Pos heldAnchor, heldCur;
    std::string heldQuick;
    bool used = false;
} UG;

bool projModified();
Sheet& projSheet() { return gTab == 1 ? (UG.active.empty() ? st.sheet : UG.held) : gOther.sheet; }
bool projModified() { return P.has && (P.modified || projSheet().modified); }

void projSnapshot(const std::string& label);
void updateTitle();

void ugSync() {
    if (UG.active.empty()) return;
    UnitGridSlot& sl = UG.slots[UG.active];
    if (st.sheet.revision == sl.rev) return;
    sl.rev = st.sheet.revision;
    int seg = P.p.unitVars(sl.unit, sl.tag, false);
    if (seg < 0) {
        if (st.sheet.doc.vars.empty() || P.p.unitHeader(sl.unit) < 0) return;
        if (!sl.snap) { projSnapshot("Variables de " + sl.unit); sl.snap = true; }
        seg = P.p.unitVars(sl.unit, sl.tag, true);
    }
    Segment before = P.p.segs[seg];
    if (!P.p.setVarGroupDoc(seg, st.sheet.doc)) return;
    if (!sl.snap) {
        Segment after = P.p.segs[seg];
        P.p.segs[seg] = before;
        projSnapshot("Variables de " + sl.unit);
        P.p.segs[seg] = after;
        sl.snap = true;
    }
    sl.syncedRaw = P.p.segs[seg].raw;
    P.modified = true;
    updateTitle();
}

void ugResetView() {
    st.editing = false;
    st.findResults.clear();
    st.findIndex = -1;
    gMap.rev = (uint64_t)-1;
}

// rend la grille au projet
void ugLeave() {
    if (UG.active.empty()) return;
    ugSync();
    UnitGridSlot& sl = UG.slots[UG.active];
    sl.sheet = std::move(st.sheet);
    sl.anchor = st.anchor;
    sl.cur = st.cur;
    sl.quick = st.quickBuf;
    sl.snap = false;
    st.sheet = std::move(UG.held);
    UG.held = Sheet();
    st.anchor = UG.heldAnchor;
    st.cur = UG.heldCur;
    std::snprintf(st.quickBuf, sizeof st.quickBuf, "%s", UG.heldQuick.c_str());
    UG.active.clear();
    ugResetView();
}

void ugClear() { ugLeave(); UG.slots.clear(); }

void ugBuild(Sheet& sh, UnitGridSlot& sl, int seg) {
    Document d;
    std::string err;
    if (seg < 0 || !P.p.varGroupDoc(seg, d, err)) {
        const std::string& e = P.p.eol;
        Document::load("<VariablesExchangeFile>" + e + "<dataBlock>" + e + "\t\t</dataBlock>" + e + "</VariablesExchangeFile>" + e, d, err);
        d.eol = e;
        d.indent = "\t\t\t";
        P.p.syncTypes(d);
    }
    sh = Sheet();
    sh.load(std::move(d), P.path);
    sl.syncedRaw = seg >= 0 ? P.p.segs[seg].raw : std::string();
    sl.rev = sh.revision;
    sl.built = true;
    sl.snap = false;
}

// affiche (prête) la grille des variables d'une unité ; à appeler à chaque image de la vue
void ugShow(const std::string& unit, const std::string& tag) {
    std::string key = toUpper(unit) + "|" + tag;
    if (UG.active != key) ugLeave();
    UG.used = true;
    int seg = P.p.unitVars(unit, tag, false);
    std::string raw = seg >= 0 ? P.p.segs[seg].raw : std::string();
    UnitGridSlot& sl = UG.slots[key];
    sl.unit = unit;
    sl.tag = tag;
    if (UG.active.empty()) {
        if (!sl.built || sl.syncedRaw != raw) ugBuild(sl.sheet, sl, seg);
        else {   // types du projet peut-être changés depuis
            P.p.syncTypes(sl.sheet.doc);
            sl.sheet.rebuildRows();
            sl.sheet.validate();
            sl.rev = sl.sheet.revision;
        }
        UG.held = std::move(st.sheet);
        UG.heldAnchor = st.anchor;
        UG.heldCur = st.cur;
        UG.heldQuick = st.quickBuf;
        st.sheet = std::move(sl.sheet);
        sl.sheet = Sheet();
        st.anchor = sl.anchor;
        st.cur = sl.cur;
        std::snprintf(st.quickBuf, sizeof st.quickBuf, "%s", sl.quick.c_str());
        UG.active = key;
        ugResetView();
    } else if (sl.syncedRaw != raw) {   // changé ailleurs (annuler du projet, XML…)
        ugBuild(st.sheet, sl, seg);
        st.anchor = st.cur = Pos();
        ugResetView();
    }
}

void switchTab(int t) {
    if (t == gTab) return;
    ugLeave();
    st.editing = false;
    std::swap(st.hasSheet, gOther.hasSheet);
    std::swap(st.sheet, gOther.sheet);
    std::swap(st.anchor, gOther.anchor);
    std::swap(st.cur, gOther.cur);
    std::string q = st.quickBuf;
    std::snprintf(st.quickBuf, sizeof st.quickBuf, "%s", gOther.quick.c_str());
    gOther.quick = q;
    st.findResults.clear();
    st.findIndex = -1;
    gMap.rev = (uint64_t)-1;
    gTab = t;
    updateTitle();
}

// ------------------------------------------------------------------ langage ST pour l'éditeur

const TextEditor::LanguageDefinition& stLanguage() {
    static TextEditor::LanguageDefinition L;
    static bool init = false;
    if (init) return L;
    init = true;
    static const char* kw[] = {"IF", "THEN", "ELSE", "ELSIF", "END_IF", "FOR", "TO", "BY", "DO", "END_FOR", "WHILE", "END_WHILE", "REPEAT", "UNTIL",
                               "END_REPEAT", "CASE", "OF", "END_CASE", "AND", "OR", "XOR", "NOT", "MOD", "TRUE", "FALSE", "RETURN", "EXIT", "JUMP",
                               "if", "then", "else", "elsif", "end_if", "for", "to", "by", "do", "end_for", "while", "end_while", "repeat", "until",
                               "end_repeat", "case", "of", "end_case", "and", "or", "xor", "not", "mod", "true", "false", "return", "exit"};
    for (auto k : kw) L.mKeywords.insert(k);
    static const char* fn[] = {"BOOL", "INT", "DINT", "UINT", "UDINT", "REAL", "LREAL", "WORD", "DWORD", "BYTE", "TIME", "DATE", "DT", "TOD", "STRING", "EBOOL",
                               "ABS", "SQRT", "MIN", "MAX", "LIMIT", "SEL", "MUX", "MOVE", "SHL", "SHR", "ROL", "ROR", "TRUNC", "LEN", "LEFT", "RIGHT", "MID",
                               "CONCAT", "INSERT", "DELETE", "REPLACE", "FIND", "TON", "TOF", "TP", "R_TRIG", "F_TRIG", "CTU", "CTD", "CTUD", "SR", "RS",
                               "READ_VAR", "WRITE_VAR", "ADDM", "SEND_REQ", "DATA_EXCH", "SET", "RESET"};
    for (auto f : fn) {
        TextEditor::Identifier id;
        id.mDeclaration = "fonction / type de la bibliothèque";
        L.mIdentifiers.insert(std::make_pair(std::string(f), id));
    }
    L.mTokenRegexStrings.push_back(std::make_pair<std::string, TextEditor::PaletteIndex>("'[^']*'", TextEditor::PaletteIndex::String));
    L.mTokenRegexStrings.push_back(std::make_pair<std::string, TextEditor::PaletteIndex>("[tT][#][0-9a-zA-Z_.]+", TextEditor::PaletteIndex::Number));
    L.mTokenRegexStrings.push_back(std::make_pair<std::string, TextEditor::PaletteIndex>("[0-9]+[#][0-9a-fA-F_]+", TextEditor::PaletteIndex::Number));
    L.mTokenRegexStrings.push_back(std::make_pair<std::string, TextEditor::PaletteIndex>("[+-]?([0-9]+([.][0-9]*)?([eE][+-]?[0-9]+)?|[.][0-9]+([eE][+-]?[0-9]+)?)", TextEditor::PaletteIndex::Number));
    L.mTokenRegexStrings.push_back(std::make_pair<std::string, TextEditor::PaletteIndex>("%[A-Za-z]+[0-9.\\\\]*", TextEditor::PaletteIndex::PreprocIdentifier));
    L.mTokenRegexStrings.push_back(std::make_pair<std::string, TextEditor::PaletteIndex>("[a-zA-Z_][a-zA-Z0-9_]*", TextEditor::PaletteIndex::Identifier));
    L.mTokenRegexStrings.push_back(std::make_pair<std::string, TextEditor::PaletteIndex>("[\\[\\]\\{\\}\\!\\%\\^\\&\\*\\(\\)\\-\\+\\=\\~\\|\\<\\>\\?\\/\\;\\,\\.\\:]", TextEditor::PaletteIndex::Punctuation));
    L.mCommentStart = "(*";
    L.mCommentEnd = "*)";
    L.mSingleLineComment = "//";
    L.mCaseSensitive = false;
    L.mAutoIndentation = true;
    L.mName = "ST";
    return L;
}

TextEditor::Palette stPalette() {
    TextEditor::Palette p = TextEditor::GetLightPalette();
    p[(int)TextEditor::PaletteIndex::Background] = C_FIELD;
    p[(int)TextEditor::PaletteIndex::Keyword] = IM_COL32(0x1f, 0x3a, 0x93, 0xff);
    p[(int)TextEditor::PaletteIndex::Comment] = IM_COL32(0x2e, 0x7d, 0x32, 0xff);
    p[(int)TextEditor::PaletteIndex::MultiLineComment] = IM_COL32(0x2e, 0x7d, 0x32, 0xff);
    p[(int)TextEditor::PaletteIndex::KnownIdentifier] = IM_COL32(0x6a, 0x1b, 0x9a, 0xff);
    p[(int)TextEditor::PaletteIndex::PreprocIdentifier] = IM_COL32(0xa0, 0x52, 0x00, 0xff);
    p[(int)TextEditor::PaletteIndex::Number] = IM_COL32(0xa0, 0x52, 0x00, 0xff);
    p[(int)TextEditor::PaletteIndex::String] = IM_COL32(0xa0, 0x30, 0x30, 0xff);
    p[(int)TextEditor::PaletteIndex::LineNumber] = IM_COL32(0x80, 0x80, 0x80, 0xff);
    p[(int)TextEditor::PaletteIndex::Selection] = IM_COL32(0xb4, 0xc8, 0xe6, 0xff);
    p[(int)TextEditor::PaletteIndex::CurrentLineFill] = IM_COL32(0x00, 0x00, 0x00, 0x0c);
    p[(int)TextEditor::PaletteIndex::CurrentLineFillInactive] = IM_COL32(0x00, 0x00, 0x00, 0x06);
    p[(int)TextEditor::PaletteIndex::CurrentLineEdge] = IM_COL32(0x00, 0x00, 0x00, 0x20);
    return p;
}

// les variables du projet deviennent des identifiants connus (survol : type et commentaire)
void refreshIdentifiers(TextEditor& te) {
    TextEditor::LanguageDefinition L = stLanguage();
    for (auto& v : projSheet().doc.vars) {
        if (v.type == "#ELEMENT") continue;
        TextEditor::Identifier id;
        id.mDeclaration = v.name + " : " + v.type + (v.address.empty() ? "" : " AT " + v.address) + (v.comment.empty() ? "" : "\n" + v.comment);
        L.mIdentifiers[v.name] = id;
    }
    for (auto& s : P.p.segs) {
        if (s.tag != "DDTSource" && s.tag != "FBSource") continue;
        TextEditor::Identifier id;
        id.mDeclaration = std::string(s.tag == "DDTSource" ? "DDT " : "DFB ") + s.name;
        L.mIdentifiers[s.name] = id;
    }
    te.SetLanguageDefinition(L);
}

// ------------------------------------------------------------------ opérations avec annulation

void projSnapshot(const std::string& label) {
    P.undo.push_back(P.p);
    P.undoLbl.push_back(label);
    if (P.undo.size() > 40) { P.undo.erase(P.undo.begin()); P.undoLbl.erase(P.undoLbl.begin()); }
    P.redo.clear();
    P.redoLbl.clear();
    P.modified = true;
    updateTitle();
}

void projTypesChanged() {
    Sheet& sh = projSheet();
    P.p.syncTypes(sh.doc);
    sh.rebuildRows();
    sh.validate();
    for (auto& [k, e] : P.eds) if (e.te) refreshIdentifiers(*e.te);
}

void projUndo(bool redo) {
    auto& from = redo ? P.redo : P.undo;
    auto& fromL = redo ? P.redoLbl : P.undoLbl;
    auto& to = redo ? P.undo : P.redo;
    auto& toL = redo ? P.undoLbl : P.redoLbl;
    if (from.empty()) return;
    to.push_back(P.p);
    toL.push_back(fromL.back());
    P.p = from.back();
    std::string l = fromL.back();
    from.pop_back();
    fromL.pop_back();
    projTypesChanged();
    P.modified = true;
    toast(std::string(redo ? "Rétabli : " : "Annulé : ") + l);
    updateTitle();
}

int selSeg() {
    if (P.node != ProjUI::N_SEG) return -1;
    for (size_t i = 0; i < P.p.segs.size(); ++i) {
        auto& s = P.p.segs[i];
        if ((s.tag == P.selTag || (P.selTag == "section" && s.isSection())) && iequals(s.name, P.selName) &&
            (!s.isSection() || iequals(s.unit, P.selUnit))) return (int)i;
    }
    return -1;
}

void selectSeg(int i) {
    if (i < 0 || i >= (int)P.p.segs.size()) return;
    P.node = ProjUI::N_SEG;
    P.selTag = P.p.segs[i].isSection() ? "section" : P.p.segs[i].tag;
    P.selName = P.p.segs[i].name;
    P.selUnit = P.p.segs[i].unit;
    P.selBlock = 0;
    if (P.p.segs[i].isUnit()) P.dfbGroup = 0;
    P.view = 0;
    P.reveal = true;
}

// ------------------------------------------------------------------ ouverture / export

bool looksLikeProject(const std::string& text, const std::string& path) {
    std::string ext = path.size() > 4 ? toUpper(path.substr(path.size() - 4)) : "";
    if (ext == ".XEF" || ext == ".ZEF") return true;
    if (text.size() > 4 && text.compare(0, 4, "PK\x03\x04") == 0) return true;
    std::string h = text.substr(0, 4096);
    return h.find("<FEFExchangeFile") != std::string::npos || h.find("<ZEFExchangeFile") != std::string::npos;
}

void openProjectText(const std::string& text, const std::string& path) {
    Project p;
    Document d;
    std::string err;
    if (!Project::load(text, p, d, err)) { toast("Projet illisible : " + err, true); return; }
    switchTab(1);
    ugClear();
    P = ProjUI();
    P.has = true;
    P.p = std::move(p);
    P.path = path;
    st.sheet = Sheet();
    st.sheet.load(std::move(d), path);
    P.p.syncTypes(st.sheet.doc);
    st.sheet.rebuildRows();
    st.sheet.validate();
    st.hasSheet = true;
    resetView();
    P.node = ProjUI::N_VARS;
    auto secs = P.p.sections();
    if (!secs.empty()) selectSeg(secs[0]);
    if (!path.empty()) addRecent(path);
    toast("Projet chargé : " + std::to_string(secs.size()) + " sections · " + std::to_string(P.p.ofTag("DDTSource").size()) + " DDT · " +
          std::to_string(P.p.ofTag("FBSource").size()) + " DFB · " + std::to_string(st.sheet.doc.vars.size()) + " variables" + (P.p.zipped ? " (ZEF)" : ""));
    updateTitle();
}

void commitEditors();
void openCodeFind(bool replace);
void openDupSubst(int mode, int seg, const std::string& text, int block = -1, int l0 = -1, int l1 = -1);
void openDupSubstPacks(int seg, int block, const std::vector<std::pair<int, int>>& packs);
void codeFindFor(const std::string& word);
void sectionCtx(int i);

bool exportProjectTo(const std::string& path) {
    commitEditors();
    Project p = P.p;
    // l'extension choisie décide du format
    std::string ext = path.size() > 4 ? toUpper(path.substr(path.size() - 4)) : "";
    if (ext == ".ZEF" && !p.zipped) {
        p.zipped = true;
        std::string base = plat::fileName(path);
        base = base.substr(0, base.size() - 4);
        p.zip = {ZipEntry{base + ".XEF", ""}};
        p.zipMain = 0;
    } else if (ext == ".XEF" && p.zipped) {
        p.zipped = false;
    }
    std::string out, err;
    if (!p.save(projSheet().doc, out, err)) { toast("Export impossible : " + err, true); return false; }
    if (!plat::writeFileAtomic(path, out, err)) { toast("Export impossible : " + err, true); return false; }
    P.path = path;
    P.modified = false;
    projSheet().modified = false;
    addRecent(path);
    int ne = projSheet().errorCount();
    if (ne) toast("Exporté avec " + std::to_string(ne) + " erreur(s) dans les variables : " + path, true);
    else toast("Projet exporté : " + path);
    updateTitle();
    return true;
}

void chooseAndExportProject() {
    std::string sug = P.path.empty() ? "projet.XEF" : P.path;
    if (!plat::hasNativeDialogs()) { askPath(true, 2); std::snprintf(st.pathBuf, sizeof st.pathBuf, "%s", sug.c_str()); return; }
    bool z = P.p.zipped;
    std::string p = plat::saveFileDialog(sug, z ? plat::FK_ZEF : plat::FK_XEF);
    if (!p.empty()) exportProjectTo(p);
}

// ------------------------------------------------------------------ zoom (Ctrl + molette)

float gCodeZoom = 1.0f, gLdZoom = 1.0f, gSfcZoom = 1.0f, gDsZoom = 1.0f;

float zoomClamp(float z) {
    z = std::clamp(z, 0.5f, 3.0f);
    return std::fabs(z - 1.0f) < 0.04f ? 1.0f : z;
}

// dans la fenêtre courante : Ctrl + molette zoome (sans faire défiler), Ctrl+0 revient à 100 %
bool zoomWheel(float& z) {
    ImGuiIO& io = ImGui::GetIO();
    if (!io.KeyCtrl) return false;
    bool ch = false;
    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows)) {
        ImGui::SetKeyOwner(ImGuiKey_MouseWheelY, ImGui::GetCurrentWindow()->ID);
        if (io.MouseWheel != 0.0f) { z = zoomClamp(io.MouseWheel > 0 ? z * 1.1f : z / 1.1f); ch = true; }
        if (ImGui::IsKeyPressed(ImGuiKey_0, false) || ImGui::IsKeyPressed(ImGuiKey_Keypad0, false)) { z = 1.0f; ch = true; }
    }
    return ch;
}

// petit réglage « − 100 % + » (clic sur le pourcentage : 100 %)
void zoomBadge(float& z, const char* id) {
    ImGui::PushID(id);
    ImGui::PushFont(fMono);
    if (ImGui::SmallButton("-")) z = zoomClamp(z / 1.1f);
    ImGui::SameLine(0, 2 * S);
    char b[24];
    std::snprintf(b, sizeof b, "%3d %%", (int)std::lround(z * 100));
    if (ImGui::SmallButton(b)) z = 1.0f;
    ImGui::SameLine(0, 2 * S);
    if (ImGui::SmallButton("+")) z = zoomClamp(z * 1.1f);
    ImGui::PopFont();
    ImGui::PopID();
}

// ------------------------------------------------------------------ aide à la saisie

// ce qui est visible depuis le code d'un segment : variables de l'unité (ou du DFB), globales, unités
CompScope compScope(int seg) {
    CompScope sc;
    sc.doc = &projSheet().doc;
    const Segment* s = seg >= 0 && seg < (int)P.p.segs.size() ? &P.p.segs[seg] : nullptr;
    if (s && s->tag == "FBSource") {
        sc.globals = false;
        static const char* gn[G_COUNT] = {"entrée", "sortie", "entrée/sortie", "publique", "privée"};
        for (int g = 0; g < G_COUNT; ++g)
            for (auto& f : s->params[g]) sc.locals.push_back({f.name, f.type, f.comment, gn[g]});
    } else if (s && !s->unit.empty()) {
        int h = P.p.unitHeader(s->unit);
        if (h >= 0)
            for (int i : P.p.unitChildren(h)) {
                const Segment& g = P.p.segs[i];
                if (!g.isVarGroup()) continue;
                const char* gl = g.tag == "publicLocalVariables" ? "publique" : g.tag == "privateLocalVariables" ? "privée"
                               : g.tag == "inputParameters" ? "entrée" : g.tag == "outputParameters" ? "sortie" : "entrée/sortie";
                for (auto& f : g.fields) sc.locals.push_back({f.name, f.type, f.comment, gl});
            }
    }
    if (!s || s->tag != "FBSource")
        for (int h : P.p.units()) {
            auto& vs = sc.unitPublics[P.p.segs[h].name];
            for (int i : P.p.unitChildren(h)) {
                const Segment& g = P.p.segs[i];
                if (g.tag == "publicLocalVariables") for (auto& f : g.fields) vs.push_back({f.name, f.type, f.comment, "publique"});
            }
        }
    for (int i : P.p.ofTag("EFSource")) sc.functions.push_back(P.p.segs[i].name);
    return sc;
}

struct AutoComp {
    std::string key;                // éditeur concerné
    bool open = false;
    CompResult res;
    int sel = 0, top = 0;
    TextEditor::Coordinates cur;    // curseur au moment du calcul
    ImRect rect;                    // liste affichée (image précédente)
    std::vector<ImRect> rows;
} AC;

void acClose() { AC.open = false; AC.key.clear(); AC.rows.clear(); AC.rect = ImRect(); }

void acCompute(TextEditor& te, int seg, const std::string& key, bool force) {
    std::string before = te.GetTextBeforeCursor();
    if (te.HasSelection() || inCommentOrString(before)) { acClose(); return; }
    CompResult r = complete(compScope(seg), before, force);
    bool useless = r.items.empty() || (r.items.size() == 1 && iequals(r.items[0].text, r.prefix) && !force);
    if (!r.active || useless) { acClose(); return; }
    AC.key = key;
    AC.open = true;
    AC.res = std::move(r);
    AC.sel = 0;
    AC.top = 0;
    AC.cur = te.GetCursorPosition();
}

void acAccept(TextEditor& te, int i) {
    if (i < 0 || i >= (int)AC.res.items.size()) return;
    auto c = te.GetCursorPosition();
    int n = (int)AC.res.prefix.size();
    te.ReplaceRange(TextEditor::Coordinates(c.mLine, std::max(0, c.mColumn - n)), c, AC.res.items[i].text);
    acClose();
}

const char* acKindTag(int k) {
    switch (k) {
        case CK_LOCAL: return "L";
        case CK_VAR: return "V";
        case CK_UNIT: return "U";
        case CK_MEMBER: return "M";
        case CK_BIT: return "b";
        case CK_FUNC: return "f";
        default: return "k";
    }
}

// liste dessinée par-dessus tout, sous le curseur ; clic : retenu par l'image suivante (avant l'éditeur)
void acDraw(TextEditor& te) {
    AC.rows.clear();
    AC.rect = ImRect();
    if (!AC.open || !te.IsCursorOnScreen()) return;
    const auto& it = AC.res.items;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImFont* f = fMono;
    float fs = ImGui::GetFontSize() * std::max(0.85f, std::min(1.6f, te.GetZoom()));
    float rh = fs + 6 * S;
    int vis = std::min<int>(12, (int)it.size());
    AC.top = std::clamp(AC.top, std::max(0, AC.sel - vis + 1), AC.sel);
    float nameW = 0, typeW = 0;
    for (int i = AC.top; i < AC.top + vis; ++i) {
        nameW = std::max(nameW, f->CalcTextSizeA(fs, FLT_MAX, 0, it[i].text.c_str()).x);
        typeW = std::max(typeW, f->CalcTextSizeA(fs, FLT_MAX, 0, it[i].type.c_str()).x);
    }
    std::string head = AC.res.owner.empty() ? "" : AC.res.owner + " : " + AC.res.ownerType;
    const CompItem& cs = it[AC.sel];
    std::string foot = cs.detail;
    std::string keys = "Tab : valider · ↑↓ · Échap" + std::string(it.size() > (size_t)vis ? " · " + std::to_string(it.size()) + " propositions" : "");
    float w = std::clamp(nameW + typeW + 52 * S, 260 * S, 720 * S);
    w = std::max(w, ImGui::CalcTextSize(keys.c_str()).x + 16 * S);
    float hh = head.empty() ? 0 : rh, fh = (foot.empty() ? 0 : rh) + ImGui::GetTextLineHeight() + 6 * S;
    float h = hh + vis * rh + fh + 4 * S;
    ImVec2 p = te.GetCursorScreenPos() + ImVec2(0, 2 * S);
    ImGuiViewport* vp = ImGui::GetMainViewport();
    if (p.y + h > vp->WorkPos.y + vp->WorkSize.y) p.y = p.y - h - fs - 8 * S;
    if (p.x + w > vp->WorkPos.x + vp->WorkSize.x) p.x = vp->WorkPos.x + vp->WorkSize.x - w - 4;
    AC.rect = ImRect(p, p + ImVec2(w, h));
    dl->AddRectFilled(p + ImVec2(3, 3), AC.rect.Max + ImVec2(3, 3), IM_COL32(0, 0, 0, 50));
    dl->AddRectFilled(p, AC.rect.Max, C_LIGHT);
    dl->AddRect(p, AC.rect.Max, C_ACCENT);
    float y = p.y + 2 * S;
    if (!head.empty()) {
        dl->AddRectFilled(ImVec2(p.x + 1, y - 1 * S), ImVec2(AC.rect.Max.x - 1, y + rh - 2 * S), C_PANEL);
        dl->AddText(f, fs, ImVec2(p.x + 6 * S, y + 2 * S), C_DIM, head.c_str());
        y += rh;
    }
    ImVec2 m = ImGui::GetMousePos();
    for (int i = AC.top; i < AC.top + vis; ++i) {
        ImRect r(ImVec2(p.x + 1, y), ImVec2(AC.rect.Max.x - 1, y + rh));
        AC.rows.push_back(r);
        bool sel = i == AC.sel;
        if (sel) dl->AddRectFilled(r.Min, r.Max, C_ACCENT);
        else if (r.Contains(m)) dl->AddRectFilled(r.Min, r.Max, C_SEL);
        ImU32 tc = sel ? C_WHITE : C_TEXT, dc = sel ? C_SEL : C_MID;
        dl->AddText(f, fs * 0.8f, ImVec2(p.x + 6 * S, y + 3 * S + fs * 0.1f), dc, acKindTag(it[i].kind));
        dl->AddText(f, fs, ImVec2(p.x + 22 * S, y + 3 * S), tc, it[i].text.c_str());
        float tw = f->CalcTextSizeA(fs, FLT_MAX, 0, it[i].type.c_str()).x;
        dl->AddText(f, fs, ImVec2(AC.rect.Max.x - tw - 8 * S, y + 3 * S), dc, it[i].type.c_str());
        y += rh;
    }
    if (!foot.empty()) {
        dl->PushClipRect(ImVec2(p.x, y), ImVec2(AC.rect.Max.x - 4 * S, y + rh), true);
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(p.x + 6 * S, y + 3 * S), C_DIM, foot.c_str());
        dl->PopClipRect();
        y += rh;
    }
    dl->AddLine(ImVec2(p.x + 1, y), ImVec2(AC.rect.Max.x - 1, y), C_GRID);
    dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(p.x + 6 * S, y + 3 * S), C_MID, keys.c_str());
}

// avant le rendu de l'éditeur : clic / molette sur la liste (l'éditeur ne doit pas les voir)
bool acMouseBefore(TextEditor& te) {
    if (!AC.open || AC.rect.GetWidth() <= 0) return false;
    ImVec2 m = ImGui::GetMousePos();
    if (!AC.rect.Contains(m)) return false;
    ImGuiIO& io = ImGui::GetIO();
    if (io.MouseWheel != 0) {
        AC.sel = std::clamp(AC.sel + (io.MouseWheel > 0 ? -1 : 1), 0, (int)AC.res.items.size() - 1);
        io.MouseWheel = 0;
    }
    if (ImGui::IsMouseClicked(0)) {
        for (size_t r = 0; r < AC.rows.size(); ++r)
            if (AC.rows[r].Contains(m)) { acAccept(te, AC.top + (int)r); return true; }
        return true;
    }
    return ImGui::IsMouseDown(0) || ImGui::IsMouseReleased(0);
}

// après le rendu : touches de la liste, recalcul à la frappe. Renvoie true si Échap a été pris.
bool acAfter(TextEditor& te, int seg, const std::string& key, bool accepted) {
    ImGuiIO& io = ImGui::GetIO();
    bool mine = AC.open && AC.key == key;
    if (!te.IsFocused()) { if (mine) acClose(); return false; }
    if (mine) {
        int n = (int)AC.res.items.size();
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) { acClose(); return true; }
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) AC.sel = std::min(n - 1, AC.sel + 1);
        if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) AC.sel = std::max(0, AC.sel - 1);
        if (ImGui::IsKeyPressed(ImGuiKey_PageDown)) AC.sel = std::min(n - 1, AC.sel + 10);
        if (ImGui::IsKeyPressed(ImGuiKey_PageUp)) AC.sel = std::max(0, AC.sel - 10);
        if (ImGui::IsKeyPressed(ImGuiKey_Tab, false) && !io.KeyShift) { acAccept(te, AC.sel); return false; }
    }
    if (accepted) return false;
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Space, false)) { acCompute(te, seg, key, true); return false; }
    if (te.IsTextChanged()) {
        std::string b = te.GetTextBeforeCursor();
        char c = b.empty() ? 0 : b.back();
        if (std::isalnum((unsigned char)c) || c == '_' || c == '.' || (mine && !b.empty())) acCompute(te, seg, key, false);
        else if (mine) acClose();
    } else if (mine && !(te.GetCursorPosition() == AC.cur)) acClose();
    return false;
}

// saisie d'une ligne (variable LD, broche de bloc) avec la même aide : liste sous le champ, Tab / clic
struct AcLine { const CompResult* res = nullptr; int* sel = nullptr; bool accepted = false; };
int acLineCb(ImGuiInputTextCallbackData* d) {
    auto* a = (AcLine*)d->UserData;
    if (!a->res || a->res->items.empty()) return 0;
    int n = (int)a->res->items.size();
    if (d->EventFlag == ImGuiInputTextFlags_CallbackHistory) {
        if (d->EventKey == ImGuiKey_DownArrow) *a->sel = std::min(n - 1, *a->sel + 1);
        if (d->EventKey == ImGuiKey_UpArrow) *a->sel = std::max(0, *a->sel - 1);
    } else if (d->EventFlag == ImGuiInputTextFlags_CallbackCompletion) {
        const std::string& t = a->res->items[std::clamp(*a->sel, 0, n - 1)].text;
        int st = (int)a->res->start;
        if (st <= d->BufTextLen) {
            d->DeleteChars(st, d->BufTextLen - st);
            d->InsertChars(st, t.c_str());
            *a->sel = 0;
            a->accepted = true;
        }
    }
    return 0;
}

struct AcLineOut { bool entered = false, picked = false, active = false, deactivated = false, edited = false; };

// champ d'une ligne avec la liste de propositions dessous ; picked : choix à la souris (buf modifié)
AcLineOut acLineInput(const char* id, char* buf, size_t n, int seg, ImGuiInputTextFlags flags, int maxShown = 12) {
    static std::string lastId;
    static int sel = 0;
    AcLineOut o;
    CompResult r = complete(compScope(seg), buf, false, 60);
    bool show = r.active && !r.items.empty() && !(r.items.size() == 1 && iequals(r.items[0].text, r.prefix));
    if (lastId != id) sel = 0;
    sel = std::clamp(sel, 0, std::max(0, (int)r.items.size() - 1));
    AcLine a{&r, &sel};
    ImGui::SetNextItemWidth(-1);
    ImGui::PushFont(fMono);
    o.entered = ImGui::InputText(id, buf, n, flags | ImGuiInputTextFlags_CallbackCompletion | ImGuiInputTextFlags_CallbackHistory, acLineCb, &a);
    ImGui::PopFont();
    o.active = ImGui::IsItemActive();
    o.deactivated = ImGui::IsItemDeactivated();
    o.edited = ImGui::IsItemDeactivatedAfterEdit();
    if (o.active) lastId = id;
    if (show && lastId == id && !a.accepted) {
        if (!r.owner.empty()) textDim("%s : %s", r.owner.c_str(), r.ownerType.c_str());
        else textDim("Propositions (Tab : valider, ↑↓) :");
        ImGui::PushFont(fMono);
        int shown = std::min<int>(maxShown, (int)r.items.size());
        int top = std::clamp(sel - shown + 1, 0, std::max(0, (int)r.items.size() - shown));
        for (int i = top; i < top + shown; ++i) {
            std::string l = r.items[i].text + "   " + r.items[i].type + "##ac" + std::to_string(i);
            if (ImGui::Selectable(l.c_str(), i == sel)) {
                std::string v = std::string(buf, std::min(r.start, std::strlen(buf))) + r.items[i].text;
                std::snprintf(buf, n, "%s", v.c_str());
                o.picked = true;
                sel = 0;
            }
            if (ImGui::IsItemHovered() && !r.items[i].detail.empty()) ImGui::SetTooltip("%s", r.items[i].detail.c_str());
        }
        ImGui::PopFont();
        if ((int)r.items.size() > shown) textDim("… %d autres", (int)r.items.size() - shown);
    }
    // la liste reste le temps d'un clic dessus, puis disparaît
    if (!o.active && lastId == id && !ImGui::IsMouseDown(0)) lastId.clear();
    return o;
}

// ------------------------------------------------------------------ éditeurs de code

TextEditor& editorFor(const std::string& key, const std::string& text, bool readOnly = false) {
    auto& e = P.eds[key];
    if (!e.te) {
        e.te = std::make_unique<TextEditor>();
        e.te->SetLanguageDefinition(stLanguage());
        refreshIdentifiers(*e.te);
        e.te->SetPalette(stPalette());
        e.te->SetShowWhitespaces(false);
        e.te->SetTabSize(4);
        e.te->SetText(text);
        e.loaded = text;
    } else if (text != e.loaded) {
        // modifié ailleurs (annulation, import…) : on recharge
        auto cur = e.te->GetText();
        if (!cur.empty() && cur.back() == '\n') cur.pop_back();
        if (cur != text) e.te->SetText(text);
        e.loaded = text;
    }
    e.te->SetReadOnly(readOnly);
    return *e.te;
}

std::string edKey(const Segment& s, int b) { return s.tag + "|" + s.unit + "/" + s.name + "|" + std::to_string(b); }

// texte de l'éditeur (GetText ajoute toujours un \n après la dernière ligne)
std::string edText(TextEditor& te, const std::string& = {}) {
    std::string t = te.GetText();
    if (!t.empty() && t.back() == '\n') t.pop_back();
    return t;
}

void commitEditors() {
    for (size_t i = 0; i < P.p.segs.size(); ++i) {
        auto& s = P.p.segs[i];
        for (size_t b = 0; b < s.code.size(); ++b) {
            auto it = P.eds.find(edKey(s, (int)b));
            if (it == P.eds.end() || !it->second.te) continue;
            std::string t = edText(*it->second.te, s.code[b].text);
            // seulement une frappe pas encore reportée (un éditeur resté sur un ancien texte ne doit rien écraser)
            if (t != it->second.loaded && t != s.code[b].text) {
                P.p.setCode((int)i, (int)b, t);
                it->second.loaded = P.p.segs[i].code[b].text;
                P.modified = true;
            }
        }
    }
}

// « Copier la sélection vers » : une entrée par bloc de code du projet
void copyToItems(int seg, int b, const std::string& txt) {
    for (size_t i = 0; i < P.p.segs.size(); ++i) {
        auto& o = P.p.segs[i];
        for (size_t k = 0; k < o.code.size(); ++k) {
            if ((int)i == seg && (int)k == b) continue;
            std::string un = o.unit.empty() ? std::string() : o.unit + " › ";
            std::string lbl = (o.isSection() ? (o.tag == "SFCProgram" ? "SFC " + un + o.name + " · " + o.code[k].name : "Section " + un + o.name)
                                             : o.tag == "FBSource" ? "DFB " + o.name + " · " + o.code[k].name : o.name) + "##" + std::to_string(i) + "_" + std::to_string(k);
            if (menuItem(lbl.c_str())) {
                commitEditors();
                projSnapshot("Copier du code vers " + o.name);
                std::string t = P.p.segs[i].code[k].text;
                if (!t.empty() && t.back() != '\n') t += "\n";
                t += txt;
                if (t.back() != '\n') t += "\n";
                P.p.setCode((int)i, (int)k, t);
                toast(std::to_string(std::count(txt.begin(), txt.end(), '\n') + 1) + " ligne(s) ajoutée(s) à la fin de " + o.name);
            }
        }
    }
}

// lignes (0…) couvertes par la sélection d'un éditeur
bool selLines(TextEditor& te, int& l0, int& l1) {
    if (!te.HasSelection()) return false;
    auto a = te.GetSelectionStart(), e = te.GetSelectionEnd();
    if (e < a) std::swap(a, e);
    l0 = a.mLine;
    l1 = e.mLine;
    if (e.mColumn == 0 && l1 > l0) --l1;   // lignes entières sélectionnées
    return true;
}

// paquets d'un éditeur, valables tant que son texte n'a pas changé
std::vector<std::pair<int, int>>& edPacks(int seg, int b) {
    auto& e = P.eds[edKey(P.p.segs[seg], b)];
    if (!e.packs.empty() && e.packsText != P.p.segs[seg].code[b].text) e.packs.clear();
    return e.packs;
}

// ajoute un paquet (les paquets qui le chevauchent sont fusionnés avec lui)
void addPack(ProjUI::Ed& e, int l0, int l1, const std::string& text) {
    if (e.packs.empty()) e.packsText = text;
    std::vector<std::pair<int, int>> out;
    for (auto& p : e.packs) {
        if (p.second < l0 || p.first > l1) out.push_back(p);
        else { l0 = std::min(l0, p.first); l1 = std::max(l1, p.second); }
    }
    out.push_back({l0, l1});
    std::sort(out.begin(), out.end());
    e.packs = out;
}

// Copies ×N du code d'un éditeur : les paquets, la sélection (lignes l0..l1) ou tout le bloc
void dsFromEditor(int seg, int b, TextEditor& te) {
    auto& packs = edPacks(seg, b);
    if (!packs.empty()) { openDupSubstPacks(seg, b, packs); return; }
    int l0 = -1, l1 = -1;
    bool hasSel = selLines(te, l0, l1);
    openDupSubst(1, seg, hasSel ? te.GetSelectedText() : P.p.segs[seg].code[b].text, b, l0, l1);
}

// menu du clic droit dans un éditeur ST (section, action / transition SFC, DFB)
void codeCtxMenu(int seg, int b, TextEditor& te, bool& changed) {
    bool hasSel = te.HasSelection(), ro = te.IsReadOnly();
    if (menuItem("Couper", "Ctrl+X", false, hasSel && !ro)) { te.Cut(); changed = true; }
    if (menuItem("Copier", "Ctrl+C", false, hasSel)) te.Copy();
    if (menuItem("Coller", "Ctrl+V", false, !ro && ImGui::GetClipboardText() && *ImGui::GetClipboardText())) { te.Paste(); changed = true; }
    if (menuItem("Tout sélectionner", "Ctrl+A")) te.SelectAll();
    ImGui::Separator();
    auto& packs = edPacks(seg, b);
    std::string what = !packs.empty() ? "Copies ×N des " + std::to_string(packs.size()) + " paquet(s)…" : hasSel ? "Copies ×N de la sélection…" : "Copies ×N de ce code…";
    if (menuItem(what.c_str())) dsFromEditor(seg, b, te);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Écrire ce code plusieurs fois avec des variables différentes : dans cette section\n(juste après chaque paquet / la sélection, aux mêmes lignes, à la fin) ou dans d'autres sections.\nCtrl + sélection : plusieurs paquets de lignes à copier ensemble.");
    {
        int l0, l1;
        if (menuItem("Ajouter la sélection aux paquets", "Ctrl+glisser", false, selLines(te, l0, l1)))
            addPack(P.eds[edKey(P.p.segs[seg], b)], l0, l1, P.p.segs[seg].code[b].text);
    }
    if (menuItem("Effacer les paquets", "Échap", false, !packs.empty())) packs.clear();
    if (ImGui::BeginMenu("Copier la sélection vers", hasSel)) {
        copyToItems(seg, b, te.GetSelectedText());
        ImGui::EndMenu();
    }
    std::string word = hasSel ? trim(te.GetSelectedText()) : te.WordUnderCursor();
    bool ident = !word.empty() && word.size() < 80 && word.find_first_of("\n;:=()") == std::string::npos;
    if (menuItem(("Chercher « " + (ident ? word : std::string("…")) + " » dans le code").c_str(), nullptr, false, ident)) codeFindFor(word);
    if (P.p.segs[seg].isSection()) {
        ImGui::Separator();
        if (ImGui::BeginMenu(("Section " + P.p.segs[seg].name).c_str())) {
            sectionCtx(seg);
            ImGui::EndMenu();
        }
    }
}

// dessine l'éditeur d'un bloc de code et reporte les modifications dans le projet
void codeEditor(int seg, int b, float height) {
    Segment& s = P.p.segs[seg];
    if (b < 0 || b >= (int)s.code.size()) return;
    TextEditor& te = editorFor(edKey(s, b), s.code[b].text);
    auto& ed = P.eds[edKey(s, b)];
    auto& packs = edPacks(seg, b);
    int pl0 = -1, pl1 = -1;
    bool pre = selLines(te, pl0, pl1);
    te.SetMarkedLines(packs, IM_COL32(0xE0, 0xA0, 0x20, 0x48));
    te.SetZoom(gCodeZoom);
    // aide à la saisie : la liste prend ↑ ↓ Tab, et ses clics
    std::string acKey = edKey(s, b);
    bool acMine = AC.open && AC.key == acKey;
    te.SetCompletionKeys(acMine);
    bool acHad = AC.open;
    bool acMouse = acMine && acMouseBefore(te);
    bool acPicked = acHad && !AC.open;
    if (acMouse) te.SetHandleMouseInputs(false);
    ImGui::PushFont(fMono);
    te.Render(("##code" + edKey(s, b)).c_str(), ImVec2(0, height), true);
    ImGui::PopFont();
    te.SetHandleMouseInputs(true);
    gCodeZoom = te.GetZoom();
    bool acEsc = acAfter(te, seg, acKey, acPicked);
    if (AC.open && AC.key == acKey) acDraw(te);
    // Ctrl + sélection : paquets de lignes (Ctrl + clic sur un paquet : le retire)
    {
        ImGuiIO& io = ImGui::GetIO();
        ImVec2 m = ImGui::GetMousePos();
        if (ImGui::IsItemHovered() && io.KeyCtrl && !io.KeyShift && ImGui::IsMouseClicked(0)) {
            ed.ctrlDown = true;
            ed.clickPos = m;
            if (packs.empty() && pre) addPack(ed, pl0, pl1, s.code[b].text);   // la sélection faite avant devient le 1er paquet
        }
        if (ed.ctrlDown && ImGui::IsMouseReleased(0)) {
            ed.ctrlDown = false;
            float dx = m.x - ed.clickPos.x, dy = m.y - ed.clickPos.y;
            int l0, l1;
            if (dx * dx + dy * dy < 16 * S * S) {   // simple clic : ajoute ou retire la ligne
                int line = te.CoordinatesAtScreenPos(ed.clickPos).mLine;
                auto it = std::find_if(packs.begin(), packs.end(), [&](auto& p) { return line >= p.first && line <= p.second; });
                if (it != packs.end()) packs.erase(it);
                else addPack(ed, line, line, s.code[b].text);
            } else if (selLines(te, l0, l1)) addPack(ed, l0, l1, s.code[b].text);
        }
        if (!acEsc && !packs.empty() && ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) packs.clear();
    }
    std::string pop = "##stctx" + edKey(s, b);
    if (ImGui::IsItemHovered() && ImGui::IsMouseReleased(ImGuiMouseButton_Right)) {
        if (!te.HasSelection()) te.SetCursorPosition(te.CoordinatesAtScreenPos(ImGui::GetMousePos()));
        ImGui::OpenPopup(pop.c_str());
    }
    bool changed = false;
    if (ImGui::BeginPopup(pop.c_str())) {
        std::string nm = s.name, un = s.unit, tg = s.tag;
        codeCtxMenu(seg, b, te, changed);
        ImGui::EndPopup();
        // la section a pu être déplacée par le sous-menu Section : on s'arrête là pour cette image
        if (seg >= (int)P.p.segs.size() || P.p.segs[seg].name != nm || P.p.segs[seg].unit != un || P.p.segs[seg].tag != tg) return;
    }
    if (te.IsTextChanged() || changed || acPicked) {
        std::string t = edText(te, s.code[b].text);
        if (t != s.code[b].text) {
            if (!P.modified) updateTitle();
            P.p.setCode(seg, b, t);
            P.eds[edKey(P.p.segs[seg], b)].loaded = P.p.segs[seg].code[b].text;
            P.modified = true;
            updateTitle();
        }
    }
}

// barre au-dessus d'un éditeur : position, copier la sélection vers une autre section
// passe à la ligne si l'élément suivant (largeur w) ne tient plus
void sameLineFit(float w, float sp = -1.0f) {
    ImGui::SameLine(0, sp);
    if (ImGui::GetContentRegionAvail().x < w) ImGui::NewLine();
}
float btnW(const char* l) { return ImGui::CalcTextSize(l, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2 + 2 * S; }

void codeToolbar(int seg, int b) {
    Segment& s = P.p.segs[seg];
    TextEditor& te = editorFor(edKey(s, b), s.code[b].text);
    auto pos = te.GetCursorPosition();
    ImGui::PushFont(fMono);
    textDim("Ligne %d, col. %d · %d lignes", pos.mLine + 1, pos.mColumn + 1, te.GetTotalLines());
    ImGui::PopFont();
    sameLineFit(btnW("Annuler la frappe"), 16 * S);
    if (btn("Annuler la frappe", false, ImVec2(0, 0), te.CanUndo())) te.Undo();
    sameLineFit(btnW("Rétablir la frappe"));
    if (btn("Rétablir la frappe", false, ImVec2(0, 0), te.CanRedo())) te.Redo();
    sameLineFit(btnW("Copier la sélection vers…"), 16 * S);
    bool hasSel = te.HasSelection();
    if (btn("Copier la sélection vers…", false, ImVec2(0, 0), hasSel)) ImGui::OpenPopup("##copyto");
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip(hasSel ? "Ajoute le texte sélectionné à la fin d'une autre section ST (ou action / transition SFC, ou DFB)."
                                 : "Sélectionnez du code d'abord (ou utilisez Ctrl+C / Ctrl+V entre deux sections).");
    auto& packs = edPacks(seg, b);
    std::string cx = packs.empty() ? "Copies ×N…" : "Copies ×N des " + std::to_string(packs.size()) + " paquets…";
    sameLineFit(btnW(cx.c_str()));
    if (btn(cx.c_str(), !packs.empty())) dsFromEditor(seg, b, te);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Écrire ce code (les paquets, la sélection, ou tout le bloc) plusieurs fois,\navec des variables différentes dans chaque copie.\nCtrl + glisser : ajoute un paquet de lignes ; Ctrl + clic : ajoute / retire une ligne ; Échap : efface les paquets.");
    if (!packs.empty()) {
        std::string lst;
        for (auto& p : packs) lst += (lst.empty() ? "" : ", ") + (p.first == p.second ? std::to_string(p.first + 1) : std::to_string(p.first + 1) + "-" + std::to_string(p.second + 1));
        std::string t = std::to_string(packs.size()) + " paquet(s) : lignes " + lst;
        sameLineFit(ImGui::CalcTextSize(t.c_str()).x);
        ImGui::TextColored(v4(C_ACCENT), "%s", t.c_str());
        sameLineFit(btnW("Effacer les paquets"));
        if (btn("Effacer les paquets")) packs.clear();
    } else {
        const char* h = "(Ctrl + sélection : paquets)";
        ImGui::SameLine();
        if (ImGui::GetContentRegionAvail().x >= ImGui::CalcTextSize(h).x + 120 * S) textDim("%s", h);   // sinon : rien (la place manque)
    }
    sameLineFit(110 * S, 16 * S);
    zoomBadge(gCodeZoom, "codez");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Zoom du code : Ctrl + molette dans l'éditeur, Ctrl+0 = 100 %%");
    if (ImGui::BeginPopup("##copyto")) {
        copyToItems(seg, b, te.GetSelectedText());
        ImGui::EndPopup();
    }
}

// ------------------------------------------------------------------ XML brut (mode expert)

void makeXmlEditor(const std::string& text, const std::string& key) {
        P.xml = std::make_unique<TextEditor>();
        TextEditor::LanguageDefinition L;
        L.mCommentStart = "<!--";
        L.mCommentEnd = "-->";
        L.mTokenRegexStrings.push_back(std::make_pair<std::string, TextEditor::PaletteIndex>("\"[^\"]*\"", TextEditor::PaletteIndex::String));
        L.mTokenRegexStrings.push_back(std::make_pair<std::string, TextEditor::PaletteIndex>("</?[A-Za-z_][A-Za-z0-9_.:-]*", TextEditor::PaletteIndex::Keyword));
        L.mTokenRegexStrings.push_back(std::make_pair<std::string, TextEditor::PaletteIndex>("[A-Za-z_][A-Za-z0-9_.:-]*", TextEditor::PaletteIndex::Identifier));
        L.mTokenRegexStrings.push_back(std::make_pair<std::string, TextEditor::PaletteIndex>("[<>=/]", TextEditor::PaletteIndex::Punctuation));
        L.mName = "XML";
        P.xml->SetLanguageDefinition(L);
        P.xml->SetPalette(stPalette());
        P.xml->SetText(text);
        P.xmlFor = key;
        P.xmlErr.clear();
}

void xmlView(int seg, bool editable) {
    Segment& s = P.p.segs[seg];
    std::string key = s.tag + "|" + s.unit + "/" + s.name;
    if (!P.xml || P.xmlFor != key) {
        std::string raw = s.raw;
        raw.erase(std::remove(raw.begin(), raw.end(), '\r'), raw.end());
        makeXmlEditor(raw, key);
    }
    P.xml->SetReadOnly(!editable);
    if (editable) {
        if (btn("Appliquer le XML", true)) {
            std::string err;
            projSnapshot("Modifier le XML de " + s.name);
            if (P.p.setRaw(seg, edText(*P.xml), err)) {
                P.xmlErr.clear();
                projTypesChanged();
                int i = P.p.find("", P.selName, P.selUnit);
                if (i >= 0) selectSeg(i);
                P.view = 1;
                toast("XML appliqué.");
            } else {
                P.undo.pop_back();
                P.undoLbl.pop_back();
                P.xmlErr = err;
            }
        }
        ImGui::SameLine();
        if (btn("Recharger")) P.xmlFor.clear();
        ImGui::SameLine();
        textDim("Mode expert : le XML de l'élément tel qu'il sera écrit dans le fichier. Il est vérifié avant d'être appliqué.");
        if (!P.xmlErr.empty()) ImGui::TextColored(v4(C_RED), "%s", P.xmlErr.c_str());
    } else {
        textDim("Lecture seule.");
    }
    ImGui::PushFont(fMono);
    P.xml->Render("##xml", ImVec2(0, 0), true);
    ImGui::PopFont();
}

// texte raccourci avec « … » pour tenir dans maxW (police courante, taille fs)
std::string fitText(const std::string& txt, float fs, float maxW) {
    auto w = [&](const std::string& x) { return ImGui::GetFont()->CalcTextSizeA(fs, FLT_MAX, 0, x.c_str()).x; };
    if (w(txt) <= maxW) return txt;
    std::string b = txt;
    while (!b.empty()) {
        b.pop_back();
        while (!b.empty() && ((unsigned char)b.back() & 0xC0) == 0x80) b.pop_back();   // pas de caractère UTF-8 coupé
        if (!b.empty() && ((unsigned char)b.back() & 0xC0) == 0xC0) { b.pop_back(); continue; }
        if (w(b + "…") <= maxW) return b + "…";
    }
    return "…";
}

// ------------------------------------------------------------------ rendu LD (lecture)

struct LdItem {
    enum K { Contact, Coil, HLink, VLink, Block, Text, Other } k = Other;
    int row = 0, col = 0, w = 1, h = 1;
    std::string type, name, text;
    std::vector<std::pair<std::string, std::string>> ins, outs;   // broche, paramètre effectif
};
struct LdModel { int cols = 11, rows = 0; std::vector<LdItem> items; };

LdModel parseLdView(const std::string& raw) {
    LdModel m;
    XNode root;
    XmlError e;
    if (!parseXml(raw, root, e)) return m;
    const XNode* src = root.child("LDSource");
    if (!src) return m;
    if (auto* a = src->attr("nbColumns")) m.cols = std::max(1, std::atoi(a->c_str()));
    int row = 0;
    for (auto& net : src->kids) {
        if (net.isText || net.name != "networkLD") continue;
        for (auto& tl : net.kids) {
            if (tl.isText) continue;
            if (tl.name == "textBox") {
                LdItem it;
                it.k = LdItem::Text;
                if (auto* p = tl.child("objPosition")) {
                    it.col = std::atoi(p->attr("posX") ? p->attr("posX")->c_str() : "0");
                    it.row = std::atoi(p->attr("posY") ? p->attr("posY")->c_str() : "0");
                }
                it.w = std::max(1, std::atoi(tl.attr("width") ? tl.attr("width")->c_str() : "4"));
                it.h = std::max(1, std::atoi(tl.attr("height") ? tl.attr("height")->c_str() : "2"));
                for (auto& k : tl.kids) if (k.isText) it.text += k.text;
                if (trim(it.text).empty()) it.text = tl.text;
                it.text = trim(it.text);
                m.items.push_back(it);
                continue;
            }
            if (tl.name != "typeLine") continue;
            if (auto* el = tl.child("emptyLine")) { row += std::max(1, std::atoi(el->attr("nbRows") ? el->attr("nbRows")->c_str() : "1")); continue; }
            int col = 0, used = 0;
            int blockItem = -1;
            std::function<void(const XNode&)> cell = [&](const XNode& c) {
                auto nb = [&](const XNode& x) { return std::max(1, std::atoi(x.attr("nbCells") ? x.attr("nbCells")->c_str() : "1")); };
                LdItem it;
                it.row = row;
                it.col = col;
                if (c.name == "emptyCell") { int n = nb(c); col += n; used += n; return; }
                if (c.name == "HLink") { it.k = LdItem::HLink; it.w = nb(c); col += it.w; used += it.w; m.items.push_back(it); return; }
                if (c.name == "VLink") { it.k = LdItem::VLink; m.items.push_back(it); return; }
                if (c.name == "shortCircuit") {
                    int c0 = col;
                    for (auto& k : c.kids) if (!k.isText) { col = c0; cell(k); }
                    if (col == c0) { col += 1; used += 1; }
                    return;
                }
                if (c.name == "contact") {
                    it.k = LdItem::Contact;
                    if (auto* a = c.attr("typeContact")) it.type = *a;
                    if (auto* a = c.attr("contactVariableName")) it.name = *a;
                    col += 1; used += 1;
                    m.items.push_back(it);
                    return;
                }
                if (c.name == "coil") {
                    it.k = LdItem::Coil;
                    if (auto* a = c.attr("typeCoil")) it.type = *a;
                    if (auto* a = c.attr("coilVariableName")) it.name = *a;
                    col += 1; used += 1;
                    m.items.push_back(it);
                    return;
                }
                if (c.name == "FFBBlock") {
                    it.k = LdItem::Block;
                    if (auto* a = c.attr("typeName")) it.type = *a;
                    if (auto* a = c.attr("instanceName")) it.name = *a;
                    it.h = std::max(2, std::atoi(c.attr("height") ? c.attr("height")->c_str() : "3"));
                    if (auto* d = c.child("descriptionFFB"))
                        for (auto& pin : d->kids) {
                            if (pin.isText) continue;
                            std::string f = pin.attr("formalParameter") ? *pin.attr("formalParameter") : "";
                            std::string v = pin.attr("effectiveParameter") ? *pin.attr("effectiveParameter") : "";
                            if (pin.name == "inputVariable") it.ins.push_back({f, v});
                            else if (pin.name == "outputVariable") it.outs.push_back({f, v});
                        }
                    blockItem = (int)m.items.size();
                    m.items.push_back(it);
                    return;
                }
                // bloc d'opération / de comparaison, autre
                it.k = LdItem::Other;
                it.type = c.name;
                for (auto& k : c.kids) if (k.isText) it.text += k.text;
                it.text = trim(it.text.empty() ? c.text : it.text);
                it.w = std::max(1, std::atoi(c.attr("width") ? c.attr("width")->c_str() : "2") / 5);
                col += it.w; used += it.w;
                m.items.push_back(it);
            };
            for (auto& c : tl.kids) if (!c.isText) cell(c);
            if (blockItem >= 0) {
                // le bloc prend les cellules restantes de la ligne ; les cellules après lui sont décalées
                int w = std::max(1, m.cols - used);
                LdItem& b = m.items[blockItem];
                b.w = w;
                for (size_t k = blockItem + 1; k < m.items.size(); ++k) if (m.items[k].row == row) m.items[k].col += w;
            }
            ++row;
        }
    }
    m.rows = row;
    for (auto& it : m.items) m.rows = std::max(m.rows, it.row + it.h);
    // lignes vides finales : on les coupe
    int last = 0;
    for (auto& it : m.items) last = std::max(last, it.row + it.h);
    m.rows = last + 1;
    return m;
}

void ldView(int seg) {
    static std::string cacheKey;
    static LdModel model;
    const Segment& s = P.p.segs[seg];
    std::string key = s.name + "#" + std::to_string(s.raw.size()) + "#" + std::to_string(std::hash<std::string>()(s.raw));
    if (key != cacheKey) { model = parseLdView(s.raw); cacheKey = key; }
    zoomBadge(gLdZoom, "ldvz");
    const float S0 = S;
    S = S0 * gLdZoom;
    float cw = 128 * S, rh = 30 * S;
    ImGui::BeginChild("##ld", ImVec2(0, 0), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
    zoomWheel(gLdZoom);
    ImGui::SetWindowFontScale(S / S0);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 o = ImGui::GetCursorScreenPos() + ImVec2(16 * S, 8 * S);
    ImGui::Dummy(ImVec2(cw * model.cols + 40 * S, rh * model.rows + 20 * S));
    ImU32 ink = C_TEXT, dim = C_MID;
    float t = std::max(1.0f, 1.5f * S);
    auto P0 = [&](int col, int row) { return o + ImVec2(col * cw, row * rh); };
    auto mid = [&](int row) { return o.y + row * rh + rh * 0.62f; };
    // rails
    dl->AddLine(ImVec2(o.x, o.y), ImVec2(o.x, o.y + model.rows * rh), ink, 3 * S);
    dl->AddLine(ImVec2(o.x + model.cols * cw, o.y), ImVec2(o.x + model.cols * cw, o.y + model.rows * rh), dim, 2 * S);
    ImGui::PushFont(fMono);
    float fs = ImGui::GetFontSize() * 0.86f;
    auto label = [&](ImVec2 c, const std::string& txt, ImU32 col, float maxW) {
        std::string s2 = fitText(txt, fs, maxW);
        ImVec2 sz = ImGui::GetFont()->CalcTextSizeA(fs, FLT_MAX, 0, s2.c_str());
        dl->AddText(ImGui::GetFont(), fs, ImVec2(c.x - sz.x * 0.5f, c.y), col, s2.c_str());
    };
    std::string hoverTip;
    for (auto& it : model.items) {
        ImVec2 a = P0(it.col, it.row);
        float y = mid(it.row);
        switch (it.k) {
            case LdItem::HLink: dl->AddLine(ImVec2(a.x, y), ImVec2(a.x + it.w * cw, y), ink, t); break;
            case LdItem::VLink: dl->AddLine(ImVec2(a.x + cw, y), ImVec2(a.x + cw, y + rh), ink, t); break;
            case LdItem::Contact: {
                float cx = a.x + cw * 0.5f, g = 6 * S, hh = 9 * S;
                dl->AddLine(ImVec2(a.x, y), ImVec2(cx - g, y), ink, t);
                dl->AddLine(ImVec2(cx + g, y), ImVec2(a.x + cw, y), ink, t);
                dl->AddLine(ImVec2(cx - g, y - hh), ImVec2(cx - g, y + hh), ink, t);
                dl->AddLine(ImVec2(cx + g, y - hh), ImVec2(cx + g, y + hh), ink, t);
                if (it.type == "closedContact") dl->AddLine(ImVec2(cx - g - 2 * S, y + hh), ImVec2(cx + g + 2 * S, y - hh), ink, t);
                if (it.type == "PContact") label(ImVec2(cx, y - fs * 0.5f), "P", ink, cw);
                if (it.type == "NContact") label(ImVec2(cx, y - fs * 0.5f), "N", ink, cw);
                label(ImVec2(cx, a.y + 1 * S), it.name, C_ACCENT, cw - 4 * S);
                if (ImGui::IsMouseHoveringRect(a, a + ImVec2(cw, rh))) hoverTip = it.type + " " + it.name;
                break;
            }
            case LdItem::Coil: {
                float cx = a.x + cw * 0.5f, r = 8 * S;
                dl->AddLine(ImVec2(a.x, y), ImVec2(cx - r, y), ink, t);
                dl->PathArcTo(ImVec2(cx + 2 * S, y), r * 1.2f, IM_PI * 0.72f, IM_PI * 1.28f);
                dl->PathStroke(ink, 0, t);
                dl->PathArcTo(ImVec2(cx - 2 * S, y), r * 1.2f, -IM_PI * 0.28f, IM_PI * 0.28f);
                dl->PathStroke(ink, 0, t);
                const char* l = it.type == "setCoil" ? "S" : it.type == "resetCoil" ? "R" : it.type == "negatedCoil" ? "/" : "";
                if (*l) label(ImVec2(cx, y - fs * 0.5f), l, ink, cw);
                label(ImVec2(cx, a.y + 1 * S), it.name, C_ACCENT, cw - 4 * S);
                if (ImGui::IsMouseHoveringRect(a, a + ImVec2(cw, rh))) hoverTip = it.type + " " + it.name;
                break;
            }
            case LdItem::Block: {
                ImVec2 b0 = a + ImVec2(10 * S, rh * 0.25f), b1 = P0(it.col + it.w, it.row + it.h) - ImVec2(10 * S, rh * 0.1f);
                dl->AddRectFilled(b0, b1, C_PANEL);
                dl->AddRect(b0, b1, ink, 0, 0, t);
                label(ImVec2((b0.x + b1.x) * 0.5f, b0.y + 2 * S), it.type, ink, b1.x - b0.x);
                label(ImVec2((b0.x + b1.x) * 0.5f, a.y - rh * 0.35f), it.name, C_ACCENT, (b1.x - b0.x) + 40 * S);
                for (size_t k = 0; k < it.ins.size(); ++k) {
                    float py = mid(it.row + 1 + (int)k);
                    dl->AddLine(ImVec2(a.x, py), ImVec2(b0.x, py), ink, t);
                    dl->AddText(ImGui::GetFont(), fs, ImVec2(b0.x + 3 * S, py - fs * 0.5f), ink, it.ins[k].first.c_str());
                    if (!it.ins[k].second.empty()) {
                        ImVec2 sz = ImGui::GetFont()->CalcTextSizeA(fs, FLT_MAX, 0, it.ins[k].second.c_str());
                        dl->AddText(ImGui::GetFont(), fs, ImVec2(a.x - sz.x + 6 * S, py - fs - 1 * S), C_ACCENT, it.ins[k].second.c_str());
                    }
                }
                for (size_t k = 0; k < it.outs.size(); ++k) {
                    float py = mid(it.row + 1 + (int)k);
                    ImVec2 sz = ImGui::GetFont()->CalcTextSizeA(fs, FLT_MAX, 0, it.outs[k].first.c_str());
                    dl->AddLine(ImVec2(b1.x, py), ImVec2(a.x + it.w * cw, py), ink, t);
                    dl->AddText(ImGui::GetFont(), fs, ImVec2(b1.x - sz.x - 3 * S, py - fs * 0.5f), ink, it.outs[k].first.c_str());
                    if (!it.outs[k].second.empty())
                        dl->AddText(ImGui::GetFont(), fs, ImVec2(b1.x + 4 * S, py - fs - 1 * S), C_ACCENT, it.outs[k].second.c_str());
                }
                break;
            }
            case LdItem::Text: {
                ImVec2 b0 = a + ImVec2(4 * S, 4 * S), b1 = P0(it.col + it.w, it.row + it.h) - ImVec2(4 * S, 4 * S);
                dl->AddRectFilled(b0, b1, IM_COL32(0xff, 0xfb, 0xe0, 0xff));
                dl->AddRect(b0, b1, dim);
                dl->PushClipRect(b0, b1, true);
                dl->AddText(ImGui::GetFont(), fs, b0 + ImVec2(4 * S, 3 * S), ink, it.text.c_str(), nullptr, b1.x - b0.x - 8 * S);
                dl->PopClipRect();
                if (ImGui::IsMouseHoveringRect(b0, b1)) hoverTip = it.text;
                break;
            }
            default: {
                ImVec2 b0 = a + ImVec2(3 * S, rh * 0.2f), b1 = P0(it.col + it.w, it.row + 1) - ImVec2(3 * S, rh * 0.05f);
                dl->AddRect(b0, b1, ink, 0, 0, t);
                dl->PushClipRect(b0, b1, true);
                dl->AddText(ImGui::GetFont(), fs, b0 + ImVec2(3 * S, 2 * S), ink, it.text.empty() ? it.type.c_str() : it.text.c_str());
                dl->PopClipRect();
                if (ImGui::IsMouseHoveringRect(b0, b1)) hoverTip = it.type + " : " + it.text;
            }
        }
    }
    ImGui::PopFont();
    ImGui::SetWindowFontScale(1.0f);
    S = S0;
    if (!hoverTip.empty()) ImGui::SetTooltip("%s", hoverTip.c_str());
    ImGui::EndChild();
}

// ------------------------------------------------------------------ éditeur LD

struct LdEdState {
    std::string key, sec;     // XML chargé, section
    LdGrid g;
    enum Tool { T_SEL, T_NO, T_NF, T_P, T_N, T_COIL, T_SET, T_RESET, T_H, T_V, T_ERASE } tool = T_SEL;
    int r = -1, c = -1;       // cellule choisie
    std::string pendSec;      // recherche : cellule à choisir à l'ouverture de cette section
    int pendR = -1, pendC = -1;
    bool focusVar = false;
    char var[128] = {0};
    std::string varFor;
    bool painting = false;
    int lastR = -1, lastC = -1;
} LE;

std::string ldKey(const Segment& s) { return s.name + "#" + std::to_string(std::hash<std::string>()(s.raw)); }

void ldApply(int seg, const std::string& what, bool snapshot = true) {
    // lignes vides finales : inutiles
    auto blank = [](const std::vector<LdCell>& row) {
        for (auto& c : row) if (c.k != LdCell::Empty || c.vlink || c.covered) return false;
        return true;
    };
    while (LE.g.rows.size() > 1 && blank(LE.g.rows.back())) LE.g.rows.pop_back();
    if (snapshot) projSnapshot(what + " (" + P.p.segs[seg].name + ")");
    P.p.setLd(seg, LE.g);
    LE.key = ldKey(P.p.segs[seg]);
    P.modified = true;
    updateTitle();
}

bool ldAnchor(const LdGrid& g, int r, int c, int& ar, int& ac) {
    if (r < 0 || r >= (int)g.rows.size() || c < 0 || c >= g.cols) return false;
    if (!g.rows[r][c].covered) { ar = r; ac = c; return true; }
    for (int rr = r; rr >= 0; --rr)
        for (int cc = c; cc >= 0; --cc) {
            const LdCell& x = g.rows[rr][cc];
            if (x.k == LdCell::Block && rr + x.height > r && cc + x.span > c) { ar = rr; ac = cc; return true; }
        }
    return false;
}

void ldSelect(int r, int c) {
    int ar = r, ac = c;
    if (ldAnchor(LE.g, r, c, ar, ac)) { r = ar; c = ac; }
    LE.r = r;
    LE.c = c;
    LE.varFor.clear();
}

const char* ldToolType(int t) {
    switch (t) {
        case LdEdState::T_NO: return "openContact";
        case LdEdState::T_NF: return "closedContact";
        case LdEdState::T_P: return "PContact";
        case LdEdState::T_N: return "NContact";
        case LdEdState::T_COIL: return "coil";
        case LdEdState::T_SET: return "setCoil";
        case LdEdState::T_RESET: return "resetCoil";
    }
    return "";
}

void ldPlace(int seg, int r, int c) {
    LdGrid& g = LE.g;
    int t = LE.tool;
    if (t == LdEdState::T_SEL) { ldSelect(r, c); return; }
    if (t == LdEdState::T_ERASE) {
        int ar, ac;
        if (r >= (int)g.rows.size() || !ldAnchor(g, r, c, ar, ac)) return;
        if (g.rows[ar][ac].k == LdCell::Empty && !g.rows[ar][ac].vlink) return;
        g.clearCell(ar, ac);
        ldApply(seg, "Effacer une cellule");
        ldSelect(ar, ac);
        return;
    }
    g.ensureRows(r + 1);
    LdCell& x = g.rows[r][c];
    if (x.covered || x.k == LdCell::Block) {
        toast("Cette cellule est occupée par un bloc. Effacez le bloc d'abord (outil Gomme).", true);
        ldSelect(r, c);
        return;
    }
    if (t >= LdEdState::T_NO && t <= LdEdState::T_RESET) {
        bool coil = t >= LdEdState::T_COIL;
        std::string v = (x.k == LdCell::Contact || x.k == LdCell::Coil) ? x.var : "";
        x.k = coil ? LdCell::Coil : LdCell::Contact;
        x.type = ldToolType(t);
        x.var = v;
        if (coil) {
            // relie la bobine au dernier élément de la ligne
            int k = c - 1;
            while (k >= 0 && g.rows[r][k].k == LdCell::Empty && !g.rows[r][k].covered && !g.rows[r][k].vlink) --k;
            if (k >= 0) for (int j = k + 1; j < c; ++j) g.rows[r][j].k = LdCell::HLink;
        }
        ldApply(seg, coil ? "Placer une bobine" : "Placer un contact");
        ldSelect(r, c);
        LE.focusVar = v.empty();
        return;
    }
    if (t == LdEdState::T_H) {
        if (x.k == LdCell::Empty) x.k = LdCell::HLink;
        else if (x.k == LdCell::HLink) { x.k = LdCell::Empty; x.vlink = false; }
        else return;
        ldApply(seg, "Liaison horizontale");
        LE.painting = x.k == LdCell::HLink;
        LE.lastR = r;
        LE.lastC = c;
        return;
    }
    if (t == LdEdState::T_V) {
        if (x.k == LdCell::Empty) {
            toast("Une liaison verticale part du bord droit d'un contact, d'une bobine ou d'une liaison horizontale.", true);
            return;
        }
        x.vlink = !x.vlink;
        g.ensureRows(r + 2);
        ldApply(seg, "Liaison verticale");
        ldSelect(r, c);
    }
}

// dessin d'une cellule (contact, bobine, liaison) dans le rectangle a..a+(cw,rh)
void ldDrawCell(ImDrawList* dl, const LdCell& x, ImVec2 a, float cw, float rh, float fs) {
    float t = std::max(1.0f, 1.5f * S), y = a.y + rh * 0.62f, cx = a.x + cw * 0.5f;
    ImU32 ink = C_TEXT;
    auto label = [&](ImVec2 c, const std::string& txt, ImU32 col, float maxW) {
        std::string s2 = fitText(txt, fs, maxW);
        ImVec2 sz = ImGui::GetFont()->CalcTextSizeA(fs, FLT_MAX, 0, s2.c_str());
        dl->AddText(ImGui::GetFont(), fs, ImVec2(c.x - sz.x * 0.5f, c.y), col, s2.c_str());
    };
    switch (x.k) {
        case LdCell::HLink: dl->AddLine(ImVec2(a.x, y), ImVec2(a.x + cw, y), ink, t); break;
        case LdCell::Contact: {
            float g = 6 * S, hh = 9 * S;
            dl->AddLine(ImVec2(a.x, y), ImVec2(cx - g, y), ink, t);
            dl->AddLine(ImVec2(cx + g, y), ImVec2(a.x + cw, y), ink, t);
            dl->AddLine(ImVec2(cx - g, y - hh), ImVec2(cx - g, y + hh), ink, t);
            dl->AddLine(ImVec2(cx + g, y - hh), ImVec2(cx + g, y + hh), ink, t);
            if (x.type == "closedContact") dl->AddLine(ImVec2(cx - g - 2 * S, y + hh), ImVec2(cx + g + 2 * S, y - hh), ink, t);
            if (x.type == "PContact") label(ImVec2(cx, y - fs * 0.5f), "P", ink, cw);
            if (x.type == "NContact") label(ImVec2(cx, y - fs * 0.5f), "N", ink, cw);
            label(ImVec2(cx, a.y + 1 * S), x.var.empty() ? "???" : x.var, x.var.empty() ? C_RED : C_ACCENT, cw - 4 * S);
            break;
        }
        case LdCell::Coil: {
            float r = 8 * S;
            dl->AddLine(ImVec2(a.x, y), ImVec2(cx - r, y), ink, t);
            dl->AddLine(ImVec2(cx + r, y), ImVec2(a.x + cw, y), ink, t);
            dl->PathArcTo(ImVec2(cx + 2 * S, y), r * 1.2f, IM_PI * 0.72f, IM_PI * 1.28f);
            dl->PathStroke(ink, 0, t);
            dl->PathArcTo(ImVec2(cx - 2 * S, y), r * 1.2f, -IM_PI * 0.28f, IM_PI * 0.28f);
            dl->PathStroke(ink, 0, t);
            const char* l = x.type == "setCoil" ? "S" : x.type == "resetCoil" ? "R" : "";
            if (*l) label(ImVec2(cx, y - fs * 0.5f), l, ink, cw);
            label(ImVec2(cx, a.y + 1 * S), x.var.empty() ? "???" : x.var, x.var.empty() ? C_RED : C_ACCENT, cw - 4 * S);
            break;
        }
        default: break;
    }
    if (x.vlink) dl->AddLine(ImVec2(a.x + cw, y), ImVec2(a.x + cw, y + rh), ink, t);
}

void ldBlockDraw(ImDrawList* dl, const LdCell& x, ImVec2 a, float cw, float rh, float fs) {
    float t = std::max(1.0f, 1.5f * S);
    ImU32 ink = C_TEXT;
    auto mid = [&](int k) { return a.y + k * rh + rh * 0.62f; };
    ImVec2 b0 = a + ImVec2(10 * S, rh * 0.25f), b1 = a + ImVec2(x.span * cw - 10 * S, x.height * rh - rh * 0.1f);
    dl->AddRectFilled(b0, b1, C_PANEL);
    dl->AddRect(b0, b1, ink, 0, 0, t);
    auto center = [&](float cx, float y, const std::string& s2, ImU32 col) {
        ImVec2 sz = ImGui::GetFont()->CalcTextSizeA(fs, FLT_MAX, 0, s2.c_str());
        dl->AddText(ImGui::GetFont(), fs, ImVec2(cx - sz.x * 0.5f, y), col, s2.c_str());
    };
    center((b0.x + b1.x) * 0.5f, b0.y + 2 * S, x.blockType, ink);
    center((b0.x + b1.x) * 0.5f, a.y - rh * 0.35f, x.var, C_ACCENT);
    int ni = 0, no = 0;
    for (auto& p : ldPins(x.raw)) {
        if (p.input) {
            float py = mid(1 + ni++);
            dl->AddLine(ImVec2(a.x, py), ImVec2(b0.x, py), ink, t);
            dl->AddText(ImGui::GetFont(), fs, ImVec2(b0.x + 3 * S, py - fs * 0.5f), ink, p.formal.c_str());
            if (!p.value.empty()) {
                ImVec2 sz = ImGui::GetFont()->CalcTextSizeA(fs, FLT_MAX, 0, p.value.c_str());
                dl->AddText(ImGui::GetFont(), fs, ImVec2(a.x - sz.x + 6 * S, py - fs - 1 * S), C_ACCENT, p.value.c_str());
            }
        } else {
            float py = mid(1 + no++);
            ImVec2 sz = ImGui::GetFont()->CalcTextSizeA(fs, FLT_MAX, 0, p.formal.c_str());
            dl->AddLine(ImVec2(b1.x, py), ImVec2(a.x + x.span * cw, py), ink, t);
            dl->AddText(ImGui::GetFont(), fs, ImVec2(b1.x - sz.x - 3 * S, py - fs * 0.5f), ink, p.formal.c_str());
            if (!p.value.empty()) dl->AddText(ImGui::GetFont(), fs, ImVec2(b1.x + 4 * S, py - fs - 1 * S), C_ACCENT, p.value.c_str());
        }
    }
}

// saisie d'une variable avec l'aide à la saisie (chemins complets : VAR.MEMBRE[2].X, UNITE.VAR, instance.Q…)
bool ldVarInput(const char* id, char* buf, size_t n, bool focus, int seg) {
    if (focus) ImGui::SetKeyboardFocusHere();
    AcLineOut o = acLineInput(id, buf, n, seg, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CharsUppercase);
    return o.entered || o.picked || o.edited;
}

void ldProps(int seg) {
    LdGrid& g = LE.g;
    bool has = LE.r >= 0 && LE.r < (int)g.rows.size() && LE.c >= 0 && LE.c < g.cols;
    if (!has) {
        textDim("Choisissez un outil en haut, puis cliquez dans la grille.");
        ImGui::Spacing();
        textDim("Branche en parallèle (OU) : placez le second contact sur la ligne du dessous, puis l'outil « Liaison verticale » sur la cellule du haut, à l'endroit où les deux branches se rejoignent.");
        ImGui::Spacing();
        textDim("La liaison horizontale se trace en glissant la souris. Une bobine placée au bout d'une ligne est reliée automatiquement.");
        ImGui::Spacing();
        textDim("Clic droit : insérer ou supprimer une ligne. Suppr : effacer la cellule choisie.");
    } else {
        LdCell& x = g.rows[LE.r][LE.c];
        ImGui::PushFont(fBold);
        ImGui::Text("Ligne %d · colonne %d", LE.r + 1, LE.c + 1);
        ImGui::PopFont();
        ImGui::Separator();
        std::string me = std::to_string(seg) + ":" + std::to_string(LE.r) + ":" + std::to_string(LE.c);
        if (x.k == LdCell::Contact || x.k == LdCell::Coil) {
            bool coil = x.k == LdCell::Coil;
            static const char* ctypes[] = {"openContact", "closedContact", "PContact", "NContact"};
            static const char* otypes[] = {"coil", "setCoil", "resetCoil"};
            const char** types = coil ? otypes : ctypes;
            int nt = coil ? 3 : 4;
            ImGui::TextUnformatted("Type");
            ImGui::SetNextItemWidth(-1);
            if (ImGui::BeginCombo("##ldtype", coil ? ldCoilLabel(x.type) : ldContactLabel(x.type))) {
                for (int i = 0; i < nt; ++i)
                    if (ImGui::Selectable(coil ? ldCoilLabel(types[i]) : ldContactLabel(types[i]), x.type == types[i]) && x.type != types[i]) {
                        x.type = types[i];
                        ldApply(seg, "Changer le type");
                    }
                ImGui::EndCombo();
            }
            ImGui::TextUnformatted("Variable");
            if (LE.varFor != me) { std::snprintf(LE.var, sizeof LE.var, "%s", x.var.c_str()); LE.varFor = me; }
            bool f = LE.focusVar;
            LE.focusVar = false;
            if (ldVarInput("##ldvar", LE.var, sizeof LE.var, f, seg)) {
                std::string v = trim(LE.var);
                if (v != x.var) { x.var = v; ldApply(seg, "Variable " + v); }
            }
            if (!x.var.empty() && x.var[0] != '%') {
                std::string ty = pathType(compScope(seg), x.var);
                if (ty.empty()) {
                    ImGui::PushStyleColor(ImGuiCol_Text, v4(C_RED));
                    ImGui::TextWrapped("%s : inconnu (ni variable, ni membre).", x.var.c_str());
                    ImGui::PopStyleColor();
                } else textDim("Type : %s", ty.c_str());
            }
        } else if (x.k == LdCell::Block) {
            ImGui::Text("Bloc %s", x.blockType.c_str());
            ImGui::PushFont(fMono);
            ImGui::Text("Instance : %s", x.var.c_str());
            ImGui::PopFont();
            textDim("Paramètres effectifs (laisser vide si la broche est câblée dans le schéma) :");
            if (ImGui::BeginTable("##pins", 2, ImGuiTableFlags_SizingFixedFit)) {
                ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 70 * S);
                ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch);
                for (auto& p : ldPins(x.raw)) {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::Text("%s %s", p.input ? "→" : "←", p.formal.c_str());
                    ImGui::TableNextColumn();
                    // tampon gardé pendant la saisie de cette broche (l'aide à la saisie lit le texte en cours)
                    static std::string pinFor;
                    static char pb[160];
                    std::string pk = me + "/" + p.formal;
                    if (pinFor != pk) std::snprintf(pb, sizeof pb, "%s", p.value.c_str());
                    char tmp[160];
                    char* buf = pinFor == pk ? pb : tmp;
                    if (buf == tmp) std::snprintf(tmp, sizeof tmp, "%s", p.value.c_str());
                    AcLineOut o = acLineInput(("##pin" + p.formal).c_str(), buf, sizeof pb, seg, 0, 8);
                    if (o.active && pinFor != pk) { pinFor = pk; std::snprintf(pb, sizeof pb, "%s", tmp); }
                    if ((o.edited || o.picked || o.entered) && p.value != buf) {
                        std::string nv = trim(buf);
                        pinFor.clear();
                        x.raw = ldSetPin(x.raw, p.formal, p.input, nv);
                        ldApply(seg, "Broche " + p.formal);
                        break;
                    }
                    if (o.deactivated && !ImGui::IsMouseDown(0)) pinFor.clear();
                }
                ImGui::EndTable();
            }
        } else if (x.k == LdCell::HLink) {
            ImGui::TextUnformatted("Liaison horizontale");
        } else {
            textDim("Cellule vide.");
        }
        if (x.k != LdCell::Empty && x.k != LdCell::Block) {
            bool v = x.vlink;
            if (ImGui::Checkbox("Liaison verticale vers la ligne du dessous", &v)) {
                x.vlink = v;
                g.ensureRows(LE.r + 2);
                ldApply(seg, "Liaison verticale");
            }
        }
        if (x.k != LdCell::Empty && btn("Effacer la cellule")) { g.clearCell(LE.r, LE.c); ldApply(seg, "Effacer une cellule"); }
        ImGui::Spacing();
        ImGui::Separator();
        textDim("Lignes");
        if (btn("Insérer au-dessus")) { g.insertRow(LE.r); ldApply(seg, "Insérer une ligne"); ++LE.r; }
        ImGui::SameLine();
        if (btn("Insérer en dessous")) { g.insertRow(LE.r + 1); ldApply(seg, "Insérer une ligne"); }
        if (btn("Supprimer la ligne")) {
            bool under = false;
            for (auto& c : g.rows[LE.r]) under |= c.covered == 2;
            if (under) toast("Cette ligne passe sous un bloc : effacez ou déplacez le bloc d'abord.", true);
            else { g.deleteRow(LE.r); ldApply(seg, "Supprimer une ligne"); LE.r = std::min(LE.r, (int)g.rows.size() - 1); }
        }
    }
    auto pb = g.problems();
    if (!pb.empty()) {
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::PushStyleColor(ImGuiCol_Text, v4(C_RED));
        ImGui::Text("À corriger (%d)", (int)pb.size());
        ImGui::PopStyleColor();
        for (size_t i = 0; i < pb.size() && i < 12; ++i) ImGui::TextWrapped("· %s", pb[i].c_str());
    }
}

void ldEditor(int seg) {
    const Segment& s = P.p.segs[seg];
    if (LE.key != ldKey(s)) {
        LE.g = parseLd(s.raw);
        LE.key = ldKey(s);
        LE.varFor.clear();
        if (LE.sec != s.name) { LE.sec = s.name; LE.r = LE.c = -1; }
    }
    if (!LE.pendSec.empty() && LE.pendSec == s.unit + "/" + s.name) {
        LE.r = LE.pendR;
        LE.c = LE.pendC;
        LE.pendSec.clear();
        LE.varFor.clear();
    }
    if (!LE.g.editable) {
        textDim("Schéma en lecture : %s. Il reste modifiable par la vue XML (expert).", LE.g.why.c_str());
        ldView(seg);
        return;
    }
    // outils
    struct T { int t; const char* l; const char* tip; };
    static const T tools[] = {
        {LdEdState::T_SEL, "Sélection", "Choisir une cellule pour la modifier (Échap)"},
        {LdEdState::T_NO, "-| |-  NO", "Contact normalement ouvert"},
        {LdEdState::T_NF, "-|/|-  NF", "Contact normalement fermé"},
        {LdEdState::T_P, "-|P|-", "Front montant"},
        {LdEdState::T_N, "-|N|-", "Front descendant"},
        {LdEdState::T_COIL, "-( )-", "Bobine"},
        {LdEdState::T_SET, "-(S)-", "Bobine de mise à 1 (SET)"},
        {LdEdState::T_RESET, "-(R)-", "Bobine de mise à 0 (RESET)"},
        {LdEdState::T_H, "Liaison horiz.", "Liaison horizontale : cliquer ou glisser (clic sur une liaison : l'enlève)"},
        {LdEdState::T_V, "Liaison vert.", "Liaison verticale sur le bord droit de la cellule, vers la ligne du dessous"},
        {LdEdState::T_ERASE, "Gomme", "Effacer une cellule ou un bloc"},
    };
    for (auto& t : tools) {
        if (&t != tools) ImGui::SameLine(0, 4 * S);
        ImGui::PushFont(fMono);
        if (btn(t.l, LE.tool == t.t)) LE.tool = (LdEdState::Tool)t.t;
        ImGui::PopFont();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", t.tip);
    }
    ImGui::SameLine(0, 16 * S);
    zoomBadge(gLdZoom, "ldez");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Zoom du schéma : Ctrl + molette sur le schéma, Ctrl+0 = 100 %%");
    LdGrid& g = LE.g;
    float panelW = 300 * S;
    float canvasW = ImGui::GetContentRegionAvail().x - panelW - 8 * S;
    const float S0 = S;
    float cw = std::clamp((canvasW - 50 * S) / g.cols, 70 * S, 150 * S) * gLdZoom;
    ImGui::BeginChild("##ldcanvas", ImVec2(canvasW, 0), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
    zoomWheel(gLdZoom);
    S = S0 * gLdZoom;
    ImGui::SetWindowFontScale(gLdZoom);
    float rh = 30 * S;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 start = ImGui::GetCursorScreenPos();
    ImVec2 o = start + ImVec2(16 * S, 18 * S);
    int nrows = (int)g.rows.size() + 6;
    for (auto& e : g.extras) nrows = std::max(nrows, e.y + 4);
    ImGui::InvisibleButton("##ldhit", ImVec2(g.cols * cw + 40 * S, nrows * rh + 30 * S));
    bool hovered = ImGui::IsItemHovered();
    ImVec2 m = ImGui::GetMousePos();
    int hr = (int)std::floor((m.y - o.y) / rh), hc = (int)std::floor((m.x - o.x) / cw);
    bool inCell = hr >= 0 && hr < nrows && hc >= 0 && hc < g.cols;
    // grille
    for (int r = 0; r <= nrows; ++r)
        for (int c = 0; c <= g.cols; ++c) dl->AddRectFilled(o + ImVec2(c * cw - 1, r * rh - 1), o + ImVec2(c * cw + 1, r * rh + 1), C_MID);
    float t = std::max(1.0f, 1.5f * S);
    dl->AddLine(ImVec2(o.x, o.y), ImVec2(o.x, o.y + nrows * rh), C_TEXT, 3 * S);
    dl->AddLine(ImVec2(o.x + g.cols * cw, o.y), ImVec2(o.x + g.cols * cw, o.y + nrows * rh), C_MID, 2 * S);
    if (hovered && inCell) dl->AddRectFilled(o + ImVec2(hc * cw, hr * rh), o + ImVec2((hc + 1) * cw, (hr + 1) * rh), (C_SEL & 0x00FFFFFF) | 0x90000000);
    ImGui::PushFont(fMono);
    float fs = ImGui::GetFontSize() * 0.86f;
    for (auto& e : g.extras) {
        XNode n;
        XmlError xe;
        if (!parseXml(e.raw, n, xe)) continue;
        int w = std::max(1, std::atoi(n.attr("width") ? n.attr("width")->c_str() : "4"));
        int h = std::max(1, std::atoi(n.attr("height") ? n.attr("height")->c_str() : "1"));
        std::string txt;
        for (auto& k : n.kids) if (k.isText) txt += k.text;
        if (trim(txt).empty()) txt = n.text;
        txt = trim(txt);
        ImVec2 b0 = o + ImVec2(e.x * cw + 4 * S, e.y * rh + 4 * S), b1 = o + ImVec2((e.x + w) * cw - 4 * S, (e.y + h) * rh - 4 * S);
        dl->AddRectFilled(b0, b1, IM_COL32(0xff, 0xfb, 0xe0, 0xff));
        dl->AddRect(b0, b1, C_MID);
        dl->PushClipRect(b0, b1, true);
        dl->AddText(ImGui::GetFont(), fs, b0 + ImVec2(4 * S, 3 * S), C_TEXT, txt.c_str(), nullptr, b1.x - b0.x - 8 * S);
        dl->PopClipRect();
    }
    for (int r = 0; r < (int)g.rows.size(); ++r)
        for (int c = 0; c < g.cols; ++c) {
            const LdCell& x = g.rows[r][c];
            ImVec2 a = o + ImVec2(c * cw, r * rh);
            if (x.k == LdCell::Block) ldBlockDraw(dl, x, a, cw, rh, fs);
            else ldDrawCell(dl, x, a, cw, rh, fs);
        }
    if (LE.r >= 0 && LE.c >= 0 && LE.r < nrows) {
        int sw = 1, sh = 1;
        if (LE.r < (int)g.rows.size() && g.rows[LE.r][LE.c].k == LdCell::Block) { sw = g.rows[LE.r][LE.c].span; sh = g.rows[LE.r][LE.c].height; }
        dl->AddRect(o + ImVec2(LE.c * cw, LE.r * rh), o + ImVec2((LE.c + sw) * cw, (LE.r + sh) * rh), C_ACCENT, 0, 0, 2.5f * S);
    }
    // numéros de ligne
    for (int r = 0; r < nrows; ++r) {
        char b[8];
        std::snprintf(b, sizeof b, "%d", r + 1);
        dl->AddText(ImGui::GetFont(), fs * 0.85f, ImVec2(start.x + 1 * S, o.y + r * rh + rh * 0.35f), C_MID, b);
    }
    ImGui::PopFont();
    // souris
    if (hovered && inCell) {
        if (ImGui::IsMouseClicked(0)) {
            if (ImGui::IsMouseDoubleClicked(0)) { ldSelect(hr, hc); LE.focusVar = true; }
            else ldPlace(seg, hr, hc);
        }
        if (ImGui::IsMouseClicked(1)) { ldSelect(hr, hc); ImGui::OpenPopup("##ldctx"); }
        if (hr < (int)g.rows.size()) {
            const LdCell& x = g.rows[hr][hc];
            if ((x.k == LdCell::Contact || x.k == LdCell::Coil) && !x.var.empty()) {
                int vi = projSheet().doc.indexOfName(x.var);
                if (vi >= 0) {
                    auto& v = projSheet().doc.vars[vi];
                    ImGui::SetTooltip("%s : %s%s%s%s%s", v.name.c_str(), v.type.c_str(), v.address.empty() ? "" : "  ", v.address.c_str(),
                                      v.comment.empty() ? "" : "\n", v.comment.c_str());
                } else if (x.var[0] == '%') ImGui::SetTooltip("%s (adresse)", x.var.c_str());
                else {
                    std::string ty = pathType(compScope(seg), x.var);
                    if (ty.empty()) ImGui::SetTooltip("%s (inconnu : ni variable, ni membre)", x.var.c_str());
                    else ImGui::SetTooltip("%s : %s", x.var.c_str(), ty.c_str());
                }
            }
        }
    }
    if (LE.painting) {
        if (!ImGui::IsMouseDown(0)) LE.painting = false;
        else if (inCell && (hr != LE.lastR || hc != LE.lastC)) {
            LE.lastR = hr;
            LE.lastC = hc;
            g.ensureRows(hr + 1);
            LdCell& x = g.rows[hr][hc];
            if (x.k == LdCell::Empty && !x.covered) { x.k = LdCell::HLink; ldApply(seg, "", false); }
        }
    }
    ImGui::SetWindowFontScale(1.0f);
    S = S0;
    if (ImGui::BeginPopup("##ldctx")) {
        if (menuItem("Insérer une ligne au-dessus")) { g.insertRow(LE.r); ldApply(seg, "Insérer une ligne"); }
        if (menuItem("Insérer une ligne en dessous")) { g.insertRow(LE.r + 1); ldApply(seg, "Insérer une ligne"); }
        if (menuItem("Supprimer la ligne", nullptr, false, LE.r < (int)g.rows.size())) {
            bool under = false;
            for (auto& c : g.rows[LE.r]) under |= c.covered == 2;
            if (under) toast("Cette ligne passe sous un bloc : effacez le bloc d'abord.", true);
            else { g.deleteRow(LE.r); ldApply(seg, "Supprimer une ligne"); }
        }
        ImGui::Separator();
        if (menuItem("Effacer la cellule")) { int k = LE.tool; LE.tool = LdEdState::T_ERASE; ldPlace(seg, LE.r, LE.c); LE.tool = (LdEdState::Tool)k; }
        ImGui::Separator();
        std::string cv;
        if (LE.r >= 0 && LE.r < (int)g.rows.size() && LE.c >= 0 && LE.c < (int)g.rows[LE.r].size()) cv = g.rows[LE.r][LE.c].var;
        if (menuItem(("Chercher « " + (cv.empty() ? std::string("…") : cv) + " » dans le code").c_str(), nullptr, false, !cv.empty())) codeFindFor(cv);
        if (menuItem("Copies ×N de cette section…")) openDupSubst(0, seg, "");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Copier ce schéma dans de nouvelles sections avec des variables différentes");
        if (ImGui::BeginMenu(("Section " + P.p.segs[seg].name).c_str())) {
            sectionCtx(seg);
            ImGui::EndMenu();
        }
        ImGui::EndPopup();
    }
    // clavier
    if (ImGui::IsWindowFocused() && !ImGui::GetIO().WantTextInput) {
        if (ImGui::IsKeyPressed(ImGuiKey_Escape)) { LE.tool = LdEdState::T_SEL; }
        if (ImGui::IsKeyPressed(ImGuiKey_Delete) && LE.r >= 0 && LE.r < (int)g.rows.size()) {
            int k = LE.tool;
            LE.tool = LdEdState::T_ERASE;
            ldPlace(seg, LE.r, LE.c);
            LE.tool = (LdEdState::Tool)k;
        }
        if (LE.r >= 0) {
            if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow) && LE.c > 0) ldSelect(LE.r, LE.c - 1);
            if (ImGui::IsKeyPressed(ImGuiKey_RightArrow) && LE.c + 1 < g.cols) ldSelect(LE.r, LE.c + 1);
            if (ImGui::IsKeyPressed(ImGuiKey_UpArrow) && LE.r > 0) ldSelect(LE.r - 1, LE.c);
            if (ImGui::IsKeyPressed(ImGuiKey_DownArrow) && LE.r + 1 < nrows) ldSelect(LE.r + 1, LE.c);
            if (ImGui::IsKeyPressed(ImGuiKey_Enter)) LE.focusVar = true;
        }
    }
    (void)t;
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##ldprops", ImVec2(0, 0), ImGuiChildFlags_Borders);
    ldProps(seg);
    ImGui::EndChild();
}

// ------------------------------------------------------------------ édition SFC (séquence)

struct SfcEdState {
    std::string key, sec;
    SfcChart c;
    int step = -1;
    char name[64] = {0};
    std::string nameFor;
} SE;

void dropEditors(const Segment& s) {
    std::string pre = s.tag + "|" + s.unit + "/" + s.name + "|";
    for (auto it = P.eds.begin(); it != P.eds.end();) it = it->first.rfind(pre, 0) == 0 ? P.eds.erase(it) : std::next(it);
}

void selectBlock(int seg, const std::string& name) {
    const Segment& s = P.p.segs[seg];
    for (size_t k = 0; k < s.code.size(); ++k) if (s.code[k].name == name) P.selBlock = (int)k;
}

bool sfcApply(int seg, const std::string& what, const std::string& focusBlock = "") {
    std::string err;
    Project before = P.p;
    if (!P.p.setSfc(seg, SE.c, err)) { toast("Grafcet non modifié : " + err, true); return false; }
    // annulation : l'état d'avant
    P.undo.push_back(before);
    P.undoLbl.push_back(what + " (" + P.p.segs[seg].name + ")");
    if (P.undo.size() > 40) { P.undo.erase(P.undo.begin()); P.undoLbl.erase(P.undoLbl.begin()); }
    P.redo.clear();
    P.redoLbl.clear();
    P.modified = true;
    dropEditors(P.p.segs[seg]);
    SE.key.clear();
    if (!focusBlock.empty()) selectBlock(seg, focusBlock);
    if (P.selBlock >= (int)P.p.segs[seg].code.size()) P.selBlock = 0;
    updateTitle();
    return true;
}

void sfcTools(int seg) {
    const Segment& s = P.p.segs[seg];
    std::string key = s.name + "#" + std::to_string(std::hash<std::string>()(s.raw));
    if (SE.key != key) {
        SE.c = parseSfc(s.raw);
        SE.key = key;
        if (SE.sec != s.name) { SE.sec = s.name; SE.step = -1; }
        SE.nameFor.clear();
    }
    SfcChart& c = SE.c;
    if (!c.editable) {
        textDim("Graphe en lecture (%s). Les actions et conditions restent modifiables ; la structure, par la vue XML.", c.why.c_str());
        return;
    }
    if (SE.step >= (int)c.steps.size()) SE.step = (int)c.steps.size() - 1;
    int i = SE.step;
    bool has = i >= 0;
    if (btn("+ Étape")) {
        int at = has ? i + 1 : (int)c.steps.size();
        SfcStep st;
        st.name = P.p.uniqueName(s.name.substr(0, 26) + "_E" + std::to_string(c.steps.size()), s.unit);
        SfcTrans tr;
        tr.name = P.p.uniqueName(st.name + "_T", s.unit);
        c.steps.insert(c.steps.begin() + at, st);
        c.trans.insert(c.trans.begin() + at, tr);
        if (sfcApply(seg, "Ajouter l'étape " + st.name, tr.name)) SE.step = at;
        return;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Ajoute une étape (et sa transition) après l'étape choisie, ou à la fin.");
    ImGui::SameLine();
    if (btn("Supprimer l'étape", false, ImVec2(0, 0), has && c.steps.size() > 1)) {
        std::string nm = c.steps[i].name;
        bool wasInit = c.steps[i].initial;
        c.steps.erase(c.steps.begin() + i);
        c.trans.erase(c.trans.begin() + i);
        if (wasInit) { c.steps[0].initial = true; c.steps[0].dirty = true; }
        if (iequals(c.jump, nm)) for (auto& x : c.steps) if (x.initial) c.jump = x.name;
        if (sfcApply(seg, "Supprimer l'étape " + nm)) SE.step = std::min(i, (int)c.steps.size() - 1);
        return;
    }
    ImGui::SameLine();
    if (btn("Initiale", false, ImVec2(0, 0), has && !c.steps[i].initial)) {
        for (auto& x : c.steps) if (x.initial) { x.initial = false; x.dirty = true; }
        c.steps[i].initial = true;
        c.steps[i].dirty = true;
        sfcApply(seg, "Étape initiale " + c.steps[i].name);
        return;
    }
    ImGui::SameLine();
    if (btn("+ Action…", false, ImVec2(0, 0), has)) ImGui::OpenPopup("##sfcact");
    if (ImGui::BeginPopup("##sfcact")) {
        static const char* qs[][2] = {{"N", "N : tant que l'étape est active"},
                                       {"P1", "P1 : une fois, à l'activation"},
                                       {"P0", "P0 : une fois, à la désactivation"},
                                       {"S", "S : mise à 1 mémorisée"},
                                       {"R", "R : remise à 0"}};
        for (auto& q : qs)
            if (menuItem(q[1])) {
                SfcAction a;
                a.qualifier = q[0];
                a.name = P.p.uniqueName(c.steps[i].name.substr(0, 28) + "_" + q[0], s.unit);
                c.steps[i].actions.push_back(a);
                c.steps[i].dirty = true;
                sfcApply(seg, "Ajouter l'action " + a.name, a.name);
                ImGui::EndPopup();
                return;
            }
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    ImGui::TextUnformatted("Renvoi vers");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(170 * S);
    if (ImGui::BeginCombo("##jump", c.jump.c_str())) {
        for (auto& x : c.steps)
            if (ImGui::Selectable(x.name.c_str(), iequals(x.name, c.jump)) && !iequals(x.name, c.jump)) {
                c.jump = x.name;
                sfcApply(seg, "Renvoi vers " + x.name);
                ImGui::EndCombo();
                return;
            }
        ImGui::EndCombo();
    }
    if (!has) { textDim("Cliquez une étape du graphe pour la renommer, lui ajouter des actions ou insérer une étape après elle."); return; }
    // étape choisie : nom et actions
    SfcStep& st = c.steps[i];
    ImGui::TextUnformatted("Étape");
    ImGui::SameLine();
    std::string me = s.name + ":" + std::to_string(i) + ":" + st.name;
    if (SE.nameFor != me) { std::snprintf(SE.name, sizeof SE.name, "%s", st.name.c_str()); SE.nameFor = me; }
    ImGui::SetNextItemWidth(200 * S);
    ImGui::PushFont(fMono);
    ImGui::InputText("##stepname", SE.name, sizeof SE.name, ImGuiInputTextFlags_CharsUppercase);
    ImGui::PopFont();
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        std::string nm = trim(SE.name);
        if (nm != st.name) {
            if (!validIdent(nm)) toast("Nom d'étape invalide : lettres, chiffres et _, 32 caractères au plus.", true);
            else if (!iequals(nm, st.name) && P.p.nameTaken(nm, s.unit)) toast(nm + " est déjà utilisé dans le projet.", true);
            else {
                if (iequals(c.jump, st.name)) c.jump = nm;
                std::string old = st.name;
                st.name = nm;
                st.dirty = true;
                sfcApply(seg, "Renommer l'étape " + old);
                return;
            }
            SE.nameFor.clear();
        }
    }
    for (size_t k = 0; k < st.actions.size(); ++k) {
        ImGui::SameLine();
        ImGui::PushID((int)k);
        std::string l = st.actions[k].qualifier + " " + st.actions[k].name + "  ×";
        if (ImGui::SmallButton(l.c_str())) {
            std::string nm = st.actions[k].name;
            st.actions.erase(st.actions.begin() + k);
            st.dirty = true;
            sfcApply(seg, "Retirer l'action " + nm);
            ImGui::PopID();
            return;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Retirer cette action de l'étape (son code est supprimé).");
        ImGui::PopID();
    }
    auto pb = c.problems();
    for (auto& p : pb) {
        ImGui::PushStyleColor(ImGuiCol_Text, v4(C_RED));
        ImGui::TextWrapped("À corriger : %s", p.c_str());
        ImGui::PopStyleColor();
    }
}

// ------------------------------------------------------------------ rendu SFC

void sfcView(int seg, float width) {
    const Segment& s = P.p.segs[seg];
    XNode root;
    XmlError e;
    if (!parseXml(s.raw, root, e)) return;
    struct It { int k; int x, y; std::string name; std::vector<std::pair<std::string, std::string>> acts; std::string cond; };
    std::vector<It> its;
    std::function<void(const XNode&)> walk = [&](const XNode& n) {
        for (auto& k : n.kids) {
            if (k.isText) continue;
            if (k.name == "step" || k.name == "transition" || k.name == "jumpSFC") {
                It it{k.name == "step" ? (k.attr("stepType") && *k.attr("stepType") == "initialStep" ? 1 : 0) : k.name == "transition" ? 2 : 3, 0, 0, "", {}, ""};
                if (auto* p = k.child("objPosition")) {
                    it.x = std::atoi(p->attr("posX") ? p->attr("posX")->c_str() : "0");
                    it.y = std::atoi(p->attr("posY") ? p->attr("posY")->c_str() : "0");
                }
                if (auto* a = k.attr("stepName")) it.name = *a;
                for (auto& a : k.kids) {
                    if (a.isText || a.name != "action") continue;
                    std::string q = a.attr("qualifier") ? *a.attr("qualifier") : "";
                    std::string nm;
                    if (auto* an = a.child("actionName")) { if (auto* sn = an->child("sectionName")) nm = sn->text; else nm = trim(an->text); }
                    it.acts.push_back({q, trim(nm)});
                }
                if (auto* tc = k.child("transitionCondition")) {
                    if (auto* sn = tc->child("sectionName")) it.cond = trim(sn->text);
                    else it.cond = trim(tc->text);
                    if (tc->attr("invertLogic") && *tc->attr("invertLogic") == "true") it.cond = "NOT " + it.cond;
                }
                its.push_back(it);
            } else walk(k);
        }
    };
    walk(root);
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
    sfcTools(seg);
    ImGui::PopTextWrapPos();
    zoomBadge(gSfcZoom, "sfcz");
    ImGui::SameLine();
    textDim("Ctrl + molette sur le Grafcet pour zoomer");
    const float S0 = S;
    ImGui::BeginChild("##sfc", ImVec2(width, 0), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
    zoomWheel(gSfcZoom);
    S = S0 * gSfcZoom;
    ImGui::SetWindowFontScale(gSfcZoom);
    float cw = 210 * S, rh = 46 * S;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 o = ImGui::GetCursorScreenPos() + ImVec2(8 * S, 8 * S);
    int mx = 1, my = 1;
    for (auto& it : its) { mx = std::max(mx, it.x + 1); my = std::max(my, it.y + 1); }
    ImGui::Dummy(ImVec2(mx * cw + 20 * S, my * rh + 20 * S));
    std::map<std::pair<int, int>, int> at;
    for (size_t i = 0; i < its.size(); ++i) at[{its[i].x, its[i].y}] = (int)i;
    float t = std::max(1.0f, 1.5f * S);
    // d'abord toutes les liaisons, puis les éléments par-dessus
    for (auto& it : its) {
        float cx = o.x + it.x * cw + 90 * S, y0 = o.y + it.y * rh;
        if (at.count({it.x, it.y + 1}) && it.k != 3) dl->AddLine(ImVec2(cx, y0 + rh * 0.5f), ImVec2(cx, y0 + rh * 1.5f), C_TEXT, t);
        if (it.k == 2) dl->AddLine(ImVec2(cx, y0), ImVec2(cx, y0 + rh), C_TEXT, t);
    }
    for (auto& it : its) {
        float cx = o.x + it.x * cw + 90 * S, y0 = o.y + it.y * rh;
        if (it.k <= 1) {
            ImGui::PushFont(fBold);
            float hw = std::max(52 * S, ImGui::CalcTextSize(it.name.c_str()).x * 0.5f + 10 * S);
            ImGui::PopFont();
            ImVec2 a(cx - hw, y0 + 6 * S), b(cx + hw, y0 + rh - 6 * S);
            dl->AddRectFilled(a, b, C_PANEL);
            int si = SE.c.find(it.name);
            bool selStep = si >= 0 && si == SE.step;
            dl->AddRect(a, b, selStep ? C_ACCENT : C_TEXT, 0, 0, selStep ? 3 * S : t);
            ImGui::SetCursorScreenPos(a);
            ImGui::PushID(("st" + it.name).c_str());
            if (ImGui::InvisibleButton("##step", b - a)) SE.step = si;
            ImGui::PopID();
            if (it.k == 1) dl->AddRect(a + ImVec2(3 * S, 3 * S), b - ImVec2(3 * S, 3 * S), C_TEXT, 0, 0, t);
            ImGui::PushFont(fBold);
            ImVec2 sz = ImGui::CalcTextSize(it.name.c_str());
            dl->AddText(ImVec2(cx - sz.x * 0.5f, (a.y + b.y - sz.y) * 0.5f), C_TEXT, it.name.c_str());
            ImGui::PopFont();
            float ax = b.x + 14 * S;
            if (!it.acts.empty()) dl->AddLine(ImVec2(b.x, (a.y + b.y) * 0.5f), ImVec2(ax, (a.y + b.y) * 0.5f), C_TEXT, t);
            float ay = a.y;
            for (auto& [q, nm] : it.acts) {
                std::string l = q + "  " + nm;
                ImGui::SetCursorScreenPos(ImVec2(ax, ay));
                ImGui::PushID(nm.c_str());
                if (ImGui::SmallButton(l.c_str()))
                    for (size_t k = 0; k < s.code.size(); ++k) if (s.code[k].name == nm) P.selBlock = (int)k;
                ImGui::PopID();
                ay += ImGui::GetFrameHeight() + 1;
            }
        } else if (it.k == 2) {
            float y = y0 + rh * 0.5f;
            dl->AddRectFilled(ImVec2(cx - 14 * S, y - 2 * S), ImVec2(cx + 14 * S, y + 2 * S), C_TEXT);
            ImGui::SetCursorScreenPos(ImVec2(cx + 22 * S, y - ImGui::GetFrameHeight() * 0.5f));
            ImGui::PushID(it.cond.c_str());
            if (ImGui::SmallButton(it.cond.c_str())) {
                std::string c = it.cond.rfind("NOT ", 0) == 0 ? it.cond.substr(4) : it.cond;
                for (size_t k = 0; k < s.code.size(); ++k) if (s.code[k].name == c) P.selBlock = (int)k;
            }
            ImGui::PopID();
        } else {
            dl->AddLine(ImVec2(cx, y0), ImVec2(cx, y0 + rh * 0.45f), C_TEXT, t);
            dl->AddTriangleFilled(ImVec2(cx - 7 * S, y0 + rh * 0.45f), ImVec2(cx + 7 * S, y0 + rh * 0.45f), ImVec2(cx, y0 + rh * 0.7f), C_TEXT);
            dl->AddText(ImVec2(cx + 12 * S, y0 + rh * 0.4f), C_TEXT, ("→ " + it.name).c_str());
        }
    }
    ImGui::SetWindowFontScale(1.0f);
    S = S0;
    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::IsMouseReleased(ImGuiMouseButton_Right)) ImGui::OpenPopup("##sfcctx");
    if (ImGui::BeginPopup("##sfcctx")) {
        if (menuItem("Copies ×N de ce Grafcet…")) openDupSubst(0, seg, "");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Copier ce Grafcet (étapes, actions, transitions) dans de nouvelles sections\navec des variables et des noms d'étapes différents");
        if (ImGui::BeginMenu(("Section " + s.name).c_str())) {
            sectionCtx(seg);
            ImGui::EndMenu();
        }
        ImGui::EndPopup();
    }
    ImGui::EndChild();
    ImGui::EndGroup();
}

// ------------------------------------------------------------------ tables DDT / DFB

// renvoie true si la liste a changé
bool fieldTable(const char* id, std::vector<PField>& fs, bool withInit, const char* what) {
    bool changed = false;
    int del = -1, up = -1, down = -1;
    if (ImGui::BeginTable(id, 6, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_ScrollY,
                          ImVec2(0, std::min(ImGui::GetContentRegionAvail().y - 40 * S, (fs.size() + 2) * (ImGui::GetFrameHeight() + 6 * S))))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, 30 * S);
        ImGui::TableSetupColumn("Nom", ImGuiTableColumnFlags_WidthFixed, 190 * S);
        ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, 210 * S);
        ImGui::TableSetupColumn(withInit ? "Valeur init." : "", ImGuiTableColumnFlags_WidthFixed, withInit ? 110 * S : 1);
        ImGui::TableSetupColumn("Commentaire", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 96 * S);
        ImGui::TableHeadersRow();
        for (size_t i = 0; i < fs.size(); ++i) {
            PField& f = fs[i];
            ImGui::PushID((int)i);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::PushFont(fMono);
            ImGui::Text("%d", (int)i + 1);
            auto edit = [&](const char* lid, std::string& v) {
                char buf[512];
                std::snprintf(buf, sizeof buf, "%s", v.c_str());
                ImGui::SetNextItemWidth(-1);
                ImGui::InputText(lid, buf, sizeof buf);
                if (ImGui::IsItemDeactivatedAfterEdit() && v != buf) { v = buf; f.dirty = true; changed = true; }
            };
            ImGui::TableNextColumn(); edit("##n", f.name);
            ImGui::TableNextColumn(); edit("##t", f.type);
            ImGui::TableNextColumn(); if (withInit) edit("##i", f.init);
            ImGui::PopFont();
            ImGui::TableNextColumn(); edit("##c", f.comment);
            ImGui::TableNextColumn();
            if (ImGui::SmallButton("↑")) up = (int)i;
            ImGui::SameLine();
            if (ImGui::SmallButton("↓")) down = (int)i;
            ImGui::SameLine();
            if (ImGui::SmallButton("×")) del = (int)i;
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (up > 0) { std::swap(fs[up], fs[up - 1]); fs[up].dirty = fs[up - 1].dirty = true; changed = true; }
    if (down >= 0 && down + 1 < (int)fs.size()) { std::swap(fs[down], fs[down + 1]); fs[down].dirty = fs[down + 1].dirty = true; changed = true; }
    if (del >= 0) { fs.erase(fs.begin() + del); changed = true; }
    if (btn((std::string("Ajouter ") + what).c_str())) {
        PField f;
        int n = (int)fs.size() + 1;
        do { f.name = std::string(std::strncmp(what, "un champ", 8) == 0 ? "CHAMP" : std::strncmp(what, "une variable", 12) == 0 ? "VAR" : "P") + std::to_string(n++); } while (std::any_of(fs.begin(), fs.end(), [&](const PField& x) { return iequals(x.name, f.name); }));
        f.type = "INT";
        f.dirty = true;
        fs.push_back(f);
        changed = true;
    }
    return changed;
}

// vérifie noms et types d'une liste de champs ; renvoie le 1er problème
std::string checkFields(const std::vector<PField>& fs) {
    std::set<std::string> seen;
    Sheet& sh = projSheet();
    for (auto& f : fs) {
        if (!validIdent(f.name)) return "nom invalide : « " + f.name + " »";
        if (!seen.insert(toUpper(f.name)).second) return "nom en double : " + f.name;
        if (!sh.doc.isKnownType(f.type) && f.type != "TON" && f.type != "TOF" && f.type != "TP" && f.type != "R_TRIG" && f.type != "F_TRIG" &&
            P.p.find("EFBSource", f.type) < 0)
            return "type inconnu pour " + f.name + " : « " + f.type + " » (vérifiez l'orthographe ; un type de bibliothèque est accepté par Control Expert)";
    }
    return "";
}

void ddtView(int seg) {
    Segment& s = P.p.segs[seg];
    ImGui::PushFont(fBold);
    ImGui::Text("Champs de %s (%d)", s.name.c_str(), (int)s.fields.size());
    ImGui::PopFont();
    std::vector<PField> fs = s.fields;
    if (fieldTable("##ddt", fs, true, "un champ")) {
        projSnapshot("Modifier le DDT " + s.name);
        P.p.segs[seg].fields = fs;
        P.p.touchFields(seg);
        projTypesChanged();
    }
    std::string w = checkFields(P.p.segs[seg].fields);
    if (!w.empty()) { ImGui::SameLine(); ImGui::TextColored(v4(C_RED), "%s", w.c_str()); }
}

void dfbView(int seg) {
    Segment& s = P.p.segs[seg];
    // onglets : groupes de paramètres, puis code
    static const char* names[] = {"Entrées", "Sorties", "Entrées/sorties", "Publiques", "Privées"};
    for (int g = 0; g <= G_COUNT; ++g) {
        if (g) ImGui::SameLine(0, 2 * S);
        std::string l = g < G_COUNT ? std::string(names[g]) + " (" + std::to_string(s.params[g].size()) + ")" : "Code (" + std::to_string(s.code.size()) + ")";
        bool on = P.dfbGroup == g;
        if (on) ImGui::PushStyleColor(ImGuiCol_Button, v4(C_SEL));
        if (btn((l + "##g" + std::to_string(g)).c_str())) P.dfbGroup = g;
        if (on) ImGui::PopStyleColor();
    }
    ImGui::Separator();
    if (P.dfbGroup < G_COUNT) {
        int g = P.dfbGroup;
        textDim(g <= G_INOUT ? "Paramètres du bloc, dans l'ordre des broches (PositionPin renuméroté automatiquement)."
                             : g == G_PUBLIC ? "Variables publiques : lisibles depuis l'extérieur (INSTANCE.VARIABLE)." : "Variables privées : internes au bloc.");
        std::vector<PField> fs = s.params[g];
        if (fieldTable("##dfb", fs, g >= G_PUBLIC || g == G_IN, "un paramètre")) {
            projSnapshot("Modifier le DFB " + s.name);
            P.p.segs[seg].params[g] = fs;
            P.p.segs[seg].groupDirty[g] = true;
            P.p.regen(P.p.segs[seg]);
            projTypesChanged();
        }
        std::vector<PField> all;
        for (int k = 0; k < G_COUNT; ++k) all.insert(all.end(), P.p.segs[seg].params[k].begin(), P.p.segs[seg].params[k].end());
        std::string w = checkFields(all);
        if (!w.empty()) { ImGui::SameLine(); ImGui::TextColored(v4(C_RED), "%s", w.c_str()); }
        return;
    }
    if (s.code.empty()) { textDim("Ce DFB n'a pas de section en ST (LD / FBD : voir l'onglet XML)."); return; }
    if (s.code.size() > 1) {
        for (size_t k = 0; k < s.code.size(); ++k) {
            if (k) ImGui::SameLine();
            if (ImGui::RadioButton(s.code[k].name.c_str(), P.selBlock == (int)k)) P.selBlock = (int)k;
        }
    }
    int b = std::clamp(P.selBlock, 0, (int)s.code.size() - 1);
    codeToolbar(seg, b);
    codeEditor(seg, b, 0);
}

// la grille de l'onglet XSY (barre d'outils, barre de formule, grille, état, clavier) sur st.sheet
void gridPane() {
    editorToolbar(false);
    formulaBar();
    float statusH = ImGui::GetFontSize() + 14 * S;
    float bodyH = ImGui::GetContentRegionAvail().y - statusH;
    ImGui::BeginChild("##gridhost", ImVec2(0, bodyH), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    grid();
    ImGui::EndChild();
    statusBar();
    if (!ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId) && ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows)) gridKeyboard();
}

// texte XML complet d'une unité (lecture)
std::string unitXml(int h) {
    std::string t = P.p.segs[h].raw;
    int e = P.p.unitEnd(h);
    for (int i = h + 1; i <= e; ++i) t += P.p.segs[i].lead + P.p.segs[i].raw;
    return t;
}

void unitView(int h) {
    const std::string unit = P.p.segs[h].name;
    struct G { const char* tag; const char* label; const char* help; };
    static const G gs[] = {
        {"publicLocalVariables", "Publiques", "Variables publiques : lisibles et modifiables depuis tout le programme, sous la forme UNITÉ.VARIABLE."},
        {"privateLocalVariables", "Privées", "Variables privées : visibles seulement par les sections de l'unité."},
        {"inputParameters", "Entrées", "Paramètres d'entrée de l'unité."},
        {"outputParameters", "Sorties", "Paramètres de sortie de l'unité."},
        {"inOutParameters", "Entrées/sorties", "Paramètres d'entrée/sortie de l'unité."},
    };
    std::vector<int> shown;   // index dans gs
    for (int g = 0; g < 5; ++g) if (g < 2 || P.p.unitVars(unit, gs[g].tag, false) >= 0) shown.push_back(g);
    auto us = P.p.unitSections(unit);
    int nTabs = (int)shown.size() + 2;   // + sections + XML
    if (P.dfbGroup >= nTabs) P.dfbGroup = 0;
    for (int t = 0; t < nTabs; ++t) {
        if (t) ImGui::SameLine(0, 2 * S);
        std::string l;
        if (t < (int)shown.size()) {
            int v = P.p.unitVars(unit, gs[shown[t]].tag, false);
            l = std::string(gs[shown[t]].label) + " (" + std::to_string(v >= 0 ? P.p.segs[v].fields.size() : 0) + ")";
        } else if (t == (int)shown.size()) l = "Sections (" + std::to_string(us.size()) + ")";
        else l = "XML (lecture)";
        bool on = P.dfbGroup == t;
        if (on) ImGui::PushStyleColor(ImGuiCol_Button, v4(C_SEL));
        if (btn((l + "##ug" + std::to_string(t)).c_str())) P.dfbGroup = t;
        if (on) ImGui::PopStyleColor();
    }
    ImGui::Separator();
    int t = P.dfbGroup;
    if (t < (int)shown.size()) {
        const G& g = gs[shown[t]];
        textDim("%s  Même grille que la table des variables : formules, étirer, dupliquer, filtres, tri, Ctrl+F… Ctrl+Z annule dans la grille.", g.help);
        ugShow(unit, g.tag);
        gridPane();
        ugSync();
        return;
    }
    if (t == (int)shown.size()) {
        textDim("Sections de l'unité, dans l'ordre d'exécution. Double-clic : ouvrir. Clic droit dans l'arbre : monter, descendre, renommer…");
        if (ImGui::BeginTable("##usecs", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, ImVec2(0, 0))) {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, 40 * S);
            ImGui::TableSetupColumn("Langage", ImGuiTableColumnFlags_WidthFixed, 80 * S);
            ImGui::TableSetupColumn("Section", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableHeadersRow();
            ImGui::PushFont(fMono);
            int open = -1;
            for (int k : us) {
                const Segment& s = P.p.segs[k];
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::Text("%d", s.order);
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(langName(s.lang));
                ImGui::TableNextColumn();
                if (ImGui::Selectable((s.name + "##us" + std::to_string(k)).c_str(), false, ImGuiSelectableFlags_AllowDoubleClick) && ImGui::IsMouseDoubleClicked(0)) open = k;
            }
            ImGui::PopFont();
            ImGui::EndTable();
            if (open >= 0) selectSeg(open);
        }
        return;
    }
    // XML de toute l'unité, en lecture
    std::string key = "unit|" + unit + "|" + std::to_string(P.undo.size());
    if (!P.xml || P.xmlFor != key) {
        std::string x = unitXml(h);
        x.erase(std::remove(x.begin(), x.end(), '\r'), x.end());
        makeXmlEditor(x, key);
    }
    P.xml->SetReadOnly(true);
    textDim("Lecture seule : chaque section se modifie dans sa propre vue XML.");
    ImGui::PushFont(fMono);
    P.xml->Render("##unitxml", ImVec2(0, 0), true);
    ImGui::PopFont();
}

void configView(int seg) {
    auto mods = P.p.modules();
    ImGui::PushFont(fBold);
    ImGui::Text("Configuration matérielle : %d modules%s", (int)mods.size(), P.p.cpu.empty() ? "" : (" · UC " + P.p.cpu).c_str());
    ImGui::PopFont();
    textDim("Lecture seule ici (modifiable dans l'onglet XML, en mode expert). Les voies et leurs réglages sont dans le XML.");
    if (ImGui::BeginTable("##mods", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, ImVec2(0, 0))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Adresse", ImGuiTableColumnFlags_WidthFixed, 140 * S);
        ImGui::TableSetupColumn("Référence", ImGuiTableColumnFlags_WidthFixed, 180 * S);
        ImGui::TableSetupColumn("Famille", ImGuiTableColumnFlags_WidthFixed, 180 * S);
        ImGui::TableSetupColumn("Version", ImGuiTableColumnFlags_WidthFixed, 90 * S);
        ImGui::TableSetupColumn("Bus", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();
        ImGui::PushFont(fMono);
        for (auto& m : mods) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(m.topo.c_str());
            ImGui::TableNextColumn(); ImGui::Text("%*s%s", m.depth * 2, "", m.partNumber.c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(m.family.c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(m.version.c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(m.bus.c_str());
        }
        ImGui::PopFont();
        ImGui::EndTable();
    }
    (void)seg;
}

// ------------------------------------------------------------------ arbre du projet

void treeLeaf(const std::string& label, bool selected, std::function<void()> onClick, std::function<void()> ctx = nullptr, const char* tip = nullptr) {
    ImGuiTreeNodeFlags f = ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth;
    if (selected) f |= ImGuiTreeNodeFlags_Selected;
    ImGui::TreeNodeEx(label.c_str(), f);
    if (selected && P.reveal && !ImGui::IsItemVisible()) ImGui::SetScrollHereY(0.5f);
    if (ImGui::IsItemClicked(0) || ImGui::IsItemClicked(1)) onClick();
    if (tip && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
    if (ctx && ImGui::BeginPopupContextItem()) { ctx(); ImGui::EndPopup(); }
}

void askName(ProjUI::Ask a, const std::string& initial, const std::string& target = "") {
    P.ask = a;
    P.openAsk = true;
    P.askErr.clear();
    P.askTarget = target;
    std::snprintf(P.nameBuf, sizeof P.nameBuf, "%s", initial.c_str());
}

std::string suggestName(const std::string& base, const std::string& unit = std::string()) {
    std::string b = base;
    int n = 2;
    std::string c = b;
    while (P.p.nameTaken(c, unit) || projSheet().doc.indexOfName(c) >= 0) c = b + "_" + std::to_string(n++);
    return c;
}

// unité où créer une nouvelle section, d'après la sélection (vide = hors unité)
std::string targetUnit(int cur) {
    if (cur < 0) return "";
    const Segment& s = P.p.segs[cur];
    return s.isUnit() || s.isSection() ? s.unit : "";
}

void sectionCtx(int i) {
    const Segment& s = P.p.segs[i];
    if (menuItem("Renommer…")) { selectSeg(i); askName(ProjUI::A_RENAME, s.name); }
    if (menuItem("Dupliquer…", nullptr, false, s.lang != Lang::SFC)) { selectSeg(i); askName(ProjUI::A_DUP, suggestName(s.name + "_COPIE", s.unit)); }
    if (menuItem("Copies avec substitution…")) { selectSeg(i); openDupSubst(0, i, ""); }
    bool moved = false;
    if (ImGui::BeginMenu("Déplacer vers")) {
        std::vector<std::string> dests = {""};
        for (int h : P.p.units()) dests.push_back(P.p.segs[h].name);
        for (auto& u : dests) {
            if (iequals(u, s.unit)) continue;
            if (menuItem(u.empty() ? "(hors unité, programme de la tâche)" : ("l'unité " + u).c_str())) {
                Project before = P.p;
                std::string name = s.name, err;
                projSnapshot("Déplacer " + name);
                int n = P.p.moveSectionTo(i, u, err);
                if (n < 0) { P.p = before; P.undo.pop_back(); P.undoLbl.pop_back(); toast("Déplacement impossible : " + err, true); }
                else {
                    selectSeg(n);
                    toast(name + " déplacée " + (u.empty() ? "hors unité" : "dans " + u) + " · vérifiez les variables privées utilisées");
                }
                moved = true;
                break;
            }
        }
        ImGui::EndMenu();
    }
    if (moved) return;   // la section a changé de place : s n'est plus valable
    if (menuItem("Monter (exécutée plus tôt)")) { projSnapshot("Monter " + s.name); P.p.moveSection(i, -1); }
    if (menuItem("Descendre (exécutée plus tard)")) { projSnapshot("Descendre " + s.name); P.p.moveSection(i, +1); }
    ImGui::Separator();
    if (menuItem("Nouvelle section ST après…")) { selectSeg(i); askName(ProjUI::A_NEW_ST, suggestName("NOUVELLE_SECTION", s.unit)); }
    if (menuItem("Nouvelle section LD après…")) { selectSeg(i); askName(ProjUI::A_NEW_LD, suggestName("NOUVELLE_SECTION", s.unit)); }
    if (menuItem("Nouvelle section SFC après…")) { selectSeg(i); askName(ProjUI::A_NEW_SFC, suggestName("NOUVEAU_GRAFCET", s.unit)); }
    if (s.unit.empty() && menuItem("Nouvelle unité de programmation après…")) { selectSeg(i); askName(ProjUI::A_NEW_UNIT, suggestName("UNITE")); }
    ImGui::Separator();
    if (menuItem("Supprimer la section…")) { selectSeg(i); P.ask = ProjUI::A_DELETE; P.openAsk = true; }
}

void unitCtx(int i) {
    const Segment& s = P.p.segs[i];
    if (menuItem("Renommer l'unité…")) { selectSeg(i); askName(ProjUI::A_RENAME, s.name); }
    if (menuItem("Monter (exécutée plus tôt)")) { projSnapshot("Monter " + s.name); P.p.moveSection(i, -1); }
    if (menuItem("Descendre (exécutée plus tard)")) { projSnapshot("Descendre " + s.name); P.p.moveSection(i, +1); }
    ImGui::Separator();
    if (menuItem("Nouvelle section ST dans l'unité…")) { selectSeg(i); askName(ProjUI::A_NEW_ST, suggestName("NOUVELLE_SECTION", s.name)); }
    if (menuItem("Nouvelle section LD dans l'unité…")) { selectSeg(i); askName(ProjUI::A_NEW_LD, suggestName("NOUVELLE_SECTION", s.name)); }
    if (menuItem("Nouvelle section SFC dans l'unité…")) { selectSeg(i); askName(ProjUI::A_NEW_SFC, suggestName("NOUVEAU_GRAFCET", s.name)); }
    if (menuItem("Nouvelle unité après…")) { selectSeg(i); askName(ProjUI::A_NEW_UNIT, suggestName("UNITE")); }
    ImGui::Separator();
    if (menuItem("Supprimer l'unité et ses sections…")) { selectSeg(i); P.ask = ProjUI::A_DELETE; P.openAsk = true; }
}

void typeCtx(int i) {
    const Segment& s = P.p.segs[i];
    if (menuItem("Renommer…")) { selectSeg(i); askName(ProjUI::A_RENAME_TYPE, s.name); }
    if (menuItem("Exporter…")) { selectSeg(i); exportTypeDialog(i); }
    ImGui::Separator();
    if (menuItem("Supprimer…")) { selectSeg(i); P.ask = ProjUI::A_DELETE; P.openAsk = true; }
}

void projectTree() {
    ImGui::PushStyleVar(ImGuiStyleVar_IndentSpacing, 14 * S);
    int cur = selSeg();
    auto mods = P.p.modules();
    treeLeaf("Configuration matérielle (" + std::to_string(mods.size()) + ")", P.node == ProjUI::N_CONFIG, [] { P.node = ProjUI::N_CONFIG; P.view = 0; });
    treeLeaf("Variables (" + std::to_string(projSheet().doc.vars.size()) + ")", P.node == ProjUI::N_VARS, [] { P.node = ProjUI::N_VARS; });
    auto ddts = P.p.ofTag("DDTSource");
    auto openIf = [&](const char* tag, const char* tag2 = "") {
        if (P.reveal && cur >= 0 && (P.p.segs[cur].tag == tag || P.p.segs[cur].tag == tag2)) ImGui::SetNextItemOpen(true);
    };
    openIf("DDTSource");
    if (ImGui::TreeNodeEx(("DDT (" + std::to_string(ddts.size()) + ")###ddt").c_str(), ImGuiTreeNodeFlags_SpanAvailWidth)) {
        std::sort(ddts.begin(), ddts.end(), [](int a, int b) { return naturalLess(P.p.segs[a].name, P.p.segs[b].name); });
        ImGui::PushFont(fMono);
        for (int i : ddts) treeLeaf(P.p.segs[i].name + "##" + std::to_string(i), cur == i, [i] { selectSeg(i); }, [i] { typeCtx(i); });
        ImGui::PopFont();
        ImGui::TreePop();
    }
    auto dfbs = P.p.ofTag("FBSource");
    openIf("FBSource");
    if (ImGui::TreeNodeEx(("DFB (" + std::to_string(dfbs.size()) + ")###dfb").c_str(), ImGuiTreeNodeFlags_SpanAvailWidth)) {
        std::sort(dfbs.begin(), dfbs.end(), [](int a, int b) { return naturalLess(P.p.segs[a].name, P.p.segs[b].name); });
        ImGui::PushFont(fMono);
        for (int i : dfbs) treeLeaf(P.p.segs[i].name + "##" + std::to_string(i), cur == i, [i] { selectSeg(i); }, [i] { typeCtx(i); });
        ImGui::PopFont();
        ImGui::TreePop();
    }
    auto secs = P.p.sections();
    auto nUnits = P.p.units().size();
    std::string progLbl = "Programme (" + std::to_string(secs.size()) + " sections" + (nUnits ? ", " + std::to_string(nUnits) + " unités" : std::string()) + ")###prog";
    auto secLeaf = [&](int i) {
        const Segment& s = P.p.segs[i];
        char lbl[160];
        std::snprintf(lbl, sizeof lbl, "%-3s %s##%d", langName(s.lang), s.name.c_str(), i);
        treeLeaf(lbl, cur == i, [i] { selectSeg(i); }, [i] { sectionCtx(i); });
    };
    if (ImGui::TreeNodeEx(progLbl.c_str(), ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth)) {
        for (auto& task : P.p.tasks()) {
            auto items = P.p.topItems(task);
            if (ImGui::TreeNodeEx(("Tâche " + task + " (" + std::to_string(items.size()) + ")###t" + task).c_str(), ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth)) {
                ImGui::PushFont(fMono);
                for (int i : items) {
                    const Segment& s = P.p.segs[i];
                    if (!s.isUnit()) { secLeaf(i); continue; }
                    auto us = P.p.unitSections(s.name);
                    bool inside = cur >= 0 && !P.p.segs[cur].isUnit() && iequals(P.p.segs[cur].unit, s.name);
                    if (P.reveal && inside) ImGui::SetNextItemOpen(true);
                    ImGuiTreeNodeFlags f = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth | (cur == i ? ImGuiTreeNodeFlags_Selected : 0);
                    char lbl[160];
                    std::snprintf(lbl, sizeof lbl, "UNITÉ %s (%d)###u%s", s.name.c_str(), (int)us.size(), s.name.c_str());
                    if (cur != i) ImGui::PushStyleColor(ImGuiCol_Text, v4(C_ACCENT));
                    bool open = ImGui::TreeNodeEx(lbl, f);
                    if (cur != i) ImGui::PopStyleColor();
                    if (cur == i && P.reveal && !ImGui::IsItemVisible()) ImGui::SetScrollHereY(0.5f);
                    if ((ImGui::IsItemClicked(0) || ImGui::IsItemClicked(1)) && !ImGui::IsItemToggledOpen()) selectSeg(i);
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Unité de programmation : variables publiques / privées et sections propres. Clic : ses variables ; flèche : ses sections.");
                    if (ImGui::BeginPopupContextItem()) { unitCtx(i); ImGui::EndPopup(); }
                    if (open) {
                        for (int k : us) secLeaf(k);
                        ImGui::TreePop();
                    }
                }
                ImGui::PopFont();
                ImGui::TreePop();
            }
        }
        ImGui::TreePop();
    }
    auto efs = P.p.ofTag("EFSource");
    auto efbs = P.p.ofTag("EFBSource");
    efs.insert(efs.end(), efbs.begin(), efbs.end());
    openIf("EFSource", "EFBSource");
    if (ImGui::TreeNodeEx(("Fonctions de bibliothèque (" + std::to_string(efs.size()) + ")###lib").c_str(), ImGuiTreeNodeFlags_SpanAvailWidth)) {
        std::sort(efs.begin(), efs.end(), [](int a, int b) { return naturalLess(P.p.segs[a].name, P.p.segs[b].name); });
        ImGui::PushFont(fMono);
        for (int i : efs) treeLeaf(P.p.segs[i].name + "##" + std::to_string(i), cur == i, [i] { selectSeg(i); }, nullptr,
                                   "Fonction de la bibliothèque Control Expert utilisée par le projet (description en lecture seule).");
        ImGui::PopFont();
        ImGui::TreePop();
    }
    P.reveal = false;
    ImGui::PopStyleVar();
}

// ------------------------------------------------------------------ dialogues du projet

void exportTypeDialog(int i) {
    const Segment& s = P.p.segs[i];
    bool dfb = s.tag == "FBSource";
    std::string sug = s.name + (dfb ? ".XDB" : ".XDD");
    if (!plat::hasNativeDialogs()) { st.pathSeg = i; askPath(true, 4); std::snprintf(st.pathBuf, sizeof st.pathBuf, "%s", sug.c_str()); return; }
    std::string p = plat::saveFileDialog(sug, dfb ? plat::FK_XDB : plat::FK_XDD);
    if (!p.empty()) exportTypeTo(i, p);
}

void exportTypeTo(int i, const std::string& path) {
    std::string err;
    if (!plat::writeFileAtomic(path, P.p.exportType(i), err)) { toast("Export impossible : " + err, true); return; }
    auto deps = P.p.typeDeps(i);
    toast(P.p.segs[i].name + " exporté" + (deps.empty() ? "" : " avec " + std::to_string(deps.size()) + " type(s) utilisé(s)") + " : " + path);
}

void importTypesFrom(const std::string& path) {
    std::string text, err;
    if (!plat::readFile(path, text, err)) { toast("Lecture impossible : " + err, true); return; }
    Project before = P.p;
    std::vector<std::string> added;
    projSnapshot("Importer des types");
    int n = P.p.importTypes(text, true, added, err);
    if (n <= 0) {
        P.p = before;
        P.undo.pop_back();
        P.undoLbl.pop_back();
        toast(err.empty() ? "Rien à importer." : "Import impossible : " + err, true);
        return;
    }
    projTypesChanged();
    std::string l;
    for (auto& a : added) l += (l.empty() ? "" : ", ") + a;
    toast("Importé : " + l);
}

void chooseImportTypes() {
    if (!plat::hasNativeDialogs()) { askPath(false, 3); return; }
    std::string p = plat::openFileDialog(plat::FK_TYPES);
    if (!p.empty()) importTypesFrom(p);
}

void projectDialogs() {
    if (P.openAsk) { ImGui::OpenPopup(P.ask == ProjUI::A_DELETE ? "Supprimer" : "Nom"); P.openAsk = false; }
    int cur = selSeg();
    if (ImGui::BeginPopupModal("Supprimer", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (cur < 0) { ImGui::CloseCurrentPopup(); ImGui::EndPopup(); return; }
        const Segment& s = P.p.segs[cur];
        std::string what = s.isSection() ? "la section " + s.name + (s.unit.empty() ? "" : " (unité " + s.unit + ")")
                         : s.isUnit() ? "l'unité " + s.name + " avec ses " + std::to_string(P.p.unitSections(s.name).size()) + " section(s) et ses variables"
                                      : (s.tag == "DDTSource" ? "le DDT " : "le DFB ") + s.name;
        ImGui::Text("Supprimer %s ?", what.c_str());
        if (s.isUnit()) textDim("Le code qui utilise %s.VARIABLE ailleurs ne compilera plus.", s.name.c_str());
        if (!s.isSection() && !s.isUnit()) {
            int users = 0;
            std::regex re("\\b" + s.name + "\\b", std::regex::icase);
            for (auto& v : projSheet().doc.vars) if (std::regex_search(v.type, re)) ++users;
            if (users) ImGui::TextColored(v4(C_RED), "%d variable(s) sont de ce type : elles deviendront invalides.", users);
        }
        textDim("Ctrl+Z (bouton Annuler de la barre) la rétablit.");
        if (btn("Supprimer", true, ImVec2(120 * S, 0))) {
            projSnapshot("Supprimer " + s.name);
            P.p.deleteSegment(cur);
            projTypesChanged();
            P.node = ProjUI::N_NONE;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (btn("Annuler", false, ImVec2(120 * S, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::SetNextWindowSize(ImVec2(520 * S, 0));
    if (ImGui::BeginPopupModal("Nom", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        const char* title = "";
        switch (P.ask) {
            case ProjUI::A_NEW_ST: title = "Nouvelle section en ST (texte structuré)"; break;
            case ProjUI::A_NEW_LD: title = "Nouvelle section en LD (ladder)"; break;
            case ProjUI::A_NEW_SFC: title = "Nouvelle section en SFC (Grafcet)"; break;
            case ProjUI::A_DUP: title = "Dupliquer la section"; break;
            case ProjUI::A_RENAME: title = cur >= 0 && P.p.segs[cur].isUnit() ? "Renommer l'unité de programmation" : "Renommer la section"; break;
            case ProjUI::A_NEW_UNIT: title = "Nouvelle unité de programmation (avec une section ST)"; break;
            case ProjUI::A_NEW_DDT: title = "Nouveau DDT (structure)"; break;
            case ProjUI::A_NEW_DFB: title = "Nouveau DFB (bloc fonction)"; break;
            case ProjUI::A_RENAME_TYPE: title = "Renommer le type (les variables et types qui l'utilisent suivent)"; break;
            default: break;
        }
        ImGui::PushFont(fBold);
        ImGui::TextUnformatted(title);
        ImGui::PopFont();
        bool newSec = P.ask == ProjUI::A_NEW_ST || P.ask == ProjUI::A_NEW_LD || P.ask == ProjUI::A_NEW_SFC;
        if (newSec && cur >= 0 && P.p.segs[cur].isUnit())
            textDim("Ajoutée à la fin de l'unité %s.", P.p.segs[cur].name.c_str());
        else if (newSec && cur >= 0 && P.p.segs[cur].isSection() && !P.p.segs[cur].unit.empty())
            textDim("Placée juste après %s, dans l'unité %s.", P.p.segs[cur].name.c_str(), P.p.segs[cur].unit.c_str());
        else if (newSec && cur >= 0 && P.p.segs[cur].isSection())
            textDim("Placée juste après %s, dans la tâche %s.", P.p.segs[cur].name.c_str(), P.p.segs[cur].task.c_str());
        if (P.ask == ProjUI::A_NEW_UNIT && cur >= 0 && (P.p.segs[cur].isSection() || P.p.segs[cur].isUnit()))
            textDim("Placée juste après %s, dans la tâche %s.", P.p.segs[cur].isUnit() || P.p.segs[cur].unit.empty() ? P.p.segs[cur].name.c_str() : P.p.segs[cur].unit.c_str(),
                    P.p.taskOf(P.p.segs[cur]).c_str());
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(-1);
        ImGui::PushFont(fMono);
        bool enter = ImGui::InputText("##nm", P.nameBuf, sizeof P.nameBuf, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CharsUppercase);
        ImGui::PopFont();
        if (!P.askErr.empty()) ImGui::TextColored(v4(C_RED), "%s", P.askErr.c_str());
        if (btn("OK", true, ImVec2(120 * S, 0)) || enter) {
            std::string nm = trim(P.nameBuf), err;
            bool ok = false;
            if (!validIdent(nm)) err = "nom invalide : lettres, chiffres et _ ; 32 caractères au plus ; pas de chiffre au début";
            else switch (P.ask) {
                case ProjUI::A_NEW_ST:
                case ProjUI::A_NEW_LD:
                case ProjUI::A_NEW_SFC: {
                    std::string unit = targetUnit(cur);
                    if (P.p.nameTaken(nm, unit)) { err = "le nom " + nm + " est déjà utilisé" + (unit.empty() ? std::string() : " dans l'unité " + unit); break; }
                    std::string task = cur >= 0 && (P.p.segs[cur].isSection() || P.p.segs[cur].isUnit()) ? P.p.taskOf(P.p.segs[cur]) : P.p.tasks()[0];
                    projSnapshot("Nouvelle section " + nm);
                    int i = P.p.addSection(nm, P.ask == ProjUI::A_NEW_LD ? Lang::LD : P.ask == ProjUI::A_NEW_SFC ? Lang::SFC : Lang::ST, task,
                                           cur >= 0 && P.p.segs[cur].isSection() ? cur : -1, unit);
                    selectSeg(i);
                    ok = true;
                    break;
                }
                case ProjUI::A_NEW_UNIT: {
                    if (P.p.nameTaken(nm)) { err = "le nom " + nm + " est déjà utilisé"; break; }
                    std::string task = cur >= 0 && (P.p.segs[cur].isSection() || P.p.segs[cur].isUnit()) ? P.p.taskOf(P.p.segs[cur]) : P.p.tasks()[0];
                    projSnapshot("Nouvelle unité " + nm);
                    int i = P.p.addUnit(nm, task, cur >= 0 && (P.p.segs[cur].isSection() || P.p.segs[cur].isUnit()) ? cur : -1);
                    selectSeg(i);
                    ok = true;
                    break;
                }
                case ProjUI::A_DUP: {
                    Project before = P.p;
                    projSnapshot("Dupliquer " + (cur >= 0 ? P.p.segs[cur].name : std::string()));
                    int i = cur >= 0 ? P.p.duplicateSection(cur, nm, err) : -1;
                    if (i >= 0) { selectSeg(i); ok = true; }
                    else { P.p = before; P.undo.pop_back(); P.undoLbl.pop_back(); }
                    break;
                }
                case ProjUI::A_RENAME: {
                    if (cur < 0) break;
                    Project before = P.p;
                    projSnapshot("Renommer " + P.p.segs[cur].name);
                    if (P.p.renameSection(cur, nm, err)) { selectSeg(cur); ok = true; }
                    else { P.p = before; P.undo.pop_back(); P.undoLbl.pop_back(); }
                    break;
                }
                case ProjUI::A_NEW_DDT:
                case ProjUI::A_NEW_DFB: {
                    if (P.p.nameTaken(nm)) { err = "le nom " + nm + " est déjà utilisé"; break; }
                    projSnapshot(std::string(P.ask == ProjUI::A_NEW_DDT ? "Nouveau DDT " : "Nouveau DFB ") + nm);
                    int i = P.ask == ProjUI::A_NEW_DDT ? P.p.addDdt(nm) : P.p.addDfb(nm);
                    projTypesChanged();
                    selectSeg(i);
                    ok = true;
                    break;
                }
                case ProjUI::A_RENAME_TYPE: {
                    if (cur < 0) break;
                    Project before = P.p;
                    std::string old = P.p.segs[cur].name;
                    projSnapshot("Renommer " + old);
                    if (P.p.renameType(cur, nm, err)) {
                        // variables du projet de ce type
                        Sheet& sh = projSheet();
                        std::regex re("\\b" + old + "\\b", std::regex::icase);
                        int n = 0;
                        for (auto& v : sh.doc.vars) {
                            std::string t = std::regex_replace(v.type, re, nm);
                            if (t != v.type) { v.type = t; v.dirty = true; ++n; }
                        }
                        if (n) sh.modified = true;
                        projTypesChanged();
                        selectSeg(cur);
                        toast(old + " → " + nm + (n ? " · " + std::to_string(n) + " variable(s) mises à jour" : ""));
                        ok = true;
                    } else { P.p = before; P.undo.pop_back(); P.undoLbl.pop_back(); }
                    break;
                }
                default: break;
            }
            if (ok) ImGui::CloseCurrentPopup();
            else P.askErr = err;
        }
        ImGui::SameLine();
        if (btn("Annuler", false, ImVec2(120 * S, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

// ------------------------------------------------------------------ écran du projet

void projectToolbar() {
    if (btn("Ouvrir…")) guardThen(Pending::Open);
    ImGui::SameLine();
    if (btn(P.p.zipped ? "Exporter le ZEF…" : "Exporter le XEF…", true)) chooseAndExportProject();
    ImGui::SameLine(0, 16 * S);
    if (btn("Annuler", false, ImVec2(0, 0), !P.undo.empty())) projUndo(false);
    if (ImGui::IsItemHovered() && !P.undo.empty()) ImGui::SetTooltip("Annuler : %s", P.undoLbl.back().c_str());
    ImGui::SameLine();
    if (btn("Rétablir", false, ImVec2(0, 0), !P.redo.empty())) projUndo(true);
    ImGui::SameLine(0, 16 * S);
    int cur = selSeg();
    bool isUnit = cur >= 0 && P.p.segs[cur].isUnit();
    bool isSec = cur >= 0 && P.p.segs[cur].isSection();
    bool isType = cur >= 0 && (P.p.segs[cur].tag == "DDTSource" || P.p.segs[cur].tag == "FBSource");
    std::string tu = targetUnit(cur);
    if (btn("+ Section ST")) askName(ProjUI::A_NEW_ST, suggestName("NOUVELLE_SECTION", tu));
    ImGui::SameLine();
    if (btn("+ Section LD")) askName(ProjUI::A_NEW_LD, suggestName("NOUVELLE_SECTION", tu));
    ImGui::SameLine();
    if (btn("+ Section SFC")) askName(ProjUI::A_NEW_SFC, suggestName("NOUVEAU_GRAFCET", tu));
    ImGui::SameLine();
    if (btn("+ Unité")) askName(ProjUI::A_NEW_UNIT, suggestName("UNITE"));
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Nouvelle unité de programmation (variables publiques / privées et sections propres)");
    ImGui::SameLine();
    if (btn("Dupliquer", false, ImVec2(0, 0), isSec && P.p.segs[cur].lang != Lang::SFC)) askName(ProjUI::A_DUP, suggestName(P.p.segs[cur].name + "_COPIE", P.p.segs[cur].unit));
    ImGui::SameLine();
    if (btn("Copies ×N…", false, ImVec2(0, 0))) openDupSubst(isSec ? 0 : 2, cur, "");
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Copier une section (ou du code) plusieurs fois avec des variables différentes :\nune ligne par copie, une colonne par fragment à remplacer (MESD6 → MESD7…)");
    ImGui::SameLine();
    if (btn("Renommer", false, ImVec2(0, 0), isSec || isType || isUnit)) askName(isSec || isUnit ? ProjUI::A_RENAME : ProjUI::A_RENAME_TYPE, P.p.segs[cur].name);
    ImGui::SameLine();
    if (btn("Supprimer", false, ImVec2(0, 0), isSec || isType || isUnit)) { P.ask = ProjUI::A_DELETE; P.openAsk = true; }
    ImGui::SameLine();
    isSec = isSec || isUnit;
    if (btn("↑", false, ImVec2(0, 0), isSec)) { projSnapshot("Monter " + P.p.segs[cur].name); P.p.moveSection(cur, -1); }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Monter la section (exécutée plus tôt dans la tâche)");
    ImGui::SameLine();
    if (btn("↓", false, ImVec2(0, 0), isSec)) { projSnapshot("Descendre " + P.p.segs[cur].name); P.p.moveSection(cur, +1); }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Descendre la section (exécutée plus tard dans la tâche)");
    ImGui::SameLine(0, 16 * S);
    if (btn("+ DDT")) askName(ProjUI::A_NEW_DDT, suggestName("T_NOUVEAU"));
    ImGui::SameLine();
    if (btn("+ DFB")) askName(ProjUI::A_NEW_DFB, suggestName("DFB_NOUVEAU"));
    ImGui::SameLine();
    if (btn("Importer DDT / DFB…")) chooseImportTypes();
    ImGui::SameLine();
    if (btn("Exporter le type…", false, ImVec2(0, 0), isType)) exportTypeDialog(cur);
    ImGui::SameLine(0, 16 * S);
    if (btn("Rechercher (Ctrl+F)")) openCodeFind(false);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Chercher une variable, un membre de DDT ou un élément de tableau dans tout le code du projet");
}

void projectContent() {
    if (P.node == ProjUI::N_VARS) {
        gridPane();
        return;
    }
    if (P.node == ProjUI::N_CONFIG) {
        int io = -1;
        for (size_t i = 0; i < P.p.segs.size(); ++i) if (P.p.segs[i].tag == "IOConf") io = (int)i;
        if (ImGui::RadioButton("Modules", P.view == 0)) P.view = 0;
        ImGui::SameLine();
        if (ImGui::RadioButton("XML (expert)", P.view == 1)) P.view = 1;
        ImGui::Separator();
        if (P.view == 1 && io >= 0) { P.selName = ""; xmlView(io, true); }
        else configView(io);
        return;
    }
    int cur = selSeg();
    if (cur < 0) {
        textDim("Choisissez un élément dans l'arbre à gauche.");
        return;
    }
    Segment& s = P.p.segs[cur];
    // en-tête
    ImGui::PushFont(fBold);
    if (s.isUnit()) {
        ImGui::Text("Unité de programmation %s   ·   tâche %s   ·   position %d", s.name.c_str(), s.task.c_str(), s.order);
        ImGui::PopFont();
        ImGui::Separator();
        unitView(cur);
        return;
    }
    if (s.isSection() && !s.unit.empty())
        ImGui::Text("%s   ·   %s   ·   unité %s (tâche %s)   ·   position %d", s.name.c_str(), langName(s.lang), s.unit.c_str(), P.p.taskOf(s).c_str(), s.order);
    else if (s.isSection()) ImGui::Text("%s   ·   %s   ·   tâche %s   ·   position %d", s.name.c_str(), langName(s.lang), s.task.c_str(), s.order);
    else if (s.tag == "DDTSource") ImGui::Text("DDT %s", s.name.c_str());
    else if (s.tag == "FBSource") ImGui::Text("DFB %s", s.name.c_str());
    else ImGui::Text("%s (bibliothèque)", s.name.c_str());
    ImGui::PopFont();
    bool lib = s.tag == "EFSource" || s.tag == "EFBSource";
    if (!lib) {
        ImGui::SameLine(0, 24 * S);
        const char* v0 = s.lang == Lang::ST ? "Code" : s.lang == Lang::LD ? "Schéma" : s.lang == Lang::SFC ? "Grafcet" : s.tag == "DDTSource" ? "Champs" : s.tag == "FBSource" ? "Interface et code" : "Vue";
        if (ImGui::RadioButton(v0, P.view == 0)) P.view = 0;
        ImGui::SameLine();
        if (ImGui::RadioButton("XML (expert)", P.view == 1)) P.view = 1;
    }
    ImGui::Separator();
    if (lib || P.view == 1) { xmlView(cur, !lib); return; }
    switch (s.lang) {
        case Lang::ST:
            codeToolbar(cur, 0);
            codeEditor(cur, 0, 0);
            return;
        case Lang::LD:
            ldEditor(cur);
            return;
        case Lang::SFC: {
            float w = std::max(300 * S, ImGui::GetContentRegionAvail().x * 0.42f);
            sfcView(cur, w);
            ImGui::SameLine();
            ImGui::BeginGroup();
            if (s.code.empty()) textDim("Pas d'action ni de transition en ST.");
            else {
                int b = std::clamp(P.selBlock, 0, (int)s.code.size() - 1);
                ImGui::SetNextItemWidth(-1);
                if (ImGui::BeginCombo("##blk", s.code[b].name.c_str())) {
                    for (size_t k = 0; k < s.code.size(); ++k) if (ImGui::Selectable(s.code[k].name.c_str(), (int)k == b)) P.selBlock = (int)k;
                    ImGui::EndCombo();
                }
                codeToolbar(cur, b);
                codeEditor(cur, b, 0);
            }
            ImGui::EndGroup();
            return;
        }
        default: break;
    }
    if (s.tag == "DDTSource") { ddtView(cur); return; }
    if (s.tag == "FBSource") { dfbView(cur); return; }
    textDim("Langage %s : édition dans l'onglet XML (mode expert).", langName(s.lang));
}

void projectStatus() {
    ImGui::PushFont(fMono);
    std::string l = (P.path.empty() ? std::string("projet") : plat::fileName(P.path)) + " · " + P.p.product + (P.p.cpu.empty() ? "" : " · UC " + P.p.cpu) + " · " +
                    std::to_string(P.p.sections().size()) + " sections · " + (P.p.units().empty() ? std::string() : std::to_string(P.p.units().size()) + " unités · ") +
                    std::to_string(projSheet().doc.vars.size()) + " variables";
    textDim("%s", l.c_str());
    ImGui::SameLine();
    if (!st.msg.empty() && ImGui::GetTime() - st.msgTime < 8) ImGui::TextColored(v4(st.msgError ? C_RED : C_TEXT), "   %s", st.msg.c_str());
    std::string right = projModified() ? "Modifié · non exporté" : "Enregistré";
    float rw = ImGui::CalcTextSize(right.c_str()).x + 16 * S;
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowContentRegionMax().x - rw));
    ImGui::TextUnformatted(right.c_str());
    ImGui::PopFont();
}

void projectHome() {
    ImGui::Dummy(ImVec2(0, 30 * S));
    ImGui::Indent(40 * S);
    ImGui::PushFont(fBig);
    ImGui::TextUnformatted("PROJET CONTROL EXPERT");
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0, 8 * S));
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 760 * S);
    ImGui::TextWrapped("Ouvrez l'export complet d'un projet (Control Expert : Fichier › Exporter le projet…, format .XEF ou .ZEF). "
                       "Tout le projet s'affiche : configuration, DDT, DFB, variables, sections ST / LD / SFC. "
                       "Le projet modifié s'exporte au même format, puis se réimporte dans Control Expert (Fichier › Ouvrir, ou Importer).");
    ImGui::Dummy(ImVec2(0, 6 * S));
    ImGui::TextWrapped("Ce qui n'a pas été modifié est réécrit à l'identique, octet par octet.");
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(0, 14 * S));
    if (btn("Ouvrir un projet XEF / ZEF…", true, ImVec2(280 * S, 36 * S))) guardThen(Pending::Open);
    ImGui::Unindent(40 * S);
}

// ------------------------------------------------------------------ Ctrl+F : recherche dans le code

struct CodeFindState {
    bool open = false, focus = false, replace = false;
    char q[256] = {0}, r[256] = {0};
    bool text = false, matchCase = false;
    std::vector<CodeHit> hits;
    std::vector<char> on;
    std::string doneQ;            // requête des résultats affichés
    bool doneText = false, doneCase = false;
    size_t undoN = 0, redoN = 0;
    int cur = -1;
    std::string msg;
} CF;

void openCodeFind(bool replace) {
    CF.open = true;
    CF.focus = true;
    CF.replace = CF.replace || replace;
}

void runCodeFind();
void codeFindFor(const std::string& word) {
    std::snprintf(CF.q, sizeof CF.q, "%s", word.c_str());
    CF.text = !parsePathQuery(word).valid();
    openCodeFind(false);
    runCodeFind();
}

bool codeFindInstead(bool replace) {    // Ctrl+F dans l'onglet Projet, hors table des variables
    if (gTab != 1 || !P.has || P.node == ProjUI::N_VARS || !UG.active.empty()) return false;
    openCodeFind(replace);
    return true;
}

void runCodeFind() {
    commitEditors();
    SearchOpts o;
    o.text = CF.text;
    o.matchCase = CF.matchCase;
    CF.hits = searchCode(P.p, CF.q, o);
    CF.on.assign(CF.hits.size(), 1);
    CF.doneQ = CF.q;
    CF.doneText = CF.text;
    CF.doneCase = CF.matchCase;
    CF.undoN = P.undo.size();
    CF.redoN = P.redo.size();
    CF.cur = -1;
    CF.msg.clear();
    if (!CF.text && trim(CF.q).size() && !parsePathQuery(CF.q).valid()) CF.msg = "Ce n'est pas un nom de variable : cochez « Texte » pour chercher ce texte tel quel.";
}

int visualCol(const std::string& line, size_t bytes, int tab) {
    int c = 0;
    for (size_t i = 0; i < bytes && i < line.size();) {
        unsigned char ch = line[i];
        if (ch == '\t') { c = (c / tab) * tab + tab; ++i; continue; }
        i += ch < 0x80 ? 1 : ch >= 0xF0 ? 4 : ch >= 0xE0 ? 3 : ch >= 0xC0 ? 2 : 1;
        ++c;
    }
    return c;
}

void gotoHit(const CodeHit& h) {
    if (h.seg < 0 || h.seg >= (int)P.p.segs.size()) return;
    selectSeg(h.seg);
    Segment& s = P.p.segs[h.seg];
    if (h.block < 0) {
        LE.pendSec = s.unit + "/" + s.name;
        LE.pendR = h.line;
        LE.pendC = h.col;
        return;
    }
    if (h.block >= (int)s.code.size()) return;
    P.selBlock = h.block;
    if (s.tag == "FBSource") P.dfbGroup = G_COUNT;
    const std::string& t = s.code[h.block].text;
    size_t ls = h.pos == 0 ? std::string::npos : t.rfind('\n', h.pos - 1);
    ls = ls == std::string::npos ? 0 : ls + 1;
    size_t le = t.find('\n', ls);
    std::string line = t.substr(ls, (le == std::string::npos ? t.size() : le) - ls);
    TextEditor& te = editorFor(edKey(s, h.block), t);
    int c0 = visualCol(line, h.pos - ls, te.GetTabSize()), c1 = visualCol(line, h.pos - ls + h.len, te.GetTabSize());
    te.SetCursorPosition(TextEditor::Coordinates(h.line, c1));
    te.SetSelection(TextEditor::Coordinates(h.line, c0), TextEditor::Coordinates(h.line, c1));
}

std::string hitPlace(const Segment& s) {
    std::string w = s.unit.empty() ? "" : s.unit + " › ";
    if (s.tag == "FBSource") return "DFB " + s.name;
    return w + s.name + "  (" + langName(s.lang) + ")";
}

void codeFindWindow() {
    if (!CF.open) return;
    ImGui::SetNextWindowSize(ImVec2(820 * S, 560 * S), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter() + ImVec2(160 * S, 20 * S), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleColor(ImGuiCol_Text, v4(C_WHITE));
    bool vis = ImGui::Begin("Rechercher dans le code (Ctrl+F)###codefind", &CF.open, ImGuiWindowFlags_NoCollapse);
    ImGui::PopStyleColor();
    if (!vis) { ImGui::End(); return; }
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) CF.open = false;
    // le projet a changé (annuler, rétablir…) : on relance
    if (!CF.doneQ.empty() && (CF.undoN != P.undo.size() || CF.redoN != P.redo.size())) runCodeFind();
    labelCol("Rechercher");
    ImGui::SetNextItemWidth(-1);
    if (CF.focus) { ImGui::SetKeyboardFocusHere(); CF.focus = false; }
    ImGui::PushFont(fMono);
    bool enter = ImGui::InputText("##cfq", CF.q, sizeof CF.q, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::PopFont();
    if (ImGui::RadioButton("Variable / membre", !CF.text)) CF.text = false;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("WCOMM : la variable, tous ses éléments et UNITE.WCOMM\nWCOMM[3] : l'élément 3   ·   WCOMM[*].0 : le bit 0 de chaque élément\n"
                          "MOTEUR.ETAT : un membre   ·   .ETAT : ce membre de n'importe quelle variable (DDT)\nCommentaires et chaînes ignorés.");
    ImGui::SameLine();
    if (ImGui::RadioButton("Texte", CF.text)) CF.text = true;
    if (CF.text) { ImGui::SameLine(); ImGui::Checkbox("Respecter la casse", &CF.matchCase); }
    ImGui::SameLine(0, 20 * S);
    if (ImGui::Checkbox("Remplacer", &CF.replace)) {}
    if (CF.replace) {
        labelCol("Remplacer par");
        ImGui::SetNextItemWidth(-1);
        ImGui::PushFont(fMono);
        ImGui::InputText("##cfr", CF.r, sizeof CF.r);
        ImGui::PopFont();
    }
    bool changed = CF.doneQ != CF.q || CF.doneText != CF.text || CF.doneCase != CF.matchCase;
    if (btn("Rechercher", true) || enter || (changed && std::strlen(CF.q) >= 2)) runCodeFind();
    ImGui::SameLine();
    if (btn("Chercher dans la table des variables")) {
        std::snprintf(st.findBuf, sizeof st.findBuf, "%s", CF.q);
        showVarsNode();
        openFind(false);
    }
    int nOn = (int)std::count(CF.on.begin(), CF.on.end(), 1);
    if (CF.replace) {
        ImGui::SameLine(0, 20 * S);
        if (btn(("Remplacer les cochées (" + std::to_string(nOn) + ")").c_str(), false, ImVec2(0, 0), nOn > 0)) {
            // vérifie que la liste correspond encore au code (frappe en cours reportée d'abord)
            auto before = CF.hits;
            auto onBefore = CF.on;
            runCodeFind();
            bool same = before.size() == CF.hits.size();
            for (size_t i = 0; same && i < before.size(); ++i)
                same = before[i].seg == CF.hits[i].seg && before[i].block == CF.hits[i].block && before[i].pos == CF.hits[i].pos && before[i].line == CF.hits[i].line;
            if (!same) toast("Le code a changé depuis la recherche : vérifiez la liste, puis recommencez.", true);
            else {
                CF.on = onBefore;
                std::vector<CodeHit> sel;
                for (size_t i = 0; i < CF.hits.size(); ++i) if (CF.on[i]) sel.push_back(CF.hits[i]);
                projSnapshot("Remplacer " + std::string(CF.q) + " par " + CF.r);
                std::string err;
                int n = replaceHits(P.p, sel, CF.r, err);
                P.modified = true;
                for (auto& [k, e] : P.eds) e.loaded = "\x01";   // éditeurs : rechargés depuis le projet
                updateTitle();
                toast(std::to_string(n) + " remplacement(s)" + (err.empty() ? "" : " · " + err), !err.empty());
                runCodeFind();
            }
        }
    }
    if (!CF.msg.empty()) ImGui::TextColored(v4(C_RED), "%s", CF.msg.c_str());
    // résumé
    std::set<int> segsHit;
    for (auto& h : CF.hits) segsHit.insert(h.seg);
    if (!CF.doneQ.empty()) textDim("%d occurrence(s) dans %d section(s)%s", (int)CF.hits.size(), (int)segsHit.size(), CF.hits.empty() ? "" : " · clic : aller au code");
    if (!CF.hits.empty()) {
        ImGui::SameLine(0, 16 * S);
        if (ImGui::SmallButton("Tout cocher")) std::fill(CF.on.begin(), CF.on.end(), 1);
        ImGui::SameLine();
        if (ImGui::SmallButton("Tout décocher")) std::fill(CF.on.begin(), CF.on.end(), 0);
    }
    ImGui::Separator();
    ImGui::BeginChild("##cfres", ImVec2(0, 0));
    ImGui::PushFont(fMono);
    float lh = ImGui::GetTextLineHeightWithSpacing();
    for (size_t i = 0; i < CF.hits.size();) {
        size_t j = i;
        while (j < CF.hits.size() && CF.hits[j].seg == CF.hits[i].seg) ++j;
        const Segment& s = P.p.segs[CF.hits[i].seg];
        ImGui::PushID((int)i);
        bool all = true;
        for (size_t k = i; k < j; ++k) all = all && CF.on[k];
        if (CF.replace) {
            bool a = all;
            if (ImGui::Checkbox("##g", &a)) for (size_t k = i; k < j; ++k) CF.on[k] = a;
            ImGui::SameLine();
        }
        ImGui::PushStyleColor(ImGuiCol_Text, v4(C_ACCENT));
        bool open = ImGui::TreeNodeEx("##grp", ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth, "%s · %d", hitPlace(s).c_str(), (int)(j - i));
        ImGui::PopStyleColor();
        if (open) {
            ImGuiListClipper clip;
            clip.Begin((int)(j - i), lh);
            while (clip.Step())
                for (int r = clip.DisplayStart; r < clip.DisplayEnd; ++r) {
                    size_t k = i + r;
                    const CodeHit& h = CF.hits[k];
                    ImGui::PushID((int)k);
                    if (CF.replace) {
                        bool b = CF.on[k];
                        if (ImGui::Checkbox("##h", &b)) CF.on[k] = b;
                        ImGui::SameLine();
                    }
                    char loc[64];
                    if (h.block >= 0) {
                        std::string bn = s.code.size() > 1 ? s.code[h.block].name + " " : std::string();
                        std::snprintf(loc, sizeof loc, "%sl.%d", bn.c_str(), h.line + 1);
                    } else std::snprintf(loc, sizeof loc, "LD l.%d c.%d", h.line + 1, h.col + 1);
                    std::string ctx = trim(h.context);
                    float w = ImGui::GetContentRegionAvail().x;
                    std::string lbl = std::string(loc) + "   " + ctx;
                    if (ImGui::Selectable((fitText(lbl, ImGui::GetFontSize(), w - 8 * S) + "##r").c_str(), CF.cur == (int)k)) {
                        CF.cur = (int)k;
                        gotoHit(h);
                    }
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s\n%s", h.found.c_str(), ctx.c_str());
                    ImGui::PopID();
                }
            ImGui::TreePop();
        }
        ImGui::PopID();
        i = j;
    }
    if (CF.hits.empty() && CF.doneQ.empty())
        textDim("Tapez un nom de variable, un membre (.ETAT) ou un élément (TAB[3]), puis Entrée.");
    ImGui::PopFont();
    ImGui::EndChild();
    ImGui::End();
}

// ------------------------------------------------------------------ copies avec substitution
//
// Une ligne par copie ; chaque colonne remplace un fragment (MESD6 → MESD7, ANT01 → ANT02…).
//   mode 0 : copier une section entière (ST, LD, SFC) → nouvelles sections
//   mode 1 : ajouter un bout de code ST à la fin de sections existantes
//   mode 2 : créer de nouvelles sections ST avec ce code

struct DupSubState {
    bool open = false, focus = false;
    int mode = 0;
    std::string srcName, srcUnit;          // section source (mode 0)
    std::string text;                      // code source (modes 1 et 2)
    // mode 1 : où insérer dans chaque section cible
    enum { AT_END, AT_TOP, AT_LINE, AFTER_SEL, BEFORE_SEL };
    int pos = AT_END;
    int line = 1;                          // AT_LINE (1 = première ligne)
    int srcBlock = -1;                     // bloc d'origine du code
    struct Pack { int l0 = -1, l1 = -1; std::string text; };
    std::vector<Pack> packs;               // paquets (ou la sélection) : lignes d'origine 0… et texte ; vide = tout le bloc
    std::vector<std::unique_ptr<TextEditor>> eds;   // un éditeur par paquet (un seul sans paquet)
    bool sized = false;
    std::vector<std::string> from;
    struct Row { std::vector<std::string> to; std::string name, unit, target; };   // target : « unité/section » (mode 1)
    std::vector<Row> rows;
    bool whole = false;
    std::vector<IndexRule> idx;            // indices de tableaux recalculés par formule
    std::vector<std::vector<IndexUse>> uses;   // indices d'origine de chaque tableau (dans le code source)
    std::string usesKey;
    std::vector<std::pair<std::string, std::string>> params;   // $NOM → valeur ou formule (N())
    struct RawRow { std::string find, to, copies; bool regex = false; };
    std::vector<RawRow> raws;              // remplacements bruts (texte exact ou regex), appliqués en dernier
    int sel = 0;
    std::string err;
    // aperçu
    std::unique_ptr<TextEditor> prev;
    std::string prevText;
    std::vector<std::string> warn;
} DS;

int dsSource() { return P.p.find("section", DS.srcName, DS.srcUnit); }

// le code vient d'une section ST (bloc 0) : on peut le recopier dans la même section
bool dsSrcIsST() {
    int s = dsSource();
    return s >= 0 && DS.srcBlock == 0 && P.p.segs[s].lang == Lang::ST;
}
bool dsIsSrc(const std::string& target) { return dsSrcIsST() && iequals(target, DS.srcUnit + "/" + DS.srcName); }

// ligne (0…) avant laquelle insérer dans une section cible ; INT_MAX = à la fin
int dsInsertLine() {
    switch (DS.pos) {
        case DupSubState::AT_TOP: return 0;
        case DupSubState::AT_LINE: return std::max(0, DS.line - 1);
        default: return INT_MAX;
    }
}
bool dsPerPack() { return !DS.packs.empty() && (DS.pos == DupSubState::AFTER_SEL || DS.pos == DupSubState::BEFORE_SEL); }

std::string dsPackLines() {
    std::string l;
    for (auto& p : DS.packs) l += (l.empty() ? "" : ", ") + (p.l0 == p.l1 ? std::to_string(p.l0 + 1) : std::to_string(p.l0 + 1) + "-" + std::to_string(p.l1 + 1));
    return l;
}

std::string dsPosLabel(bool same) {
    bool many = DS.packs.size() > 1;
    switch (DS.pos) {
        case DupSubState::AT_TOP: return "inséré au début";
        case DupSubState::AT_LINE: return "inséré à la ligne " + std::to_string(std::max(1, DS.line));
        case DupSubState::AFTER_SEL:
            return same ? (many ? "juste après chaque paquet" : "juste après la sélection") : "après les lignes " + dsPackLines();
        case DupSubState::BEFORE_SEL:
            return same ? (many ? "aux lignes de chaque paquet" : "aux lignes de la sélection") : "aux mêmes lignes (" + dsPackLines() + ")";
        default: return "ajouté à la fin";
    }
}

// code d'une copie : chaque paquet substitué, à la suite
std::string dsCopyText(const Subst& sb) {
    if (DS.packs.size() <= 1) return substText(DS.text, sb);
    std::string o;
    for (auto& p : DS.packs) {
        std::string t = substText(p.text, sb);
        if (!t.empty() && t.back() != '\n') t += "\n";
        o += t;
    }
    return o;
}

// le texte de chaque paquet a changé dans un éditeur : DS.text suit (fragments, indices, noms inconnus)
void dsJoinPacks() {
    if (DS.packs.size() <= 1) { if (DS.packs.size() == 1) DS.packs[0].text = DS.text; return; }
    DS.text.clear();
    for (auto& p : DS.packs) {
        DS.text += p.text;
        if (!DS.text.empty() && DS.text.back() != '\n') DS.text += "\n";
    }
}

void dsMakeEditors() {
    DS.eds.clear();
    size_t n = std::max<size_t>(1, DS.packs.size());
    for (size_t i = 0; i < n; ++i) {
        auto te = std::make_unique<TextEditor>();
        te->SetLanguageDefinition(stLanguage());
        te->SetPalette(stPalette());
        te->SetShowWhitespaces(false);
        te->SetTabSize(4);
        te->SetText(DS.packs.size() > 1 ? DS.packs[i].text : DS.text);
        DS.eds.push_back(std::move(te));
    }
}

std::string dsSourceText() {     // texte où chercher les fragments
    if (DS.mode != 0) return DS.text;
    int src = dsSource();
    if (src < 0) return "";
    const Segment& s = P.p.segs[src];
    std::string t;
    for (auto& c : s.code) t += c.text + "\n";
    if (s.lang == Lang::LD) {
        LdGrid g = parseLd(s.raw);
        for (auto& r : g.rows)
            for (auto& c : r) {
                if (!c.var.empty()) t += c.var + "\n";
                if (c.k == LdCell::Block) for (auto& pn : ldPins(c.raw)) t += pn.value + "\n";
            }
    }
    return t;
}

// valeur d'une cellule : texte tel quel, ou formule (=…) avec N() = numéro de la copie
// paramètres $NOM calculés pour la copie k (chacun peut utiliser les précédents)
CopyParams dsParams(size_t k, std::string* err = nullptr) {
    CopyParams acc;
    for (auto& [name, val] : DS.params) {
        std::string nm = trim(name);
        if (!nm.empty() && nm[0] == '$') nm = nm.substr(1);
        if (nm.empty()) continue;
        std::string out, e;
        if (!copyFormula(val, (long)k + 1, out, e, 0, false, &acc)) {
            if (err && err->empty()) *err = "paramètre $" + nm + " : " + e;
            out = val;
        }
        acc.push_back({nm, out});
    }
    return acc;
}

std::string dsCell(const std::string& v, size_t k, std::string* err = nullptr, const CopyParams* prm = nullptr) {
    std::string out, e;
    CopyParams own;
    if (!prm && !DS.params.empty() && v.find('$') != std::string::npos) { own = dsParams(k); prm = &own; }
    if (!copyFormula(v, (long)k + 1, out, e, 0, false, prm)) {
        if (err && err->empty()) *err = "formule " + v + " : " + e;
        return v;
    }
    return out;
}

std::vector<std::string> dsUnitNames() {
    std::vector<std::string> u;
    for (int h : P.p.units()) u.push_back(P.p.segs[h].name);
    return u;
}

Subst dsSubst(size_t k, std::string* err = nullptr, std::vector<std::string>* warn = nullptr) {
    const auto& r = DS.rows[k];
    Subst sb;
    sb.from = DS.from;
    sb.to.resize(sb.from.size());
    sb.params = dsParams(k, err);
    for (size_t c = 0; c < sb.from.size(); ++c) sb.to[c] = dsCell(c < r.to.size() ? r.to[c] : std::string(), k, err, &sb.params);
    sb.wholeWord = DS.whole;
    for (auto& x : DS.idx) if (!trim(x.var).empty()) sb.index.push_back(x);
    sb.n = (long)k + 1;
    sb.units = dsUnitNames();
    sb.warn = warn;
    for (size_t i = 0; i < DS.raws.size(); ++i) {
        const auto& rr = DS.raws[i];
        if (rr.find.empty()) continue;
        std::string le;
        bool in = copyInList(rr.copies, (long)k + 1, &le);
        if (!le.empty() && err && err->empty()) *err = "remplacement brut " + std::to_string(i + 1) + " : " + le;
        if (!in) continue;
        if (rr.regex) {
            try { std::regex test(rr.find); } catch (const std::regex_error&) {
                if (err && err->empty()) *err = "remplacement brut " + std::to_string(i + 1) + " : expression régulière invalide";
                continue;
            }
        }
        RawRepl x;
        x.find = rr.find;
        x.to = !rr.to.empty() && rr.to[0] == '=' ? dsCell(rr.to, k, err, &sb.params) : rr.to;
        x.regex = rr.regex;
        sb.raw.push_back(x);
    }
    return sb;
}

// indices d'origine de chaque tableau, recalculés quand le code source ou les tableaux changent
void dsRefreshUses() {
    std::string src = dsSourceText();
    std::string key = src;
    for (auto& r : DS.idx) key += "\x01" + r.var;
    if (key == DS.usesKey && DS.uses.size() == DS.idx.size()) return;
    DS.usesKey = key;
    DS.uses.clear();
    auto units = dsUnitNames();
    for (auto& r : DS.idx) {
        DS.uses.push_back(trim(r.var).empty() ? std::vector<IndexUse>() : arrayIndexUses(src, r.var, units));
        indexStats(r, DS.uses.back());
    }
}

const char* ixModeName(int m) {
    switch (m) {
        case IX_FORMULA: return "Formule";
        case IX_CONST: return "Constante";
        case IX_NEXT: return "À la suite";
        case IX_STEP: return "Pas";
        case IX_KEEP: return "Inchangé";
        default: return "(comme le tableau)";
    }
}

const char* ixModeHint(int m) {
    switch (m) {
        case IX_FORMULA: return "=INDICE()+10*N()";
        case IX_CONST: return "12, ou =50+N(), ou $DEBUT";
        case IX_STEP: return "10, ou $PAS";
        default: return "";
    }
}

// combo du réglage d'un indice ; withDefault : propose « comme le tableau »
bool ixModeCombo(const char* id, int& m, bool withDefault) {
    bool ch = false;
    if (ImGui::BeginCombo(id, ixModeName(m))) {
        static const int order[] = {IX_DEFAULT, IX_NEXT, IX_STEP, IX_CONST, IX_FORMULA, IX_KEEP};
        for (int k : order) {
            if (k == IX_DEFAULT && !withDefault) continue;
            if (ImGui::Selectable(ixModeName(k), m == k)) { m = k; ch = true; }
            if (ImGui::IsItemHovered()) {
                const char* t = k == IX_FORMULA ? "Formule de la grille : INDICE() = indice d'origine, N() = n° de copie, $MIN $MAX $NB $ETENDUE $RANG, vos $PARAMÈTRES"
                              : k == IX_CONST   ? "Même indice dans chaque copie (ou une formule de N() : =50+N())"
                              : k == IX_NEXT    ? "À la suite : indice + N() × étendue des indices d'origine (MAX-MIN+1) ; [0..3] → [4..7], [8..11]…"
                              : k == IX_STEP    ? "Indice + N() × pas"
                              : k == IX_KEEP    ? "L'indice ne change pas"
                                                : "Réglage choisi pour tout le tableau";
                ImGui::SetTooltip("%s", t);
            }
        }
        ImGui::EndCombo();
    }
    return ch;
}

std::string dsName(size_t k) {   // nom de la nouvelle section (mode 0 / 2)
    const auto& r = DS.rows[k];
    if (!trim(r.name).empty()) return dsCell(trim(r.name), k);
    if (DS.mode == 0) {
        std::string n = substText(DS.srcName, dsSubst(k));
        return iequals(n, DS.srcName) && iequals(r.unit, DS.srcUnit) ? n + "_" + std::to_string(k + 2) : n;
    }
    std::string base = "NOUVELLE_SECTION";
    for (auto& t : r.to) if (!trim(t).empty()) { base = "SECTION_" + trim(t); break; }
    return base;
}

// ---- listes avec recherche (variables du code source)
std::string dsPickFilter;

// noms du code source : variables, chemins (sans indices), morceaux numérotés ; avec le nombre d'emplois
std::vector<std::pair<std::string, int>> dsNames() {
    std::map<std::string, std::pair<std::string, int>> m;
    auto add = [&](const std::string& n) { auto& e = m[toUpper(n)]; if (e.first.empty()) e.first = n; e.second++; };
    std::string t = dsSourceText();
    for (auto& p : stPaths(t)) {
        std::string chain;
        for (auto& c : p.comps) {
            if (c.text[0] == '[') break;
            chain += c.text;
            add(chain);
        }
    }
    for (auto& f : proposeFragments(t, 60)) add(f);
    std::vector<std::pair<std::string, int>> v;
    for (auto& [k, e] : m) v.push_back(e);
    std::stable_sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    return v;
}

// tableaux du code source : ce qui précède un indice (WCOMM, UNITE.WCOMM, MOTEUR.TAB)
std::vector<std::pair<std::string, int>> dsArrays() {
    std::map<std::string, std::pair<std::string, int>> m;
    for (auto& p : stPaths(dsSourceText())) {
        std::string chain;
        for (auto& c : p.comps) {
            if (c.text[0] == '[') {
                auto& e = m[toUpper(chain)];
                if (e.first.empty()) e.first = chain;
                e.second++;
                break;
            }
            chain += c.text;
        }
    }
    std::vector<std::pair<std::string, int>> v;
    for (auto& [k, e] : m) v.push_back(e);
    std::stable_sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    return v;
}

// popup : champ de recherche + liste ; true quand un élément est choisi
bool dsPick(const char* id, const std::vector<std::pair<std::string, int>>& items, std::string& chosen) {
    bool r = false;
    ImGui::SetNextWindowSizeConstraints(ImVec2(320 * S, 0), ImVec2(520 * S, 420 * S));
    if (ImGui::BeginPopup(id)) {
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(-1);
        bool enter = ImGui::InputTextWithHint("##flt", "rechercher…", &dsPickFilter, ImGuiInputTextFlags_EnterReturnsTrue);
        std::string fu = toUpper(dsPickFilter);
        ImGui::BeginChild("##pl", ImVec2(0, 320 * S));
        int shown = 0;
        for (auto& [n, cnt] : items) {
            if (!fu.empty() && toUpper(n).find(fu) == std::string::npos) continue;
            ++shown;
            if (ImGui::Selectable((n + "   (" + std::to_string(cnt) + ")##" + std::to_string(shown)).c_str()) || (enter && shown == 1)) { chosen = n; r = true; ImGui::CloseCurrentPopup(); break; }
        }
        if (!shown && !dsPickFilter.empty()) {
            if (ImGui::Selectable(("Utiliser « " + dsPickFilter + " »").c_str()) || enter) { chosen = dsPickFilter; r = true; ImGui::CloseCurrentPopup(); }
        }
        ImGui::EndChild();
        ImGui::EndPopup();
    }
    return r;
}

void openDupSubst(int mode, int seg, const std::string& text, int block, int l0, int l1) {
    commitEditors();
    DS.sized = DS.open ? DS.sized : false;
    DS.srcBlock = block;
    DS.packs.clear();
    if (l0 >= 0) DS.packs.push_back({l0, std::max(l0, l1), text});
    DS.pos = l0 >= 0 ? DupSubState::AFTER_SEL : DupSubState::AT_END;
    DS.line = l0 >= 0 ? l0 + 1 : 1;
    DS.idx.clear();
    DS.raws.clear();
    DS.uses.clear();
    DS.usesKey.clear();
    DS.open = true;
    DS.focus = true;
    DS.mode = mode;
    DS.err.clear();
    DS.sel = 0;
    DS.prevText = "\x01";
    if (seg >= 0 && seg < (int)P.p.segs.size() && P.p.segs[seg].isSection()) { DS.srcName = P.p.segs[seg].name; DS.srcUnit = P.p.segs[seg].unit; }
    else if (mode != 0) { DS.srcName.clear(); DS.srcUnit.clear(); }
    if (mode != 0) DS.text = text;
    dsMakeEditors();
    // fragments proposés, et deux copies en série pour démarrer
    DS.from.clear();
    DS.rows.clear();
    for (auto& f : proposeFragments(dsSourceText(), 2)) DS.from.push_back(f);
    if (DS.from.empty()) DS.from.push_back("");
    for (int k = 1; k <= 2; ++k) {
        DupSubState::Row r;
        for (auto& f : DS.from) r.to.push_back(f.empty() ? "" : seriesNext(f, k));
        r.unit = DS.srcUnit;
        if (mode == 1 && dsSrcIsST()) r.target = DS.srcUnit + "/" + DS.srcName;   // dans la même section par défaut
        DS.rows.push_back(r);
    }
}

// identifiants du code qui ne sont ni des variables du projet, ni des variables de l'unité cible
std::set<std::string> unknownRoots(const std::string& code, const std::string& unit) {
    std::set<std::string> out;
    Sheet& sh = projSheet();
    std::vector<std::string> units;
    for (int h : P.p.units()) units.push_back(P.p.segs[h].name);
    auto unitHas = [&](const std::string& u, const std::string& v, bool publicOnly) {
        int h = P.p.unitHeader(u);
        if (h < 0) return false;
        for (int i : P.p.unitChildren(h)) {
            const Segment& g = P.p.segs[i];
            if (!g.isVarGroup() || (publicOnly && g.tag != "publicLocalVariables")) continue;
            for (auto& f : g.fields) if (iequals(f.name, v)) return true;
        }
        return false;
    };
    for (auto& p : stPaths(code)) {
        const std::string& r = p.comps[0].text;
        if (r[0] == '%') continue;
        size_t k = p.pos + p.len;
        while (k < code.size() && (code[k] == ' ' || code[k] == '\t')) ++k;
        if (k < code.size() && code[k] == '(') continue;   // appel de fonction / bloc
        if (sh.doc.indexOfName(r) >= 0) continue;
        if (!unit.empty() && unitHas(unit, r, false)) continue;
        bool isUnit = std::any_of(units.begin(), units.end(), [&](const std::string& u) { return iequals(u, r); });
        if (isUnit) {
            if (p.comps.size() >= 2 && p.comps[1].text[0] == '.' && !unitHas(r, p.comps[1].text.substr(1), true)) out.insert(r + p.comps[1].text);
            continue;
        }
        if (P.p.find("EFSource", r) >= 0 || P.p.find("EFBSource", r) >= 0 || P.p.find("FBSource", r) >= 0) continue;
        out.insert(r);
    }
    return out;
}

// Copies ×N de plusieurs paquets de lignes d'un même bloc
void openDupSubstPacks(int seg, int block, const std::vector<std::pair<int, int>>& packs) {
    const std::string& code = P.p.segs[seg].code[block].text;
    std::vector<std::string> lines;
    for (size_t i = 0;;) {
        size_t e = code.find('\n', i);
        lines.push_back(code.substr(i, e == std::string::npos ? std::string::npos : e - i));
        if (e == std::string::npos) break;
        i = e + 1;
    }
    std::vector<DupSubState::Pack> pk;
    for (auto& [a, b] : packs) {
        DupSubState::Pack p{a, b, ""};
        for (int l = a; l <= b && l < (int)lines.size(); ++l) p.text += lines[l] + "\n";
        pk.push_back(p);
    }
    openDupSubst(1, seg, "", block, pk.empty() ? -1 : pk[0].l0, pk.empty() ? -1 : pk[0].l1);
    DS.packs = pk;
    dsJoinPacks();
    dsMakeEditors();
    // fragments proposés sur l'ensemble des paquets
    DS.from.clear();
    DS.rows.clear();
    for (auto& f : proposeFragments(DS.text, 2)) DS.from.push_back(f);
    if (DS.from.empty()) DS.from.push_back("");
    for (int k = 1; k <= 2; ++k) {
        DupSubState::Row r;
        for (auto& f : DS.from) r.to.push_back(f.empty() ? "" : seriesNext(f, k));
        r.unit = DS.srcUnit;
        if (dsSrcIsST()) r.target = DS.srcUnit + "/" + DS.srcName;
        DS.rows.push_back(r);
    }
}

void dsApply() {
    commitEditors();
    Project backup = P.p;
    std::string label = DS.mode == 0 ? "Copies de " + DS.srcName : DS.mode == 1 ? std::to_string(DS.rows.size()) + " copie(s) de code" : "Nouvelles sections";
    projSnapshot(label);
    std::string err;
    int first = -1;
    std::string prevName, prevUnit;
    std::vector<int> tOrder;                // mode 1 : sections cibles, dans l'ordre des lignes
    std::map<int, std::string> tAdd;        // code à insérer (les copies d'une même cible, dans l'ordre)
    std::map<int, std::vector<std::string>> tPack;   // par paquet : ses copies (juste après / aux lignes de chaque paquet)
    for (size_t k = 0; k < DS.rows.size() && err.empty(); ++k) {
        const auto& r = DS.rows[k];
        std::string fe;
        Subst sb = dsSubst(k, &fe);
        if (!fe.empty()) { err = "copie " + std::to_string(k + 1) + " : " + fe; break; }
        std::string e;
        if (DS.mode == 0) {
            int src = dsSource();
            if (src < 0) { err = "section source introuvable"; break; }
            std::string name = dsName(k), task = r.unit.empty() ? P.p.taskOf(P.p.segs[src]) : "";
            if (task.empty() && r.unit.empty()) task = P.p.tasks()[0];
            int after = !prevName.empty() && iequals(prevUnit, r.unit) ? P.p.find("section", prevName, prevUnit) : iequals(r.unit, DS.srcUnit) ? src : -1;
            int n = P.p.copySectionSubst(src, name, r.unit, task, after, sb, e);
            if (n < 0) { err = "copie " + std::to_string(k + 1) + " : " + e; break; }
            prevName = name;
            prevUnit = r.unit;
            if (first < 0) first = n;
        } else if (DS.mode == 1) {
            size_t sl = r.target.find('/');
            int t = sl == std::string::npos ? -1 : P.p.find("section", r.target.substr(sl + 1), r.target.substr(0, sl));
            if (t < 0 || P.p.segs[t].lang != Lang::ST || P.p.segs[t].code.empty()) { err = "ligne " + std::to_string(k + 1) + " : choisissez une section ST cible"; break; }
            if (!tAdd.count(t)) tOrder.push_back(t);
            if (dsPerPack()) {
                auto& v = tPack[t];
                v.resize(DS.packs.size());
                for (size_t q = 0; q < DS.packs.size(); ++q) {
                    std::string add = substText(DS.packs[q].text, sb);
                    if (!add.empty() && add.back() != '\n') add += "\n";
                    v[q] += add;
                }
                tAdd[t];
            } else {
                std::string add = dsCopyText(sb);
                if (!add.empty() && add.back() != '\n') add += "\n";
                tAdd[t] += add;
            }
            if (first < 0) first = t;
        } else {
            std::string name = dsName(k);
            if (!validIdent(name)) { err = "ligne " + std::to_string(k + 1) + " : nom invalide " + name; break; }
            if (P.p.nameTaken(name, r.unit)) { err = "ligne " + std::to_string(k + 1) + " : " + name + " existe déjà"; break; }
            int cur = selSeg();
            std::string task = r.unit.empty() ? (cur >= 0 && (P.p.segs[cur].isSection() || P.p.segs[cur].isUnit()) && P.p.taskOf(P.p.segs[cur]).size() ? P.p.taskOf(P.p.segs[cur]) : P.p.tasks()[0]) : "";
            int after = !prevName.empty() && iequals(prevUnit, r.unit) ? P.p.find("section", prevName, prevUnit) : (cur >= 0 && P.p.segs[cur].isSection() ? cur : -1);
            int n = P.p.addSection(name, Lang::ST, task, after, r.unit);
            if (n < 0) { err = "ligne " + std::to_string(k + 1) + " : création impossible"; break; }
            std::string code = dsCopyText(sb);
            if (!code.empty() && code.back() != '\n') code += "\n";
            P.p.setCode(n, 0, code);
            prevName = name;
            prevUnit = r.unit;
            if (first < 0) first = n;
        }
    }
    if (err.empty())
        for (int t : tOrder) {
            if (dsPerPack()) {
                std::vector<std::pair<int, std::string>> ins;
                for (size_t q = 0; q < DS.packs.size(); ++q)
                    ins.push_back({DS.pos == DupSubState::AFTER_SEL ? DS.packs[q].l1 + 1 : DS.packs[q].l0, tPack[t][q]});
                P.p.setCode(t, 0, insertLinesAt(P.p.segs[t].code[0].text, ins));
            } else P.p.setCode(t, 0, insertLines(P.p.segs[t].code[0].text, dsInsertLine(), tAdd[t]));
        }
    if (!err.empty()) {
        P.p = backup;
        P.undo.pop_back();
        P.undoLbl.pop_back();
        DS.err = err;
        return;
    }
    P.modified = true;
    for (auto& [key, e] : P.eds) e.loaded = "\x01";
    updateTitle();
    toast(DS.mode == 1 ? label + " insérée(s) dans " + std::to_string(tOrder.size()) + " section(s)" : label + " : " + std::to_string(DS.rows.size()) + " section(s) créée(s)");
    if (first >= 0) selectSeg(first);
    DS.open = false;
}

void dupSubstWindow() {
    if (!DS.open) return;
    if (!DS.sized) {   // à chaque ouverture : presque tout l'écran
        ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowSize(ImVec2(vp->WorkSize.x * 0.94f, vp->WorkSize.y * 0.92f), ImGuiCond_Always);
        ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        DS.sized = true;
    }
    ImGui::PushStyleColor(ImGuiCol_Text, v4(C_WHITE));
    bool vis = ImGui::Begin("Copies avec substitution de variables###dupsub", &DS.open, ImGuiWindowFlags_NoCollapse);
    ImGui::PopStyleColor();
    if (!vis) { ImGui::End(); return; }
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) DS.open = false;
    int src = dsSource();
    // ---- quoi
    ImGui::PushFont(fBold);
    ImGui::TextUnformatted("1. Quoi copier");
    ImGui::PopFont();
    if (ImGui::RadioButton("Une section entière", DS.mode == 0) && src >= 0) { DS.mode = 0; DS.prevText = "\x01"; }
    if (src < 0 && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("Choisissez d'abord une section dans l'arbre.");
    ImGui::SameLine();
    if (ImGui::RadioButton("Du code ST → dans des sections existantes (ou la même)", DS.mode == 1)) { DS.mode = 1; DS.prevText = "\x01"; }
    ImGui::SameLine();
    if (ImGui::RadioButton("Du code ST → nouvelles sections", DS.mode == 2)) { DS.mode = 2; DS.prevText = "\x01"; }
    if (DS.mode == 0) {
        if (src < 0) textDim("Section source introuvable : choisissez une section dans l'arbre, puis rouvrez cette fenêtre.");
        else {
            const Segment& s = P.p.segs[src];
            ImGui::PushFont(fMono);
            ImGui::Text("Source : %s%s  (%s, %d ligne(s) de code ST)", s.unit.empty() ? "" : (s.unit + " › ").c_str(), s.name.c_str(), langName(s.lang),
                        s.code.empty() ? 0 : (int)std::count(s.code[0].text.begin(), s.code[0].text.end(), '\n'));
            ImGui::PopFont();
            textDim("La copie reprend tout : code, schéma LD, Grafcet. Les fragments sont remplacés partout (code, contacts, blocs, noms d'étapes).");
        }
    } else {
        bool many = DS.packs.size() > 1;
        if (many) textDim("Code à copier : %d paquets (lignes %s), modifiables ; chaque copie reprend tous les paquets. Ctrl + molette : zoom.", (int)DS.packs.size(), dsPackLines().c_str());
        else textDim("Code à copier (tapez-le ou collez-le ; les fragments de la table seront remplacés dans chaque copie). Ctrl + molette : zoom.");
        if (DS.eds.empty()) dsMakeEditors();
        float lh = ImGui::GetTextLineHeightWithSpacing();
        float th = std::max(8 * lh, ImGui::GetContentRegionAvail().y * 0.22f);
        ImGui::BeginChild("##dscode", ImVec2(0, th), ImGuiChildFlags_Borders);
        bool edited = false;
        for (size_t i = 0; i < DS.eds.size(); ++i) {
            auto& te = *DS.eds[i];
            if (many) {
                ImGui::PushFont(fBold);
                ImGui::Text("Paquet %d", (int)i + 1);
                ImGui::PopFont();
                ImGui::SameLine();
                textDim("lignes %d à %d", DS.packs[i].l0 + 1, DS.packs[i].l1 + 1);
            }
            float h = many ? std::clamp((float)te.GetTotalLines() + 1.6f, 3.0f, 14.0f) * lh * gDsZoom : ImGui::GetContentRegionAvail().y;
            te.SetZoom(gDsZoom);
            ImGui::PushFont(fMono);
            te.Render(("##dsed" + std::to_string(i)).c_str(), ImVec2(0, h), many);
            ImGui::PopFont();
            gDsZoom = te.GetZoom();
            if (te.IsTextChanged()) {
                std::string t = te.GetText();
                if (many) {
                    if (!t.empty() && t.back() != '\n') t += "\n";
                    DS.packs[i].text = t;
                } else {
                    if (!t.empty() && t.back() == '\n' && (DS.text.empty() || DS.text.back() != '\n')) t.pop_back();
                    DS.text = t;
                }
                edited = true;
            }
        }
        ImGui::EndChild();
        if (edited) { dsJoinPacks(); DS.prevText = "\x01"; }
        if (DS.mode == 1) {
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("Où insérer :");
            ImGui::SameLine();
            bool hasSel = !DS.packs.empty();
            bool many = DS.packs.size() > 1;
            ImGui::RadioButton("à la fin", &DS.pos, DupSubState::AT_END);
            ImGui::SameLine();
            ImGui::RadioButton("au début", &DS.pos, DupSubState::AT_TOP);
            ImGui::SameLine();
            ImGui::RadioButton("à la ligne", &DS.pos, DupSubState::AT_LINE);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Insère les copies avant cette ligne, dans chaque section cible (aux mêmes lignes partout).");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(90 * S);
            if (ImGui::InputInt("##dsline", &DS.line)) { DS.line = std::max(1, DS.line); DS.pos = DupSubState::AT_LINE; }
            ImGui::SameLine(0, 16 * S);
            ImGui::BeginDisabled(!hasSel);
            ImGui::RadioButton(many ? "juste après chaque paquet" : "juste après la sélection", &DS.pos, DupSubState::AFTER_SEL);
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip(many ? "Sous chaque paquet : ses copies 1, 2, 3… (dans une autre section : après les mêmes numéros de ligne)."
                                       : "Sous la sélection : les copies 1, 2, 3… (dans une autre section : après les mêmes numéros de ligne).");
            ImGui::SameLine();
            ImGui::RadioButton(many ? "aux mêmes lignes (avant chaque paquet)" : "aux mêmes lignes (avant la sélection)", &DS.pos, DupSubState::BEFORE_SEL);
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("Les copies prennent la place des lignes d'origine, qui descendent en dessous\n(dans une autre section : insérées aux mêmes numéros de ligne).");
            ImGui::EndDisabled();
            if (hasSel) {
                ImGui::SameLine();
                textDim(many ? "(paquets : lignes %s)" : "(sélection : lignes %s)", dsPackLines().c_str());
            } else if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("Sélectionnez du code dans l'éditeur (Ctrl + sélection pour plusieurs paquets)\npuis clic droit → « Copies ×N ».");
            if (dsSrcIsST()) {
                ImGui::SameLine(0, 16 * S);
                if (btn(("Toutes dans " + DS.srcName).c_str())) {
                    for (auto& r : DS.rows) r.target = DS.srcUnit + "/" + DS.srcName;
                    DS.prevText = "\x01";
                }
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("Toutes les copies dans la section d'origine (les copies se suivent, dans l'ordre des lignes)");
            }
        }
    }
    ImGui::Separator();
    // ---- substitutions
    ImGui::PushFont(fBold);
    ImGui::TextUnformatted("2. Une ligne par copie : ce qui remplace chaque fragment");
    ImGui::PopFont();
    bool dirty = false;
    if (btn("+ Copie")) {
        DupSubState::Row r;
        const DupSubState::Row* last = DS.rows.empty() ? nullptr : &DS.rows.back();
        for (size_t c = 0; c < DS.from.size(); ++c) {
            std::string base = last && c < last->to.size() && !last->to[c].empty() ? last->to[c] : DS.from[c];
            r.to.push_back(base.empty() ? "" : seriesNext(base, 1));
        }
        r.unit = last ? last->unit : DS.srcUnit;
        DS.rows.push_back(r);
        dirty = true;
    }
    ImGui::SameLine();
    if (btn("+ Fragment (colonne)")) { DS.from.push_back(""); for (auto& r : DS.rows) r.to.push_back(""); dirty = true; }
    ImGui::SameLine();
    if (btn("Proposer")) {
        for (auto& f : proposeFragments(dsSourceText(), 6))
            if (std::none_of(DS.from.begin(), DS.from.end(), [&](const std::string& x) { return iequals(x, f); })) {
                if (DS.from.size() == 1 && DS.from[0].empty()) { DS.from[0] = f; for (size_t k = 0; k < DS.rows.size(); ++k) { DS.rows[k].to.resize(1); DS.rows[k].to[0] = seriesNext(f, (int)k + 1); } continue; }
                DS.from.push_back(f);
                for (size_t k = 0; k < DS.rows.size(); ++k) DS.rows[k].to.push_back(seriesNext(f, (int)k + 1));
            }
        dirty = true;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Ajoute les morceaux de noms numérotés du code source (MESD6, ANT01, E64A…)");
    ImGui::SameLine();
    if (btn("Remplir en série")) {
        for (size_t k = 0; k < DS.rows.size(); ++k)
            for (size_t c = 0; c < DS.from.size(); ++c) {
                DS.rows[k].to.resize(DS.from.size());
                if (DS.from[c].empty()) continue;
                DS.rows[k].to[c] = seriesNext(DS.from[c], (int)k + 1);
            }
        dirty = true;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Ligne 1 : fragment + 1, ligne 2 : + 2… (ANT01 → ANT02, ANT03… ; E64A → E64B, E64C…)");
    ImGui::SameLine();
    if (btn("Coller depuis Excel")) {
        std::string clip = ImGui::GetClipboardText() ? ImGui::GetClipboardText() : "";
        std::vector<DupSubState::Row> rs;
        std::istringstream in(clip);
        std::string line;
        bool withName = false;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (trim(line).empty()) continue;
            std::vector<std::string> cells;
            size_t a = 0;
            for (;;) { size_t b = line.find('\t', a); cells.push_back(trim(line.substr(a, b == std::string::npos ? std::string::npos : b - a))); if (b == std::string::npos) break; a = b + 1; }
            if (rs.empty()) withName = cells.size() == DS.from.size() + 1;
            DupSubState::Row r;
            size_t c0 = 0;
            r.unit = DS.srcUnit;
            if (withName && !cells.empty()) {
                c0 = 1;
                if (DS.mode == 1) {
                    for (int i : P.p.sections())
                        if (P.p.segs[i].lang == Lang::ST && (iequals(P.p.segs[i].name, cells[0]) || iequals(P.p.segs[i].unit + "." + P.p.segs[i].name, cells[0]))) { r.target = P.p.segs[i].unit + "/" + P.p.segs[i].name; break; }
                } else r.name = cells[0];
            }
            for (size_t c = c0; c < cells.size(); ++c) r.to.push_back(cells[c]);
            r.to.resize(DS.from.size());
            rs.push_back(r);
        }
        if (rs.empty()) toast("Presse-papiers vide : copiez des cellules dans Excel (une ligne par copie).", true);
        else { DS.rows = rs; dirty = true; toast(std::to_string(rs.size()) + " ligne(s) collée(s)"); }
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Une ligne Excel par copie, une colonne par fragment.\nAvec une colonne de plus au début : le nom de la section (ou la section cible).");
    ImGui::SameLine();
    ImGui::Checkbox("Mots entiers seulement", &DS.whole);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Coché : MESD6 ne remplace pas le morceau MESD6 de DEFAUT_MESD6.\nDécoché (par défaut) : remplace aussi les morceaux de noms.");
    // liste des sections ST (mode 1) et des unités
    std::vector<int> stSecs;
    if (DS.mode == 1) for (int i : P.p.sections()) if (P.p.segs[i].lang == Lang::ST) stSecs.push_back(i);
    std::vector<std::string> unitNames = {""};
    for (int h : P.p.units()) unitNames.push_back(P.p.segs[h].name);
    int nCols = 2 + (DS.mode == 1 ? 1 : 2) + (int)DS.from.size() + 1;
    float rowH = ImGui::GetFrameHeight() + 6 * S;
    float tableH = std::min(ImGui::GetContentRegionAvail().y * 0.32f, std::max<float>((float)DS.rows.size() + 2.5f, 4.5f) * rowH);
    int delRow = -1, delCol = -1;
    if (ImGui::BeginTable("##dstab", nCols, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_ScrollX | ImGuiTableFlags_SizingFixedFit,
                          ImVec2(0, tableH))) {
        ImGui::TableSetupScrollFreeze(2, 2);
        ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, 34 * S);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 24 * S);
        if (DS.mode == 1) ImGui::TableSetupColumn("Section cible (ST)", ImGuiTableColumnFlags_WidthFixed, 280 * S);
        else {
            ImGui::TableSetupColumn("Nom de la nouvelle section", ImGuiTableColumnFlags_WidthFixed, 230 * S);
            ImGui::TableSetupColumn("Unité", ImGuiTableColumnFlags_WidthFixed, 170 * S);
        }
        for (size_t c = 0; c < DS.from.size(); ++c) ImGui::TableSetupColumn(("Fragment " + std::to_string(c + 1)).c_str(), ImGuiTableColumnFlags_WidthFixed, 150 * S);
        ImGui::TableSetupColumn("État", ImGuiTableColumnFlags_WidthFixed, 260 * S);
        ImGui::TableHeadersRow();
        // ligne des fragments à remplacer
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        textDim("rempl.");
        ImGui::TableNextColumn();
        ImGui::TableNextColumn();
        textDim(DS.mode == 1 ? "(fragment recherché →)" : "(fragment recherché →)");
        if (DS.mode != 1) ImGui::TableNextColumn();
        ImGui::PushFont(fMono);
        for (size_t c = 0; c < DS.from.size(); ++c) {
            ImGui::TableNextColumn();
            ImGui::PushID((int)c + 10000);
            ImGui::SetNextItemWidth(-48 * S);
            if (ImGui::InputText("##f", &DS.from[c])) dirty = true;
            ImGui::SameLine(0, 2 * S);
            if (ImGui::SmallButton("…")) { ImGui::OpenPopup("##pickf"); dsPickFilter.clear(); }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Choisir une variable ou un morceau de nom du code source (avec recherche)");
            std::string chosen;
            if (dsPick("##pickf", dsNames(), chosen)) { DS.from[c] = chosen; dirty = true; }
            ImGui::SameLine(0, 2 * S);
            if (ImGui::SmallButton("×")) delCol = (int)c;
            ImGui::PopID();
        }
        ImGui::PopFont();
        ImGui::TableNextColumn();
        // noms en double entre lignes
        std::map<std::string, int> seen;
        if (DS.mode != 1) for (size_t k = 0; k < DS.rows.size(); ++k) seen[toUpper(DS.rows[k].unit + "/" + dsName(k))]++;
        for (size_t k = 0; k < DS.rows.size(); ++k) {
            auto& r = DS.rows[k];
            r.to.resize(DS.from.size());
            ImGui::PushID((int)k);
            ImGui::TableNextRow();
            if ((int)k == DS.sel) ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, C_SEL);
            ImGui::TableNextColumn();
            if (ImGui::Selectable(std::to_string(k + 1).c_str(), (int)k == DS.sel)) DS.sel = (int)k;
            ImGui::TableNextColumn();
            if (ImGui::SmallButton("×")) delRow = (int)k;
            ImGui::PushFont(fMono);
            std::string state;
            bool bad = false;
            if (DS.mode == 1) {
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-1);
                std::string shown = "(choisir)";
                if (!r.target.empty()) {
                    size_t sl = r.target.find('/');
                    shown = sl == 0 ? r.target.substr(1) : r.target.substr(0, sl) + " › " + r.target.substr(sl + 1);
                }
                if (ImGui::BeginCombo("##tg", shown.c_str(), ImGuiComboFlags_HeightLarge)) {
                    if (ImGui::IsWindowAppearing()) { dsPickFilter.clear(); ImGui::SetKeyboardFocusHere(); }
                    ImGui::SetNextItemWidth(-1);
                    ImGui::InputTextWithHint("##tgf", "rechercher une section…", &dsPickFilter);
                    std::string fu = toUpper(dsPickFilter);
                    for (int i : stSecs) {
                        const Segment& s = P.p.segs[i];
                        std::string key = s.unit + "/" + s.name;
                        std::string l = (s.unit.empty() ? "" : s.unit + " › ") + s.name + (dsIsSrc(key) ? "   (section d'origine)" : "");
                        if (!fu.empty() && toUpper(l).find(fu) == std::string::npos) continue;
                        if (ImGui::Selectable((l + "##" + std::to_string(i)).c_str(), key == r.target)) { r.target = key; dirty = true; }
                    }
                    ImGui::EndCombo();
                }
                if (r.target.empty()) { state = "section cible à choisir"; bad = true; }
                else state = dsPosLabel(dsIsSrc(r.target));
            } else {
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-1);
                std::string auto_ = dsName(k);
                if (ImGui::InputTextWithHint("##nm", auto_.c_str(), &r.name)) dirty = true;
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-1);
                if (ImGui::BeginCombo("##un", r.unit.empty() ? "(hors unité)" : r.unit.c_str(), ImGuiComboFlags_HeightLarge)) {
                    for (auto& u : unitNames)
                        if (ImGui::Selectable(u.empty() ? "(hors unité)" : u.c_str(), iequals(u, r.unit))) { r.unit = u; dirty = true; }
                    ImGui::EndCombo();
                }
                std::string nm = dsName(k);
                if (!validIdent(nm)) { state = "nom invalide"; bad = true; }
                else if (P.p.nameTaken(nm, r.unit)) { state = nm + " existe déjà"; bad = true; }
                else if (seen[toUpper(r.unit + "/" + nm)] > 1) { state = "nom en double"; bad = true; }
                else state = "nouvelle section";
            }
            std::string fe;
            dsSubst(k, &fe);
            if (!fe.empty()) { state = fe; bad = true; }
            for (size_t c = 0; c < DS.from.size(); ++c) {
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-1);
                if (ImGui::InputText(("##t" + std::to_string(c)).c_str(), &r.to[c])) dirty = true;
                if (!r.to[c].empty() && r.to[c][0] == '=' && ImGui::IsItemHovered()) ImGui::SetTooltip("= %s", dsCell(r.to[c], k).c_str());
            }
            ImGui::PopFont();
            ImGui::TableNextColumn();
            ImGui::TextColored(v4(bad ? C_RED : C_TEXT), "%s", state.c_str());
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    // ---- indices de tableaux
    // ---- paramètres et indices de tableaux (zone à hauteur limitée, défilante)
    dsRefreshUses();
    int nPrev = std::min<int>(3, (int)DS.rows.size());
    std::vector<CopyParams> prmK;
    for (int k = 0; k < nPrev; ++k) prmK.push_back(dsParams((size_t)k));
    ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(FLT_MAX, std::max(120 * S, ImGui::GetContentRegionAvail().y * 0.55f)));
    ImGui::BeginChild("##dsextra", ImVec2(0, 0), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_Borders);
    // paramètres
    {
        ImGui::PushFont(fBold);
        ImGui::TextUnformatted("Paramètres");
        ImGui::PopFont();
        ImGui::SameLine();
        textDim("$NOM dans toute formule de cette fenêtre (noms, fragments, indices). Valeur : nombre, texte, ou =formule avec N().");
        int delP = -1;
        if (!DS.params.empty() && ImGui::BeginTable("##dsprm", 3 + nPrev, ImGuiTableFlags_Borders | ImGuiTableFlags_SizingFixedFit)) {
            ImGui::TableSetupColumn("Nom", ImGuiTableColumnFlags_WidthFixed, 160 * S);
            ImGui::TableSetupColumn("Valeur", ImGuiTableColumnFlags_WidthFixed, 300 * S);
            for (int k = 0; k < nPrev; ++k) ImGui::TableSetupColumn(("Copie " + std::to_string(k + 1)).c_str(), ImGuiTableColumnFlags_WidthFixed, 110 * S);
            ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 24 * S);
            ImGui::TableHeadersRow();
            ImGui::PushFont(fMono);
            for (size_t i = 0; i < DS.params.size(); ++i) {
                ImGui::PushID((int)i + 30000);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-1);
                if (ImGui::InputTextWithHint("##pn", "$PAS", &DS.params[i].first, ImGuiInputTextFlags_CharsUppercase)) dirty = true;
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-1);
                if (ImGui::InputTextWithHint("##pv", "10, ANT, ou =100*N()", &DS.params[i].second)) dirty = true;
                std::string nm = trim(DS.params[i].first);
                if (!nm.empty() && nm[0] == '$') nm = nm.substr(1);
                for (int k = 0; k < nPrev; ++k) {
                    ImGui::TableNextColumn();
                    std::string v;
                    for (auto& [a, b] : prmK[k]) if (iequals(a, nm)) v = b;
                    ImGui::TextUnformatted(v.c_str());
                }
                ImGui::TableNextColumn();
                if (ImGui::SmallButton("×")) delP = (int)i;
                ImGui::PopID();
            }
            ImGui::PopFont();
            ImGui::EndTable();
        }
        if (delP >= 0) { DS.params.erase(DS.params.begin() + delP); dirty = true; }
        if (btn("+ Paramètre")) {
            DS.params.push_back({"$P" + std::to_string(DS.params.size() + 1), "=N()"});
            dirty = true;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Ex. $PAS = 10, puis indice : Pas = $PAS ; ou $BASE = =100*N(), puis fragment : =CONCAT(\"MW\";$BASE)");
    }
    ImGui::Separator();
    // remplacements bruts
    {
        ImGui::PushFont(fBold);
        ImGui::TextUnformatted("Remplacements bruts");
        ImGui::PopFont();
        ImGui::SameLine();
        textDim("texte exact (majuscules comprises), appliqué en dernier sur le résultat de chaque copie. Remplacer par : texte ou =formule ; Copies : vide = toutes, ou 1,3-5.");
        int delR = -1;
        if (!DS.raws.empty() && ImGui::BeginTable("##dsraw", 5 + nPrev, ImGuiTableFlags_Borders | ImGuiTableFlags_SizingFixedFit)) {
            ImGui::TableSetupColumn("Chercher", ImGuiTableColumnFlags_WidthFixed, 220 * S);
            ImGui::TableSetupColumn("Remplacer par", ImGuiTableColumnFlags_WidthFixed, 240 * S);
            ImGui::TableSetupColumn("Regex", ImGuiTableColumnFlags_WidthFixed, 50 * S);
            ImGui::TableSetupColumn("Copies", ImGuiTableColumnFlags_WidthFixed, 90 * S);
            for (int k = 0; k < nPrev; ++k) ImGui::TableSetupColumn(("Copie " + std::to_string(k + 1)).c_str(), ImGuiTableColumnFlags_WidthFixed, 130 * S);
            ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 24 * S);
            ImGui::TableHeadersRow();
            ImGui::PushFont(fMono);
            for (size_t i = 0; i < DS.raws.size(); ++i) {
                auto& rr = DS.raws[i];
                ImGui::PushID((int)i + 40000);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-1);
                if (ImGui::InputTextWithHint("##rf", rr.regex ? "MW(\\d+)" : "texte à chercher", &rr.find)) dirty = true;
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-1);
                if (ImGui::InputTextWithHint("##rt", rr.regex ? "MW$1 (groupes $1, $2…)" : "texte, ou =formule", &rr.to)) dirty = true;
                ImGui::TableNextColumn();
                if (ImGui::Checkbox("##rx", &rr.regex)) dirty = true;
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("Expression régulière (ECMAScript) : . * + ? [ ] ( ) ; dans « Remplacer par », $1 $2… reprennent les groupes.");
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-1);
                if (ImGui::InputTextWithHint("##rc", "toutes", &rr.copies)) dirty = true;
                for (int k = 0; k < nPrev; ++k) {
                    ImGui::TableNextColumn();
                    std::string le;
                    if (!copyInList(rr.copies, k + 1, &le)) textDim("—");
                    else if (!le.empty()) ImGui::TextColored(v4(C_RED), "liste ?");
                    else {
                        std::string v = !rr.to.empty() && rr.to[0] == '=' ? dsCell(rr.to, (size_t)k, nullptr, &prmK[k]) : rr.to;
                        ImGui::TextUnformatted(v.empty() ? "(vide)" : v.c_str());
                    }
                }
                ImGui::TableNextColumn();
                if (ImGui::SmallButton("×")) delR = (int)i;
                ImGui::PopID();
            }
            ImGui::PopFont();
            ImGui::EndTable();
        }
        if (delR >= 0) { DS.raws.erase(DS.raws.begin() + delR); dirty = true; }
        if (btn("+ Remplacement brut")) {
            DS.raws.push_back({});
            dirty = true;
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Pour un changement simple et sûr sans passer par les fragments :\nex. « := FALSE » → « := TRUE » seulement dans la copie 2, ou « (* TODO *) » → « » partout.");
    }
    ImGui::Separator();
    // indices de tableaux
    ImGui::PushFont(fBold);
    ImGui::TextUnformatted("Indices de tableaux");
    ImGui::PopFont();
    ImGui::SameLine();
    textDim("choisissez le tableau : ses indices d'origine s'affichent, réglez-les ensemble ou un par un. Paramètres : $MIN $MAX $NB $ETENDUE $RANG, INDICE(), N().");
    int delIdx = -1;
    for (size_t x = 0; x < DS.idx.size(); ++x) {
        ImGui::PushID((int)x + 20000);
        auto& rule = DS.idx[x];
        ImGui::PushFont(fMono);
        if (btn((rule.var.empty() ? std::string("(choisir le tableau)") : rule.var).c_str(), false, ImVec2(240 * S, 0))) { ImGui::OpenPopup("##picka"); dsPickFilter.clear(); }
        std::string chosen;
        if (dsPick("##picka", dsArrays(), chosen)) { rule.var = chosen; rule.per.clear(); dirty = true; }
        ImGui::PopFont();
        ImGui::SameLine();
        ImGui::TextUnformatted("tous les indices :");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(150 * S);
        if (ixModeCombo("##im", rule.mode, false)) dirty = true;
        if (rule.mode == IX_FORMULA || rule.mode == IX_CONST || rule.mode == IX_STEP) {
            ImGui::SameLine();
            ImGui::PushFont(fMono);
            ImGui::SetNextItemWidth(260 * S);
            if (ImGui::InputTextWithHint("##if", ixModeHint(rule.mode), &rule.formula)) dirty = true;
            ImGui::PopFont();
        } else if (rule.mode == IX_NEXT && !rule.literals.empty()) {
            ImGui::SameLine();
            textDim("étendue %ld (indices %ld à %ld)", rule.literals.back() - rule.literals.front() + 1, rule.literals.front(), rule.literals.back());
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("×")) delIdx = (int)x;
        // indices d'origine
        const auto& uses = x < DS.uses.size() ? DS.uses[x] : std::vector<IndexUse>();
        if (!rule.var.empty() && uses.empty()) textDim("   Aucun accès indexé à %s dans le code source.", rule.var.c_str());
        if (!uses.empty() && ImGui::BeginTable("##ixu", 4 + nPrev, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
            ImGui::TableSetupColumn("Indice d'origine", ImGuiTableColumnFlags_WidthFixed, 150 * S);
            ImGui::TableSetupColumn("Accès", ImGuiTableColumnFlags_WidthFixed, 50 * S);
            ImGui::TableSetupColumn("Réglage", ImGuiTableColumnFlags_WidthFixed, 160 * S);
            ImGui::TableSetupColumn("Valeur", ImGuiTableColumnFlags_WidthFixed, 220 * S);
            for (int k = 0; k < nPrev; ++k) ImGui::TableSetupColumn(("Copie " + std::to_string(k + 1)).c_str(), ImGuiTableColumnFlags_WidthFixed, 140 * S);
            ImGui::TableHeadersRow();
            for (size_t u = 0; u < uses.size(); ++u) {
                ImGui::PushID((int)u);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::PushFont(fMono);
                ImGui::Text("[%s]", uses[u].text.c_str());
                ImGui::PopFont();
                ImGui::TableNextColumn();
                ImGui::Text("×%d", uses[u].count);
                ImGui::TableNextColumn();
                std::string key = indexKey(uses[u].text);
                IndexSpec sp;
                auto it = rule.per.find(key);
                if (it != rule.per.end()) sp = it->second;
                ImGui::SetNextItemWidth(-1);
                if (ixModeCombo("##um", sp.mode, true)) {
                    if (sp.mode == IX_DEFAULT) rule.per.erase(key);
                    else rule.per[key] = sp;
                    dirty = true;
                }
                ImGui::TableNextColumn();
                if (sp.mode == IX_FORMULA || sp.mode == IX_CONST || sp.mode == IX_STEP) {
                    ImGui::PushFont(fMono);
                    ImGui::SetNextItemWidth(-1);
                    if (ImGui::InputTextWithHint("##uv", ixModeHint(sp.mode), &sp.value)) { rule.per[key] = sp; dirty = true; }
                    ImGui::PopFont();
                }
                for (int k = 0; k < nPrev; ++k) {
                    ImGui::TableNextColumn();
                    std::string out, e;
                    ImGui::PushFont(fMono);
                    if (newIndex(rule, uses[u].text, k + 1, prmK[k], out, e)) ImGui::Text("[%s]", out.c_str());
                    else {
                        ImGui::TextColored(v4(C_RED), "inchangé");
                        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", e.c_str());
                    }
                    ImGui::PopFont();
                }
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        ImGui::PopID();
    }
    if (btn("+ Indices d'un tableau…")) {
        IndexRule r;
        r.mode = IX_NEXT;
        r.formula = "=INDICE()+N()";
        DS.idx.push_back(r);
        dirty = true;
        ImGui::OpenPopup("##picka_new");
        dsPickFilter.clear();
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Recalcule les indices d'un tableau dans chaque copie : à la suite, pas, constante, formule…");
    {
        std::string chosen;
        if (dsPick("##picka_new", dsArrays(), chosen) && !DS.idx.empty()) { DS.idx.back().var = chosen; dirty = true; }
    }
    if (delIdx >= 0) { DS.idx.erase(DS.idx.begin() + delIdx); dirty = true; }
    ImGui::EndChild();
    if (delRow >= 0) { DS.rows.erase(DS.rows.begin() + delRow); dirty = true; }
    if (delCol >= 0 && DS.from.size() > 1) { DS.from.erase(DS.from.begin() + delCol); for (auto& r : DS.rows) if (delCol < (int)r.to.size()) r.to.erase(r.to.begin() + delCol); dirty = true; }
    if (dirty) DS.prevText = "\x01";
    DS.sel = std::clamp(DS.sel, 0, std::max(0, (int)DS.rows.size() - 1));
    // ---- aperçu
    ImGui::Separator();
    ImGui::PushFont(fBold);
    ImGui::Text("3. Aperçu de la copie %d", DS.sel + 1);
    ImGui::PopFont();
    float bottom = ImGui::GetFrameHeight() + 14 * S + (DS.err.empty() ? 0 : ImGui::GetTextLineHeightWithSpacing());
    std::string result;
    std::string targetUnit;
    std::vector<std::string> idxWarn;
    if (!DS.rows.empty()) {
        const auto& r = DS.rows[DS.sel];
        Subst sb = dsSubst(DS.sel, nullptr, &idxWarn);
        if (DS.mode == 0 && src >= 0) {
            const Segment& s = P.p.segs[src];
            if (!s.code.empty()) result = substText(s.code[0].text, sb);
            if (s.lang == Lang::LD) {
                LdGrid g = parseLd(substXml(s.raw, sb));
                std::set<std::string> vs;
                for (auto& row : g.rows) for (auto& c : row) if ((c.k == LdCell::Contact || c.k == LdCell::Coil) && !c.var.empty()) vs.insert(c.var);
                result = "(* Schéma LD : variables des contacts et bobines de la copie *)\n";
                for (auto& v : vs) result += v + ";\n";
            }
            targetUnit = r.unit;
        } else if (DS.mode != 0) {
            result = dsCopyText(sb);
            if (DS.mode == 1) { size_t sl = r.target.find('/'); targetUnit = sl == std::string::npos ? "" : r.target.substr(0, sl); }
            else targetUnit = r.unit;
        }
    }
    std::string key = result + "\x02" + targetUnit;
    for (auto& w : idxWarn) key += "\x03" + w;
    if (key != DS.prevText) {
        DS.prevText = key;
        if (!DS.prev) {
            DS.prev = std::make_unique<TextEditor>();
            DS.prev->SetLanguageDefinition(stLanguage());
            DS.prev->SetPalette(stPalette());
            DS.prev->SetReadOnly(true);
            DS.prev->SetShowWhitespaces(false);
        }
        DS.prev->SetText(result);
        DS.warn.clear();
        std::string before = DS.mode == 0 ? dsSourceText() : DS.text;
        auto unkSrc = unknownRoots(before, DS.mode == 0 ? DS.srcUnit : targetUnit);
        for (auto& u : unknownRoots(result, targetUnit)) if (!unkSrc.count(u)) DS.warn.push_back(u);
        for (auto& w : idxWarn) DS.warn.push_back(w);
    }
    float warnW = 280 * S;
    ImGui::BeginChild("##dsprev", ImVec2(ImGui::GetContentRegionAvail().x - warnW - 8 * S, -bottom), ImGuiChildFlags_Borders);
    ImGui::PushFont(fMono);
    if (DS.prev) {
        DS.prev->SetZoom(gDsZoom);
        DS.prev->Render("##dsprevte", ImVec2(0, 0), false);
        gDsZoom = DS.prev->GetZoom();
    }
    ImGui::PopFont();
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##dswarn", ImVec2(0, -bottom), ImGuiChildFlags_Borders);
    if (DS.warn.empty()) textDim("Aucun nom inconnu créé par la substitution.");
    else {
        ImGui::TextColored(v4(C_RED), "Noms inconnus du projet (%d) :", (int)DS.warn.size());
        textDim("à déclarer, ou substitution à corriger");
        ImGui::PushFont(fMono);
        for (auto& w : DS.warn) ImGui::TextUnformatted(w.c_str());
        ImGui::PopFont();
    }
    ImGui::EndChild();
    if (!DS.err.empty()) ImGui::TextColored(v4(C_RED), "%s", DS.err.c_str());
    bool can = !DS.rows.empty() && (DS.mode != 0 || src >= 0);
    std::set<std::string> tgts;
    for (auto& r : DS.rows) tgts.insert(toUpper(r.target));
    std::string go = DS.mode == 1 ? "Ajouter " + std::to_string(DS.rows.size()) + " copie(s) dans " + std::to_string(tgts.size()) + " section(s)"
                                  : "Créer " + std::to_string(DS.rows.size()) + " section(s)";
    if (btn(go.c_str(), true, ImVec2(0, 0), can)) dsApply();
    ImGui::SameLine();
    if (btn("Fermer")) DS.open = false;
    ImGui::SameLine(0, 16 * S);
    textDim("Ctrl+Z (Annuler) défait toutes les copies d'un coup.");
    ImGui::End();
}

void projectScreen() {
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos + ImVec2(0, gTabH));
    ImGui::SetNextWindowSize(vp->WorkSize - ImVec2(0, gTabH));
    ImGui::Begin("##project", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
    if (!P.has) { projectHome(); ImGui::End(); return; }
    projectToolbar();
    float statusH = ImGui::GetFontSize() + 12 * S;
    float bodyH = ImGui::GetContentRegionAvail().y - statusH;
    ImGui::BeginChild("##ptree", ImVec2(290 * S, bodyH), ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX);
    projectTree();
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##pbody", ImVec2(0, bodyH), ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    UG.used = false;
    projectContent();
    ugSync();
    if (!UG.used) ugLeave();
    ImGui::EndChild();
    projectStatus();
    projectDialogs();
    ImGui::End();
    codeFindWindow();
    dupSubstWindow();
}

// ------------------------------------------------------------------ onglets

void tabBar() {
    ImGuiViewport* vp = ImGui::GetMainViewport();
    gTabH = ImGui::GetFontSize() + 18 * S;
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(ImVec2(vp->WorkSize.x, gTabH));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8 * S, 4 * S));
    ImGui::Begin("##tabs", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleVar();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    auto tab = [&](int t, const std::string& label) {
        bool on = gTab == t;
        ImVec2 sz = ImGui::CalcTextSize(label.c_str()) + ImVec2(28 * S, 8 * S);
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImRect r(p, p + sz);
        bool clicked = ImGui::InvisibleButton(("##tab" + std::to_string(t)).c_str(), sz);
        dl->AddRectFilled(r.Min, r.Max, on ? C_FIELD : (ImGui::IsItemHovered() ? C_SEL : C_PANEL));
        bevel(r, !on ? true : false, dl);
        if (on) dl->AddRectFilled(ImVec2(r.Min.x, r.Max.y - 3 * S), ImVec2(r.Max.x, r.Max.y), C_ACCENT);
        ImGui::PushFont(on ? fBold : fSans);
        dl->AddText(r.Min + ImVec2(14 * S, 4 * S), C_TEXT, label.c_str());
        ImGui::PopFont();
        if (clicked) switchTab(t);
        ImGui::SameLine(0, 4 * S);
    };
    const Sheet& xs = gTab == 0 ? st.sheet : gOther.sheet;
    bool xHas = gTab == 0 ? st.hasSheet : gOther.hasSheet;
    std::string l0 = "Variables (XSY)";
    if (xHas) l0 += " · " + (xs.filePath.empty() ? std::string("nouveau") : plat::fileName(xs.filePath)) + (xs.modified ? " *" : "");
    std::string l1 = "Projet (XEF / ZEF)";
    if (P.has) l1 += " · " + (P.path.empty() ? std::string("projet") : plat::fileName(P.path)) + (projModified() ? " *" : "");
    tab(0, l0);
    tab(1, l1);
    ImGui::End();
}

bool curModified() { return gTab == 1 ? projModified() : (st.hasSheet && st.sheet.modified); }
void markSaved() { if (gTab == 1) { projSheet().modified = false; P.modified = false; } else st.sheet.modified = false; }
std::string projTitle() {
    if (!P.has) return "";
    return (projModified() ? "* " : "") + (P.path.empty() ? std::string("projet") : plat::fileName(P.path)) + " — projet — XSY Studio";
}
void showVarsNode() { if (gTab == 1 && P.has) P.node = ProjUI::N_VARS; }
