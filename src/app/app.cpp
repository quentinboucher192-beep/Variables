// XSY Studio — interface Dear ImGui, thème ISA-101 (gris neutres, angles droits, couleur réservée aux anomalies).
#include "app.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <memory>
#include "../core/sheet.h"
#include "../core/project.h"
#include "../core/codesearch.h"
#include "../core/complete.h"
#include "../core/xml.h"
#define IMGUI_DEFINE_MATH_OPERATORS
#include "imgui.h"
#include "imgui_internal.h"
#include "imgui_stdlib.h"
#include "TextEditor.h"
#include "platform.h"

extern "C" {
extern const unsigned char font_sans_regular[];
extern const unsigned int font_sans_regular_size;
extern const unsigned char font_sans_semibold[];
extern const unsigned int font_sans_semibold_size;
extern const unsigned char font_mono_regular[];
extern const unsigned int font_mono_regular_size;
}

using namespace xsy;

namespace app {
namespace {

// ------------------------------------------------------------------ couleurs ISA-101
constexpr ImU32 rgb(unsigned v) { return IM_COL32((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF, 255); }
const ImU32 C_BG = rgb(0xc3c6c9), C_PANEL = rgb(0xd4d6d8), C_FIELD = rgb(0xeeefe9), C_WHITE = rgb(0xffffff),
            C_TEXT = rgb(0x101418), C_DIM = rgb(0x4a5560), C_LIGHT = rgb(0xf4f5f6), C_DARK = rgb(0x3a3f46),
            C_MID = rgb(0x7a7f86), C_NAVY = rgb(0x2b3a55), C_STEEL = rgb(0x3e5a7a), C_SEL = rgb(0xb9c7d6),
            C_ACCENT = rgb(0x22406a), C_RED = rgb(0xb0272d), C_AMBER = rgb(0xe7c36a), C_GRID = rgb(0xc9cbc4),
            C_TIP = rgb(0xfdf6c8), C_LOCKED = rgb(0xe2e3dd), C_REDTEXT = rgb(0xffffff);

ImVec4 v4(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

ImFont* fSans = nullptr;
ImFont* fBold = nullptr;
ImFont* fMono = nullptr;
ImFont* fBig = nullptr;
float S = 1.0f;

// ------------------------------------------------------------------ état

struct Pos { int row = 0, col = 0; };   // col = index dans les colonnes visibles

enum class Pending { None, Open, New, Quit, OpenRecent, PasteXsyHome };

struct RuleUI { int mode = 0; int step = 1; char formula[256] = {0}; };

struct State {
    bool hasSheet = false;
    Sheet sheet;
    Pos anchor, cur;
    bool editing = false;
    bool editFocus = false;
    bool editCaretEnd = false;
    int editEndFrame = -1;     // image où l'édition s'est terminée (évite qu'Entrée la relance)
    char editBuf[8192] = {0};
    char formulaBuf[8192] = {0};
    std::string formulaFor;
    bool dragSel = false;
    bool filling = false;
    bool fillCopy = false;
    int fillTarget = -1;
    float selBottomY = 0, selLeftX = 0, selRightX = 0;
    ImRect fillHandle;
    bool fillHandleVisible = false;
    ImRect selVis;              // contour visible de la sélection (image courante)
    bool selVisValid = false;
    ImVec2 handleAt;            // coin bas-droit visible de la dernière ligne sélectionnée
    bool handleValid = false;
    bool openCtx = false;
    bool gridHovered = false;   // une cellule était survolée à l'image précédente
    int scrollToRow = -1;
    bool scrollCenter = false;   // centrer la ligne (recherche) plutôt que le défilement minimal
    bool scrollCol = false;      // amener la colonne courante dans la vue
    int hoverRow = -1, hoverCol = -1;
    float gridTopY = 0, gridBottomY = 0;
    float rowH = 22;
    std::vector<int> vis;                // ids des colonnes visibles
    int headerCol = -1;                  // colonne du menu d'en-tête
    std::string msg;
    bool msgError = false;
    double msgTime = 0;
    std::vector<std::string> recent;
    // dialogues
    bool openDup = false, openSize = false, openConvert = false, openPasteMap = false, openRename = false, openAttr = false,
         openAbout = false, openPathPrompt = false, openUnsaved = false, openGoto = false, openSort = false;
    // tri
    int sortCol = -1;
    bool sortAsc = true;
    uint64_t sortRev = 0;          // révision de la feuille juste après le tri (l'indicateur disparaît à la modification suivante)
    struct SortLevel { int colId = 0; bool asc = true; bool on = false; };
    SortLevel sortLevels[3];
    // filtre par colonne (panneau ouvert depuis l'entonnoir d'un en-tête)
    int fltCol = -1;
    ColumnFilter fltWork;
    char fltText1[256] = "", fltText2[256] = "", fltSearch[128] = "";
    std::vector<std::pair<std::string, int>> fltVals;
    std::vector<char> fltChecked;
    bool sortSelOnly = false;
    // rechercher dans la sélection
    std::string findScopeLabel;
    bool showFind = false, findReplaceMode = false, findFocus = false;
    bool showHelp = false;
    // carte mémoire
    bool showMap = false;
    int mapZone = -1;
    int mapFreeLen = 10;
    char mapFrom[32] = {0};
    bool mapEven = false;
    int mapFoundZone = -1;
    long long mapFoundStart = 0, mapFoundLen = 0;
    bool mapScrollFound = false;
    bool mapList = false;        // zones mémoire : liste au lieu de la grille
    int mapOpenAll = 0;          // 1 : tout déplier, -1 : tout replier (une image)
    char mapFilter[64] = {0};
    int helpSection = 0;
    char helpSearch[128] = {0};
    Pending pending = Pending::None;
    std::string pendingPath;
    bool quitOk = false;
    // dialogue « dupliquer le groupe × N »
    std::vector<uint64_t> grpIds;
    int grpCopies = 4, grpAddr = 0;
    bool grpAtEnd = false;
    std::vector<RuleUI> grpName, grpComment, grpAddress;
    // taille du tableau
    uint64_t sizeVar = 0;
    int sizeLo = 1, sizeHi = 1, sizeMode = 0;
    // collage avec correspondance
    std::vector<std::vector<std::string>> pasteCells;
    std::vector<int> pasteMap;
    bool pasteHeader = false;
    // renommer colonne / attribut
    int renameCol = -1;
    char renameBuf[128] = {0};
    char attrName[128] = {0}, attrValue[128] = {0};
    char pathBuf[1024] = {0};
    bool pathForSave = false;
    int pathKind = 0;          // 0 XSY, 2 export projet, 3 import de types, 4 export d'un type
    int pathSeg = -1;
    // recherche
    char findBuf[256] = {0}, replBuf[256] = {0};
    Sheet::FindOptions findOpt;
    std::vector<Sheet::Match> findResults;
    int findIndex = -1;
    char quickBuf[128] = {0};
} st;

// onglets (Variables XSY / Projet XEF) : voir project_ui.inc
int gTab = 0;
float gTabH = 0;
void switchTab(int t);
bool looksLikeProject(const std::string& text, const std::string& path);
void openProjectText(const std::string& text, const std::string& path);
bool projModified();
bool curModified();
void markSaved();
std::string projTitle();
void showVarsNode();
bool codeFindInstead(bool replace);
void chooseAndExportProject();
bool exportProjectTo(const std::string& path);
void importTypesFrom(const std::string& path);
void exportTypeTo(int seg, const std::string& path);
void exportTypeDialog(int seg);

void toast(const std::string& m, bool err = false) {
    st.msg = m;
    st.msgError = err;
    st.msgTime = ImGui::GetTime();
}

// ------------------------------------------------------------------ dessin ISA-101

void bevel(const ImRect& r, bool raised, ImDrawList* dl = nullptr) {
    if (!dl) dl = ImGui::GetWindowDrawList();
    ImU32 tl = raised ? C_LIGHT : C_MID, br = raised ? C_DARK : C_LIGHT;
    float t = std::max(1.0f, std::floor(1.5f * S));
    dl->AddRectFilled(r.Min, ImVec2(r.Max.x, r.Min.y + t), tl);
    dl->AddRectFilled(r.Min, ImVec2(r.Min.x + t, r.Max.y), tl);
    dl->AddRectFilled(ImVec2(r.Min.x, r.Max.y - t), r.Max, br);
    dl->AddRectFilled(ImVec2(r.Max.x - t, r.Min.y), r.Max, br);
}

bool btn(const char* label, bool primary = false, ImVec2 size = ImVec2(0, 0), bool enabled = true) {
    if (!enabled) ImGui::BeginDisabled();
    if (primary) ImGui::PushFont(fBold);
    bool r = ImGui::Button(label, size);
    if (primary) ImGui::PopFont();
    ImRect rc(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    bevel(rc, !ImGui::IsItemActive());
    if (primary) ImGui::GetWindowDrawList()->AddRect(rc.Min + ImVec2(3 * S, 3 * S), rc.Max - ImVec2(3 * S, 3 * S), C_ACCENT, 0, 0, 1.0f);
    if (!enabled) ImGui::EndDisabled();
    return r && enabled;
}

void sunken(const ImRect& r) { bevel(r, false); }

void textDim(const char* fmt, ...) {
    ImGui::PushStyleColor(ImGuiCol_Text, v4(C_DIM));
    va_list a;
    va_start(a, fmt);
    ImGui::TextWrappedV(fmt, a);
    va_end(a);
    ImGui::PopStyleColor();
}

void sectionTitle(const char* t) {
    ImGui::PushFont(fBold);
    ImGui::TextUnformatted(t);
    ImGui::PopFont();
}

void applyTheme() {
    ImGuiStyle& s = ImGui::GetStyle();
    s = ImGuiStyle();
    s.WindowRounding = s.ChildRounding = s.FrameRounding = s.PopupRounding = s.ScrollbarRounding = s.GrabRounding = s.TabRounding = 0;
    s.WindowBorderSize = 1;
    s.FrameBorderSize = 1;
    s.PopupBorderSize = 1;
    s.ChildBorderSize = 1;
    s.WindowPadding = ImVec2(8, 8);
    s.FramePadding = ImVec2(7, 4);
    s.ItemSpacing = ImVec2(6, 5);
    s.ItemInnerSpacing = ImVec2(5, 4);
    s.ScrollbarSize = 16;
    s.GrabMinSize = 14;
    s.CellPadding = ImVec2(4, 2);
    s.WindowTitleAlign = ImVec2(0, 0.5f);
    s.SeparatorTextBorderSize = 2;
    ImVec4* c = s.Colors;
    c[ImGuiCol_Text] = v4(C_TEXT);
    c[ImGuiCol_TextDisabled] = v4(rgb(0x6a7078));
    c[ImGuiCol_WindowBg] = v4(C_BG);
    c[ImGuiCol_ChildBg] = v4(C_BG);
    c[ImGuiCol_PopupBg] = v4(C_PANEL);
    c[ImGuiCol_Border] = v4(C_MID);
    c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_FrameBg] = v4(C_WHITE);
    c[ImGuiCol_FrameBgHovered] = v4(rgb(0xf7f7f2));
    c[ImGuiCol_FrameBgActive] = v4(C_WHITE);
    c[ImGuiCol_TitleBg] = v4(C_NAVY);
    c[ImGuiCol_TitleBgActive] = v4(C_NAVY);
    c[ImGuiCol_TitleBgCollapsed] = v4(C_NAVY);
    c[ImGuiCol_MenuBarBg] = v4(C_PANEL);
    c[ImGuiCol_ScrollbarBg] = v4(rgb(0xd9dbdc));
    c[ImGuiCol_ScrollbarGrab] = v4(rgb(0xa3a8ad));
    c[ImGuiCol_ScrollbarGrabHovered] = v4(rgb(0x8b9096));
    c[ImGuiCol_ScrollbarGrabActive] = v4(C_MID);
    c[ImGuiCol_CheckMark] = v4(C_ACCENT);
    c[ImGuiCol_SliderGrab] = v4(C_STEEL);
    c[ImGuiCol_SliderGrabActive] = v4(C_ACCENT);
    c[ImGuiCol_Button] = v4(C_PANEL);
    c[ImGuiCol_ButtonHovered] = v4(rgb(0xdfe1e3));
    c[ImGuiCol_ButtonActive] = v4(rgb(0xc8cacd));
    c[ImGuiCol_Header] = v4(C_STEEL);
    c[ImGuiCol_HeaderHovered] = v4(C_STEEL);
    c[ImGuiCol_HeaderActive] = v4(C_ACCENT);
    c[ImGuiCol_Separator] = v4(C_MID);
    c[ImGuiCol_ResizeGrip] = v4(C_PANEL);
    c[ImGuiCol_TableHeaderBg] = v4(C_PANEL);
    c[ImGuiCol_TableBorderStrong] = v4(C_MID);
    c[ImGuiCol_TableBorderLight] = v4(C_GRID);
    c[ImGuiCol_TableRowBg] = v4(C_FIELD);
    c[ImGuiCol_TableRowBgAlt] = v4(C_FIELD);
    c[ImGuiCol_TextSelectedBg] = v4(C_SEL);
    c[ImGuiCol_ModalWindowDimBg] = ImVec4(0.15f, 0.17f, 0.2f, 0.35f);
    c[ImGuiCol_NavHighlight] = v4(C_ACCENT);
    c[ImGuiCol_Tab] = v4(C_PANEL);
    c[ImGuiCol_TabHovered] = v4(rgb(0xdfe1e3));
    c[ImGuiCol_TabSelected] = v4(C_BG);
    s.ScaleAllSizes(S);
}

// Menu : sélection en bleu acier, texte blanc
bool menuItem(const char* label, const char* shortcut = nullptr, bool selected = false, bool enabled = true) {
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, v4(C_STEEL));
    bool hovered = false;
    bool r = ImGui::MenuItem(label, shortcut, selected, enabled);
    hovered = ImGui::IsItemHovered();
    ImGui::PopStyleColor();
    if (hovered && enabled) {
        // texte blanc sur fond acier
        ImRect rc(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(rc.Min, rc.Max, C_STEEL);
        ImGuiStyle& s = ImGui::GetStyle();
        float x = rc.Min.x + (selected ? 0 : 0);
        dl->AddText(ImVec2(x, rc.Min.y + (rc.GetHeight() - ImGui::GetFontSize()) * 0.5f), C_WHITE, label);
        if (shortcut) {
            float w = ImGui::CalcTextSize(shortcut).x;
            dl->AddText(ImVec2(rc.Max.x - w - s.ItemSpacing.x, rc.Min.y + (rc.GetHeight() - ImGui::GetFontSize()) * 0.5f), C_WHITE, shortcut);
        }
        if (selected) {
            float sz = ImGui::GetFontSize() * 0.5f;
            ImVec2 p(rc.Max.x - sz * 2 - (shortcut ? ImGui::CalcTextSize(shortcut).x + 2 * s.ItemSpacing.x : s.ItemSpacing.x), rc.Min.y + rc.GetHeight() * 0.5f);
            dl->AddLine(p + ImVec2(-sz * 0.5f, 0), p + ImVec2(0, sz * 0.5f), C_WHITE, 2);
            dl->AddLine(p + ImVec2(0, sz * 0.5f), p + ImVec2(sz, -sz * 0.6f), C_WHITE, 2);
        }
    }
    return r;
}

// ------------------------------------------------------------------ fichiers récents

std::string recentPath() { return plat::configDir() + "/recent.txt"; }

void loadRecent() {
    st.recent.clear();
    std::string txt, err;
    if (!plat::readFile(recentPath(), txt, err)) return;
    std::istringstream in(txt);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty()) st.recent.push_back(line);
    }
}

void addRecent(const std::string& p) {
    st.recent.erase(std::remove(st.recent.begin(), st.recent.end(), p), st.recent.end());
    st.recent.insert(st.recent.begin(), p);
    if (st.recent.size() > 8) st.recent.resize(8);
    std::string out;
    for (auto& r : st.recent) out += r + "\n";
    std::string err;
    plat::writeFileAtomic(recentPath(), out, err);
}

// ------------------------------------------------------------------ ouverture / export

void updateTitle() {
    if (gTab == 1) { std::string t = projTitle(); plat::setWindowTitle(t.empty() ? "XSY Studio" : t); return; }
    if (!st.hasSheet) { plat::setWindowTitle("XSY Studio"); return; }
    std::string n = st.sheet.filePath.empty() ? "nouveau fichier" : plat::fileName(st.sheet.filePath);
    plat::setWindowTitle((st.sheet.modified ? "* " : "") + n + " — XSY Studio");
}

void resetView() {
    st.anchor = st.cur = Pos{};
    st.editing = false;
    st.findResults.clear();
    st.findIndex = -1;
    st.quickBuf[0] = 0;
}

bool loadText(const std::string& text, const std::string& path) {
    Document d;
    std::string err;
    if (!Document::load(text, d, err)) { toast("Fichier illisible : " + err, true); return false; }
    st.sheet = Sheet();
    st.sheet.load(std::move(d), path);
    st.hasSheet = true;
    resetView();
    if (!path.empty()) addRecent(path);
    toast(std::to_string(st.sheet.doc.vars.size()) + " variables chargées · " + std::to_string(st.sheet.doc.ddts.size()) + " DDT · " +
          std::to_string(st.sheet.doc.dfbs.size()) + " DFB");
    updateTitle();
    return true;
}

void doOpenPath(const std::string& path) {
    std::string text, err;
    if (!plat::readFile(path, text, err)) { toast("Impossible d'ouvrir le fichier : " + err, true); return; }
    int target = looksLikeProject(text, path) ? 1 : 0;
    if (target != gTab) {
        switchTab(target);
        if (curModified()) { st.pending = Pending::OpenRecent; st.pendingPath = path; st.openUnsaved = true; return; }
    }
    if (target == 1) openProjectText(text, path);
    else loadText(text, path);
}

void doNew() {
    switchTab(0);
    st.sheet = Sheet();
    st.sheet.load(Document::empty(), "");
    st.hasSheet = true;
    resetView();
    st.sheet.insertVariable(0, "NOUVELLE_VAR", "INT");
    st.sheet.modified = false;
    updateTitle();
}

void askPath(bool forSave, int kind = 0) {
    st.pathForSave = forSave;
    st.pathKind = kind;
    std::snprintf(st.pathBuf, sizeof st.pathBuf, "%s", forSave && !st.sheet.filePath.empty() ? st.sheet.filePath.c_str() : "");
    st.openPathPrompt = true;
}

void chooseAndOpen() {
    if (!plat::hasNativeDialogs()) { askPath(false); return; }
    std::string p = plat::openFileDialog(plat::FK_ANY);
    if (!p.empty()) doOpenPath(p);
}

bool exportTo(const std::string& path) {
    if (st.sheet.errorCount() > 0)
        toast("Attention : " + std::to_string(st.sheet.errorCount()) + " erreur(s) — Control Expert risque de refuser le fichier.", true);
    std::string err;
    if (!plat::writeFileAtomic(path, st.sheet.save(), err)) { toast("Export impossible : " + err, true); return false; }
    st.sheet.filePath = path;
    st.sheet.modified = false;
    addRecent(path);
    if (st.sheet.errorCount() == 0) toast("Exporté : " + path);
    updateTitle();
    return true;
}

void chooseAndExport() {
    if (gTab == 1) { chooseAndExportProject(); return; }
    if (!plat::hasNativeDialogs()) { askPath(true); return; }
    std::string p = plat::saveFileDialog(st.sheet.filePath.empty() ? "variables.XSY" : st.sheet.filePath);
    if (!p.empty()) exportTo(p);
}

void copyXsy() {
    ImGui::SetClipboardText(st.sheet.save().c_str());
    toast("Le fichier XSY complet est dans le presse-papier.");
}

void guardThen(Pending p, const std::string& path = "") {
    if (curModified()) { st.pending = p; st.pendingPath = path; st.openUnsaved = true; return; }
    switch (p) {
        case Pending::Open: chooseAndOpen(); break;
        case Pending::New: doNew(); break;
        case Pending::Quit: st.quitOk = true; break;
        case Pending::OpenRecent: doOpenPath(path); break;
        case Pending::PasteXsyHome: {
            const char* c = ImGui::GetClipboardText();
            std::string t = c ? c : "";
            if (t.find("<VariablesExchangeFile") != std::string::npos) loadText(t, "");
            else if (looksLikeXsy(t)) { doNew(); st.sheet.doc.vars.clear(); st.sheet.pasteXml(t, -1); st.sheet.modified = true; updateTitle(); }
            else if (!t.empty()) {
                doNew();
                st.sheet.doc.vars.clear();
                st.sheet.rebuildRows();
                st.pasteCells = parseClipboardTable(t);
                st.pasteMap.assign(st.pasteCells.empty() ? 0 : st.pasteCells[0].size(), 5);
                for (size_t i = 0; i < st.pasteMap.size() && i < 5; ++i) st.pasteMap[i] = (int)i;
                st.openPasteMap = true;
            } else toast("Le presse-papier est vide.", true);
            break;
        }
        default: break;
    }
}

// ------------------------------------------------------------------ sélection

int selR0() { return std::min(st.anchor.row, st.cur.row); }
int selR1() { return std::max(st.anchor.row, st.cur.row); }
int selC0() { return std::min(st.anchor.col, st.cur.col); }
int selC1() { return std::max(st.anchor.col, st.cur.col); }

std::vector<int> selColIds() {
    std::vector<int> ids;
    for (int c = selC0(); c <= selC1() && c < (int)st.vis.size(); ++c) ids.push_back(st.vis[c]);
    return ids;
}

bool inSel(int r, int c) { return r >= selR0() && r <= selR1() && c >= selC0() && c <= selC1(); }

void clampSel() {
    int nr = (int)st.sheet.rows.size(), nc = (int)st.vis.size();
    auto cl = [&](Pos& p) { p.row = std::clamp(p.row, 0, std::max(0, nr - 1)); p.col = std::clamp(p.col, 0, std::max(0, nc - 1)); };
    cl(st.anchor);
    cl(st.cur);
}

void selectCell(int r, int c, bool extend) {
    st.cur = {r, c};
    if (!extend) st.anchor = st.cur;
    clampSel();
    st.scrollToRow = st.cur.row;   // défilement seulement si la cellule sort de la vue
    st.scrollCol = true;
}

std::vector<uint64_t> selectedVarIds() {
    std::vector<uint64_t> ids;
    for (int r = selR0(); r <= selR1() && r < (int)st.sheet.rows.size(); ++r) {
        uint64_t id = st.sheet.rows[r].key.var;
        if (std::find(ids.begin(), ids.end(), id) == ids.end()) ids.push_back(id);
    }
    return ids;
}

const Row* curRow() { return st.cur.row >= 0 && st.cur.row < (int)st.sheet.rows.size() ? &st.sheet.rows[st.cur.row] : nullptr; }
int curColId() { return st.cur.col >= 0 && st.cur.col < (int)st.vis.size() ? st.vis[st.cur.col] : 0; }

std::string cellName(int row, int colId) { return columnLetters(colId) + std::to_string(row + 1); }

void selectKey(const RowKey& k, int colId) {
    st.sheet.revealRow(k);
    if (st.sheet.filtersCleared) { st.sheet.filtersCleared = false; toast("Filtres effacés pour afficher la variable"); }
    int r = st.sheet.rowOf(k);
    if (r < 0) return;
    int c = 0;
    for (size_t i = 0; i < st.vis.size(); ++i) if (st.vis[i] == colId) c = (int)i;
    selectCell(r, c, false);
    st.scrollCenter = true;
}

// ------------------------------------------------------------------ commandes

void afterChange() {
    st.sheet.validate();
    clampSel();
    updateTitle();
}

void cmdUndo() { if (st.sheet.undo()) { toast("Annulé : " + std::string(st.sheet.canRedo() ? "" : "")); afterChange(); } }
void cmdRedo() { if (st.sheet.redo()) afterChange(); }

void cmdCopy() {
    ImGui::SetClipboardText(st.sheet.copyText(selR0(), selR1(), selColIds()).c_str());
    int n = (selR1() - selR0() + 1) * (selC1() - selC0() + 1);
    toast(std::to_string(n) + " cellule(s) copiée(s) — collez dans Excel ou le Bloc-notes.");
}

void cmdClear() {
    st.sheet.checkpoint("Effacer");
    int skipped = 0;
    for (int r = selR0(); r <= selR1(); ++r)
        for (int c : selColIds()) {
            const Column* col = st.sheet.column(c);
            if (!st.sheet.editable(st.sheet.rows[r].key, c)) continue;
            if (col && col->kind == ColKind::Name) { ++skipped; continue; }   // un nom ne peut pas être vide
            st.sheet.set(st.sheet.rows[r].key, c, "", 0, false);
        }
    st.sheet.recalc();
    afterChange();
    if (skipped) toast("Les noms ne sont pas effacés (une variable doit avoir un nom).");
}

void cmdCut() { cmdCopy(); cmdClear(); }

void cmdPaste(bool valuesOnly) {
    const char* c = ImGui::GetClipboardText();
    std::string t = c ? c : "";
    if (t.empty()) { toast("Le presse-papier est vide.", true); return; }
    if (looksLikeXsy(t)) { toast(st.sheet.pasteXml(t, st.cur.row)); afterChange(); return; }
    auto cells = parseClipboardTable(t);
    std::vector<int> cols;
    for (size_t i = st.cur.col; i < st.vis.size(); ++i) cols.push_back(st.vis[i]);
    std::string r = st.sheet.paste(st.cur.row, cols, cells, valuesOnly);
    if (!r.empty()) toast(r);
    else toast(std::to_string(cells.size()) + " ligne(s) collée(s).");
    afterChange();
}

void cmdPasteMapped() {
    const char* c = ImGui::GetClipboardText();
    std::string t = c ? c : "";
    st.pasteCells = parseClipboardTable(t);
    if (st.pasteCells.empty()) { toast("Le presse-papier est vide.", true); return; }
    size_t nc = 0;
    for (auto& r : st.pasteCells) nc = std::max(nc, r.size());
    st.pasteMap.assign(nc, 5);
    for (size_t i = 0; i < nc && i < 5; ++i) st.pasteMap[i] = (int)i;
    st.pasteHeader = false;
    st.openPasteMap = true;
}

void cmdInsertRow(bool above) {
    const Row* r = curRow();
    if (!r) { st.sheet.checkpoint("Insérer"); st.sheet.insertVariable((int)st.sheet.doc.vars.size()); afterChange(); return; }
    st.sheet.checkpoint("Insérer une ligne");
    if (!r->key.path.empty() && r->isIndex && r->depth == 1) {
        std::string e = st.sheet.insertArrayElement(r->key.var, r->index, !above);
        if (!e.empty()) toast(e, true);
    } else {
        int vi = st.sheet.doc.indexOf(r->key.var);
        uint64_t id = st.sheet.insertVariable(above ? vi : vi + 1);
        selectKey(RowKey{id, ""}, 0);
    }
    afterChange();
}

void cmdDeleteRows() {
    const Row* r = curRow();
    if (!r) return;
    if (!r->key.path.empty()) {
        if (r->isIndex && r->depth == 1) {
            st.sheet.checkpoint("Supprimer l'élément");
            std::string e = st.sheet.deleteArrayElement(r->key.var, r->index);
            if (!e.empty()) toast(e, true);
            afterChange();
        } else toast("Un champ de DDT ou un paramètre de DFB ne se supprime pas ici.", true);
        return;
    }
    std::vector<uint64_t> ids;
    for (int i = selR0(); i <= selR1(); ++i)
        if (st.sheet.rows[i].key.path.empty()) ids.push_back(st.sheet.rows[i].key.var);
    st.sheet.checkpoint("Supprimer");
    st.sheet.deleteVariables(ids);
    toast(std::to_string(ids.size()) + " variable(s) supprimée(s) — Ctrl+Z pour annuler.");
    afterChange();
}

std::vector<RuleUI> toUi(const std::vector<PartRule>& rules) {
    std::vector<RuleUI> out(rules.size());
    for (size_t i = 0; i < rules.size(); ++i) {
        out[i].mode = (int)rules[i].mode;
        out[i].step = (int)rules[i].step;
        std::snprintf(out[i].formula, sizeof out[i].formula, "%s", rules[i].formula.empty() ? "=V+K" : rules[i].formula.c_str());
    }
    return out;
}

std::vector<PartRule> fromUi(const std::vector<RuleUI>& ui) {
    std::vector<PartRule> out(ui.size());
    for (size_t i = 0; i < ui.size(); ++i) {
        out[i].mode = (PartRule::Mode)ui[i].mode;
        out[i].step = ui[i].step;
        out[i].formula = ui[i].formula;
    }
    return out;
}

GroupDupOptions groupOptionsFromUi() {
    GroupDupOptions o;
    o.copies = st.grpCopies;
    o.atEnd = st.grpAtEnd;
    o.nameRules = fromUi(st.grpName);
    o.commentRules = fromUi(st.grpComment);
    o.addressRules = fromUi(st.grpAddress);
    o.addressMode = (GroupDupOptions::AddrMode)st.grpAddr;
    return o;
}

// Ctrl+D : une copie du bloc sélectionné, placée juste en dessous (numéros continués)
void cmdDuplicate() {
    auto ids = selectedVarIds();
    if (ids.empty()) { toast("Sélectionnez des variables.", true); return; }
    GroupDupOptions o = st.sheet.groupDefaults(ids);
    o.copies = 1;
    std::string err;
    auto made = st.sheet.groupDuplicate(ids, o, err);
    if (!err.empty()) { toast(err, true); return; }
    afterChange();
    if (!made.empty()) {
        int r0 = st.sheet.rowOf(RowKey{made.front(), ""}), r1 = st.sheet.rowOf(RowKey{made.back(), ""});
        if (r0 >= 0 && r1 >= 0) { st.anchor = {r0, 0}; st.cur = {r1, 0}; st.scrollToRow = r1; }
    }
    toast(std::to_string(made.size()) + " variable(s) dupliquée(s).");
}

void openDupDialog() {
    auto ids = selectedVarIds();
    if (ids.empty()) { toast("Sélectionnez une ou plusieurs variables.", true); return; }
    st.grpIds = ids;
    GroupDupOptions o = st.sheet.groupDefaults(ids);
    st.grpCopies = 4;
    st.grpAtEnd = false;
    st.grpAddr = (int)o.addressMode;
    st.grpName = toUi(o.nameRules);
    st.grpComment = toUi(o.commentRules);
    st.grpAddress = toUi(o.addressRules);
    st.openDup = true;
}

void openSizeDialog() {
    const Row* r = curRow();
    if (!r) return;
    const Variable* v = st.sheet.doc.find(r->key.var);
    TypeInfo t = v ? parseType(v->type) : TypeInfo();
    if (!v || t.kind != TypeInfo::Array || t.dims.size() != 1) { toast("Placez-vous sur un tableau à une dimension (ou l'un de ses éléments).", true); return; }
    st.sizeVar = v->id;
    st.sizeLo = (int)t.dims[0].first;
    st.sizeHi = (int)t.dims[0].second;
    st.sizeMode = 0;
    st.openSize = true;
}

void cmdFillDown() {
    int r0 = selR0(), r1 = selR1();
    if (r1 <= r0) return;
    st.sheet.checkpoint("Remplir vers le bas");
    FormulaHost h = st.sheet.host();
    for (int c : selColIds()) {
        const RowKey& top = st.sheet.rows[r0].key;
        std::string f = st.sheet.internalFormula(top, c);
        std::string v = st.sheet.value(top, c);
        for (int r = r0 + 1; r <= r1; ++r) {
            const RowKey& k = st.sheet.rows[r].key;
            if (!st.sheet.editable(k, c)) continue;
            if (!f.empty()) st.sheet.setInternalFormula(k, c, formulaShift(f, r - r0, h), r - r0);
            else st.sheet.set(k, c, v, 0, false);
        }
    }
    st.sheet.recalc();
    afterChange();
}

void cmdToggle(bool open) {
    const Row* r = curRow();
    if (!r) return;
    if (r->container && r->expanded != open) { RowKey k = r->key; st.sheet.setExpanded(k, open); selectKey(k, curColId()); }
    else if (!open && !r->key.path.empty()) {
        // remonter au parent et le replier
        auto segs = splitPath(r->key.path);
        std::string parent;
        for (size_t i = 0; i + 1 < segs.size(); ++i) parent = joinPath(parent, segs[i]);
        RowKey pk{r->key.var, parent};
        st.sheet.setExpanded(pk, false);
        selectKey(pk, curColId());
    }
}

// ------------------------------------------------------------------ tri

void doSort(const std::vector<Sheet::SortKey>& keys, bool selectionOnly) {
    Sheet& sh = st.sheet;
    std::vector<uint64_t> ids;
    if (selectionOnly) {
        for (uint64_t id : selectedVarIds()) ids.push_back(id);
        if (ids.size() < 2) { toast("Sélectionnez au moins deux variables à trier.", true); return; }
    }
    RowKey keep = curRow() ? curRow()->key : RowKey{};
    int n = sh.sortVariables(keys, ids);
    if (n == 0) { toast("Déjà dans cet ordre."); return; }
    afterChange();
    if (selectionOnly) {   // la sélection suit les variables triées
        int r0 = INT_MAX, r1 = -1;
        for (uint64_t id : ids) { int r = sh.rowOf(RowKey{id, ""}); if (r >= 0) { r0 = std::min(r0, r); r1 = std::max(r1, r); } }
        if (r1 >= 0) { st.anchor.row = r0; st.cur.row = r1; }
    } else if (!keep.path.empty() || keep.var) {
        int r = sh.rowOf(RowKey{keep.var, ""});
        if (r >= 0) { st.anchor.row = st.cur.row = r; st.scrollToRow = r; }
    }
    if (keys.size() == 1) { st.sortCol = keys[0].colId; st.sortAsc = keys[0].ascending; } else st.sortCol = -1;
    st.sortRev = sh.revision;
    std::string what;
    for (auto& k : keys) {
        const Column* c = sh.column(k.colId);
        what += (what.empty() ? "" : ", puis ") + (k.colId == Sheet::SORT_IMPORT ? std::string("ordre d'import") : c ? c->title : columnLetters(k.colId)) +
                (k.colId == Sheet::SORT_IMPORT ? "" : (k.ascending ? " ↑" : " ↓"));
    }
    toast(std::to_string(n) + " variable(s) triée(s)" + (selectionOnly ? " (sélection)" : "") + " par " + what + " — Ctrl+Z pour annuler.");
}

void sortByColumn(int colId, bool asc) { doSort({{colId, asc}}, false); }

void openSortDialog(int colId) {
    st.sortLevels[0] = {colId >= 0 ? colId : 0, true, true};
    st.sortLevels[1] = {2, true, false};
    st.sortLevels[2] = {0, true, false};
    st.sortSelOnly = selectedVarIds().size() > 1 && selR0() != selR1();
    st.openSort = true;
}

// fige la sélection actuelle comme portée de Ctrl+F / Ctrl+H
void captureFindScope() {
    Sheet& sh = st.sheet;
    st.findOpt.scopeRows.clear();
    st.findOpt.scopeCols.clear();
    for (int r = selR0(); r <= selR1() && r < (int)sh.rows.size(); ++r) st.findOpt.scopeRows.insert(sh.rows[r].key.str());
    for (int c = selC0(); c <= selC1() && c < (int)st.vis.size(); ++c) st.findOpt.scopeCols.insert(st.vis[c]);
    if (sh.rows.empty() || st.vis.empty()) { st.findScopeLabel = ""; return; }
    std::string a = columnLetters(st.vis[selC0()]) + std::to_string(selR0() + 1), b = columnLetters(st.vis[selC1()]) + std::to_string(selR1() + 1);
    st.findScopeLabel = a + ":" + b + "  (" + std::to_string(selR1() - selR0() + 1) + " ligne(s) × " + std::to_string(selC1() - selC0() + 1) + " colonne(s))";
}

void openFind(bool replace) {
    if (codeFindInstead(replace)) return;
    showVarsNode();
    // une plage sélectionnée (plus d'une cellule) : on cherche dedans, comme Excel
    bool range = selR0() != selR1() || selC0() != selC1();
    if (range) { captureFindScope(); st.findOpt.selectionOnly = true; }
    else if (!st.showFind) st.findOpt.selectionOnly = false;
    if (!st.showFind) st.findOpt.visibleOnly = st.sheet.activeColumnFilters() > 0 || st.sheet.filter != Filter::All || !st.sheet.quickFilter.empty();
    st.findResults.clear();
    st.findIndex = -1;
    st.showFind = true;
    st.findReplaceMode = replace;
    st.findFocus = true;
    if (!st.findBuf[0] && curRow() && !range) {
        std::string v = st.sheet.value(curRow()->key, curColId());
        if (v.size() < sizeof st.findBuf && v.find('\n') == std::string::npos) std::snprintf(st.findBuf, sizeof st.findBuf, "%s", v.c_str());
    }
}

void runFind() {
    st.findResults = st.sheet.find(st.findBuf, st.findOpt);
    st.findIndex = st.findResults.empty() ? -1 : 0;
}

void gotoFind(int i) {
    if (st.findResults.empty()) return;
    st.findIndex = (i % (int)st.findResults.size() + (int)st.findResults.size()) % (int)st.findResults.size();
    auto& m = st.findResults[st.findIndex];
    selectKey(m.row, m.col);
}

// ------------------------------------------------------------------ édition de cellule

void startEdit(const std::string& initial, bool caretEnd) {
    const Row* r = curRow();
    if (!r) return;
    if (!st.sheet.editable(r->key, curColId())) { toast("Cette cellule n'est pas modifiable (champ défini par le type).", true); return; }
    st.anchor = st.cur;
    std::snprintf(st.editBuf, sizeof st.editBuf, "%s", initial.c_str());
    st.editing = true;
    st.editFocus = true;
    st.editCaretEnd = caretEnd;
    st.scrollToRow = st.cur.row;   // la cellule doit être affichée pour recevoir la saisie
    st.scrollCol = true;
}

void commitEdit(int moveRow, int moveCol) {
    if (!st.editing) return;
    st.editing = false;
    st.editEndFrame = ImGui::GetFrameCount();
    const Row* r = curRow();
    if (!r) return;
    RowKey k = r->key;
    int col = curColId();
    std::string before = st.sheet.raw(k, col);
    if (before != st.editBuf) {
        st.sheet.checkpoint("Modifier " + cellName(st.cur.row, col));
        std::string err = st.sheet.set(k, col, st.editBuf);
        if (!err.empty()) toast(err, true);
        st.sheet.rebuildRows();
        afterChange();
        int nr = st.sheet.rowOf(k);
        if (nr >= 0) st.cur.row = st.anchor.row = nr;
    }
    if (moveRow || moveCol) selectCell(st.cur.row + moveRow, st.cur.col + moveCol, false);
}

int editCallback(ImGuiInputTextCallbackData* d) {
    if (st.editCaretEnd) {
        d->CursorPos = d->BufTextLen;
        d->SelectionStart = d->SelectionEnd = d->CursorPos;
        st.editCaretEnd = false;
    }
    return 0;
}

// ------------------------------------------------------------------ menus

void contextMenuItems() {
    const Row* r = curRow();
    bool isVar = r && r->key.path.empty();
    bool isElem = r && !r->key.path.empty() && r->isIndex && r->depth == 1;
    const Variable* v = r ? st.sheet.doc.find(r->key.var) : nullptr;
    TypeInfo t = v ? parseType(v->type) : TypeInfo();
    bool arr1 = v && t.kind == TypeInfo::Array && t.dims.size() == 1;
    if (menuItem("Couper", "Ctrl+X")) cmdCut();
    if (menuItem("Copier", "Ctrl+C")) cmdCopy();
    if (menuItem("Coller", "Ctrl+V")) cmdPaste(false);
    if (menuItem("Coller les valeurs seules", "Ctrl+Maj+V")) cmdPaste(true);
    if (menuItem("Coller comme nouvelles variables…", "Ctrl+Alt+V")) cmdPasteMapped();
    ImGui::Separator();
    if (menuItem(isElem ? "Insérer un élément au-dessus" : "Insérer une ligne au-dessus", "Ctrl++", false, isVar || isElem)) cmdInsertRow(true);
    if (menuItem(isElem ? "Insérer un élément en dessous" : "Insérer une ligne en dessous", nullptr, false, isVar || isElem)) cmdInsertRow(false);
    if (menuItem("Insérer une colonne de travail")) { st.sheet.addWorkColumn(); toast("Colonne de travail ajoutée (non exportée)."); }
    ImGui::Separator();
    bool multi = selR0() != selR1();
    if (menuItem(multi ? "Dupliquer le groupe" : "Dupliquer", "Ctrl+D", false, isVar || multi)) cmdDuplicate();
    if (menuItem(multi ? "Dupliquer le groupe × N…" : "Dupliquer × N…", "Ctrl+Maj+D", false, isVar || multi)) openDupDialog();
    ImGui::Separator();
    if (menuItem("Changer la taille du tableau…", nullptr, false, arr1)) openSizeDialog();
    if (menuItem("Convertir en tableau…", nullptr, false, isVar && v && t.kind != TypeInfo::Array)) { st.sizeVar = v->id; st.sizeLo = 1; st.sizeHi = 10; st.openConvert = true; }
    if (ImGui::BeginMenu("Ajouter un attribut", isVar)) {
        for (auto& c : st.sheet.columns)
            if (c.kind == ColKind::Attr && menuItem(c.attrName.c_str())) {
                st.sheet.checkpoint("Attribut");
                for (auto id : selectedVarIds()) if (auto* vv = st.sheet.doc.find(id)) if (!vv->attr(c.attrName)) vv->setAttr(c.attrName, "0");
                afterChange();
            }
        if (menuItem("Autre attribut…")) { st.attrName[0] = 0; std::snprintf(st.attrValue, sizeof st.attrValue, "0"); st.openAttr = true; }
        ImGui::EndMenu();
    }
    ImGui::Separator();
    if (r && r->container) { if (menuItem(r->expanded ? "Replier" : "Déplier", r->expanded ? "Ctrl+←" : "Ctrl+→")) cmdToggle(!r->expanded); }
    if (menuItem("Remplir vers le bas", "Ctrl+B", false, selR1() > selR0())) cmdFillDown();
    if (menuItem(isElem ? "Supprimer l'élément" : "Supprimer la ligne", "Ctrl+-", false, isVar || isElem)) cmdDeleteRows();
}

// ------------------------------------------------------------------ filtres par colonne (comme le filtre automatique d'Excel)

int openFilterLater = -1;

void filtersChanged(const std::string& msg) {
    Sheet& sh = st.sheet;
    sh.rebuildRows();
    clampSel();
    int n = 0;
    for (auto& v : sh.doc.vars) if (v.type != "#ELEMENT") ++n;
    int shown = 0;
    for (auto& v : sh.doc.vars) if (v.type != "#ELEMENT" && sh.passesFilter(v)) ++shown;
    toast(msg + " · " + std::to_string(shown) + " / " + std::to_string(n) + " variables affichées");
}

void clearColumnFilter(int colId) {
    const Column* c = st.sheet.column(colId);
    st.sheet.colFilters.erase(colId);
    filtersChanged("Filtre de « " + (c ? c->title : std::string()) + " » effacé");
}

void clearAllFilters() {
    st.sheet.colFilters.clear();
    filtersChanged("Filtres effacés");
}

void openColumnFilter(int colId) {
    Sheet& sh = st.sheet;
    st.fltCol = colId;
    auto it = sh.colFilters.find(colId);
    st.fltWork = it != sh.colFilters.end() ? it->second : ColumnFilter{};
    std::snprintf(st.fltText1, sizeof st.fltText1, "%s", st.fltWork.text1.c_str());
    std::snprintf(st.fltText2, sizeof st.fltText2, "%s", st.fltWork.text2.c_str());
    st.fltSearch[0] = 0;
    st.fltVals = sh.distinctValues(colId);
    st.fltChecked.assign(st.fltVals.size(), 1);
    if (st.fltWork.useValues)
        for (size_t i = 0; i < st.fltVals.size(); ++i) st.fltChecked[i] = st.fltWork.values.count(st.fltVals[i].first) ? 1 : 0;
    ImGui::OpenPopup("##colfilter");
}

static bool fltSearchMatch(const std::string& v) {
    if (!st.fltSearch[0]) return true;
    std::string a = toUpper(v.empty() ? "(Vides)" : v), b = toUpper(st.fltSearch);
    return a.find(b) != std::string::npos;
}

void columnFilterPopup() {
    Sheet& sh = st.sheet;
    ImGui::SetNextWindowSize(ImVec2(400 * S, 0));
    if (!ImGui::BeginPopup("##colfilter")) return;
    const Column* c = sh.column(st.fltCol);
    std::string t = c ? c->title : "";
    ImGui::PushFont(fBold);
    ImGui::Text("Filtrer « %s »", t.c_str());
    ImGui::PopFont();
    ImGui::Separator();
    if (menuItem(("Trier par " + t + " : croissant").c_str())) { doSort({{st.fltCol, true}}, false); ImGui::CloseCurrentPopup(); }
    if (menuItem(("Trier par " + t + " : décroissant").c_str())) { doSort({{st.fltCol, false}}, false); ImGui::CloseCurrentPopup(); }
    auto it = sh.colFilters.find(st.fltCol);
    bool had = it != sh.colFilters.end() && it->second.active();
    if (menuItem(("Effacer le filtre de « " + t + " »").c_str(), nullptr, false, had)) { clearColumnFilter(st.fltCol); ImGui::CloseCurrentPopup(); }
    if (menuItem("Effacer tous les filtres", nullptr, false, sh.activeColumnFilters() > 0)) { clearAllFilters(); ImGui::CloseCurrentPopup(); }
    ImGui::Separator();

    // conditions texte
    ImGui::TextUnformatted("Afficher les lignes dont la valeur :");
    auto condRow = [&](const char* id, ColumnFilter::Op& op, char* buf, size_t n) {
        ImGui::PushID(id);
        ImGui::SetNextItemWidth(205 * S);
        if (ImGui::BeginCombo("##op", filterOpName(op))) {
            for (int o = ColumnFilter::None; o <= ColumnFilter::NotEmpty; ++o)
                if (ImGui::Selectable(filterOpName(o), o == op)) op = (ColumnFilter::Op)o;
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        bool needsText = op != ColumnFilter::None && op != ColumnFilter::Empty && op != ColumnFilter::NotEmpty;
        ImGui::BeginDisabled(!needsText);
        ImGui::SetNextItemWidth(-1);
        ImGui::PushFont(fMono);
        ImGui::InputText("##txt", buf, n);
        ImGui::PopFont();
        ImGui::EndDisabled();
        if (op == ColumnFilter::Regex && buf[0]) {
            try { std::regex r(buf); } catch (...) { ImGui::TextColored(v4(C_RED), "Expression régulière invalide"); }
        }
        ImGui::PopID();
    };
    condRow("c1", st.fltWork.op1, st.fltText1, sizeof st.fltText1);
    if (ImGui::RadioButton("Et", st.fltWork.both)) st.fltWork.both = true;
    ImGui::SameLine();
    if (ImGui::RadioButton("Ou", !st.fltWork.both)) st.fltWork.both = false;
    condRow("c2", st.fltWork.op2, st.fltText2, sizeof st.fltText2);
    ImGui::Separator();

    // liste des valeurs à cocher
    ImGui::SetNextItemWidth(-1);
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::InputTextWithHint("##fs", "Rechercher dans les valeurs…", st.fltSearch, sizeof st.fltSearch);
    std::vector<int> idx;
    for (size_t i = 0; i < st.fltVals.size(); ++i) if (fltSearchMatch(st.fltVals[i].first)) idx.push_back((int)i);
    int nOn = 0;
    for (int i : idx) nOn += st.fltChecked[i];
    ImGui::BeginChild("##fv", ImVec2(0, 230 * S), ImGuiChildFlags_Borders);
    {
        bool all = !idx.empty() && nOn == (int)idx.size();
        if (nOn > 0 && !all) ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, true);
        bool b = all;
        if (ImGui::Checkbox(st.fltSearch[0] ? "(Sélectionner tous les résultats)" : "(Tout sélectionner)", &b))
            for (int i : idx) st.fltChecked[i] = b ? 1 : 0;
        if (nOn > 0 && !all) ImGui::PopItemFlag();
        ImGui::PushFont(fMono);
        ImGuiListClipper clip;
        clip.Begin((int)idx.size());
        while (clip.Step())
            for (int k = clip.DisplayStart; k < clip.DisplayEnd; ++k) {
                int i = idx[k];
                auto& [v, n] = st.fltVals[i];
                std::string lbl = (v.empty() ? std::string("(Vides)") : v) + "  (" + std::to_string(n) + ")##" + std::to_string(i);
                bool on = st.fltChecked[i];
                if (ImGui::Checkbox(lbl.c_str(), &on)) st.fltChecked[i] = on;
            }
        ImGui::PopFont();
    }
    ImGui::EndChild();
    if (st.fltSearch[0]) ImGui::TextDisabled("%d trouvée%s sur %d · OK garde seulement celles-ci", (int)idx.size(), idx.size() > 1 ? "s" : "", (int)st.fltVals.size());
    else ImGui::TextDisabled("%d valeur%s différente%s", (int)st.fltVals.size(), st.fltVals.size() > 1 ? "s" : "", st.fltVals.size() > 1 ? "s" : "");
    ImGui::Separator();
    bool any = nOn > 0;
    if (btn("OK", true, ImVec2(90 * S, 0), any) || (any && ImGui::IsKeyPressed(ImGuiKey_Enter) && !ImGui::IsAnyItemActive())) {
        ColumnFilter f = st.fltWork;
        f.text1 = st.fltText1;
        f.text2 = st.fltText2;
        if (f.op1 == ColumnFilter::None && f.op2 != ColumnFilter::None) { f.op1 = f.op2; f.text1 = f.text2; f.op2 = ColumnFilter::None; f.text2.clear(); }
        f.values.clear();
        bool all = true;
        for (size_t i = 0; i < st.fltVals.size(); ++i) {
            bool on = st.fltChecked[i] && fltSearchMatch(st.fltVals[i].first);
            if (on) f.values.insert(st.fltVals[i].first);
            else all = false;
        }
        f.useValues = !all;
        if (all) f.values.clear();
        if (f.active()) sh.colFilters[st.fltCol] = f;
        else sh.colFilters.erase(st.fltCol);
        filtersChanged(f.active() ? "Filtre appliqué sur « " + t + " »" : "Filtre de « " + t + " » effacé");
        ImGui::CloseCurrentPopup();
    }
    if (!any && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("Cochez au moins une valeur");
    ImGui::SameLine();
    if (btn("Annuler", false, ImVec2(90 * S, 0))) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void headerMenu() {
    if (!ImGui::BeginPopup("##header")) return;
    {
        const Column* c = st.sheet.column(st.headerCol);
        std::string t = c ? c->title : "";
        bool multi = selectedVarIds().size() > 1 && selR0() != selR1();
        if (menuItem(("Trier par " + t + " : croissant (A → Z, 0 → 9)").c_str())) doSort({{st.headerCol, true}}, false);
        if (menuItem(("Trier par " + t + " : décroissant (Z → A, 9 → 0)").c_str())) doSort({{st.headerCol, false}}, false);
        if (multi) {
            if (menuItem("Trier seulement la sélection : croissant")) doSort({{st.headerCol, true}}, true);
            if (menuItem("Trier seulement la sélection : décroissant")) doSort({{st.headerCol, false}}, true);
        }
        if (menuItem("Tri personnalisé (plusieurs colonnes)…")) openSortDialog(st.headerCol);
        if (menuItem("Revenir à l'ordre d'import")) doSort({{Sheet::SORT_IMPORT, true}}, false);
        ImGui::Separator();
        auto fit = st.sheet.colFilters.find(st.headerCol);
        bool filtered = fit != st.sheet.colFilters.end() && fit->second.active();
        if (menuItem(("Filtrer par " + t + "…").c_str())) openFilterLater = st.headerCol;
        if (menuItem(("Effacer le filtre de « " + t + " »").c_str(), nullptr, false, filtered)) clearColumnFilter(st.headerCol);
        if (menuItem("Effacer tous les filtres", nullptr, false, st.sheet.activeColumnFilters() > 0)) clearAllFilters();
        ImGui::Separator();
    }
    ImGui::PushFont(fBold);
    ImGui::TextUnformatted("Colonnes affichées");
    ImGui::PopFont();
    ImGui::Separator();
    for (auto& c : st.sheet.columns) {
        std::string lbl = columnLetters(c.id) + " · " + c.title + (c.kind == ColKind::Name ? " (toujours)" : "");
        if (menuItem(lbl.c_str(), nullptr, c.visible, c.kind != ColKind::Name)) c.visible = !c.visible;
    }
    ImGui::Separator();
    if (menuItem("Insérer une colonne de travail")) st.sheet.addWorkColumn();
    const Column* hc = st.sheet.column(st.headerCol);
    bool work = hc && hc->kind == ColKind::Work;
    if (menuItem("Renommer la colonne…", nullptr, false, work)) { st.renameCol = st.headerCol; std::snprintf(st.renameBuf, sizeof st.renameBuf, "%s", hc->title.c_str()); st.openRename = true; }
    if (menuItem("Supprimer la colonne de travail", nullptr, false, work)) { st.sheet.checkpoint("Supprimer la colonne"); st.sheet.removeColumn(st.headerCol); }
    if (menuItem("Tout afficher")) for (auto& c : st.sheet.columns) c.visible = true;
    ImGui::EndPopup();
}

void mainMenu() {
    if (!ImGui::BeginMainMenuBar()) return;
    bool hs = st.hasSheet;
    if (ImGui::BeginMenu("Fichier")) {
        if (menuItem("Ouvrir un fichier XSY ou un projet XEF / ZEF…", "Ctrl+O")) guardThen(Pending::Open);
        if (menuItem("Coller un XSY / un tableau depuis le presse-papier")) guardThen(Pending::PasteXsyHome);
        if (menuItem("Nouveau fichier vide", "Ctrl+N")) guardThen(Pending::New);
        ImGui::Separator();
        if (menuItem(gTab == 1 ? "Exporter le projet (XEF / ZEF)…" : "Exporter le XSY…", "Ctrl+S", false, hs)) chooseAndExport();
        if (menuItem("Copier le XSY complet", "Ctrl+Maj+C", false, hs)) copyXsy();
        if (menuItem("Copier les variables sélectionnées en XSY", nullptr, false, hs)) {
            ImGui::SetClipboardText(st.sheet.selectionXsy(selectedVarIds()).c_str());
            toast("XSY des variables sélectionnées copié.");
        }
        ImGui::Separator();
        if (ImGui::BeginMenu("Fichiers récents", !st.recent.empty())) {
            for (auto& r : st.recent) if (menuItem(r.c_str())) { guardThen(Pending::OpenRecent, r); }
            ImGui::EndMenu();
        }
        if (menuItem("Fermer le fichier", nullptr, false, hs)) { if (!st.sheet.modified) st.hasSheet = false; else guardThen(Pending::New); }
        ImGui::Separator();
        if (menuItem("Quitter", "Alt+F4")) guardThen(Pending::Quit);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Édition", hs)) {
        if (menuItem("Annuler", "Ctrl+Z", false, st.sheet.canUndo())) cmdUndo();
        if (menuItem("Rétablir", "Ctrl+Y", false, st.sheet.canRedo())) cmdRedo();
        ImGui::Separator();
        if (menuItem("Trier…", "Ctrl+Maj+T")) openSortDialog(curColId());
        if (menuItem("Revenir à l'ordre d'import")) doSort({{Sheet::SORT_IMPORT, true}}, false);
        ImGui::Separator();
        contextMenuItems();
        ImGui::Separator();
        if (menuItem("Rechercher…", "Ctrl+F")) openFind(false);
        if (menuItem("Remplacer…", "Ctrl+H")) openFind(true);
        if (menuItem("Tout sélectionner", "Ctrl+A")) { st.anchor = {0, 0}; st.cur = {(int)st.sheet.rows.size() - 1, (int)st.vis.size() - 1}; }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Affichage", hs)) {
        if (menuItem("Déplier les variables (1 niveau)")) st.sheet.expandAll(true);
        if (menuItem("Tout replier")) st.sheet.expandAll(false);
        ImGui::Separator();
        if (menuItem("Carte mémoire", "Ctrl+M", st.showMap)) st.showMap = !st.showMap;
        if (menuItem("Effacer tous les filtres de colonnes", "Ctrl+Maj+L", false, st.sheet.activeColumnFilters() > 0)) clearAllFilters();
        ImGui::Separator();
        if (ImGui::BeginMenu("Colonnes")) {
            for (auto& c : st.sheet.columns) {
                std::string lbl = columnLetters(c.id) + " · " + c.title;
                if (menuItem(lbl.c_str(), nullptr, c.visible, c.kind != ColKind::Name)) c.visible = !c.visible;
            }
            ImGui::EndMenu();
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Formules")) {
        if (menuItem("Liste des formules disponibles")) { st.showHelp = true; st.helpSection = 2; }
        if (menuItem("Étirer : mode d'emploi")) { st.showHelp = true; st.helpSection = 3; }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Aide")) {
        if (menuItem("Aide rapide", "F1")) { st.showHelp = true; st.helpSection = 0; }
        if (menuItem("Raccourcis clavier")) { st.showHelp = true; st.helpSection = 1; }
        if (menuItem("Formules disponibles")) { st.showHelp = true; st.helpSection = 2; }
        if (menuItem("Étirer et dupliquer")) { st.showHelp = true; st.helpSection = 3; }
        if (menuItem("Tableaux, DDT et DFB")) { st.showHelp = true; st.helpSection = 4; }
        if (menuItem("Carte mémoire")) { st.showHelp = true; st.helpSection = 8; }
        if (menuItem("Projet XEF / ZEF")) { st.showHelp = true; st.helpSection = 9; }
        if (menuItem("Ladder (LD)")) { st.showHelp = true; st.helpSection = 10; }
        if (menuItem("Grafcet (SFC)")) { st.showHelp = true; st.helpSection = 11; }
        if (menuItem("Unités de programmation")) { st.showHelp = true; st.helpSection = 12; }
        if (menuItem("Chercher dans le code (Ctrl+F)")) { st.showHelp = true; st.helpSection = 13; }
        if (menuItem("Copies avec substitution")) { st.showHelp = true; st.helpSection = 14; }
        ImGui::Separator();
        if (menuItem("À propos de XSY Studio")) st.openAbout = true;
        ImGui::EndMenu();
    }
    ImGui::EndMainMenuBar();
}

// ------------------------------------------------------------------ menu principal (accueil)

void homeScreen() {
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos + ImVec2(0, gTabH));
    ImGui::SetNextWindowSize(vp->WorkSize - ImVec2(0, gTabH));
    ImGui::Begin("##home", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
    float W = std::min(980.0f * S, ImGui::GetContentRegionAvail().x - 40 * S);
    float x0 = (ImGui::GetContentRegionAvail().x - W) * 0.5f + ImGui::GetCursorPosX();
    ImGui::SetCursorPos(ImVec2(x0, 36 * S));
    ImGui::BeginGroup();
    {
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImRect box(p, p + ImVec2(W, 92 * S));
        ImGui::GetWindowDrawList()->AddRectFilled(box.Min, box.Max, C_PANEL);
        bevel(box, true);
        ImGui::SetCursorScreenPos(p + ImVec2(22 * S, 16 * S));
        ImGui::PushFont(fBig);
        ImGui::TextUnformatted("XSY STUDIO");
        ImGui::PopFont();
        ImGui::SetCursorScreenPos(p + ImVec2(22 * S, 56 * S));
        ImGui::TextUnformatted("Importez un export de variables Control Expert (.XSY), éditez-le comme un tableur, puis exportez-le ou copiez-le.");
        ImGui::SetCursorScreenPos(ImVec2(p.x, box.Max.y + 18 * S));
    }
    float bw = (W - 2 * 14 * S) / 3;
    ImVec2 bs(bw, 74 * S);
    auto bigButton = [&](const char* id, const char* title, const char* sub, bool primary) {
        ImVec2 p = ImGui::GetCursorScreenPos();
        bool r = ImGui::InvisibleButton(id, bs);
        bool hov = ImGui::IsItemHovered(), act = ImGui::IsItemActive();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImRect rc(p, p + bs);
        dl->AddRectFilled(rc.Min, rc.Max, hov ? rgb(0xdfe1e3) : C_PANEL);
        bevel(rc, !act);
        if (primary) dl->AddRect(rc.Min + ImVec2(5 * S, 5 * S), rc.Max - ImVec2(5 * S, 5 * S), C_ACCENT, 0, 0, 2 * S);
        dl->AddText(fBold, fBold->FontSize, p + ImVec2(18 * S, 16 * S), C_TEXT, title);
        dl->AddText(fSans, fSans->FontSize * 0.92f, p + ImVec2(18 * S, 42 * S), C_DIM, sub);
        return r;
    };
    if (bigButton("##imp", "Importer un fichier XSY…", "Ctrl+O · ouvre l'éditeur avec toutes les variables", true)) guardThen(Pending::Open);
    ImGui::SameLine(0, 14 * S);
    if (bigButton("##paste", "Coller depuis le presse-papier", "Texte XSY copié, ou tableau Excel / Bloc-notes", false)) guardThen(Pending::PasteXsyHome);
    ImGui::SameLine(0, 14 * S);
    if (bigButton("##new", "Nouveau fichier vide", "Ctrl+N · partir d'une grille vierge", false)) guardThen(Pending::New);
    ImGui::Dummy(ImVec2(0, 10 * S));
    {
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImRect dz(p, p + ImVec2(W, 64 * S));
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(dz.Min, dz.Max, rgb(0xccced1));
        for (float x = dz.Min.x; x < dz.Max.x; x += 10 * S) {
            dl->AddLine(ImVec2(x, dz.Min.y), ImVec2(std::min(x + 5 * S, dz.Max.x), dz.Min.y), C_MID, 2 * S);
            dl->AddLine(ImVec2(x, dz.Max.y), ImVec2(std::min(x + 5 * S, dz.Max.x), dz.Max.y), C_MID, 2 * S);
        }
        for (float y = dz.Min.y; y < dz.Max.y; y += 10 * S) {
            dl->AddLine(ImVec2(dz.Min.x, y), ImVec2(dz.Min.x, std::min(y + 5 * S, dz.Max.y)), C_MID, 2 * S);
            dl->AddLine(ImVec2(dz.Max.x, y), ImVec2(dz.Max.x, std::min(y + 5 * S, dz.Max.y)), C_MID, 2 * S);
        }
        const char* t = "Ou glissez un fichier .XSY dans cette fenêtre";
        ImVec2 ts = fMono->CalcTextSizeA(fMono->FontSize, FLT_MAX, 0, t);
        dl->AddText(fMono, fMono->FontSize, ImVec2(dz.GetCenter().x - ts.x / 2, dz.GetCenter().y - ts.y / 2), C_DIM, t);
        ImGui::Dummy(ImVec2(W, 64 * S));
    }
    ImGui::Dummy(ImVec2(0, 8 * S));
    sectionTitle("FICHIERS RÉCENTS");
    if (st.recent.empty()) textDim("Aucun fichier ouvert récemment.");
    else if (ImGui::BeginTable("##recent", 2, ImGuiTableFlags_BordersOuter | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg, ImVec2(W, 0))) {
        ImGui::TableSetupColumn("Fichier", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Dossier", ImGuiTableColumnFlags_WidthStretch, 2.4f);
        ImGui::TableHeadersRow();
        for (size_t i = 0; i < st.recent.size(); ++i) {
            ImGui::TableNextRow(0, 24 * S);
            ImGui::TableSetColumnIndex(0);
            ImGui::PushID((int)i);
            std::string fn = plat::fileName(st.recent[i]);
            if (ImGui::Selectable(fn.c_str(), false, ImGuiSelectableFlags_SpanAllColumns)) guardThen(Pending::OpenRecent, st.recent[i]);
            ImGui::PopID();
            ImGui::TableSetColumnIndex(1);
            ImGui::PushFont(fMono);
            ImGui::TextUnformatted(st.recent[i].substr(0, st.recent[i].size() - fn.size()).c_str());
            ImGui::PopFont();
        }
        ImGui::EndTable();
    }
    ImGui::Dummy(ImVec2(0, 10 * S));
    textDim("Compatible avec les exports Control Expert (« Fichier source variables », DTD 41). Les DDT, les DFB et leur code ST sont recopiés tels quels à l'export. Aide : F1.");
    ImGui::EndGroup();
    ImGui::End();
}

// ------------------------------------------------------------------ grille

void drawTriangle(ImDrawList* dl, ImVec2 c, float sz, bool down, ImU32 col) {
    if (down) dl->AddTriangleFilled(c + ImVec2(-sz, -sz * 0.5f), c + ImVec2(sz, -sz * 0.5f), c + ImVec2(0, sz * 0.6f), col);
    else dl->AddTriangleFilled(c + ImVec2(-sz * 0.5f, -sz), c + ImVec2(-sz * 0.5f, sz), c + ImVec2(sz * 0.6f, 0), col);
}

void drawCell(int r, int vi, int colId, const Row& row) {
    Sheet& sh = st.sheet;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    float h = st.rowH;
    ImRect rc(p, p + ImVec2(w, h));
    const Column* col = sh.column(colId);
    bool editing = st.editing && r == st.cur.row && vi == st.cur.col;
    bool editable = sh.editable(row.key, colId);
    const Issue* iss = sh.issue(row.key, colId);
    bool sel = inSel(r, vi);

    ImU32 bg = editable ? C_FIELD : C_LOCKED;
    ImU32 fg = editable ? C_TEXT : C_DIM;
    bool inherited = col && col->kind == ColKind::Comment && sh.inheritedComment(row.key);   // texte venant du type
    if (inherited) fg = C_DIM;
    if (!sel && st.showFind && st.findOpt.selectionOnly && sh.inScope(row.key, colId, st.findOpt)) bg = C_TIP;   // portée de la recherche
    if (sel) bg = C_SEL;
    if (iss) { bg = iss->sev == Severity::Error ? C_RED : C_AMBER; fg = iss->sev == Severity::Error ? C_REDTEXT : C_TEXT; }
    dl->AddRectFilled(rc.Min, rc.Max, bg);

    if (editing) {
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4 * S, (h - ImGui::GetFontSize()) * 0.5f - 1));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0);
        ImGui::SetNextItemWidth(w);
        if (st.editFocus) { ImGui::SetKeyboardFocusHere(); st.editFocus = false; }
        // Tant que le champ n'est pas encore actif (activation à l'image suivante),
        // les caractères tapés sont ajoutés au tampon pour ne rien perdre.
        if (ImGui::GetActiveID() != ImGui::GetID("##edit") && ImGui::GetIO().InputQueueCharacters.Size > 0) {
            ImGuiIO& io = ImGui::GetIO();
            size_t len = std::strlen(st.editBuf);
            for (ImWchar c : io.InputQueueCharacters) {
                if (c < 32) continue;
                char b[5] = {0};
                ImTextCharToUtf8(b, c); size_t n = std::strlen(b);
                if (len + n < sizeof st.editBuf - 1) { std::memcpy(st.editBuf + len, b, n); len += n; }
            }
            st.editBuf[len] = 0;
            io.InputQueueCharacters.resize(0);
            st.editCaretEnd = true;
        }
        bool enter = ImGui::InputText("##edit", st.editBuf, sizeof st.editBuf, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackAlways, editCallback);
        bool esc = ImGui::IsKeyPressed(ImGuiKey_Escape);
        bool tab = ImGui::IsKeyPressed(ImGuiKey_Tab);
        if (enter) commitEdit(1, 0);
        else if (ImGui::IsItemDeactivated()) {
            if (esc) { st.editing = false; st.editEndFrame = ImGui::GetFrameCount(); }
            else commitEdit(0, tab ? (ImGui::GetIO().KeyShift ? -1 : 1) : 0);
        }
        ImGui::PopStyleVar(2);
        dl->AddRect(rc.Min, rc.Max, C_ACCENT, 0, 0, 2 * S);
        return;
    }

    ImGui::PushID(vi);
    ImGui::InvisibleButton("##c", ImVec2(std::max(1.0f, w), h), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    ImGui::PopID();
    if (hovered) { st.hoverRow = r; st.hoverCol = vi; }

    float indent = 0;
    if (col && col->kind == ColKind::Name) {
        indent = 6 * S + row.depth * 16 * S;
        float tx = rc.Min.x + indent;
        if (row.container) {
            ImRect tri(ImVec2(tx, rc.Min.y), ImVec2(tx + 14 * S, rc.Max.y));
            drawTriangle(dl, tri.GetCenter(), 4.0f * S, row.expanded, iss && iss->sev == Severity::Error ? C_WHITE : C_DARK);
            if (hovered && ImGui::IsMouseClicked(0) && tri.Contains(ImGui::GetIO().MousePos)) {
                RowKey k = row.key;
                int keepCol = vi;
                st.sheet.toggle(r);
                int nr = st.sheet.rowOf(k);
                st.anchor = st.cur = {nr < 0 ? r : nr, keepCol};
                st.dragSel = false;
                return;
            }
        }
        indent += 16 * S;
    } else indent = 5 * S;

    // interactions
    ImGuiIO& io = ImGui::GetIO();
    if (hovered && !st.filling && !(st.fillHandleVisible && st.fillHandle.Contains(io.MousePos))) {
        if (ImGui::IsMouseDoubleClicked(0)) { selectCell(r, vi, false); startEdit(sh.raw(row.key, colId), true); }
        else if (ImGui::IsMouseClicked(0)) {
            if (st.editing) commitEdit(0, 0);
            selectCell(r, vi, io.KeyShift);
            st.dragSel = true;
        } else if (ImGui::IsMouseClicked(1)) {
            if (!inSel(r, vi)) selectCell(r, vi, false);
            st.openCtx = true;   // ouvert au niveau du tableau (même pile d'identifiants que BeginPopup)
        }
    }

    // texte
    std::string text = sh.value(row.key, colId);
    if (col && col->kind == ColKind::Name && !row.section.empty()) text += "   (" + row.section + ")";
    bool mono = col && (col->kind == ColKind::Address || col->kind == ColKind::Init || col->kind == ColKind::Type || col->kind == ColKind::Attr);
    ImFont* f = mono ? fMono : (col && col->kind == ColKind::Name && row.depth == 0 ? fBold : fSans);
    dl->PushClipRect(rc.Min, rc.Max, true);
    float ty = rc.Min.y + (h - f->FontSize) * 0.5f;
    dl->AddText(f, f->FontSize, ImVec2(rc.Min.x + indent, ty), fg, text.c_str());
    if (sh.isFormula(row.key, colId))
        dl->AddTriangleFilled(rc.Min, rc.Min + ImVec2(7 * S, 0), rc.Min + ImVec2(0, 7 * S), C_ACCENT);
    dl->PopClipRect();
    if (hovered && iss) ImGui::SetTooltip("%s", iss->message.c_str());
    else if (hovered && inherited && !text.empty()) ImGui::SetTooltip("Commentaire du type (grisé). Tapez un texte pour donner un commentaire propre à cet élément ; effacez-le pour revenir à celui du type.\n\n%s", text.c_str());
    else if (hovered && col && col->kind == ColKind::Comment && ImGui::CalcTextSize(text.c_str()).x > w - 8) ImGui::SetTooltip("%s", text.c_str());

    // curseur et sélection
    if (r == st.cur.row && vi == st.cur.col) dl->AddRect(rc.Min, rc.Max, C_ACCENT, 0, 0, 2 * S);
    if (inSel(r, vi)) {
        // partie visible de la cellule (la colonne peut être coupée par le défilement horizontal)
        ImVec2 cmin = dl->GetClipRectMin(), cmax = dl->GetClipRectMax();
        ImRect vis(ImMax(rc.Min, cmin), ImMin(rc.Max, cmax));
        if (vis.Min.x < vis.Max.x && vis.Min.y < vis.Max.y) {
            if (!st.selVisValid) { st.selVis = vis; st.selVisValid = true; }
            else st.selVis.Add(vis);
            if (r == selR1() && (!st.handleValid || vis.Max.x > st.handleAt.x)) {
                st.handleAt = vis.Max;
                st.handleValid = true;
                st.selBottomY = rc.Max.y;
            }
        }
    }
    if (r == selR1() && vi == selC0()) st.selLeftX = rc.Min.x;
    if (r == selR1() && vi == selC1()) st.selRightX = rc.Max.x;
}

void gridKeyboard() {
    Sheet& sh = st.sheet;
    ImGuiIO& io = ImGui::GetIO();
    if (st.editing || sh.rows.empty()) return;
    if (st.editEndFrame == ImGui::GetFrameCount()) return;
    if (ImGui::IsAnyItemActive() || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)) return;
    bool ctrl = io.KeyCtrl, shift = io.KeyShift, alt = io.KeyAlt;
    auto pressed = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, true); };
    int page = 20;
    auto move = [&](int dr, int dc) { selectCell(st.cur.row + dr, st.cur.col + dc, shift); };
    if (ctrl && pressed(ImGuiKey_RightArrow)) { cmdToggle(true); return; }
    if (ctrl && pressed(ImGuiKey_LeftArrow)) { cmdToggle(false); return; }
    if (pressed(ImGuiKey_UpArrow)) move(-1, 0);
    if (pressed(ImGuiKey_DownArrow)) move(1, 0);
    if (pressed(ImGuiKey_LeftArrow)) move(0, -1);
    if (pressed(ImGuiKey_RightArrow)) move(0, 1);
    if (pressed(ImGuiKey_PageUp)) move(-page, 0);
    if (pressed(ImGuiKey_PageDown)) move(page, 0);
    if (pressed(ImGuiKey_Home)) selectCell(ctrl ? 0 : st.cur.row, 0, shift);
    if (pressed(ImGuiKey_End)) selectCell(ctrl ? (int)sh.rows.size() - 1 : st.cur.row, (int)st.vis.size() - 1, shift);
    if (pressed(ImGuiKey_Tab)) move(0, shift ? -1 : 1);
    if (pressed(ImGuiKey_Enter) || pressed(ImGuiKey_KeypadEnter) || pressed(ImGuiKey_F2)) {
        const Row* r = curRow();
        if (r) startEdit(sh.raw(r->key, curColId()), true);
        return;
    }
    if (pressed(ImGuiKey_Delete)) { cmdClear(); return; }
    if (ctrl && !alt) {
        if (pressed(ImGuiKey_C)) { if (shift) copyXsy(); else cmdCopy(); }
        if (pressed(ImGuiKey_X)) cmdCut();
        if (pressed(ImGuiKey_V)) cmdPaste(shift);
        if (pressed(ImGuiKey_D)) { if (shift) openDupDialog(); else cmdDuplicate(); }
        if (pressed(ImGuiKey_B)) cmdFillDown();
        if (pressed(ImGuiKey_A)) { st.anchor = {0, 0}; st.cur = {(int)sh.rows.size() - 1, (int)st.vis.size() - 1}; }
        if (pressed(ImGuiKey_Equal) || pressed(ImGuiKey_KeypadAdd)) cmdInsertRow(true);
        if (pressed(ImGuiKey_Minus) || pressed(ImGuiKey_KeypadSubtract)) cmdDeleteRows();
        return;
    }
    if (ctrl && alt && pressed(ImGuiKey_V)) { cmdPasteMapped(); return; }
    // frappe directe : commence l'édition
    if (!ctrl && !alt && io.InputQueueCharacters.Size > 0) {
        std::string s;
        for (ImWchar c : io.InputQueueCharacters) {
            if (c < 32) continue;
            char buf[5] = {0};
            ImTextCharToUtf8(buf, c);
            s += buf;
        }
        io.InputQueueCharacters.resize(0);
        if (!s.empty()) startEdit(s, true);
    }
}

void editorToolbar(bool full = true) {
    if (full) {
        if (btn("Ouvrir…")) guardThen(Pending::Open);
        ImGui::SameLine();
        if (btn("Exporter XSY…", true)) chooseAndExport();
        ImGui::SameLine();
        if (btn("Copier le XSY")) copyXsy();
        ImGui::SameLine(0, 16 * S);
    }
    if (btn("Annuler", false, ImVec2(0, 0), st.sheet.canUndo())) cmdUndo();
    if (ImGui::IsItemHovered() && st.sheet.canUndo()) ImGui::SetTooltip("Ctrl+Z : %s", st.sheet.undoLabel().c_str());
    ImGui::SameLine();
    if (btn("Rétablir", false, ImVec2(0, 0), st.sheet.canRedo())) cmdRedo();
    ImGui::SameLine(0, 16 * S);
    if (btn("Insérer ligne")) cmdInsertRow(false);
    ImGui::SameLine();
    if (btn("Insérer colonne")) { st.sheet.addWorkColumn(); toast("Colonne de travail ajoutée (non exportée)."); }
    ImGui::SameLine();
    if (btn("Dupliquer")) cmdDuplicate();
    ImGui::SameLine();
    if (btn("Dupliquer × N…")) openDupDialog();
    ImGui::SameLine();
    if (btn("Taille du tableau…")) openSizeDialog();
    ImGui::SameLine(0, 16 * S);
    if (btn("Déplier")) st.sheet.expandAll(true);
    ImGui::SameLine();
    if (btn("Replier")) st.sheet.expandAll(false);
    ImGui::SameLine(0, 16 * S);
    if (btn("Rechercher (Ctrl+F)")) openFind(false);
    ImGui::SameLine();
    if (btn("Remplacer (Ctrl+H)")) openFind(true);
    ImGui::SameLine(0, 16 * S);
    if (btn("Carte mémoire")) st.showMap = !st.showMap;
}

void formulaBar() {
    const Row* r = curRow();
    std::string ref = r ? (selR0() != selR1() || selC0() != selC1()
                               ? columnLetters(st.vis[selC0()]) + std::to_string(selR0() + 1) + ":" + columnLetters(st.vis[selC1()]) + std::to_string(selR1() + 1)
                               : cellName(st.cur.row, curColId()))
                        : "";
    ImGui::PushFont(fMono);
    ImGui::SetNextItemWidth(110 * S);
    char refBuf[64];
    std::snprintf(refBuf, sizeof refBuf, "%s", ref.c_str());
    ImGui::InputText("##ref", refBuf, sizeof refBuf, ImGuiInputTextFlags_ReadOnly);
    ImGui::PopFont();
    ImGui::SameLine();
    ImGui::PushFont(fBold);
    ImGui::TextUnformatted("fx");
    ImGui::PopFont();
    ImGui::SameLine();
    std::string key = r ? r->key.str() + "#" + std::to_string(curColId()) + "#" + std::to_string(st.sheet.canUndo()) + st.sheet.raw(r->key, curColId()) : "";
    bool barActive = ImGui::GetActiveID() == ImGui::GetID("##formula");
    if (st.editing) {   // reflète la saisie en cours dans la cellule
        std::snprintf(st.formulaBuf, sizeof st.formulaBuf, "%s", st.editBuf);
        st.formulaFor.clear();
    } else if (key != st.formulaFor && !barActive) {
        st.formulaFor = key;
        std::snprintf(st.formulaBuf, sizeof st.formulaBuf, "%s", r ? st.sheet.raw(r->key, curColId()).c_str() : "");
    }
    bool editable = r && st.sheet.editable(r->key, curColId());
    ImGui::PushFont(fMono);
    ImGui::SetNextItemWidth(-1);
    ImGuiInputTextFlags fl = ImGuiInputTextFlags_EnterReturnsTrue | (editable && !st.editing ? 0 : ImGuiInputTextFlags_ReadOnly);
    if (ImGui::InputText("##formula", st.formulaBuf, sizeof st.formulaBuf, fl) && editable) {
        std::snprintf(st.editBuf, sizeof st.editBuf, "%s", st.formulaBuf);
        st.editing = true;
        commitEdit(0, 0);
        st.formulaFor.clear();
    }
    ImGui::PopFont();
}

void leftPanel() {
    Sheet& sh = st.sheet;
    sectionTitle("FILTRES");
    struct F { Filter f; const char* name; int n; };
    int ne = 0;
    {
        std::set<uint64_t> ev;
        for (auto& i : sh.issues) ev.insert(i.row.var);
        ne = (int)ev.size();
    }
    F fs[] = {{Filter::All, "Toutes", (int)sh.doc.vars.size()}, {Filter::Arrays, "Tableaux", sh.countArrays()}, {Filter::DdtInstances, "Instances DDT", sh.countDdt()},
              {Filter::DfbInstances, "Instances DFB", sh.countDfb()}, {Filter::Addressed, "Adressées", sh.countAddressed()}, {Filter::Errors, "À vérifier", ne}};
    ImGui::PushFont(fMono);
    for (auto& f : fs) {
        char lbl[96];
        std::snprintf(lbl, sizeof lbl, "%-14s %5d", f.name, f.n);
        bool selected = sh.filter == f.f;
        if (selected) ImGui::PushStyleColor(ImGuiCol_Text, v4(C_WHITE));
        if (ImGui::Selectable(lbl, selected)) { sh.filter = f.f; sh.rebuildRows(); clampSel(); }
        if (selected) ImGui::PopStyleColor();
    }
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0, 4 * S));
    ImGui::SetNextItemWidth(-1);
    if (ImGui::InputTextWithHint("##quick", "Filtrer la liste…", st.quickBuf, sizeof st.quickBuf)) {
        sh.quickFilter = st.quickBuf;
        sh.rebuildRows();
        clampSel();
    }
    ImGui::Dummy(ImVec2(0, 6 * S));
    sectionTitle("TYPES DU FICHIER");
    ImGui::BeginChild("##types", ImVec2(0, 0), ImGuiChildFlags_Borders);
    ImGui::PushFont(fMono);
    if (ImGui::TreeNodeEx("DDT", ImGuiTreeNodeFlags_DefaultOpen, "DDT (%d)", (int)sh.doc.ddts.size())) {
        for (auto& [k, d] : sh.doc.ddts) {
            ImGui::BulletText("%s", d.name.c_str());
            if (ImGui::IsItemHovered()) {
                std::string tip;
                for (auto& f : d.fields) tip += f.name + " : " + f.type + "\n";
                ImGui::SetTooltip("%s", tip.c_str());
            }
        }
        ImGui::TreePop();
    }
    if (ImGui::TreeNodeEx("DFB", ImGuiTreeNodeFlags_DefaultOpen, "DFB (%d)", (int)sh.doc.dfbs.size())) {
        for (auto& [k, d] : sh.doc.dfbs) {
            ImGui::BulletText("%s", d.name.c_str());
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%d entrées · %d sorties · %d publiques", (int)d.inputs.size(), (int)d.outputs.size(), (int)d.publics.size());
        }
        ImGui::TreePop();
    }
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0, 6 * S));
    textDim("Clic droit sur un en-tête de colonne pour l'afficher ou la masquer.");
    ImGui::EndChild();
}

void statusBar() {
    Sheet& sh = st.sheet;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    auto cellBox = [&](const std::string& t, ImU32 bg, ImU32 fg) {
        ImVec2 sz = ImGui::CalcTextSize(t.c_str());
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImRect r(p, p + ImVec2(sz.x + 16 * S, ImGui::GetFontSize() + 6 * S));
        if (bg) dl->AddRectFilled(r.Min, r.Max, bg);
        else sunken(r);
        dl->AddText(p + ImVec2(8 * S, 3 * S), fg, t.c_str());
        ImGui::Dummy(r.GetSize());
        ImGui::SameLine(0, 4 * S);
    };
    ImGui::PushFont(fMono);
    cellBox(std::to_string(sh.doc.vars.size()) + " variables · " + std::to_string(sh.doc.ddts.size()) + " DDT · " + std::to_string(sh.doc.dfbs.size()) + " DFB · " +
                std::to_string(sh.rows.size()) + " lignes affichées", 0, C_TEXT);
    if (int nf = sh.activeColumnFilters()) {
        int shown = 0, total = 0;
        for (auto& v : sh.doc.vars) if (v.type != "#ELEMENT") { ++total; if (sh.passesFilter(v)) ++shown; }
        std::string names;
        for (auto& [cid, f] : sh.colFilters)
            if (f.active()) if (const Column* c = sh.column(cid)) names += (names.empty() ? "" : ", ") + c->title;
        cellBox("Filtres : " + names + " · " + std::to_string(shown) + " / " + std::to_string(total) + " variables", C_TIP, C_TEXT);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%d colonne%s filtrée%s (soulignées en bleu dans l'en-tête).", nf, nf > 1 ? "s" : "", nf > 1 ? "s" : "");
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8 * S, 3 * S));
        if (btn("Effacer les filtres")) clearAllFilters();
        ImGui::PopStyleVar();
        ImGui::SameLine(0, 4 * S);
    }
    int n = (selR1() - selR0() + 1) * (selC1() - selC0() + 1);
    cellBox("Sélection : " + std::to_string(n) + " cellule" + (n > 1 ? "s" : ""), 0, C_TEXT);
    int ne = sh.errorCount(), nw = sh.warningCount();
    if (ne) cellBox(std::to_string(ne) + " ERREUR" + (ne > 1 ? "S" : ""), C_RED, C_WHITE);
    if (nw) cellBox(std::to_string(nw) + " avertissement" + (nw > 1 ? "s" : ""), C_AMBER, C_TEXT);
    if (!ne && !nw) cellBox("Aucune erreur", 0, C_TEXT);
    if (!st.msg.empty() && ImGui::GetTime() - st.msgTime < 8) cellBox(st.msg, st.msgError ? C_RED : C_TIP, st.msgError ? C_WHITE : C_TEXT);
    std::string right = sh.modified ? "Modifié · non exporté" : "Enregistré";
    float rw = ImGui::CalcTextSize(right.c_str()).x + 16 * S;
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowContentRegionMax().x - rw));
    cellBox(right, 0, C_TEXT);
    ImGui::PopFont();
}

void grid() {
    Sheet& sh = st.sheet;
    ImGuiIO& io = ImGui::GetIO();
    st.vis.clear();
    for (auto& c : sh.columns) if (c.visible) st.vis.push_back(c.id);
    if (st.vis.empty()) { sh.columns[0].visible = true; st.vis.push_back(sh.columns[0].id); }
    clampSel();
    st.hoverRow = -1;
    st.selVisValid = st.handleValid = false;
    st.rowH = std::floor(22 * S);

    // début de l'étirement (poignée vue à l'image précédente)
    static ImRect lastHandle;
    static bool lastHandleVisible = false;
    if (!st.filling && lastHandleVisible && st.gridHovered && lastHandle.Contains(io.MousePos) && ImGui::IsMouseClicked(0) && !st.editing) {
        st.filling = true;
        st.fillTarget = selR1();
    }

    int ncol = 1 + (int)sh.columns.size();
    ImGuiTableFlags flags = ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV |
                            ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_BordersOuter | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoPadInnerX | ImGuiTableFlags_NoPadOuterX;
    std::string tid = "##grid" + std::to_string(sh.columns.size());
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(0, 0));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, v4(C_FIELD));
    if (ImGui::BeginTable(tid.c_str(), ncol, flags, ImGui::GetContentRegionAvail())) {
        ImGui::TableSetupScrollFreeze(1, 1);
        ImGui::TableSetupColumn("##n", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize | ImGuiTableColumnFlags_NoHide, 52 * S);
        for (auto& c : sh.columns) {
            std::string lbl = columnLetters(c.id) + " · " + c.title + "##" + std::to_string(c.id);
            ImGui::TableSetupColumn(lbl.c_str(), ImGuiTableColumnFlags_WidthFixed, c.width * S);
        }
        for (size_t i = 0; i < sh.columns.size(); ++i) ImGui::TableSetColumnEnabled((int)i + 1, sh.columns[i].visible);
        // en-tête
        ImGui::TableNextRow(ImGuiTableRowFlags_Headers, st.rowH + 2 * S);
        ImGui::TableSetColumnIndex(0);
        ImGui::TableHeader("");
        for (size_t i = 0; i < sh.columns.size(); ++i) {
            if (!sh.columns[i].visible || !ImGui::TableSetColumnIndex((int)i + 1)) continue;
            ImGui::PushFont(fBold);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6 * S, 4 * S));
            ImGui::PushStyleColor(ImGuiCol_HeaderHovered, v4(C_SEL));   // texte noir lisible au survol
            ImGui::PushStyleColor(ImGuiCol_HeaderActive, v4(C_SEL));
            ImGui::TableHeader(ImGui::TableGetColumnName((int)i + 1));
            ImGui::PopStyleColor(2);
            ImGui::PopStyleVar();
            ImGui::PopFont();
            ImRect hr(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
            bevel(hr, true);
            // bouton de tri (triangles dessinés) à droite de l'en-tête
            int cid = sh.columns[i].id;
            ImRect sr(ImVec2(hr.Max.x - 18 * S, hr.Min.y), hr.Max);
            bool hoverHdr = ImGui::IsItemHovered();
            bool hoverSort = hoverHdr && sr.Contains(ImGui::GetMousePos());
            bool sorted = st.sortCol == cid && st.sortRev == sh.revision;
            ImRect fr(ImVec2(hr.Max.x - 36 * S, hr.Min.y), ImVec2(hr.Max.x - 18 * S, hr.Max.y));
            bool hoverFilt = hoverHdr && fr.Contains(ImGui::GetMousePos());
            auto fit = sh.colFilters.find(cid);
            bool filtered = fit != sh.colFilters.end() && fit->second.active();
            {
                ImDrawList* hdl = ImGui::GetWindowDrawList();
                if (filtered) hdl->AddRectFilled(ImVec2(hr.Min.x + 1, hr.Max.y - 3 * S), ImVec2(hr.Max.x - 1, hr.Max.y - 1), C_ACCENT);
                if (hoverFilt) hdl->AddRectFilled(fr.Min + ImVec2(1, 2), fr.Max - ImVec2(1, 2), C_SEL);
                if (filtered || hoverHdr) {
                    ImU32 col = filtered || hoverFilt ? C_ACCENT : C_MID;
                    ImVec2 c((fr.Min.x + fr.Max.x) * 0.5f, (fr.Min.y + fr.Max.y) * 0.5f);
                    float w = 5 * S;
                    hdl->AddTriangleFilled(c + ImVec2(-w, -w * 0.8f), c + ImVec2(w, -w * 0.8f), c + ImVec2(0, w * 0.35f), col);
                    hdl->AddRectFilled(c + ImVec2(-1.2f * S, 0), c + ImVec2(1.2f * S, w * 0.95f), col);
                }
            }
            if (hoverFilt) ImGui::SetTooltip(filtered ? "Filtre actif sur cette colonne — clic : modifier" : "Filtrer les variables selon cette colonne");
            {
                ImDrawList* hdl = ImGui::GetWindowDrawList();
                ImVec2 c((sr.Min.x + sr.Max.x) * 0.5f, (sr.Min.y + sr.Max.y) * 0.5f);
                float w = 4 * S;
                if (hoverSort) hdl->AddRectFilled(sr.Min + ImVec2(1, 2), sr.Max - ImVec2(2, 2), C_SEL);
                if (sorted) {
                    if (st.sortAsc) hdl->AddTriangleFilled(c + ImVec2(-w, w * 0.6f), c + ImVec2(w, w * 0.6f), c + ImVec2(0, -w * 0.9f), C_ACCENT);
                    else hdl->AddTriangleFilled(c + ImVec2(-w, -w * 0.6f), c + ImVec2(w, -w * 0.6f), c + ImVec2(0, w * 0.9f), C_ACCENT);
                } else if (hoverHdr) {
                    ImU32 col = hoverSort ? C_ACCENT : C_MID;
                    hdl->AddTriangleFilled(c + ImVec2(-w * 0.8f, -1.5f * S), c + ImVec2(w * 0.8f, -1.5f * S), c + ImVec2(0, -w * 1.4f), col);
                    hdl->AddTriangleFilled(c + ImVec2(-w * 0.8f, 1.5f * S), c + ImVec2(w * 0.8f, 1.5f * S), c + ImVec2(0, w * 1.4f), col);
                }
            }
            if (hoverSort) ImGui::SetTooltip(sorted ? (st.sortAsc ? "Trié croissant — clic : décroissant" : "Trié décroissant — clic : croissant")
                                                    : "Trier les variables selon cette colonne (clic droit : plus d'options)");
            if (ImGui::IsItemClicked(1)) { st.headerCol = cid; ImGui::OpenPopup("##header"); }
            if (ImGui::IsItemClicked(0) && hoverFilt) openColumnFilter(cid);
            else if (ImGui::IsItemClicked(0) && hoverSort) sortByColumn(cid, sorted ? !st.sortAsc : true);
            else if (ImGui::IsItemClicked(0) && !sh.rows.empty()) {   // sélectionne la colonne
                int vi = (int)(std::find(st.vis.begin(), st.vis.end(), sh.columns[i].id) - st.vis.begin());
                st.anchor = {0, vi};
                st.cur = {(int)sh.rows.size() - 1, vi};
            }
        }
        headerMenu();
        if (openFilterLater >= 0) { openColumnFilter(openFilterLater); openFilterLater = -1; }
        columnFilterPopup();
        // colonne courante hors de la vue (déplacement au clavier) : défilement horizontal minimal
        if (st.scrollCol && st.cur.col >= 0 && st.cur.col < (int)st.vis.size()) {
            ImGuiTable* t = ImGui::GetCurrentTable();
            int ci = sh.columnIndex(st.vis[st.cur.col]) + 1;
            if (ci > 0 && ci < t->ColumnsCount) {
                float left = t->Columns[0].MaxX, right = t->InnerClipRect.Max.x;
                const ImGuiTableColumn& col = t->Columns[ci];
                if (col.MinX < left) ImGui::SetScrollX(ImGui::GetScrollX() - (left - col.MinX));
                else if (col.MaxX > right) ImGui::SetScrollX(ImGui::GetScrollX() + std::min(col.MaxX - right, col.MinX - left));
            }
            st.scrollCol = false;
        }
        // lignes
        ImGuiListClipper clip;
        clip.Begin((int)sh.rows.size(), st.rowH);
        if (st.scrollToRow >= 0 && st.scrollToRow < (int)sh.rows.size()) clip.IncludeItemByIndex(st.scrollToRow);
        while (clip.Step()) {
            for (int r = clip.DisplayStart; r < clip.DisplayEnd; ++r) {
                const Row row = sh.rows[r];
                ImGui::TableNextRow(0, st.rowH);
                ImGui::PushID(r);
                ImGui::TableSetColumnIndex(0);
                {
                    ImVec2 p = ImGui::GetCursorScreenPos();
                    ImRect rc(p, p + ImVec2(ImGui::GetContentRegionAvail().x, st.rowH));
                    ImGui::GetWindowDrawList()->AddRectFilled(rc.Min, rc.Max, (r >= selR0() && r <= selR1()) ? rgb(0xa9b6c4) : C_PANEL);
                    std::string num = std::to_string(r + 1);
                    float tw = fMono->CalcTextSizeA(fMono->FontSize, FLT_MAX, 0, num.c_str()).x;
                    ImGui::GetWindowDrawList()->AddText(fMono, fMono->FontSize, ImVec2(rc.Max.x - tw - 6 * S, rc.Min.y + (st.rowH - fMono->FontSize) * 0.5f), C_DIM, num.c_str());
                    ImGui::InvisibleButton("##rn", rc.GetSize());
                    if (ImGui::IsItemClicked(0)) { st.anchor = {io.KeyShift ? st.anchor.row : r, 0}; st.cur = {r, (int)st.vis.size() - 1}; st.dragSel = false; }
                    if (ImGui::IsItemHovered()) st.hoverRow = r;
                    if (r == st.scrollToRow) {
                        float top = ImGui::GetWindowPos().y + st.rowH + 2 * S;   // sous l'en-tête figé
                        float bottom = ImGui::GetWindowPos().y + ImGui::GetWindowHeight() - ImGui::GetStyle().ScrollbarSize;
                        if (st.scrollCenter) ImGui::SetScrollHereY(0.35f);
                        else if (p.y < top) ImGui::SetScrollY(ImGui::GetScrollY() - (top - p.y));
                        else if (p.y + st.rowH > bottom) ImGui::SetScrollY(ImGui::GetScrollY() + (p.y + st.rowH - bottom));
                        st.scrollToRow = -1;
                        st.scrollCenter = false;
                    }
                }
                for (int vi = 0; vi < (int)st.vis.size(); ++vi) {
                    int ci = sh.columnIndex(st.vis[vi]);
                    if (!ImGui::TableSetColumnIndex(ci + 1)) continue;
                    drawCell(r, vi, st.vis[vi], row);
                    if (r >= (int)sh.rows.size()) break;   // une action a modifié les lignes
                }
                ImGui::PopID();
                if (r >= (int)sh.rows.size()) break;
            }
        }
        // menu contextuel des cellules
        if (st.openCtx) { ImGui::OpenPopup("##ctx"); st.openCtx = false; }
        if (ImGui::BeginPopup("##ctx")) { contextMenuItems(); ImGui::EndPopup(); }
        // défilement automatique pendant un glissement
        if ((st.dragSel || st.filling) && ImGui::IsMouseDown(0)) {
            float top = ImGui::GetWindowPos().y + st.rowH * 2, bottom = ImGui::GetWindowPos().y + ImGui::GetWindowHeight() - st.rowH;
            if (io.MousePos.y > bottom) ImGui::SetScrollY(ImGui::GetScrollY() + st.rowH);
            if (io.MousePos.y < top) ImGui::SetScrollY(std::max(0.0f, ImGui::GetScrollY() - st.rowH));
        }
        st.gridBottomY = ImGui::GetWindowPos().y + ImGui::GetWindowHeight();
        // contour de la plage sélectionnée + poignée d'étirement, limités à la zone visible
        ImRect inner = ImGui::GetCurrentTable()->InnerClipRect;
        ImDrawList* gridDL = ImGui::GetWindowDrawList();
        st.fillHandleVisible = st.handleValid;
        if (st.handleValid) {
            float hs = 7 * S;
            ImVec2 c(std::min(st.handleAt.x, inner.Max.x - hs * 0.5f - 1), std::min(st.handleAt.y, inner.Max.y - hs * 0.5f - 1));
            st.fillHandle = ImRect(c - ImVec2(hs * 0.5f + 1, hs * 0.5f + 1), c + ImVec2(hs * 0.5f, hs * 0.5f));
            st.fillHandleVisible = true;
        }
        ImGui::EndTable();
        // dessiné après la fusion des canaux du tableau pour couvrir toutes les colonnes
        if (st.selVisValid && (selR0() != selR1() || selC0() != selC1())) {
            gridDL->PushClipRect(inner.Min, inner.Max, false);
            gridDL->AddRect(st.selVis.Min, st.selVis.Max, C_ACCENT, 0, 0, 2 * S);
            gridDL->PopClipRect();
        }
        if (st.fillHandleVisible && !st.editing) {   // poignée : dans la grille, donc sous les fenêtres et menus
            gridDL->PushClipRect(inner.Min, inner.Max, false);
            gridDL->AddRectFilled(st.fillHandle.Min, st.fillHandle.Max, C_TEXT);
            gridDL->AddRect(st.fillHandle.Min - ImVec2(1, 1), st.fillHandle.Max + ImVec2(1, 1), C_WHITE);
            gridDL->PopClipRect();
        }
    }
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();

    // sélection à la souris
    if (st.dragSel) {
        if (!ImGui::IsMouseDown(0)) st.dragSel = false;
        else if (st.hoverRow >= 0 && st.hoverCol >= 0) { st.cur = {st.hoverRow, st.hoverCol}; }
    }

    // poignée d'étirement
    ImDrawList* fg = ImGui::GetForegroundDrawList();
    if (st.fillHandleVisible && !st.editing && st.hoverRow >= 0) {
        if (st.fillHandle.Contains(io.MousePos)) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
            if (!st.filling) ImGui::SetTooltip("Étirer : glisser vers le bas (Ctrl : copier sans incrémenter)");
        }
    }
    lastHandle = st.fillHandle;
    lastHandleVisible = st.fillHandleVisible;
    st.gridHovered = st.hoverRow >= 0;
    if (st.filling) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
        int count = std::max(0, (int)std::floor((io.MousePos.y - st.selBottomY) / st.rowH + 0.5f));
        st.fillTarget = selR1() + count;
        st.fillCopy = io.KeyCtrl;
        if (count > 0) {
            ImRect ghost(ImVec2(st.selLeftX, st.selBottomY), ImVec2(st.selRightX, st.selBottomY + count * st.rowH));
            for (float x = ghost.Min.x; x < ghost.Max.x; x += 8 * S) {
                fg->AddLine(ImVec2(x, ghost.Max.y), ImVec2(std::min(x + 4 * S, ghost.Max.x), ghost.Max.y), C_ACCENT, 2 * S);
            }
            for (float y = ghost.Min.y; y < ghost.Max.y; y += 8 * S) {
                fg->AddLine(ImVec2(ghost.Min.x, y), ImVec2(ghost.Min.x, std::min(y + 4 * S, ghost.Max.y)), C_ACCENT, 2 * S);
                fg->AddLine(ImVec2(ghost.Max.x, y), ImVec2(ghost.Max.x, std::min(y + 4 * S, ghost.Max.y)), C_ACCENT, 2 * S);
            }
            auto plan = sh.planFill(selR0(), selR1(), selColIds(), st.fillTarget, st.fillCopy);
            std::string tip = "Étirer ↓ " + plan.summary + (st.fillCopy ? "  (copie)" : "");
            ImVec2 tsz = fMono->CalcTextSizeA(fMono->FontSize, FLT_MAX, 0, tip.c_str());
            ImVec2 tp(st.selLeftX + 4 * S, ghost.Max.y + 6 * S);
            fg->AddRectFilled(tp, tp + tsz + ImVec2(12 * S, 8 * S), C_TIP);
            fg->AddRect(tp, tp + tsz + ImVec2(12 * S, 8 * S), C_DARK);
            fg->AddText(fMono, fMono->FontSize, tp + ImVec2(6 * S, 4 * S), C_TEXT, tip.c_str());
        }
        if (!ImGui::IsMouseDown(0)) {
            st.filling = false;
            if (count > 0) {
                auto ids = selColIds();
                int r0 = selR0(), r1 = selR1();
                auto plan = sh.planFill(r0, r1, ids, st.fillTarget, st.fillCopy);
                sh.applyFill(r0, r1, ids, st.fillTarget, st.fillCopy);
                afterChange();
                toast(plan.summary);
                st.cur.row = std::min((int)sh.rows.size() - 1, r1 + count);
            }
        }
    }
}

void editorScreen() {
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos + ImVec2(0, gTabH));
    ImGui::SetNextWindowSize(vp->WorkSize - ImVec2(0, gTabH));
    ImGui::Begin("##editor", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
    editorToolbar();
    formulaBar();
    float statusH = ImGui::GetFontSize() + 14 * S;
    float bodyH = ImGui::GetContentRegionAvail().y - statusH;
    ImGui::BeginChild("##left", ImVec2(230 * S, bodyH), ImGuiChildFlags_Borders);
    leftPanel();
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##gridhost", ImVec2(0, bodyH), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    grid();
    ImGui::EndChild();
    statusBar();
    if (!ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId) && ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows)) gridKeyboard();
    ImGui::End();
}

// ------------------------------------------------------------------ dialogues

bool beginModal(const char* name, bool& flag, float width, bool fitHeight = false) {
    if (flag) { ImGui::OpenPopup(name); flag = false; }
    if (fitHeight) {   // la hauteur suit le contenu (sections qui apparaissent), sans dépasser l'écran
        ImVec2 vp = ImGui::GetMainViewport()->Size;
        ImGui::SetNextWindowSizeConstraints(ImVec2(width * S, 0), ImVec2(width * S, vp.y * 0.94f));
        ImGui::SetNextWindowSize(ImVec2(width * S, 0), ImGuiCond_Always);
        // ancré en haut : il ne grandit que vers le bas, les champs ne bougent pas pendant la saisie
        ImGui::SetNextWindowPos(ImVec2(ImGui::GetMainViewport()->GetCenter().x, ImGui::GetMainViewport()->Pos.y + vp.y * 0.03f),
                                ImGuiCond_Appearing, ImVec2(0.5f, 0.0f));
    } else {
        ImGui::SetNextWindowSize(ImVec2(width * S, 0), ImGuiCond_Appearing);
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    }
    ImGui::PushStyleColor(ImGuiCol_Text, v4(C_WHITE));   // titre blanc sur bandeau marine
    bool open = ImGui::BeginPopupModal(name, nullptr, ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleColor();
    return open;
}

void labelCol(const char* l) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(l);
    ImGui::SameLine(190 * S);
}

void dialogs() {
    Sheet& sh = st.sheet;
    // ----- trier
    if (beginModal("Trier les variables", st.openSort, 620)) {
        std::vector<std::string> names;
        std::vector<int> ids;
        for (auto& c : sh.columns) { names.push_back(columnLetters(c.id) + " · " + c.title); ids.push_back(c.id); }
        names.push_back("Ordre d'import");
        ids.push_back(Sheet::SORT_IMPORT);
        const char* lv[] = {"Trier par", "puis par", "puis par"};
        for (int L = 0; L < 3; ++L) {
            auto& sl = st.sortLevels[L];
            ImGui::PushID(L);
            if (L > 0) { ImGui::Checkbox("##on", &sl.on); ImGui::SameLine(); }
            else { sl.on = true; ImGui::Dummy(ImVec2(ImGui::GetFrameHeight(), 0)); ImGui::SameLine(); }
            ImGui::BeginDisabled(!sl.on);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(lv[L]);
            ImGui::SameLine(140 * S);
            int ci = (int)(std::find(ids.begin(), ids.end(), sl.colId) - ids.begin());
            if (ci >= (int)ids.size()) ci = 0;
            ImGui::SetNextItemWidth(250 * S);
            if (ImGui::BeginCombo("##c", names[ci].c_str())) {
                for (size_t i = 0; i < names.size(); ++i) if (ImGui::Selectable(names[i].c_str(), (int)i == ci)) sl.colId = ids[i];
                ImGui::EndCombo();
            }
            ImGui::SameLine();
            if (ImGui::RadioButton("croissant", sl.asc)) sl.asc = true;
            ImGui::SameLine();
            if (ImGui::RadioButton("décroissant", !sl.asc)) sl.asc = false;
            ImGui::EndDisabled();
            ImGui::PopID();
        }
        int nsel = (int)selectedVarIds().size();
        ImGui::BeginDisabled(nsel < 2);
        ImGui::Checkbox(("Seulement les variables sélectionnées (" + std::to_string(nsel) + ") ; les autres restent en place").c_str(), &st.sortSelOnly);
        ImGui::EndDisabled();
        if (nsel < 2) st.sortSelOnly = false;
        textDim("Tri stable, ordre naturel (E2 avant E10), nombres comparés comme des nombres, cellules vides en dernier. "
                "Adresses : par zone puis par position réelle (%%MD4 entre %%MW3 et %%MW5). Les éléments restent sous leur variable. "
                "L'ordre change aussi dans le XSY exporté ; Ctrl+Z annule.");
        if (btn("Trier", true, ImVec2(110 * S, 0))) {
            std::vector<Sheet::SortKey> keys;
            for (auto& sl : st.sortLevels) if (sl.on) keys.push_back({sl.colId, sl.asc});
            doSort(keys, st.sortSelOnly);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (btn("Annuler", false, ImVec2(110 * S, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    // ----- dupliquer le groupe × N
    if (beginModal("Dupliquer le groupe × N", st.openDup, 1000, true)) {
        std::vector<const Variable*> g;
        for (auto id : st.grpIds) if (const Variable* v = sh.doc.find(id)) g.push_back(v);
        std::sort(g.begin(), g.end(), [&](const Variable* a, const Variable* b) { return sh.doc.indexOf(a->id) < sh.doc.indexOf(b->id); });
        if (g.empty()) { ImGui::CloseCurrentPopup(); ImGui::EndPopup(); }
        else {
            std::string names;
            for (size_t i = 0; i < g.size() && i < 6; ++i) names += (i ? ", " : "") + g[i]->name;
            if (g.size() > 6) names += ", …";
            ImGui::Text("Groupe : %d variable(s)", (int)g.size());
            ImGui::SameLine();
            ImGui::PushFont(fMono); ImGui::TextUnformatted(names.c_str()); ImGui::PopFont();
            labelCol("Nombre de copies");
            ImGui::SetNextItemWidth(120 * S);
            ImGui::InputInt("##cnt", &st.grpCopies);
            st.grpCopies = std::clamp(st.grpCopies, 1, 5000);
            ImGui::SameLine(0, 30 * S);
            if (ImGui::RadioButton("à la suite du groupe", !st.grpAtEnd)) st.grpAtEnd = false;
            ImGui::SameLine();
            if (ImGui::RadioButton("en fin de liste", st.grpAtEnd)) st.grpAtEnd = true;

            // découpage : chaque nombre du texte reçoit une règle
            auto partsEditor = [&](const char* id, const char* title, std::vector<RuleUI>& rules, std::function<std::string(const Variable&)> get, bool follow) {
                ImGui::PushID(id);
                // modèle : texte de la 1re ligne avec les nombres repérés ‹1›, ‹2›…
                std::string model;
                for (auto* v : g) { std::string t = get(*v); if (!splitNumbers(t).empty()) { model = t; break; } }
                if (model.empty() && !g.empty()) model = get(*g.front());
                std::string shown;
                size_t last = 0;
                auto parts = splitNumbers(model);
                for (size_t p = 0; p < parts.size(); ++p) {
                    shown += model.substr(last, parts[p].pos - last) + "‹" + std::to_string(p + 1) + ":" + model.substr(parts[p].pos, parts[p].len) + "›";
                    last = parts[p].pos + parts[p].len;
                }
                shown += model.substr(last);
                ImGui::PushFont(fBold); ImGui::TextUnformatted(title); ImGui::PopFont();
                ImGui::SameLine(190 * S);
                ImGui::PushFont(fMono); ImGui::TextUnformatted(shown.empty() ? "(vide)" : shown.c_str()); ImGui::PopFont();
                if (rules.empty()) { textDim("    aucun nombre : texte recopié tel quel."); ImGui::PopID(); return; }
                const char* modes[] = {"Suite (continue le groupe)", "+ pas à chaque copie", "Identique", "Formule", "Comme le nom"};
                int nModes = follow ? 5 : 4;
                for (size_t p = 0; p < rules.size(); ++p) {
                    ImGui::PushID((int)p);
                    // valeurs de ce nombre dans le groupe
                    std::string vals;
                    std::set<long long> seen;
                    for (auto* v : g) {
                        auto ps = splitNumbers(get(*v));
                        if (p < ps.size() && seen.insert(ps[p].value).second && seen.size() <= 5) vals += (vals.empty() ? "" : ", ") + std::to_string(ps[p].value);
                    }
                    if (seen.size() > 5) vals += ", …";
                    ImGui::AlignTextToFramePadding();
                    ImGui::Text("      nombre ‹%d›", (int)p + 1);
                    ImGui::SameLine(190 * S);
                    ImGui::PushFont(fMono); ImGui::Text("%-14s", vals.c_str()); ImGui::PopFont();
                    ImGui::SameLine(330 * S);
                    ImGui::SetNextItemWidth(230 * S);
                    if (rules[p].mode >= nModes) rules[p].mode = 0;
                    ImGui::Combo("##m", &rules[p].mode, modes, nModes);
                    if (rules[p].mode == PartRule::PerCopy) {
                        ImGui::SameLine();
                        ImGui::SetNextItemWidth(110 * S);
                        ImGui::InputInt("##s", &rules[p].step);
                    } else if (rules[p].mode == PartRule::Formula) {
                        ImGui::SameLine();
                        ImGui::SetNextItemWidth(-1);
                        ImGui::PushFont(fMono);
                        ImGui::InputText("##f", rules[p].formula, sizeof rules[p].formula);
                        ImGui::PopFont();
                    }
                    ImGui::PopID();
                }
                ImGui::PopID();
            };
            ImGui::Separator();
            partsEditor("nom", "Nom", st.grpName, [](const Variable& v) { return v.name; }, false);
            ImGui::Separator();
            ImGui::PushFont(fBold); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Adresse"); ImGui::PopFont();
            ImGui::SameLine(190 * S);
            ImGui::SetNextItemWidth(420 * S);
            const char* am[] = {"À la suite (selon la zone et la taille du type)", "Règle pour chaque nombre (formules…)", "Identiques", "Vides"};
            ImGui::Combo("##am", &st.grpAddr, am, 4);
            if (st.grpAddr == GroupDupOptions::AddrNext) textDim("    %%MW10.15 → %%MW11.0 · %%MW100 (DINT) → %%MW102 · %%MD4 → %%MD6 · %%M1000 (ARRAY[0..159] OF EBOOL) → %%M1160 · %%I0.3.44 → %%I0.3.45");
            if (st.grpAddr == GroupDupOptions::AddrRules) partsEditor("adr", "    découpage", st.grpAddress, [](const Variable& v) { return v.address; }, true);
            ImGui::Separator();
            partsEditor("com", "Commentaire", st.grpComment, [](const Variable& v) { return v.comment; }, true);
            ImGui::Separator();
            textDim("Formules : %s", groupFormulaHelp());

            GroupDupOptions o = groupOptionsFromUi();
            auto pv = sh.groupPreview(st.grpIds, o);
            int takenN = 0, takenA = 0;
            std::string firstErr;
            for (auto& r : pv) { takenN += r.nameTaken; takenA += r.addressTaken; if (firstErr.empty() && !r.error.empty()) firstErr = r.name + " — " + r.error; }
            sectionTitle("Aperçu");
            ImGui::SameLine();
            textDim("%d variable(s) créée(s)", (int)pv.size());
            // l'aperçu prend la place restante à l'écran (boutons toujours visibles)
            float used = ImGui::GetCursorScreenPos().y - ImGui::GetWindowPos().y;
            float footer = 70 * S;
            float previewH = std::clamp(ImGui::GetMainViewport()->Size.y * 0.94f - used - footer, 90 * S,
                                        (float)std::min<size_t>(pv.size() + 1, 14) * ImGui::GetTextLineHeightWithSpacing() * 1.25f + 8 * S);
            if (ImGui::BeginTable("##gp", 5, ImGuiTableFlags_BordersInner | ImGuiTableFlags_BordersOuter | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable,
                                  ImVec2(0, previewH))) {
                ImGui::TableSetupScrollFreeze(0, 1);
                ImGui::TableSetupColumn("Copie", ImGuiTableColumnFlags_WidthFixed, 56 * S);
                ImGui::TableSetupColumn("Nom", ImGuiTableColumnFlags_WidthFixed, 250 * S);
                ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, 160 * S);
                ImGui::TableSetupColumn("Adresse", ImGuiTableColumnFlags_WidthFixed, 130 * S);
                ImGui::TableSetupColumn("Commentaire", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableHeadersRow();
                ImGui::PushFont(fMono);
                ImGuiListClipper clip;
                clip.Begin((int)pv.size());
                while (clip.Step())
                    for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
                        auto& r = pv[i];
                        ImGui::TableNextRow();
                        if (r.index == 0 && i > 0) ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, rgb(0xe4e6e1));
                        ImGui::TableSetColumnIndex(0); ImGui::Text("%d.%d", r.copy, r.index + 1);
                        ImGui::TableSetColumnIndex(1);
                        if (!r.error.empty()) ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, C_RED);
                        else if (r.nameTaken) ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, C_AMBER);
                        ImGui::TextUnformatted(r.name.c_str());
                        ImGui::TableSetColumnIndex(2); ImGui::TextUnformatted(r.type.c_str());
                        ImGui::TableSetColumnIndex(3);
                        if (r.addressTaken) ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, C_AMBER);
                        ImGui::TextUnformatted(r.address.c_str());
                        ImGui::TableSetColumnIndex(4); ImGui::TextUnformatted(r.comment.c_str());
                    }
                ImGui::PopFont();
                ImGui::EndTable();
            }
            if (btn("OK", true, ImVec2(110 * S, 0), firstErr.empty())) {
                std::string err;
                auto made = sh.groupDuplicate(st.grpIds, o, err);
                if (!err.empty()) toast(err, true);
                else {
                    afterChange();
                    if (!made.empty()) {
                        int r0 = sh.rowOf(RowKey{made.front(), ""}), r1 = sh.rowOf(RowKey{made.back(), ""});
                        if (r0 >= 0 && r1 >= 0) { st.anchor = {r0, 0}; st.cur = {r1, 0}; st.scrollToRow = r0; st.scrollCenter = true; }
                    }
                    toast(std::to_string(made.size()) + " variable(s) créée(s) — Ctrl+Z pour annuler.");
                    ImGui::CloseCurrentPopup();
                }
            }
            ImGui::SameLine();
            if (btn("Annuler", false, ImVec2(110 * S, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
            // état sur la ligne des boutons (hauteur constante : les boutons ne bougent pas)
            std::string msg;
            ImU32 bg = C_AMBER, fg = C_TEXT;
            if (!firstErr.empty()) { msg = "Formule invalide : " + firstErr; bg = C_RED; fg = C_WHITE; }
            else {
                if (takenN) msg += std::to_string(takenN) + " nom(s) déjà pris (suffixe _2)";
                if (takenA) msg += (msg.empty() ? "" : " · ") + std::to_string(takenA) + " adresse(s) chevauchent des variables existantes : à vérifier";
            }
            if (!msg.empty()) {
                ImGui::SameLine(0, 16 * S);
                ImVec2 p = ImGui::GetCursorScreenPos();
                float w = ImGui::GetContentRegionAvail().x, h = ImGui::GetFrameHeight();
                ImGui::GetWindowDrawList()->AddRectFilled(p, p + ImVec2(w, h), bg);
                ImGui::PushClipRect(p, p + ImVec2(w, h), true);
                ImGui::SetCursorScreenPos(p + ImVec2(8 * S, ImGui::GetStyle().FramePadding.y));
                ImGui::PushStyleColor(ImGuiCol_Text, v4(fg));
                ImGui::TextUnformatted(msg.c_str());
                ImGui::PopStyleColor();
                ImGui::PopClipRect();
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", msg.c_str());
            }
            ImGui::EndPopup();
        }
    }
    // ----- taille du tableau
    if (beginModal("Taille du tableau", st.openSize, 560)) {
        const Variable* v = sh.doc.find(st.sizeVar);
        TypeInfo t = v ? parseType(v->type) : TypeInfo();
        if (!v || t.kind != TypeInfo::Array) { ImGui::CloseCurrentPopup(); }
        else {
            ImGui::PushFont(fMono); ImGui::Text("%s : %s", v->name.c_str(), v->type.c_str()); ImGui::PopFont();
            labelCol("Bornes"); ImGui::SetNextItemWidth(110 * S); ImGui::InputInt("##lo", &st.sizeLo); ImGui::SameLine(); ImGui::TextUnformatted(".."); ImGui::SameLine();
            ImGui::SetNextItemWidth(110 * S); ImGui::InputInt("##hi", &st.sizeHi);
            labelCol("Nouveaux éléments"); ImGui::SetNextItemWidth(-1);
            const char* modes[] = {"Copier le dernier élément", "Vides", "Étirer (incrémenter)"};
            ImGui::Combo("##mode", &st.sizeMode, modes, 3);
            long lost = 0;
            for (auto& e : v->elemInits) {
                if (e.first.empty() || e.first[0] != '[') continue;
                long idx = std::strtol(e.first.c_str() + 1, nullptr, 10);
                if (idx < st.sizeLo || idx > st.sizeHi) ++lost;
            }
            long diff = (long)(st.sizeHi - st.sizeLo) - (long)(t.dims[0].second - t.dims[0].first);
            ImGui::PushFont(fMono);
            ImGui::Text("→ %s (%s%ld élément%s)", formatArrayType({{st.sizeLo, st.sizeHi}}, t.elemType).c_str(), diff >= 0 ? "+" : "", diff, std::labs(diff) > 1 ? "s" : "");
            ImGui::PopFont();
            if (lost) {
                ImVec2 p = ImGui::GetCursorScreenPos();
                std::string w = "  " + std::to_string(lost) + " valeur(s) initiale(s) seront supprimées.";
                ImGui::GetWindowDrawList()->AddRectFilled(p, p + ImVec2(ImGui::GetContentRegionAvail().x, ImGui::GetFontSize() + 8 * S), C_RED);
                ImGui::SetCursorScreenPos(p + ImVec2(0, 4 * S));
                ImGui::TextColored(v4(C_WHITE), "%s", w.c_str());
                ImGui::Dummy(ImVec2(0, 4 * S));
            }
            bool ok = st.sizeHi >= st.sizeLo;
            if (btn("OK", true, ImVec2(110 * S, 0), ok)) {
                sh.checkpoint("Taille du tableau");
                std::string e = sh.resizeArray(st.sizeVar, st.sizeLo, st.sizeHi, st.sizeMode);
                if (!e.empty()) toast(e, true);
                afterChange();
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (btn("Annuler", false, ImVec2(110 * S, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    // ----- convertir en tableau
    if (beginModal("Convertir en tableau", st.openConvert, 480)) {
        const Variable* v = sh.doc.find(st.sizeVar);
        if (v) {
            ImGui::PushFont(fMono); ImGui::Text("%s : %s", v->name.c_str(), v->type.c_str()); ImGui::PopFont();
            labelCol("Bornes"); ImGui::SetNextItemWidth(110 * S); ImGui::InputInt("##clo", &st.sizeLo); ImGui::SameLine(); ImGui::TextUnformatted(".."); ImGui::SameLine();
            ImGui::SetNextItemWidth(110 * S); ImGui::InputInt("##chi", &st.sizeHi);
            ImGui::PushFont(fMono); ImGui::Text("→ %s", formatArrayType({{st.sizeLo, st.sizeHi}}, v->type).c_str()); ImGui::PopFont();
            if (btn("OK", true, ImVec2(110 * S, 0), st.sizeHi >= st.sizeLo)) {
                sh.checkpoint("Convertir en tableau");
                std::string e = sh.convertToArray(st.sizeVar, st.sizeLo, st.sizeHi);
                if (!e.empty()) toast(e, true);
                afterChange();
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
        }
        if (btn("Annuler", false, ImVec2(110 * S, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    // ----- collage avec correspondance des colonnes
    if (beginModal("Coller depuis Excel / Bloc-notes", st.openPasteMap, 760)) {
        size_t nc = st.pasteMap.size();
        ImGui::Text("%d ligne(s) × %d colonne(s) détectées.", (int)st.pasteCells.size(), (int)nc);
        const char* kinds[] = {"Nom", "Type", "Adresse", "Valeur init.", "Commentaire", "(ignorer)"};
        if (nc && ImGui::BeginTable("##pm", (int)nc, ImGuiTableFlags_BordersInner | ImGuiTableFlags_BordersOuter | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY, ImVec2(0, 220 * S))) {
            for (size_t c = 0; c < nc; ++c) ImGui::TableSetupColumn(("##" + std::to_string(c)).c_str(), ImGuiTableColumnFlags_WidthFixed, 150 * S);
            ImGui::TableNextRow();
            for (size_t c = 0; c < nc; ++c) {
                ImGui::TableSetColumnIndex((int)c);
                ImGui::PushID((int)c);
                ImGui::SetNextItemWidth(-1);
                ImGui::Combo("##k", &st.pasteMap[c], kinds, 6);
                ImGui::PopID();
            }
            ImGui::PushFont(fMono);
            for (size_t r = 0; r < st.pasteCells.size() && r < 50; ++r) {
                ImGui::TableNextRow();
                for (size_t c = 0; c < nc; ++c) {
                    ImGui::TableSetColumnIndex((int)c);
                    bool hdr = st.pasteHeader && r == 0;
                    if (c < st.pasteCells[r].size()) { if (hdr) ImGui::TextDisabled("%s", st.pasteCells[r][c].c_str()); else ImGui::TextUnformatted(st.pasteCells[r][c].c_str()); }
                }
            }
            ImGui::PopFont();
            ImGui::EndTable();
        }
        ImGui::Checkbox("Première ligne = en-têtes", &st.pasteHeader);
        bool hasName = std::find(st.pasteMap.begin(), st.pasteMap.end(), 0) != st.pasteMap.end();
        if (!hasName) ImGui::TextColored(v4(C_RED), "Indiquez quelle colonne contient le nom.");
        if (btn("Insérer comme nouvelles variables", true, ImVec2(0, 0), hasName)) {
            std::vector<ColKind> map;
            ColKind ks[] = {ColKind::Name, ColKind::Type, ColKind::Address, ColKind::Init, ColKind::Comment, ColKind::Work};
            for (int m : st.pasteMap) map.push_back(ks[m]);
            toast(sh.pasteAsNewVariables(st.cur.row, map, st.pasteCells, st.pasteHeader));
            afterChange();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (btn("Annuler", false, ImVec2(110 * S, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    // ----- renommer une colonne
    if (beginModal("Renommer la colonne", st.openRename, 420)) {
        ImGui::SetNextItemWidth(-1);
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        bool enter = ImGui::InputText("##rn", st.renameBuf, sizeof st.renameBuf, ImGuiInputTextFlags_EnterReturnsTrue);
        if (btn("OK", true, ImVec2(110 * S, 0)) || enter) {
            for (auto& c : sh.columns) if (c.id == st.renameCol) c.title = st.renameBuf;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (btn("Annuler", false, ImVec2(110 * S, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    // ----- attribut
    if (beginModal("Ajouter un attribut", st.openAttr, 460)) {
        labelCol("Nom"); ImGui::SetNextItemWidth(-1); ImGui::InputText("##an", st.attrName, sizeof st.attrName);
        labelCol("Valeur"); ImGui::SetNextItemWidth(-1); ImGui::InputText("##av", st.attrValue, sizeof st.attrValue);
        if (btn("OK", true, ImVec2(110 * S, 0), st.attrName[0] != 0)) {
            sh.checkpoint("Attribut");
            for (auto id : selectedVarIds()) if (auto* v = sh.doc.find(id)) v->setAttr(st.attrName, st.attrValue);
            bool has = false;
            for (auto& c : sh.columns) if (c.kind == ColKind::Attr && c.attrName == st.attrName) has = true;
            if (!has) {
                int id = 0;
                for (auto& c : sh.columns) id = std::max(id, c.id + 1);
                sh.columns.push_back({id, ColKind::Attr, st.attrName, st.attrName, 120, true});
            }
            afterChange();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (btn("Annuler", false, ImVec2(110 * S, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    // ----- chemin (sans boîte de dialogue du système)
    if (beginModal(st.pathForSave ? "Exporter vers…" : "Ouvrir un fichier", st.openPathPrompt, 640)) {
        ImGui::TextUnformatted("Chemin du fichier :");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        bool enter = ImGui::InputText("##path", st.pathBuf, sizeof st.pathBuf, ImGuiInputTextFlags_EnterReturnsTrue);
        if (btn("OK", true, ImVec2(110 * S, 0)) || enter) {
            switch (st.pathKind) {
                case 2: exportProjectTo(st.pathBuf); break;
                case 3: importTypesFrom(st.pathBuf); break;
                case 4: exportTypeTo(st.pathSeg, st.pathBuf); break;
                default: if (st.pathForSave) exportTo(st.pathBuf); else doOpenPath(st.pathBuf);
            }
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (btn("Annuler", false, ImVec2(110 * S, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    // ----- modifications non exportées
    if (beginModal("Modifications non exportées", st.openUnsaved, 520)) {
        ImGui::TextWrapped("Le fichier a été modifié depuis le dernier export. Exporter avant de continuer ?");
        Pending p = st.pending;
        auto proceed = [&]() {
            markSaved();
            ImGui::CloseCurrentPopup();
            guardThen(p, st.pendingPath);
        };
        if (btn("Exporter…", true, ImVec2(120 * S, 0))) {
            if (gTab == 1) {
                ImGui::CloseCurrentPopup();
                chooseAndExportProject();
            } else {
                std::string path = plat::hasNativeDialogs() ? plat::saveFileDialog(st.sheet.filePath.empty() ? "variables.XSY" : st.sheet.filePath) : st.sheet.filePath;
                if (!path.empty() && exportTo(path)) proceed();
            }
        }
        ImGui::SameLine();
        if (btn("Ne pas exporter", false, ImVec2(150 * S, 0))) proceed();
        ImGui::SameLine();
        if (btn("Annuler", false, ImVec2(110 * S, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) { st.pending = Pending::None; ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
    // ----- à propos
    if (beginModal("À propos de XSY Studio", st.openAbout, 520)) {
        ImGui::PushFont(fBig); ImGui::TextUnformatted("XSY STUDIO"); ImGui::PopFont();
        ImGui::TextUnformatted("Version 1.0 — éditeur de variables Control Expert (.XSY)");
        textDim("Interface Dear ImGui (MIT). Polices IBM Plex (SIL OFL 1.1). Aucun accès réseau : vos fichiers restent sur votre poste.");
        if (btn("Fermer", true, ImVec2(110 * S, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

// ------------------------------------------------------------------ rechercher / remplacer

void findWindow() {
    if (!st.showFind) return;
    ImGui::SetNextWindowSize(ImVec2(620 * S, 420 * S), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter() + ImVec2(200 * S, -80 * S), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    const char* title = st.findReplaceMode ? "Rechercher et remplacer (Ctrl+H)###find" : "Rechercher (Ctrl+F)###find";
    ImGui::PushStyleColor(ImGuiCol_Text, v4(C_WHITE));
    bool vis = ImGui::Begin(title, &st.showFind, ImGuiWindowFlags_NoCollapse);
    ImGui::PopStyleColor();
    if (!vis) { ImGui::End(); return; }
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) st.showFind = false;
    Sheet& sh = st.sheet;
    labelCol("Rechercher");
    ImGui::SetNextItemWidth(-1);
    if (st.findFocus) { ImGui::SetKeyboardFocusHere(); st.findFocus = false; }
    bool enter = ImGui::InputText("##fw", st.findBuf, sizeof st.findBuf, ImGuiInputTextFlags_EnterReturnsTrue);
    if (st.findReplaceMode) { labelCol("Remplacer par"); ImGui::SetNextItemWidth(-1); ImGui::InputText("##rw", st.replBuf, sizeof st.replBuf); }
    labelCol("Dans");
    ImGui::SetNextItemWidth(260 * S);
    std::vector<std::string> names = {"Toutes les colonnes"};
    std::vector<int> ids = {-1};
    for (auto& c : sh.columns) { names.push_back(columnLetters(c.id) + " · " + c.title); ids.push_back(c.id); }
    int ci = (int)(std::find(ids.begin(), ids.end(), st.findOpt.colId) - ids.begin());
    if (ci >= (int)ids.size()) ci = 0;
    if (ImGui::BeginCombo("##in", names[ci].c_str())) {
        for (size_t i = 0; i < names.size(); ++i) if (ImGui::Selectable(names[i].c_str(), (int)i == ci)) st.findOpt.colId = ids[i];
        ImGui::EndCombo();
    }
    ImGui::Checkbox("Respecter la casse", &st.findOpt.matchCase); ImGui::SameLine();
    ImGui::Checkbox("Mot entier", &st.findOpt.wholeWord); ImGui::SameLine();
    ImGui::Checkbox("Expression régulière", &st.findOpt.regex);
    ImGui::Checkbox("Chercher aussi dans les éléments repliés", &st.findOpt.includeCollapsed);
    {
        bool was = st.findOpt.visibleOnly;
        ImGui::Checkbox("Seulement les variables affichées (filtres)", &st.findOpt.visibleOnly);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Ignore les variables masquées par les filtres de colonnes ou de la liste de gauche.\nDécoché : un résultat masqué efface les filtres pour être affiché.");
        if (st.findOpt.visibleOnly != was) { st.findResults.clear(); st.findIndex = -1; }
    }
    {
        bool was = st.findOpt.selectionOnly;
        ImGui::Checkbox("Dans la sélection seulement", &st.findOpt.selectionOnly);
        if (st.findOpt.selectionOnly && (!was && st.findOpt.scopeRows.empty())) captureFindScope();
        if (st.findOpt.selectionOnly != was) { st.findResults.clear(); st.findIndex = -1; }
        if (st.findOpt.selectionOnly) {
            ImGui::SameLine();
            ImGui::PushFont(fMono);
            ImGui::TextUnformatted(st.findScopeLabel.c_str());
            ImGui::PopFont();
            ImGui::SameLine();
            if (btn("Reprendre la sélection actuelle")) { captureFindScope(); st.findResults.clear(); st.findIndex = -1; }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("La sélection est figée à l'ouverture (le curseur se déplace sur les résultats).\nSélectionnez une autre plage dans la grille puis cliquez ici.");
        }
    }
    if (enter || btn("Rechercher", true)) { runFind(); gotoFind(0); }
    ImGui::SameLine();
    if (btn("← Précédent", false, ImVec2(0, 0), !st.findResults.empty())) gotoFind(st.findIndex - 1);
    ImGui::SameLine();
    if (btn("Suivant →", false, ImVec2(0, 0), !st.findResults.empty())) gotoFind(st.findIndex + 1);
    if (st.findReplaceMode) {
        ImGui::SameLine(0, 16 * S);
        if (btn("Remplacer", false, ImVec2(0, 0), st.findIndex >= 0)) {
            if (sh.replaceOne(st.findResults[st.findIndex], st.findBuf, st.replBuf, st.findOpt)) { afterChange(); runFind(); gotoFind(st.findIndex); }
        }
        ImGui::SameLine();
        if (btn("Remplacer tout", true)) {
            // détail par colonne, pour voir tout de suite si des noms ou des types ont été touchés
            std::map<int, int> perCol;
            for (auto& m : sh.find(st.findBuf, st.findOpt)) perCol[m.col]++;
            int n = sh.replaceAll(st.findBuf, st.replBuf, st.findOpt);
            afterChange();
            std::string detail;
            for (auto& [c, k] : perCol) {
                const Column* col = sh.column(c);
                detail += (detail.empty() ? " (" : ", ") + (col ? col->title : columnLetters(c)) + " : " + std::to_string(k);
            }
            if (!detail.empty()) detail += ")";
            bool risky = perCol.count(0) || perCol.count(1);   // Nom ou Type
            toast(std::to_string(n) + " remplacement(s)" + detail + " — Ctrl+Z pour annuler.", risky);
            runFind();
        }
    }
    ImGui::Text("%d résultat(s)%s", (int)st.findResults.size(), st.findIndex >= 0 ? (" · " + std::to_string(st.findIndex + 1) + "/" + std::to_string(st.findResults.size())).c_str() : "");
    if (ImGui::BeginTable("##fr", 3, ImGuiTableFlags_BordersOuter | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, ImGui::GetContentRegionAvail())) {
        ImGui::TableSetupColumn("Variable / élément", ImGuiTableColumnFlags_WidthStretch, 1.4f);
        ImGui::TableSetupColumn("Colonne", ImGuiTableColumnFlags_WidthStretch, 0.7f);
        ImGui::TableSetupColumn("Valeur", ImGuiTableColumnFlags_WidthStretch, 1.6f);
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
        ImGuiListClipper clip;
        clip.Begin((int)st.findResults.size());
        while (clip.Step())
            for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
                auto& m = st.findResults[i];
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::PushID(i);
                if (ImGui::Selectable(sh.pathText(m.row).c_str(), i == st.findIndex, ImGuiSelectableFlags_SpanAllColumns)) gotoFind(i);
                ImGui::PopID();
                ImGui::TableSetColumnIndex(1);
                const Column* c = sh.column(m.col);
                ImGui::TextUnformatted(c ? (columnLetters(c->id) + " · " + c->title).c_str() : "");
                ImGui::TableSetColumnIndex(2);
                ImGui::PushFont(fMono); ImGui::TextUnformatted(m.text.c_str()); ImGui::PopFont();
            }
        ImGui::EndTable();
    }
    ImGui::End();
}

// ------------------------------------------------------------------ aide

void helpText(const char* t) { ImGui::TextWrapped("%s", t); ImGui::Dummy(ImVec2(0, 4 * S)); }

void shortcutTable(const std::vector<std::pair<const char*, const char*>>& rows) {
    if (ImGui::BeginTable("##sc", 2, ImGuiTableFlags_BordersInner | ImGuiTableFlags_BordersOuter | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("Touches", ImGuiTableColumnFlags_WidthFixed, 200 * S);
        ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthStretch);
        for (auto& r : rows) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0); ImGui::PushFont(fMono); ImGui::TextUnformatted(r.first); ImGui::PopFont();
            ImGui::TableSetColumnIndex(1); ImGui::TextWrapped("%s", r.second);
        }
        ImGui::EndTable();
    }
}

// ------------------------------------------------------------------ carte mémoire

struct MapCell { int words = 0; uint16_t bits = 0; bool conflict = false; };
struct MapZoneData {
    std::map<long long, MapCell> cells;   // unité (mot ou bit) -> état
    int vars = 0;
    long long usedUnits = 0;
    int overlaps = 0;
};
struct MapCache {
    uint64_t rev = ~0ull;
    std::vector<MemSpan> spans;
    std::vector<MemOverlap> overlaps;
    MapZoneData zones[ZoneCount];
};
MapCache gMap;

void rebuildMap() {
    Sheet& sh = st.sheet;
    if (gMap.rev == sh.revision) return;
    gMap = MapCache();
    gMap.rev = sh.revision;
    gMap.spans = sh.memorySpans();
    gMap.overlaps = sh.memoryOverlaps(gMap.spans);
    const long long cap = 1 << 20;   // garde-fou : adresse absurde
    for (auto& sp : gMap.spans) {
        MapZoneData& z = gMap.zones[sp.zone];
        z.vars++;
        if (sp.zone == ZoneIO) continue;
        if (memZoneIsWords(sp.zone)) {
            if (sp.wordBit)
                for (long long b = sp.start; b < sp.end() && b < sp.start + cap; ++b) z.cells[b / 16].bits |= (uint16_t)(1u << (b % 16));
            else
                for (long long w = sp.start / 16; w < (sp.end() + 15) / 16 && w < sp.start / 16 + cap; ++w) z.cells[w].words++;
        } else
            for (long long u = sp.start; u < sp.end() && u < sp.start + cap; ++u) z.cells[u].words++;
    }
    for (auto& o : gMap.overlaps) {
        MapZoneData& z = gMap.zones[o.zone];
        z.overlaps++;
        if (o.zone == ZoneIO) continue;
        long long a = memZoneIsWords(o.zone) ? o.start / 16 : o.start, b = memZoneIsWords(o.zone) ? (o.start + o.len - 1) / 16 : o.start + o.len - 1;
        for (long long u = a; u <= b && u < a + cap; ++u) z.cells[u].conflict = true;
    }
    for (int i = 0; i < ZoneCount; ++i) gMap.zones[i].usedUnits = (long long)gMap.zones[i].cells.size();
}

std::string varLabel(uint64_t id) {
    const Variable* v = st.sheet.doc.find(id);
    return v ? v->name + "  " + v->type + "  " + v->address : "?";
}


// ---- liste arborescente des variables d'une zone (E/S : par module ; mémoire : par adresse)

// Module d'une adresse d'E/S : %I0.3.44 / %IW0.3.2.0 → "0.3" ; %I\2.1\0.3.44 → "\2.1\0.3"
std::string ioModule(const std::string& address) {
    std::string a = toUpper(address);
    if (a.size() > 4 && a.compare(a.size() - 4, 4, ".ERR") == 0) a.resize(a.size() - 4);
    size_t i = 1;
    while (i < a.size() && std::isalpha((unsigned char)a[i])) ++i;
    std::string rest = a.substr(i), head;
    if (!rest.empty() && rest[0] == '\\') {
        size_t e = rest.find('\\', 1);
        if (e != std::string::npos) { head = rest.substr(0, e + 1); rest = rest.substr(e + 1); }
    }
    size_t d1 = rest.find('.');
    size_t d2 = d1 == std::string::npos ? std::string::npos : rest.find('.', d1 + 1);
    return head + (d2 == std::string::npos ? rest : rest.substr(0, d2));
}

// tri naturel : %I0.3.9 avant %I0.3.10
bool naturalLess(const std::string& a, const std::string& b) {
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (std::isdigit((unsigned char)a[i]) && std::isdigit((unsigned char)b[j])) {
            size_t i2 = i, j2 = j;
            while (i2 < a.size() && std::isdigit((unsigned char)a[i2])) ++i2;
            while (j2 < b.size() && std::isdigit((unsigned char)b[j2])) ++j2;
            long long x = std::stoll(a.substr(i, std::min<size_t>(i2 - i, 17))), y = std::stoll(b.substr(j, std::min<size_t>(j2 - j, 17)));
            if (x != y) return x < y;
            i = i2; j = j2;
        } else {
            char x = (char)std::toupper((unsigned char)a[i]), y = (char)std::toupper((unsigned char)b[j]);
            if (x != y) return x < y;
            ++i; ++j;
        }
    }
    return a.size() - i < b.size() - j;
}

void applyOpenAll() {
    if (st.mapOpenAll) ImGui::SetNextItemOpen(st.mapOpenAll > 0);
}

// Une ligne de variable ou d'élément, dépliable si le type a des enfants.
// base/unit : adresse du nœud dans la zone (bits), -1 si inconnue (E/S, champs de DDT).
void mapNode(const Variable& v, const std::string& path, const std::string& type, const std::string& label, const std::string& addr,
             int zone, long long base, bool wordBit, bool conflict, int depth) {
    Sheet& sh = st.sheet;
    const Document& d = sh.doc;
    ImGui::TableNextRow();
    if (conflict) ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, C_AMBER);
    ImGui::TableSetColumnIndex(0);
    bool kids = depth < 12 && d.hasChildren(type);
    ImGuiTreeNodeFlags fl = ImGuiTreeNodeFlags_SpanFullWidth | ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick;
    if (!kids) fl |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    if (kids) applyOpenAll();
    ImGui::PushID(path.empty() ? ("v" + std::to_string(v.id)).c_str() : path.c_str());
    ImGui::PushFont(path.empty() ? fBold : fMono);
    bool open = ImGui::TreeNodeEx("##n", fl, "%s", label.c_str());
    ImGui::PopFont();
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen()) selectKey(RowKey{v.id, path}, 0);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Clic : aller à la ligne dans la grille");
    ImGui::TableSetColumnIndex(1);
    ImGui::PushFont(fMono);
    ImGui::TextUnformatted(addr.c_str());
    ImGui::TableSetColumnIndex(2);
    ImGui::TextUnformatted(type.c_str());
    ImGui::PopFont();
    ImGui::TableSetColumnIndex(3);
    const std::string* own = path.empty() ? nullptr : v.elemComment(path);
    std::string com = path.empty() ? v.comment : (own ? *own : d.commentAt(v, path));
    if (!path.empty() && !own) ImGui::PushStyleColor(ImGuiCol_Text, v4(C_DIM));
    ImGui::TextUnformatted(com.c_str());
    if (!path.empty() && !own) ImGui::PopStyleColor();
    if (kids && open) {
        TypeInfo t = parseType(type);
        bool isArray = t.kind == TypeInfo::Array;
        long long elemBits = 0;
        long elemBytes = 0;
        if (isArray && base >= 0) {
            if (wordBit || !memZoneIsWords(zone)) elemBits = sh.storageUnits(t.elemType, true);
            else {   // octets : un tableau de BYTE range 2 éléments par mot
                elemBytes = sh.storageBytes(t.elemType);
                if (elemBytes > 1 && elemBytes % 2) ++elemBytes;
                elemBits = (long long)elemBytes * 8;
            }
        }
        auto ch = d.children(type, 5000);
        std::vector<long> offs = (!isArray && base >= 0 && memZoneIsWords(zone) && !wordBit) ? sh.ddtFieldOffsets(type) : std::vector<long>();
        for (size_t ci = 0; ci < ch.size(); ++ci) {
            const Child& c = ch[ci];
            std::string cp = joinPath(path, c.label);
            std::string ca;
            long long cb = -1;
            if (isArray && base >= 0 && c.isIndex) {
                cb = base + c.index * elemBits;
                ca = memAddress(zone, cb, wordBit);
                if (elemBytes == 1) ca += (cb / 8) % 2 ? " octet 1" : " octet 0";
            } else if (ci < offs.size()) {   // champ de DDT : adresse estimée (alignement 16 bits)
                cb = base + (long long)offs[ci] * 8;
                ca = "≈ " + memAddress(zone, cb);
                if (sh.storageBytes(c.type) == 1) ca += (offs[ci] % 2) ? " octet 1" : " octet 0";
            }
            mapNode(v, cp, c.type, c.label, ca, zone, cb, wordBit, false, depth + 1);
        }
        if ((long)ch.size() < d.childCount(type)) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            textDim("… %ld éléments au total (dépliez dans la grille pour tout voir)", d.childCount(type));
        }
        ImGui::TreePop();
    }
    ImGui::PopID();
}

void mapVariableList(int Z) {
    Sheet& sh = st.sheet;
    std::set<uint64_t> conflicted;
    for (auto& o : gMap.overlaps) if (o.zone == Z) { conflicted.insert(o.a); conflicted.insert(o.b); }
    std::vector<const MemSpan*> vs;
    std::string f = toUpper(st.mapFilter);
    for (auto& sp : gMap.spans) {
        if (sp.zone != Z) continue;
        const Variable* v = sh.doc.find(sp.var);
        if (!v) continue;
        if (!f.empty() && toUpper(v->name).find(f) == std::string::npos && toUpper(v->address).find(f) == std::string::npos &&
            toUpper(v->comment).find(f) == std::string::npos && toUpper(v->type).find(f) == std::string::npos)
            continue;
        vs.push_back(&sp);
    }
    std::sort(vs.begin(), vs.end(), [&](const MemSpan* a, const MemSpan* b) {
        if (Z == ZoneIO) {
            const std::string &x = sh.doc.find(a->var)->address, &y = sh.doc.find(b->var)->address;
            std::string mx = ioModule(x), my = ioModule(y);
            if (mx != my) return naturalLess(mx, my);
            return naturalLess(x, y);
        }
        if (a->start != b->start) return a->start < b->start;
        return !a->wordBit && b->wordBit;
    });
    // barre : filtre + tout déplier / replier
    ImGui::SetNextItemWidth(260 * S);
    ImGui::InputTextWithHint("##mf", "Filtrer (nom, adresse, type, commentaire)", st.mapFilter, sizeof st.mapFilter);
    ImGui::SameLine();
    int openAll = 0;
    if (btn("Tout déplier")) openAll = 1;
    ImGui::SameLine();
    if (btn("Tout replier")) openAll = -1;
    ImGui::SameLine();
    textDim("%d variable(s)", (int)vs.size());
    if (ImGui::BeginTable("##ml", 4, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_BordersOuter | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable,
                          ImVec2(0, 0))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn(Z == ZoneIO ? "Module / variable" : "Variable", ImGuiTableColumnFlags_WidthStretch, 1.1f);
        ImGui::TableSetupColumn(Z == ZoneIO ? "Adresse" : "Adresse (occupe)", ImGuiTableColumnFlags_WidthFixed, (Z == ZoneIO ? 130 : 190) * S);
        ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthStretch, 0.9f);
        ImGui::TableSetupColumn("Commentaire", ImGuiTableColumnFlags_WidthStretch, 1.6f);
        ImGui::TableHeadersRow();
        st.mapOpenAll = openAll;
        auto varRow = [&](const MemSpan& sp) {
            const Variable& v = *sh.doc.find(sp.var);
            std::string addr = v.address;
            if (Z != ZoneIO) {
                bool words = memZoneIsWords(Z);
                long long last = sp.end() - (words && !sp.wordBit ? 16 : 1);
                if (last > sp.start) addr += "  → " + memAddress(Z, last, sp.wordBit);
            }
            mapNode(v, "", v.type, v.name, addr, Z, Z == ZoneIO ? -1 : sp.start, sp.wordBit, conflicted.count(v.id) > 0, 0);
        };
        if (Z == ZoneIO) {
            // regroupement par module (rack.module)
            size_t i = 0;
            while (i < vs.size()) {
                std::string mod = ioModule(sh.doc.find(vs[i]->var)->address);
                size_t j = i;
                int nConf = 0;
                while (j < vs.size() && ioModule(sh.doc.find(vs[j]->var)->address) == mod) { nConf += conflicted.count(vs[j]->var) > 0; ++j; }
                ImGui::TableNextRow();
                ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, nConf ? C_AMBER : C_LOCKED);
                ImGui::TableSetColumnIndex(0);
                applyOpenAll();
                if (!st.mapOpenAll) ImGui::SetNextItemOpen(vs.size() <= 60 || nConf > 0, ImGuiCond_Once);   // aperçu replié si beaucoup de voies
                ImGui::PushFont(fBold);
                bool open = ImGui::TreeNodeEx(("Module " + mod + "##m" + mod).c_str(), ImGuiTreeNodeFlags_SpanAllColumns);
                ImGui::PopFont();
                ImGui::TableSetColumnIndex(1);
                textDim("%d variable(s)%s", (int)(j - i), nConf ? " · conflit" : "");
                // objets présents : %I ×44, %IW ×4…
                std::map<std::string, int> kinds;
                for (size_t k = i; k < j; ++k) {
                    std::string a = toUpper(sh.doc.find(vs[k]->var)->address);
                    size_t e = 1;
                    while (e < a.size() && std::isalpha((unsigned char)a[e])) ++e;
                    std::string kd = a.substr(0, e);
                    if (a.size() > 4 && a.compare(a.size() - 4, 4, ".ERR") == 0) kd += " .ERR";
                    kinds[kd]++;
                }
                std::string ks;
                for (auto& [k, n] : kinds) ks += (ks.empty() ? "" : " · ") + k + " ×" + std::to_string(n);
                ImGui::TableSetColumnIndex(2);
                textDim("%s", ks.c_str());
                if (open) {
                    for (size_t k = i; k < j; ++k) varRow(*vs[k]);
                    ImGui::TreePop();
                }
                i = j;
            }
        } else
            for (auto* sp : vs) varRow(*sp);
        st.mapOpenAll = 0;
        ImGui::EndTable();
    }
}

void memoryMapWindow() {
    if (!st.showMap) return;
    rebuildMap();
    {   // à droite, sous la barre d'outils : la colonne Nom de la grille reste visible
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        float w = std::min(1000 * S, vp->Size.x * 0.66f), h = std::min(700 * S, vp->Size.y * 0.8f);
        ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x - w - 12 * S, vp->Pos.y + 96 * S), ImGuiCond_FirstUseEver);
    }
    ImGui::PushStyleColor(ImGuiCol_Text, v4(C_WHITE));
    bool vis = ImGui::Begin("Carte mémoire (Ctrl+M)###memmap", &st.showMap, ImGuiWindowFlags_NoCollapse);
    ImGui::PopStyleColor();
    if (!vis) { ImGui::End(); return; }
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) st.showMap = false;
    Sheet& sh = st.sheet;

    // zones présentes
    std::vector<int> zones;
    for (int z = 0; z < ZoneCount; ++z) if (gMap.zones[z].vars) zones.push_back(z);
    if (zones.empty()) {
        textDim("Aucune variable adressée en mémoire (%%M, %%MW, %%MD, %%MF, %%KW, %%S…) ni en entrée/sortie.");
        ImGui::End();
        return;
    }
    if (std::find(zones.begin(), zones.end(), st.mapZone) == zones.end())
        st.mapZone = std::find(zones.begin(), zones.end(), (int)ZoneMW) != zones.end() ? (int)ZoneMW : zones.front();
    for (int z : zones) {
        const MapZoneData& d = gMap.zones[z];
        std::string lbl = std::string(memZoneName(z)) + (z == ZoneMW ? " · %MD · %MF" : "") + "  (" + std::to_string(d.vars) + ")";
        if (d.overlaps) lbl += " · " + std::to_string(d.overlaps) + " conflit(s)";
        lbl += "##z" + std::to_string(z);
        bool cur = z == st.mapZone;
        if (cur) { ImGui::PushStyleColor(ImGuiCol_Button, v4(C_NAVY)); ImGui::PushStyleColor(ImGuiCol_ButtonHovered, v4(C_STEEL)); ImGui::PushStyleColor(ImGuiCol_ButtonActive, v4(C_NAVY)); ImGui::PushStyleColor(ImGuiCol_Text, v4(C_WHITE)); }
        if (btn(lbl.c_str())) st.mapZone = z;
        if (cur) ImGui::PopStyleColor(4);
        ImGui::SameLine();
    }
    ImGui::NewLine();
    const int Z = st.mapZone;
    const MapZoneData& zd = gMap.zones[Z];
    const bool words = memZoneIsWords(Z);
    const char* unitName = words ? "mot(s)" : "bit(s)";

    // chevauchements de la zone
    std::vector<const MemOverlap*> zov;
    for (auto& o : gMap.overlaps) if (o.zone == Z) zov.push_back(&o);

    if (Z == ZoneIO) {
        textDim("Entrées / sorties : %d variable(s) sur des adresses topologiques. Seules les adresses identiques sont comparées.", zd.vars);
    } else {
        long long lo = zd.cells.empty() ? 0 : zd.cells.begin()->first, hi = zd.cells.empty() ? 0 : zd.cells.rbegin()->first;
        auto ua = [&](long long u) { return words ? memAddress(Z, u * 16) : memAddress(Z, u); };
        ImGui::Text("%d variable(s) · de %s à %s · %lld %s occupé(s)", zd.vars, ua(lo).c_str(), ua(hi).c_str(), zd.usedUnits, unitName);
        // zone libre
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Chercher");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(110 * S);
        ImGui::InputInt("##flen", &st.mapFreeLen);
        st.mapFreeLen = std::clamp(st.mapFreeLen, 1, 100000);
        ImGui::SameLine();
        ImGui::Text("%s libres à partir de", unitName);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(120 * S);
        ImGui::PushFont(fMono);
        bool go = ImGui::InputTextWithHint("##ffrom", (std::string(memZoneName(Z)) + "0").c_str(), st.mapFrom, sizeof st.mapFrom, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::PopFont();
        if (words) { ImGui::SameLine(); ImGui::Checkbox("départ pair (DINT, REAL)", &st.mapEven); }
        ImGui::SameLine();
        if (btn("Chercher", true) || go) {
            long long from = 0;
            MemSpan f;
            if (st.mapFrom[0] && sh.spanFor(st.mapFrom, "INT", f) && f.zone == Z) from = f.start;
            long long len = words ? (long long)st.mapFreeLen * 16 : st.mapFreeLen;
            long long align = words ? (st.mapEven ? 32 : 16) : 1;
            st.mapFoundStart = sh.firstFree(gMap.spans, Z, len, from, align);
            st.mapFoundLen = len;
            st.mapFoundZone = Z;
            st.mapScrollFound = true;
        }
        if (st.mapFoundZone == Z) {
            std::string a = memAddress(Z, st.mapFoundStart), b = memAddress(Z, st.mapFoundStart + st.mapFoundLen - (words ? 16 : 1));
            ImGui::SameLine(0, 14 * S);
            ImGui::PushFont(fBold);
            ImGui::Text("→ %s … %s", a.c_str(), b.c_str());
            ImGui::PopFont();
            ImGui::SameLine();
            if (btn(("Copier " + a).c_str())) { ImGui::SetClipboardText(a.c_str()); toast(a + " copié dans le presse-papier."); }
        }
    }

    if (!zov.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, v4(C_TEXT));
        ImGui::PushStyleColor(ImGuiCol_Header, v4(C_AMBER));
        bool open = ImGui::CollapsingHeader((std::to_string(zov.size()) + " chevauchement(s) — cliquer pour aller à la variable###ov").c_str(), ImGuiTreeNodeFlags_DefaultOpen);
        ImGui::PopStyleColor(2);
        if (open) {
            ImGui::BeginChild("##ovl", ImVec2(0, std::min<float>(zov.size(), 6) * ImGui::GetTextLineHeightWithSpacing() + ImGui::GetStyle().WindowPadding.y * 2 + 4 * S), ImGuiChildFlags_Borders);
            ImGui::PushFont(fMono);
            for (size_t i = 0; i < zov.size(); ++i) {
                const MemOverlap& o = *zov[i];
                std::string where;
                if (Z != ZoneIO) {
                    bool bit = words && (o.start % 16 || o.len % 16);
                    where = memAddress(Z, o.start, bit);
                    if (o.len > (bit || !words ? 1 : 16)) where += "…" + memAddress(Z, o.start + o.len - (bit || !words ? 1 : 16), bit);
                    where += " : ";
                }
                std::string line = where + varLabel(o.a) + "   /   " + varLabel(o.b) + "##o" + std::to_string(i);
                if (ImGui::Selectable(line.c_str())) selectKey(RowKey{o.b, ""}, 2);
            }
            ImGui::PopFont();
            ImGui::EndChild();
        }
    } else if (Z != ZoneIO) {
        textDim("Aucun chevauchement dans cette zone. (Un mot et ses bits, %%MW10 et %%MW10.3, peuvent se superposer : ce n'est pas signalé.)");
    } else {
        textDim("Aucune adresse d'entrée/sortie utilisée deux fois.");
    }
    if (Z != ZoneIO) {   // vue : grille ou liste
        auto tab = [&](const char* l, bool on) {
            if (on) { ImGui::PushStyleColor(ImGuiCol_Button, v4(C_NAVY)); ImGui::PushStyleColor(ImGuiCol_ButtonHovered, v4(C_STEEL)); ImGui::PushStyleColor(ImGuiCol_ButtonActive, v4(C_NAVY)); ImGui::PushStyleColor(ImGuiCol_Text, v4(C_WHITE)); }
            bool r = btn(l);
            if (on) ImGui::PopStyleColor(4);
            return r;
        };
        if (tab("Carte##vg", !st.mapList)) st.mapList = false;
        ImGui::SameLine();
        if (tab("Liste des variables##vl", st.mapList)) st.mapList = true;
        if (st.mapList) ImGui::SameLine(0, 18 * S);
    }
    if (Z == ZoneIO || st.mapList) { mapVariableList(Z); ImGui::End(); return; }

    // légende
    float cs = 22 * S, gap = 2 * S;
    auto legend = [&](ImU32 fill, ImU32 border, const char* t, bool dots = false) {
        ImVec2 p = ImGui::GetCursorScreenPos() + ImVec2(0, 2 * S);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p, p + ImVec2(cs * 0.8f, cs * 0.8f), fill);
        dl->AddRect(p, p + ImVec2(cs * 0.8f, cs * 0.8f), border);
        if (dots) for (int k = 0; k < 4; ++k) dl->AddRectFilled(p + ImVec2(2 * S + k * 3.2f * S, 6 * S), p + ImVec2(4 * S + k * 3.2f * S, 8 * S), C_STEEL);
        ImGui::Dummy(ImVec2(cs * 0.8f, cs * 0.8f));
        ImGui::SameLine();
        ImGui::TextUnformatted(t);
        ImGui::SameLine(0, 18 * S);
    };
    legend(C_FIELD, C_GRID, "libre");
    legend(C_STEEL, C_DARK, "occupé");
    if (words) legend(C_FIELD, C_GRID, "bits utilisés (%MWi.j)", true);
    legend(C_AMBER, C_RED, "chevauchement");
    legend(C_SEL, C_ACCENT, "zone libre trouvée");
    ImGui::NewLine();

    // lignes de 32 unités ; les grandes plages vides sont résumées sur une ligne
    const long long perRow = 32;
    struct MapLine { long long row; long long gapTo; };   // gapTo >= 0 : lignes row..gapTo vides
    std::vector<MapLine> lines;
    std::set<long long> rowsUsed;
    for (auto& c : zd.cells) rowsUsed.insert(c.first / perRow);
    long long fRow0 = -1, fRow1 = -1;
    if (st.mapFoundZone == Z) {
        long long u0 = words ? st.mapFoundStart / 16 : st.mapFoundStart, u1 = words ? (st.mapFoundStart + st.mapFoundLen - 1) / 16 : st.mapFoundStart + st.mapFoundLen - 1;
        fRow0 = u0 / perRow; fRow1 = u1 / perRow;
        for (long long r = fRow0; r <= fRow1 && r < fRow0 + 4096; ++r) rowsUsed.insert(r);
    }
    long long prev = -1;
    for (long long r : rowsUsed) {
        if (r - prev > 2) lines.push_back({prev + 1, r - 1});
        else for (long long q = prev + 1; q < r; ++q) lines.push_back({q, -1});
        lines.push_back({r, -1});
        prev = r;
    }
    int foundLine = -1;
    for (size_t i = 0; i < lines.size(); ++i) if (lines[i].gapTo < 0 && lines[i].row == fRow0) { foundLine = (int)i; break; }

    ImGui::BeginChild("##grid", ImVec2(0, 0), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float rowH = cs + gap * 2;
    float labelW = 92 * S;
    if (st.mapScrollFound && foundLine >= 0) {
        ImGui::SetScrollY(std::max(0.0f, foundLine * rowH - ImGui::GetWindowHeight() * 0.3f));
        st.mapScrollFound = false;
    }
    auto unitAddr = [&](long long u) { return words ? memAddress(Z, u * 16) : memAddress(Z, u); };
    ImGuiListClipper clip;
    clip.Begin((int)lines.size(), rowH);
    long long hovered = -1;
    while (clip.Step()) {
        for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
            const MapLine& L = lines[i];
            ImVec2 p = ImGui::GetCursorScreenPos();
            ImGui::PushFont(fMono);
            if (L.gapTo >= 0) {
                long long a = L.row * perRow, b = (L.gapTo + 1) * perRow - 1;
                std::string t = unitAddr(a) + " … " + unitAddr(b) + " : libres (" + std::to_string(b - a + 1) + " " + unitName + ")";
                ImGui::PushStyleColor(ImGuiCol_Text, v4(C_DIM));
                ImGui::SetCursorScreenPos(p + ImVec2(4 * S, gap + (cs - ImGui::GetTextLineHeight()) * 0.5f));
                ImGui::TextUnformatted(t.c_str());
                ImGui::PopStyleColor();
                ImGui::PopFont();
                ImGui::SetCursorScreenPos(p);
                ImGui::Dummy(ImVec2(labelW + perRow * (cs + gap) + 4 * gap, rowH));
                continue;
            }
            std::string lbl = unitAddr(L.row * perRow);
            dl->AddText(p + ImVec2(4 * S, gap + (cs - ImGui::GetTextLineHeight()) * 0.5f), C_TEXT, lbl.c_str());
            ImGui::PopFont();
            for (long long k = 0; k < perRow; ++k) {
                long long u = L.row * perRow + k;
                float x = p.x + labelW + k * (cs + gap) + (k / 8) * gap * 3;
                ImVec2 a(x, p.y + gap), b(x + cs, p.y + gap + cs);
                auto it = zd.cells.find(u);
                const MapCell* c = it == zd.cells.end() ? nullptr : &it->second;
                bool found = false;
                if (st.mapFoundZone == Z) {
                    long long ub = words ? u * 16 : u, ue = words ? ub + 16 : ub + 1;
                    found = ub < st.mapFoundStart + st.mapFoundLen && ue > st.mapFoundStart;
                }
                ImU32 fill = C_FIELD, border = C_GRID;
                if (c && c->conflict) { fill = C_AMBER; border = C_RED; }
                else if (c && c->words) { fill = C_STEEL; border = C_DARK; }
                else if (found) { fill = C_SEL; border = C_ACCENT; }
                dl->AddRectFilled(a, b, fill);
                dl->AddRect(a, b, border);
                if (c && c->bits) {   // 16 bits en 4×4
                    float d = (cs - 4 * S) / 4;
                    for (int bi = 0; bi < 16; ++bi)
                        if (c->bits & (1u << bi)) {
                            ImVec2 q = a + ImVec2(2 * S + (bi % 4) * d, 2 * S + (bi / 4) * d);
                            dl->AddRectFilled(q + ImVec2(0.5f, 0.5f), q + ImVec2(d - 0.5f, d - 0.5f), c->words ? C_LIGHT : C_STEEL);
                        }
                }
                if (ImGui::IsMouseHoveringRect(a, b) && ImGui::IsWindowHovered()) {
                    hovered = u;
                    dl->AddRect(a - ImVec2(1, 1), b + ImVec2(1, 1), C_TEXT, 0, 0, 2.0f);
                }
            }
            ImGui::SetCursorScreenPos(p);
            ImGui::Dummy(ImVec2(labelW + perRow * (cs + gap) + 4 * gap * 3, rowH));
        }
    }
    clip.End();
    if (hovered >= 0) {
        long long ub = words ? hovered * 16 : hovered, ue = words ? ub + 16 : ub + 1;
        std::vector<const MemSpan*> on;
        for (auto& sp : gMap.spans) if (sp.zone == Z && sp.start < ue && sp.end() > ub) on.push_back(&sp);
        ImGui::BeginTooltip();
        ImGui::PushFont(fBold);
        ImGui::TextUnformatted(unitAddr(hovered).c_str());
        ImGui::PopFont();
        if (on.empty()) textDim("libre");
        ImGui::PushFont(fMono);
        for (size_t i = 0; i < on.size() && i < 12; ++i) ImGui::TextUnformatted(varLabel(on[i]->var).c_str());
        if (on.size() > 12) ImGui::Text("… et %d autre(s)", (int)on.size() - 12);
        ImGui::PopFont();
        if (!on.empty()) textDim("clic : aller à la variable");
        ImGui::EndTooltip();
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !on.empty()) {
            const MemSpan* best = on.front();
            for (auto* s2 : on) if (!s2->wordBit) { best = s2; break; }
            selectKey(RowKey{best->var, ""}, 2);
        }
    }
    ImGui::EndChild();
    ImGui::End();
}

void helpWindow() {
    if (!st.showHelp) return;
    ImGui::SetNextWindowSize(ImVec2(920 * S, 600 * S), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleColor(ImGuiCol_Text, v4(C_WHITE));
    bool vis = ImGui::Begin("Aide — XSY Studio###help", &st.showHelp, ImGuiWindowFlags_NoCollapse);
    ImGui::PopStyleColor();
    if (!vis) { ImGui::End(); return; }
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) st.showHelp = false;
    const char* sections[] = {"Démarrage rapide", "Raccourcis clavier", "Formules", "Étirer et dupliquer", "Tableaux, DDT et DFB", "Presse-papier et Excel", "Rechercher, remplacer, trier, filtrer", "Exporter le XSY", "Carte mémoire", "Projet XEF / ZEF", "Ladder (LD)", "Grafcet (SFC)", "Unités de programmation", "Chercher dans le code", "Copies avec substitution"};
    ImGui::BeginChild("##hnav", ImVec2(210 * S, 0), ImGuiChildFlags_Borders);
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##hs", "Rechercher une formule…", st.helpSearch, sizeof st.helpSearch);
    if (st.helpSearch[0]) st.helpSection = 2;
    for (int i = 0; i < IM_ARRAYSIZE(sections); ++i) {
        bool sel = st.helpSection == i;
        if (sel) ImGui::PushStyleColor(ImGuiCol_Text, v4(C_WHITE));
        if (ImGui::Selectable(sections[i], sel)) st.helpSection = i;
        if (sel) ImGui::PopStyleColor();
    }
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##hbody", ImVec2(0, 0), ImGuiChildFlags_Borders);
    ImGui::PushFont(fBig);
    ImGui::TextUnformatted(sections[st.helpSection]);
    ImGui::PopFont();
    ImGui::Separator();
    switch (st.helpSection) {
        case 0:
            helpText("1. Menu Fichier › Importer un fichier XSY… (ou glissez le fichier dans la fenêtre). Le fichier vient de Control Expert : Outils › Éditeur de données › clic droit › Exporter, format .XSY.");
            helpText("2. Toutes les variables s'affichent dans la grille. Cliquez sur le triangle à gauche d'un nom (ou Ctrl+→) pour déplier un tableau, une instance de DDT ou de DFB : chaque élément et chaque champ a sa ligne, à l'infini.");
            helpText("3. Éditez comme dans Excel : tapez directement dans une cellule, Entrée pour valider, Échap pour annuler, F2 ou double-clic pour modifier. Une cellule qui commence par = est une formule.");
            helpText("4. Étirez : la petite poignée noire en bas à droite de la sélection se glisse vers le bas. Elle crée de nouvelles variables numérotées, remplit des cellules ou agrandit un tableau.");
            helpText("5. Fichier › Exporter le XSY… (Ctrl+S) écrit le fichier, ou Copier le XSY complet pour le presse-papier. Importez-le ensuite dans Control Expert.");
            helpText("Couleurs : gris = normal ; cellule gris foncé = non modifiable (défini par le type) ; rouge = erreur (refusée par Control Expert) ; ambre = à vérifier. Survolez une cellule colorée pour lire le message.");
            break;
        case 1:
            shortcutTable({{"Ctrl+O / Ctrl+N", "Importer / nouveau fichier"}, {"Ctrl+S", "Exporter le XSY"}, {"Ctrl+Maj+C", "Copier le XSY complet"},
                           {"Ctrl+Z / Ctrl+Y", "Annuler / rétablir (illimité)"}, {"Flèches, Tab, Page↑/↓", "Se déplacer (Maj : étendre la sélection)"},
                           {"Ctrl+→ / Ctrl+←", "Déplier / replier la ligne"}, {"Entrée, F2, double-clic", "Modifier la cellule"}, {"Taper du texte", "Remplace le contenu de la cellule"},
                           {"Échap", "Annuler la saisie"}, {"Suppr", "Effacer les cellules sélectionnées"}, {"Ctrl+C / Ctrl+X / Ctrl+V", "Copier / couper / coller (compatible Excel, Bloc-notes)"},
                           {"Ctrl+Maj+V", "Coller les valeurs seules"}, {"Ctrl+Alt+V", "Coller comme nouvelles variables (choix des colonnes)"},
                           {"Ctrl+D / Ctrl+Maj+D", "Dupliquer la sélection / dupliquer le groupe × N"}, {"Ctrl+B", "Remplir vers le bas"}, {"Ctrl++ / Ctrl+-", "Insérer / supprimer une ligne"},
                           {"Ctrl+A", "Tout sélectionner"}, {"Ctrl+F / Ctrl+H", "Rechercher / remplacer"}, {"Ctrl+M", "Carte mémoire"}, {"Ctrl+Maj+T", "Trier…"}, {"Ctrl+Maj+L", "Filtrer la colonne / effacer les filtres"}, {"F1", "Cette aide"},
                           {"Clic droit (cellule)", "Menu : insérer, dupliquer, taille du tableau, attributs…"}, {"Clic droit (en-tête)", "Afficher / masquer les colonnes"}});
            break;
        case 2: {
            helpText("Une cellule qui commence par = contient une formule. Séparateur ; (ou , si aucun ;). Références : A14, $A$14 (fixe), plages A2:A10. Quand la ligne visée est repliée, la référence s'affiche par son chemin : {GW_REQ[1].ESCLAVE}D. Les références suivent la cellule visée même si l'on replie, déplie ou insère des lignes. Noms français ou anglais acceptés.");
            std::string q = toUpper(st.helpSearch);
            if (ImGui::BeginTable("##fd", 4, ImGuiTableFlags_BordersInner | ImGuiTableFlags_BordersOuter | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, ImVec2(0, ImGui::GetContentRegionAvail().y - 40 * S))) {
                ImGui::TableSetupColumn("Fonction", ImGuiTableColumnFlags_WidthFixed, 230 * S);
                ImGui::TableSetupColumn("Rôle", ImGuiTableColumnFlags_WidthStretch, 1.0f);
                ImGui::TableSetupColumn("Exemple → résultat", ImGuiTableColumnFlags_WidthStretch, 1.3f);
                ImGui::TableSetupColumn("##c", ImGuiTableColumnFlags_WidthFixed, 70 * S);
                ImGui::TableSetupScrollFreeze(0, 1);
                ImGui::TableHeadersRow();
                int i = 0;
                for (auto& d : functionDocs()) {
                    std::string all = toUpper(std::string(d.name) + " " + d.alias + " " + d.description + " " + d.category);
                    if (!q.empty() && all.find(q) == std::string::npos) continue;
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0); ImGui::PushFont(fMono); ImGui::TextWrapped("%s", d.name); ImGui::PopFont();
                    if (d.alias[0]) { ImGui::PushStyleColor(ImGuiCol_Text, v4(C_DIM)); ImGui::TextWrapped("aussi : %s", d.alias); ImGui::PopStyleColor(); }
                    ImGui::TableSetColumnIndex(1); ImGui::TextWrapped("%s", d.description);
                    ImGui::TableSetColumnIndex(2); ImGui::PushFont(fMono); ImGui::TextWrapped("%s", d.example); ImGui::PopFont();
                    ImGui::TableSetColumnIndex(3);
                    ImGui::PushID(i++);
                    if (ImGui::SmallButton("Copier")) {
                        std::string ex = d.example;
                        size_t arrow = ex.find(" →");
                        ImGui::SetClipboardText((arrow == std::string::npos ? ex : ex.substr(0, arrow)).c_str());
                        toast("Exemple copié : collez-le dans une cellule.");
                    }
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
            textDim("Astuce : sélectionnez deux cellules (ANT05, ANT07) puis étirez : le pas de 2 est repris (ANT09, ANT11…).");
            break;
        }
        case 3:
            helpText("La poignée : le petit carré noir en bas à droite de la sélection. Glissez-la vers le bas ; une infobulle montre ce qui va être créé. Maintenez Ctrl pour copier sans incrémenter.");
            helpText("Sur des variables, avec la colonne Nom sélectionnée : de NOUVELLES variables sont créées sous la sélection. Le dernier nombre du nom est incrémenté (DI_ANT05_DEF_DISJ → DI_ANT06_DEF_DISJ), de même l'adresse (dernier champ : %I0.2.33 → %I0.2.34) et le commentaire. Le type, les attributs et les valeurs initiales sont recopiés.");
            helpText("Sur le dernier élément d'un tableau : le tableau est AGRANDI (ARRAY[1..22] → ARRAY[1..25]) et les nouvelles valeurs suivent la série.");
            helpText("Ailleurs : les cellules sous la sélection sont remplies (comme Excel). Nombres : progression (1, 2, 3 ou le pas des deux premières). Textes numérotés : le dernier nombre avance en gardant les zéros (ANT05 → ANT06). Formules : les références relatives se décalent, N() vaut 1, 2, 3…");
            helpText("Dupliquer × N (Ctrl+Maj+D) : sélectionnez une variable ou un groupe de lignes (ex. toutes les variables d'une antenne), puis choisissez le nombre de copies. Chaque nombre du nom, de l'adresse et du commentaire est repéré (‹1›, ‹2›…) et reçoit une règle : Suite (E1, E2 → E3, E4 : le groupe continue), + pas à chaque copie (ANT13 → ANT14, ANT15), Identique, Formule, ou Comme le nom (« Antenne 13 » suit ANT13).");
            helpText("Adresses : « À la suite » continue chaque zone en tenant compte de la taille du type (%MW10.15 → %MW11.0 ; un DINT occupe 2 mots ; un tableau de 160 EBOOL en %M1000 → %M1160), ou une règle par nombre, par exemple mot =10+ENT(R/16) et bit =MOD(R;16).");
            helpText((std::string("Variables des formules : ") + groupFormulaHelp()).c_str());
            helpText("Ctrl+D duplique la sélection une fois, juste en dessous, avec les règles par défaut. Les noms déjà pris reçoivent le suffixe _2 ; les adresses déjà utilisées sont signalées dans l'aperçu.");
            break;
        case 4:
            helpText("Tableaux : ARRAY[a..b] OF type (et ARRAY[a..b,c..d] à plusieurs dimensions). Dépliez pour voir chaque élément [i], sa valeur initiale et son commentaire. Clic droit › Changer la taille du tableau… ou étirez le dernier élément. Clic droit sur un élément › Insérer / supprimer un élément décale les valeurs suivantes.");
            helpText("Instances de DDT : les champs viennent de la définition du DDT dans le fichier (section DDTSource). Leur type est fixé par le DDT ; la valeur initiale et le commentaire de chaque champ se modifient pour cette instance.");
            helpText("Commentaires des éléments : chaque case d'un tableau (et chaque champ d'une instance) peut avoir son propre commentaire. En gris : le commentaire hérité du type ; tapez par-dessus pour le remplacer, effacez pour revenir au type. Étirer la colonne Commentaire sur les éléments numérote les textes (Voyant 1, Voyant 2…).");
            helpText("Instances de DFB : les entrées, sorties et variables publiques sont affichées avec leur valeur initiale ; les variables privées ne sont pas modifiables dans Control Expert, elles ne sont pas montrées.");
            helpText("Types absents du fichier (DDT/DFB de bibliothèque, blocs comme TON) : signalés en ambre, sans blocage. Les définitions DDT/DFB et leur code ST sont recopiés tels quels à l'export.");
            break;
        case 5:
            helpText("Copier (Ctrl+C) met la sélection en texte tabulé : collez-la dans Excel ou le Bloc-notes. Coller (Ctrl+V) accepte un tableau copié depuis Excel (tabulations) ou un fichier texte (une valeur par ligne, ou des « ; »).");
            helpText("Coller remplit à partir de la cellule active ; si vous collez des noms au-delà de la dernière ligne, de nouvelles variables sont créées. Les cellules non modifiables sont ignorées et comptées.");
            helpText("Ctrl+Alt+V : coller comme nouvelles variables, en choisissant pour chaque colonne collée s'il s'agit du nom, du type, de l'adresse, de la valeur initiale ou du commentaire.");
            helpText("Un texte XSY copié depuis un autre fichier (balises <variables …>) est reconnu : ses variables sont ajoutées, renommées si le nom existe déjà.");
            break;
        case 6:
            helpText("Ctrl+F ouvre la recherche, Ctrl+H la recherche et le remplacement. Options : respecter la casse, mot entier, expression régulière, colonne précise, et recherche dans les éléments repliés (valeurs initiales des tableaux et des DDT). Cliquez un résultat pour l'afficher : les parents se déplient. Remplacer tout s'annule d'un seul Ctrl+Z.");
            helpText("Dans la sélection : sélectionnez une plage (plusieurs lignes et/ou colonnes) puis Ctrl+F ou Ctrl+H — la case « Dans la sélection seulement » est cochée et la plage est figée (teintée en jaune pâle dans la grille), même quand le curseur saute d'un résultat à l'autre. « Reprendre la sélection actuelle » change de plage. Les éléments repliés d'une variable sélectionnée sont compris dans la plage.");
            helpText("Trier : petit triangle à droite de chaque en-tête de colonne (clic : croissant, puis décroissant), ou clic droit sur l'en-tête (trier toute la liste, seulement la sélection, tri personnalisé, revenir à l'ordre d'import), ou Édition › Trier… (Ctrl+Maj+T) pour trier sur 3 colonnes. Ordre naturel (E2 avant E10), nombres comparés comme des nombres, cellules vides en dernier, adresses par zone puis position réelle. Les éléments restent sous leur variable ; l'ordre change aussi dans le XSY exporté ; Ctrl+Z annule.");
            helpText("Filtrer (comme le filtre automatique d'Excel) : petit entonnoir à gauche du triangle de tri dans chaque en-tête, clic droit › Filtrer…, ou Ctrl+Maj+L sur la colonne courante. Cochez les valeurs à garder (ex. Type = EBOOL et INT seulement ; « (Vides) » pour les cellules vides), et/ou posez jusqu'à deux conditions reliées par Et / Ou : contient, commence par (adresse commence par %I0.3), est supérieur ou égal à (adresse ≥ %MW100, comparée par zone et position), expression régulière, est vide…");
            helpText("Les filtres de plusieurs colonnes se combinent (et avec la liste de gauche). Une colonne filtrée est soulignée en bleu, la barre d'état indique « Filtres : … · 120 / 667 variables » avec un bouton pour tout effacer (aussi Affichage › Effacer tous les filtres, ou Ctrl+Maj+L). Remplir vers le bas, copier, supprimer et Rechercher / remplacer ne touchent que les lignes affichées (case « Seulement les variables affichées », cochée d'office quand un filtre est actif). Aller à une variable masquée efface les filtres.");
            break;
        case 7:
            helpText("Fichier › Exporter le XSY… écrit un fichier UTF-8 avec fins de ligne Windows, identique à l'original pour tout ce qui n'a pas été modifié (vérifié octet par octet). Les variables modifiées sont réécrites dans le format de Control Expert.");
            helpText("S'il reste des erreurs (rouge), l'export se fait quand même mais un message vous prévient : Control Expert refusera probablement ces lignes.");
            helpText("À vérifier lors du premier import d'un fichier qui contient des valeurs initiales ajoutées par XSY Studio : l'ordre des balises variableInit / instanceElementDesc suit la DTD 41 telle que nous la connaissons.");
            break;
        case 8:
            helpText("Affichage › Carte mémoire (Ctrl+M) montre où chaque variable adressée est rangée, zone par zone : %M (bits), %MW avec %MD et %MF (qui occupent 2 mots à partir du même numéro), %KW, %S / %SW, et les entrées/sorties topologiques.");
            helpText("Chaque case est un mot (ou un bit pour %M) : gris clair = libre, bleu = occupé, petits carrés = bits %MWi.j utilisés, ambre = chevauchement. Survolez une case pour voir les variables, cliquez pour aller à la variable dans la grille. Les grandes plages vides sont résumées sur une ligne.");
            helpText("Taille occupée : INT 1 mot, DINT/REAL/TIME 2, LREAL/DT 4, STRING[n] (n+1)/2, tableaux = nombre d'éléments × taille, DDT = somme des champs (BOOL/BYTE sur 1 octet, champs de 2 octets ou plus alignés sur un mot). Sur M580 l'alignement des DDT peut être plus large : leur taille est alors un minimum.");
            helpText("Un chevauchement (ex. un DINT en %MW100 et un INT en %MW101, ou un EBOOL dans un tableau de %M) est signalé en ambre dans la colonne Adresse et listé en haut de la carte. Un mot et ses bits (%MW10 et %MW10.3) ne sont pas signalés : c'est un usage courant. Pour les entrées/sorties, seules les adresses identiques sont comparées.");
            helpText("Onglet E/S, et bouton « Liste des variables » des zones mémoire : les variables en arbre. Les E/S sont regroupées par module (rack.module, ex. 0.3 pour %I0.3.x et %IW0.3.x, avec le détail %I ×44 · %IW ×4), les voies triées dans l'ordre. Chaque tableau ou DDT se déplie jusqu'à ses éléments avec leur adresse calculée (%MW203 pour l'élément [3] d'un tableau d'INT en %MW200 ; tableaux de BYTE : octet 0 / octet 1 de chaque mot ; champs de DDT : adresse estimée, notée ≈). Filtre, Tout déplier / Tout replier, clic sur une ligne : aller à la ligne dans la grille.");
            helpText("« Chercher N mots libres à partir de… » donne la première plage libre assez grande (départ pair en option pour les DINT et REAL), la surligne et permet de copier son adresse. La duplication d'un groupe signale aussi les adresses qui chevauchent des variables existantes.");
            break;
        case 9:
            helpText("Deux onglets en haut de la fenêtre : « Variables (XSY) » pour un fichier de variables, « Projet (XEF / ZEF) » pour un programme complet exporté de Control Expert (Fichier › Exporter le projet, format .XEF ou .ZEF). Ouvrir un XEF ou un ZEF bascule tout seul sur l'onglet Projet ; chaque onglet garde son fichier et ses modifications.");
            helpText("L'arbre de gauche montre tout le projet : configuration matérielle (lecture), variables (la même grille que l'onglet XSY : formules, étirement, filtres…), DDT, DFB, sections par tâche dans l'ordre d'exécution (ST, LD, SFC), fonctions de bibliothèque utilisées. Clic droit sur une section ou un type : renommer, dupliquer, monter / descendre, exporter, supprimer.");
            helpText("Sections : + Section ST / LD / SFC (placée juste après la section choisie), Dupliquer (ST et LD), Renommer, Supprimer, ↑ ↓ pour changer l'ordre d'exécution. Le code ST s'édite dans un éditeur coloré (numéros de ligne, survol d'une variable : type, adresse, commentaire). « Copier la sélection vers… » ajoute les lignes choisies à la fin d'une autre section, d'une action / transition SFC ou du code d'un DFB.");
            helpText("DDT : tableau des champs (nom, type, valeur initiale, commentaire ; ajouter, monter, descendre, supprimer). DFB : un onglet par famille de variables — Entrées, Sorties, Entrées/sorties (broches numérotées automatiquement), Publiques, Privées — et un onglet Code. Renommer un type met à jour les variables et les champs qui l'utilisent.");
            helpText("Importer DDT / DFB… lit n'importe quel fichier Control Expert qui en contient (.XDD, .XDB, .XEF, .ZEF, .XSY) ; Exporter le type… écrit un .XDD (DDT) ou un .XDB (DFB, avec les DDT dont il a besoin).");
            helpText("Vue XML (expert) : le texte exact de l'élément, modifiable, vérifié avant d'être appliqué. Annuler / Rétablir (Ctrl+Z / Ctrl+Y) couvrent toutes les opérations du projet.");
            helpText("Export : Exporter le XEF… écrit un .XEF ou un .ZEF selon l'extension choisie. Ce qui n'a pas été modifié est réécrit à l'octet près. À la réimportation, Control Expert recalcule les DFB modifiés ; contrôlez-les avec Générer le projet.");
            break;
        case 10:
            helpText("Ladder : choisissez un outil en haut du schéma (contact NO, NF, front montant P, front descendant N, bobine, bobine S, bobine R, liaison horizontale, liaison verticale, gomme), puis cliquez dans la grille. Après un contact ou une bobine, tapez la variable : des propositions viennent de la table des variables (BOOL et EBOOL d'abord). Une bobine est reliée automatiquement au dernier élément de sa ligne.");
            helpText("OU (branches en parallèle) : placez le second contact sur la ligne du dessous, puis l'outil Liaison verticale sur la cellule du haut, à l'endroit où les branches se rejoignent : la liaison part du bord droit de cette cellule vers la ligne du dessous. La liaison horizontale se trace aussi en glissant la souris.");
            helpText("Clic sur une cellule (outil Sélection) : son type, sa variable et sa liaison verticale se modifient à droite ; flèches pour se déplacer, Suppr pour effacer, Entrée pour saisir la variable. Clic droit : insérer ou supprimer une ligne. Les blocs (TON, TP, DFB…) et commentaires existants sont conservés et suivent les lignes insérées ; leurs paramètres (ex. PT = t#2s) se modifient dans le panneau de droite. Le panneau liste aussi ce qui est à corriger (variable manquante, bobine reliée à rien).");
            break;
        case 11:
            helpText("Grafcet : + Étape ajoute une étape et sa transition après l'étape choisie (cliquez une étape dans le graphe pour la choisir). Renommer dans le champ Étape, Initiale, Supprimer l'étape, + Action… (N, P1, P0, S, R) ; cliquez une action ou une transition du graphe pour écrire son code ST à droite. Une condition de transition est une expression ST (ex. GEN_REPRISE_DEMANDEE AND NOT GEN_DEF_AU). « Renvoi vers » choisit l'étape visée en fin de séquence.");
            helpText("L'éditeur de Grafcet traite les séquences simples (une colonne d'étapes terminée par un renvoi). Un Grafcet avec divergences ET / OU s'affiche, ses actions et conditions se modifient, et sa structure se modifie par la vue XML.");
            break;
        case 12:
            helpText("Les unités de programmation (ZEF / XEF de M580 avec unités) apparaissent dans l'arbre, dans la tâche, à leur place dans l'ordre d'exécution, entre les sections : UNITÉ NOM (nombre de sections). La flèche déplie ses sections ; un clic sur son nom ouvre la vue de l'unité.");
            helpText("Vue de l'unité : onglets Publiques et Privées (et Entrées / Sorties si l'unité en a). Ce sont les mêmes grilles que la table des variables (onglet XSY) : formules, étirer, Dupliquer, Dupliquer × N avec ses règles et formules, Taille du tableau, déplier les tableaux et DDT, filtres de colonnes, tri, Rechercher / Remplacer (Ctrl+F / Ctrl+H), commentaires et valeurs des éléments. Ctrl+Z annule dans la grille ; « Annuler » du projet défait toutes les modifications faites pendant la visite. Les variables publiques se lisent ailleurs sous la forme UNITÉ.VARIABLE. Onglet Sections : la liste dans l'ordre d'exécution (double-clic : ouvrir) ; onglet XML : le texte complet de l'unité.");
            helpText("+ Unité crée une unité (avec une section ST « Principal ») juste après l'élément choisi. Clic droit sur une unité : renommer, monter / descendre, nouvelle section ST / LD / SFC dans l'unité, supprimer (avec ses sections). Les sections d'une unité se créent, dupliquent, renomment et déplacent comme les autres ; un même nom de section peut exister dans plusieurs unités.");
            helpText("Une section peut être dans une unité ou hors unité (directement dans la tâche). Clic droit sur une section, « Déplacer vers » : hors unité, ou dans l'unité choisie (à la fin de ses sections). Pensez aux variables privées : une section sortie de son unité ne les voit plus. Ctrl+Z annule.");
            break;
        case 13:
            helpText("Ctrl+F dans l'onglet Projet (hors grille des variables) ouvre « Rechercher dans le code » : tout le code est parcouru (sections ST, actions et transitions SFC, code des DFB, sections des unités, contacts / bobines / blocs des schémas LD). Commentaires et chaînes sont ignorés, ainsi que les noms de paramètres d'un appel (IN :=).");
            helpText("Mode Variable / membre : WCOMM trouve WCOMM, WCOMM[3], WCOMM[i].0 et UNITÉ.WCOMM ; WCOMM[3] seulement l'élément 3 ; WCOMM[*].0 le bit 0 de tous les éléments ; MOTEUR.ETAT un membre ; .ETAT le membre ETAT de n'importe quelle variable (tous les DDT). Mode Texte : recherche littérale, commentaires compris.");
            helpText("Les résultats sont groupés par section ; un clic ouvre la section et sélectionne l'accès (ou la cellule du schéma LD). Remplacer : cochez les occurrences voulues, tapez le remplacement, « Remplacer les cochées » (une seule annulation pour tout). « Chercher dans la table des variables » lance la recherche de la grille.");
            break;
        case 14:
            helpText("« Copies ×N… » (barre d'outils, clic droit sur une section, ou au-dessus du code) fait plusieurs copies avec des variables différentes. Une ligne par copie ; chaque colonne remplace un fragment de texte (ex. MESD6 → MESD7, ANT01 → ANT02). Les remplacements sont faits ensemble (A1↔A2 s'échangent bien), sans tenir compte des majuscules ; cochez « Mots entiers seulement » pour ne pas toucher les morceaux de noms.");
            helpText("Trois façons : copier une section entière (ST, LD ou Grafcet : code, contacts, blocs, noms d'étapes) vers de nouvelles sections, dans l'unité de votre choix ; ajouter un bout de code ST à la fin de plusieurs sections existantes ; créer de nouvelles sections ST avec ce code. Depuis l'éditeur, le code proposé est la sélection (ou tout le bloc).");
            helpText("Proposer : ajoute les morceaux de noms numérotés trouvés dans le code. Remplir en série : ligne 1 = fragment + 1, ligne 2 = + 2… (ANT01 → ANT02, ANT03 ; E64A → E64B, E64C). Coller depuis Excel : une ligne par copie, une colonne par fragment, avec en option une première colonne pour le nom de la section (ou la section cible).");
            helpText("L'aperçu montre le code de la copie choisie et les noms inconnus du projet que la substitution a créés (variable non déclarée, membre public absent d'une unité) : à déclarer ou à corriger avant de créer. La colonne État signale les noms invalides ou déjà pris. Ctrl+Z défait toutes les copies d'un coup.");
            helpText("Clic droit : dans le code ST (section, action / transition SFC, DFB) → couper, copier, coller, « Copies ×N de la sélection », « Copier la sélection vers », « Chercher … dans le code », et le menu de la section ; dans un schéma LD (sur une cellule) ou un Grafcet → « Copies ×N de cette section » et le menu de la section.");
            helpText("Où insérer (code ajouté à des sections existantes) : à la fin, au début, à la ligne N (les mêmes lignes dans chaque section), juste après la sélection, ou aux mêmes lignes (les copies prennent la place des lignes d'origine, qui descendent). Depuis une sélection, les copies vont par défaut dans la même section, juste après la sélection, dans l'ordre des lignes ; « Toutes dans … » remet toutes les copies dans la section d'origine.");
            helpText("Paquets : dans le code ST, Ctrl + glisser ajoute un paquet de lignes (surligné en ambre), Ctrl + clic ajoute ou retire une ligne ; une sélection faite avant devient le premier paquet. Échap ou « Effacer les paquets » les retire ; ils disparaissent aussi dès que le code change. « Copies ×N des X paquets » copie tous les paquets ensemble (un éditeur par paquet dans la fenêtre) : à la fin (copie 1 = tous les paquets, puis copie 2…), juste après chaque paquet (sous chaque paquet, ses copies 1, 2, 3…), ou aux mêmes lignes (avant chaque paquet).");
            helpText("Remplacements bruts : « + Remplacement brut » remplace un texte exact (majuscules comprises), en dernier, dans le résultat de chaque copie : utile pour un changement simple sans fragment (ex. « := FALSE » → « := TRUE »). Remplacer par : texte ou =formule (N(), $PARAMÈTRES). Copies : vide = toutes, ou 2 / 1,3-5 pour certaines copies seulement. Case Regex : expression régulière, $1 $2… reprennent les groupes (MW(\\d+) → MD$1).");
            helpText("Choisir une variable : le bouton « … » à côté d'un fragment ouvre la liste des noms du code source avec une recherche (tapez une partie du nom, Entrée prend le premier). La section cible (ajout de code) a aussi sa recherche.");
            helpText("Formules : une case (nom, fragment) qui commence par = est calculée pour chaque copie, comme dans la grille, avec N() = numéro de la copie (1, 2…). Ex. =CONCAT(\"ANT\";TEXTE(N()+1;\"00\")) donne ANT02, ANT03… ; =100+N() donne 101, 102…");
            helpText("Paramètres : « + Paramètre » crée un $NOM (valeur : nombre, texte, ou =formule avec N()) utilisable dans toutes les formules de la fenêtre : noms, fragments, indices. Ex. $PAS = 10, $BASE = =100*N(), fragment =CONCAT(\"ANT\";TEXTE($BASE;\"000\")).");
            helpText("Aide à la saisie : en tapant dans le code ST (sections, actions et transitions SFC, DFB, sections d'unités), une liste propose les variables et, après un point, les membres : champs de DDT, entrées / sorties / publiques d'une instance de DFB, broches des blocs (TON.Q, CTU.CV…), variables publiques d'une unité (UNITE.VAR), bits d'un entier (.0…). Profondeur illimitée : ANT01.Q_POMPE.MESURES[i].VALEUR. Tab valide (ou clic), ↑ ↓ choisissent, Échap ferme, Ctrl+Espace ouvre la liste à tout moment. Dans une unité : ses variables d'abord ; dans un DFB : ses paramètres et variables. Rien n'est proposé dans les commentaires et les chaînes. Même aide pour la variable d'un contact / d'une bobine LD et les broches des blocs LD.");
            helpText("Zoom : Ctrl + molette dans le code ST, l'aperçu et le code de la fenêtre Copies, un schéma LD ou un Grafcet ; Ctrl+0 ou un clic sur le pourcentage revient à 100 %. Quand une fenêtre (Copies, Rechercher, Aide…) est ouverte, ce qui est dessous devient un peu transparent, d'autant plus qu'il y a de fenêtres empilées.");
            helpText("Indices de tableaux : « + Indices d'un tableau… » ouvre la liste des tableaux du code (avec recherche). Ses indices d'origine s'affichent (nombre d'accès, valeur dans les premières copies). Réglage pour tout le tableau, et pour chaque indice si besoin : À la suite (+ N() × étendue des indices d'origine : [2] [3] → [4] [5], puis [6] [7]), Pas (+ N() × pas, ex. 10 ou $PAS), Constante (même indice partout, ou =50+N()), Formule (INDICE() = indice d'origine, N(), $MIN, $MAX, $NB, $ETENDUE, $RANG = rang de l'indice, vos $PARAMÈTRES), Inchangé. Un indice calculé (WCOMM[I]) devient WCOMM[I + 10] si le réglage ajoute une constante ; sinon il est laissé tel quel et signalé. Seule la première dimension change ; code, contacts et blocs LD sont concernés.");
            break;
    }
    ImGui::EndChild();
    ImGui::End();
}

#include "project_ui.inc"

// ------------------------------------------------------------------ raccourcis globaux

void globalShortcuts() {
    ImGuiIO& io = ImGui::GetIO();
    if (ImGui::IsKeyPressed(ImGuiKey_F1, false)) { st.showHelp = !st.showHelp; st.helpSection = 0; }
    if (!io.KeyCtrl) return;
    bool textActive = ImGui::GetIO().WantTextInput && !st.editing;
    if (ImGui::IsKeyPressed(ImGuiKey_O, false)) guardThen(Pending::Open);
    if (ImGui::IsKeyPressed(ImGuiKey_N, false)) guardThen(Pending::New);
    if (!st.hasSheet) return;
    if (ImGui::IsKeyPressed(ImGuiKey_S, false)) chooseAndExport();
    if (ImGui::IsKeyPressed(ImGuiKey_F, false)) openFind(false);
    if (ImGui::IsKeyPressed(ImGuiKey_H, false)) openFind(true);
    if (ImGui::IsKeyPressed(ImGuiKey_M, false)) st.showMap = !st.showMap;
    if (io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_T, false)) openSortDialog(curColId());
    if (io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_L, false) && !textActive) {   // comme Excel : filtres oui / non
        if (st.sheet.activeColumnFilters() > 0) clearAllFilters();
        else openFilterLater = curColId();
    }
    if (!textActive && !st.editing) {
        bool projUndoKeys = gTab == 1 && P.node != ProjUI::N_VARS && UG.active.empty();
        if (ImGui::IsKeyPressed(ImGuiKey_Z, true)) { if (projUndoKeys) projUndo(false); else cmdUndo(); }
        if (ImGui::IsKeyPressed(ImGuiKey_Y, true)) { if (projUndoKeys) projUndo(true); else cmdRedo(); }
    }
}

} // namespace

// ------------------------------------------------------------------ API

void init(float dpiScale) {
    S = dpiScale > 0 ? dpiScale : 1.0f;
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;   // la grille gère le clavier elle-même
    static const ImWchar ranges[] = {0x0020, 0x017F, 0x2000, 0x206F, 0x20AC, 0x20AC, 0x2190, 0x21FF, 0x2200, 0x22FF, 0x25A0, 0x25FF, 0};
    ImFontConfig cfg;
    cfg.FontDataOwnedByAtlas = false;
    cfg.OversampleH = 2;
    fSans = io.Fonts->AddFontFromMemoryTTF((void*)font_sans_regular, (int)font_sans_regular_size, 15.0f * S, &cfg, ranges);
    fBold = io.Fonts->AddFontFromMemoryTTF((void*)font_sans_semibold, (int)font_sans_semibold_size, 15.0f * S, &cfg, ranges);
    fMono = io.Fonts->AddFontFromMemoryTTF((void*)font_mono_regular, (int)font_mono_regular_size, 14.0f * S, &cfg, ranges);
    fBig = io.Fonts->AddFontFromMemoryTTF((void*)font_sans_semibold, (int)font_sans_semibold_size, 24.0f * S, &cfg, ranges);
    io.FontDefault = fSans;
    applyTheme();
    loadRecent();
    updateTitle();
}

void openPath(const std::string& path) { guardThen(Pending::OpenRecent, path); }

// Fenêtres de dialogue ouvertes : ce qui est dessous devient un peu transparent, d'autant plus
// qu'il y a de dialogues empilés au-dessus (profondeur). Une fenêtre non modale ne fait pas
// pâlir la fenêtre où l'on travaille (celle qui a le focus).
void afterRender() {
    ImGuiContext& g = *GImGui;
    auto isDialog = [](ImGuiWindow* w) {
        if (w->Flags & ImGuiWindowFlags_Modal) return true;
        if (w->Flags & (ImGuiWindowFlags_Popup | ImGuiWindowFlags_Tooltip | ImGuiWindowFlags_ChildWindow | ImGuiWindowFlags_ChildMenu)) return false;
        return !(w->Flags & ImGuiWindowFlags_NoBringToFrontOnFocus);
    };
    ImGuiWindow* focus = g.NavWindow ? g.NavWindow->RootWindow : nullptr;
    std::vector<ImGuiWindow*> roots;
    for (ImGuiWindow* w : g.Windows)
        if (w->Active && !w->Hidden && w->RootWindow == w) roots.push_back(w);
    std::map<ImGuiWindow*, float> alpha;
    for (size_t i = 0; i < roots.size(); ++i) {
        int depth = 0;
        for (size_t j = i + 1; j < roots.size(); ++j) {
            ImGuiWindow* d = roots[j];
            if (!isDialog(d)) continue;
            if (!(d->Flags & ImGuiWindowFlags_Modal) && roots[i] == focus) continue;
            ++depth;
        }
        if (depth > 0) alpha[roots[i]] = std::max(0.45f, std::pow(0.8f, (float)depth));
    }
    if (alpha.empty()) return;
    for (ImGuiWindow* w : g.Windows) {
        if (!w->Active || w->Hidden || !w->DrawList) continue;
        auto it = alpha.find(w->RootWindow);
        if (it == alpha.end()) continue;
        float a = it->second;
        for (ImDrawVert& v : w->DrawList->VtxBuffer) {
            unsigned int ca = (v.col >> IM_COL32_A_SHIFT) & 0xFF;
            v.col = (v.col & ~IM_COL32_A_MASK) | ((ImU32)(ca * a + 0.5f) << IM_COL32_A_SHIFT);
        }
    }
}

void frame() {
    for (auto& f : plat::takeDroppedFiles()) { openPath(f); break; }
    globalShortcuts();
    mainMenu();
    tabBar();
    if (gTab == 1) projectScreen();
    else if (st.hasSheet) editorScreen();
    else homeScreen();
    dialogs();
    if (st.hasSheet) findWindow();
    if (st.hasSheet) memoryMapWindow();
    helpWindow();
}

bool requestQuit() {
    if (st.quitOk) return true;
    bool xsyMod = gTab == 0 ? (st.hasSheet && st.sheet.modified) : (gOther.hasSheet && gOther.sheet.modified);
    bool prMod = projModified();
    if (!xsyMod && !prMod) return true;
    if (!curModified()) switchTab(gTab == 0 ? 1 : 0);
    guardThen(Pending::Quit);
    return false;
}

bool quitConfirmed() { return st.quitOk; }

void shutdown() {}

} // namespace app
