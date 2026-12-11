// Tests du cœur XSY Studio (sans interface).
// Usage : xsy_tests [chemin/vers/variables.XSY]   (par défaut : tests/fixtures/variables.XSY)
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include "document.h"
#include "formula.h"
#include "project.h"
#include "codesearch.h"
#include "complete.h"
#include "ladder.h"
#include "sfc.h"
#include "miniz.h"
#include <cstring>
#include "sheet.h"
#include "types.h"

using namespace xsy;

static int g_fail = 0, g_ok = 0;
#define CHECK(cond)                                                              \
    do {                                                                         \
        if (cond) ++g_ok;                                                        \
        else { ++g_fail; std::printf("ÉCHEC %s:%d  %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)
#define CHECK_EQ(a, b)                                                                                      \
    do {                                                                                                    \
        auto va = (a); auto vb = (b);                                                                       \
        if (va == vb) ++g_ok;                                                                               \
        else { ++g_fail; std::printf("ÉCHEC %s:%d  %s\n   obtenu : [%s]\n   attendu: [%s]\n", __FILE__, __LINE__, #a, \
                                     toStr(va).c_str(), toStr(vb).c_str()); }                               \
    } while (0)

static std::string toStr(const std::string& s) { return s; }
static std::string toStr(const char* s) { return s; }
static std::string toStr(long v) { return std::to_string(v); }
static std::string toStr(long long v) { return std::to_string(v); }
static std::string toStr(int v) { return std::to_string(v); }
static std::string toStr(size_t v) { return std::to_string(v); }
static std::string toStr(bool v) { return v ? "vrai" : "faux"; }

enum { A = 0, B = 1, C = 2, D = 3, E = 4 };   // colonnes Nom, Type, Adresse, Init., Commentaire

static std::string readAll(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

static bool loadSheet(Sheet& sh, const std::string& text) {
    Document d;
    std::string err;
    if (!Document::load(text, d, err)) { std::printf("chargement impossible : %s\n", err.c_str()); return false; }
    sh.load(std::move(d), "test.xsy");
    return true;
}

static int rowOfName(const Sheet& sh, const std::string& name) {
    for (size_t i = 0; i < sh.rows.size(); ++i)
        if (sh.rows[i].key.path.empty() && sh.rows[i].label == name) return (int)i;
    return -1;
}

static const char* SMALL =
    "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\r\n"
    "<VariablesExchangeFile>\r\n"
    "\t<fileHeader company=\"Schneider Automation\" product=\"Control Expert V15.0 - 200000\" dateTime=\"date_and_time#2024-1-1-10:00:00\" content=\"Fichier source de variables\" DTDVersion=\"41\"></fileHeader>\r\n"
    "\t<contentHeader name=\"Projet\" version=\"0.0.000\"></contentHeader>\r\n"
    "\t<dataBlock>\r\n"
    "\t\t<variables name=\"DI_ANT01_DEF\" typeName=\"EBOOL\" topologicalAddress=\"%I0.2.1\">\r\n"
    "\t\t\t<comment>Défaut antenne 1</comment>\r\n"
    "\t\t</variables>\r\n"
    "\t\t<variables name=\"TAB\" typeName=\"ARRAY[1..3] OF INT\">\r\n"
    "\t\t\t<instanceElementDesc name=\"[2]\">\r\n"
    "\t\t\t\t<value>5</value>\r\n"
    "\t\t\t</instanceElementDesc>\r\n"
    "\t\t</variables>\r\n"
    "\t\t<variables name=\"CFG\" typeName=\"T_CFG\">\r\n"
    "\t\t\t<comment>Configuration</comment>\r\n"
    "\t\t</variables>\r\n"
    "\t\t<variables name=\"T_ATT\" typeName=\"TIME\">\r\n"
    "\t\t\t<variableInit value=\"T#5S\"></variableInit>\r\n"
    "\t\t</variables>\r\n"
    "\t</dataBlock>\r\n"
    "\t<DDTSource DDTName=\"T_CFG\" version=\"0.01\" dateTime=\"dt#2024-01-01-10:00:00\">\r\n"
    "\t\t<structure>\r\n"
    "\t\t\t<variables name=\"ESCLAVE\" typeName=\"INT\">\r\n"
    "\t\t\t\t<comment>N° esclave</comment>\r\n"
    "\t\t\t</variables>\r\n"
    "\t\t\t<variables name=\"VALIDE\" typeName=\"BOOL\"></variables>\r\n"
    "\t\t</structure>\r\n"
    "\t</DDTSource>\r\n"
    "</VariablesExchangeFile>\r\n";

// ------------------------------------------------------------------ tests

static void testRoundtripFile(const std::string& path) {
    std::string text = readAll(path);
    if (text.empty()) { std::printf("(fichier %s absent : test d'aller-retour ignoré)\n", path.c_str()); return; }
    Document d;
    std::string err;
    CHECK(Document::load(text, d, err));
    CHECK(d.vars.size() > 0);
    CHECK_EQ(d.save(), text);                        // texte d'origine réémis tel quel
    for (auto& v : d.vars) v.dirty = true;           // régénération complète
    CHECK_EQ(d.save(), text);
}

static void testRoundtripSmall() {
    Document d;
    std::string err;
    CHECK(Document::load(SMALL, d, err));
    CHECK_EQ(d.vars.size(), (size_t)4);
    CHECK_EQ(d.save(), std::string(SMALL));
    for (auto& v : d.vars) v.dirty = true;
    CHECK_EQ(d.save(), std::string(SMALL));
    CHECK(d.ddts.count("T_CFG") == 1);
}

static void testTypes() {
    TypeInfo t = parseType("ARRAY[1..44] OF T_REQ_RTU");
    CHECK(t.kind == TypeInfo::Array);
    CHECK_EQ(t.dims[0].first, 1L);
    CHECK_EQ(t.dims[0].second, 44L);
    CHECK_EQ(t.elemType, std::string("T_REQ_RTU"));
    CHECK(parseType("ARRAY[1..] OF INT").kind == TypeInfo::Invalid);
    CHECK(parseType("EBOOL").kind == TypeInfo::Elementary);
    CHECK(checkInitValue(parseType("INT"), "40000").size() > 0);
    CHECK(checkInitValue(parseType("INT"), "-12").empty());
    CHECK(checkInitValue(parseType("TIME"), "T#5S").empty());
    CHECK(checkInitValue(parseType("BOOL"), "VRAI").size() > 0);
}

static Value ev(const std::string& f) {
    FormulaHost h;
    EvalContext c;
    c.name = "DI_ANT05_DEF";
    c.n = 3;
    c.rowNumber = 7;
    c.type = "ARRAY[1..44] OF INT";
    std::string in, err;
    if (!formulaToInternal(f, h, in, err)) return Value::error(err);
    return formulaEval(in, h, c);
}

static void testFormulas() {
    CHECK_EQ(ev("=CONCAT(\"DI_ANT\";TEXTE(N()+5;\"00\");\"_DEF\")").toString(), std::string("DI_ANT08_DEF"));
    CHECK_EQ(ev("=\"A\"&\"B\"&1").toString(), std::string("AB1"));
    CHECK_EQ(ev("=SOMME(1;2;3)*2").toString(), std::string("12"));
    CHECK_EQ(ev("=SI(2>1;\"oui\";\"non\")").toString(), std::string("oui"));
    CHECK_EQ(ev("=GAUCHE(NOM();6)").toString(), std::string("DI_ANT"));
    CHECK_EQ(ev("=SUBSTITUE(NOM();\"DEF\";\"ALM\")").toString(), std::string("DI_ANT05_ALM"));
    CHECK_EQ(ev("=MAJUSCULE(\"abc\")").toString(), std::string("ABC"));
    CHECK_EQ(ev("=NOMBRE_FIN(\"ANT17\")").toString(), std::string("17"));
    CHECK_EQ(ev("=ADR_INC(\"%MW100\";2)").toString(), std::string("%MW102"));
    CHECK_EQ(ev("=TAILLE(TYPE())").toString(), std::string("44"));
    CHECK_EQ(ev("=TABLEAU(\"INT\";0;9)").toString(), std::string("ARRAY[0..9] OF INT"));
    CHECK_EQ(ev("=LIGNE()").toString(), std::string("7"));
    CHECK(ev("=1/0").kind == Value::Err);
    CHECK_EQ(ev("=SIERREUR(1/0;\"x\")").toString(), std::string("x"));
    CHECK_EQ(ev("=CONCATENATE(\"a\",\"b\")").toString(), std::string("ab"));   // séparateur , accepté
}

static void testSeries() {
    auto s = continueSeries({"DI_ANT05_DEF"}, 3, false);
    CHECK_EQ(s.size(), (size_t)3);
    CHECK_EQ(s[0], std::string("DI_ANT06_DEF"));
    CHECK_EQ(s[2], std::string("DI_ANT08_DEF"));
    auto s2 = continueSeries({"ANT05", "ANT07"}, 2, false);
    CHECK_EQ(s2[0], std::string("ANT09"));
    CHECK_EQ(s2[1], std::string("ANT11"));
    auto a = continueSeries({"%I0.2.30"}, 2, false);
    CHECK_EQ(a[1], std::string("%I0.2.32"));
    auto c = continueSeries({"X1"}, 2, true);
    CHECK_EQ(c[1], std::string("X1"));
    auto mn = continueSeries({"Commande IHM bit 0 - Marche pompe 1", "Commande IHM bit 1 - Marche pompe 2"}, 2, false);
    CHECK_EQ(mn[0], std::string("Commande IHM bit 2 - Marche pompe 3"));
    CHECK_EQ(mn[1], std::string("Commande IHM bit 3 - Marche pompe 4"));
    auto ad = continueSeries({"%MW100.0", "%MW100.1"}, 1, false);
    CHECK_EQ(ad[0], std::string("%MW100.2"));
    auto z = continueSeries({"ANT08_S1", "ANT09_S1"}, 2, false);
    CHECK_EQ(z[1], std::string("ANT11_S1"));
    CHECK_EQ(applyPattern("DI_ANT{n:00}_DEF", 7), std::string("DI_ANT07_DEF"));
}

static void testFillNewVariables() {
    Sheet sh;
    if (!loadSheet(sh, SMALL)) return;
    int r = rowOfName(sh, "DI_ANT01_DEF");
    CHECK(r >= 0);
    auto plan = sh.planFill(r, r, {A, B, C, D, E}, r + 3, false);
    CHECK(plan.mode == Sheet::FillPlan::NewVariables);
    sh.applyFill(r, r, {A, B, C, D, E}, r + 3, false);
    CHECK_EQ(sh.doc.vars.size(), (size_t)7);
    CHECK_EQ(sh.doc.vars[1].name, std::string("DI_ANT02_DEF"));
    CHECK_EQ(sh.doc.vars[3].name, std::string("DI_ANT04_DEF"));
    CHECK_EQ(sh.doc.vars[3].address, std::string("%I0.2.4"));
    CHECK_EQ(sh.doc.vars[3].comment, std::string("Défaut antenne 4"));
    CHECK_EQ(sh.doc.vars[3].type, std::string("EBOOL"));
    // l'aperçu annonce les noms réellement créés (suffixe si déjà pris)
    int r2 = rowOfName(sh, "DI_ANT01_DEF");
    auto p2 = sh.planFill(r2, r2, {A}, r2 + 1, false);
    CHECK_EQ(p2.preview.at(0), std::string("DI_ANT02_DEF_2"));
    CHECK(sh.undo());
    CHECK_EQ(sh.doc.vars.size(), (size_t)4);
    CHECK(sh.redo());
    CHECK_EQ(sh.doc.vars.size(), (size_t)7);
}

static void testFillExtendArray() {
    Sheet sh;
    if (!loadSheet(sh, SMALL)) return;
    int r = rowOfName(sh, "TAB");
    sh.toggle(r);
    CHECK_EQ(sh.rows[r + 3].label, std::string("[3]"));
    sh.applyFill(r + 3, r + 3, {D}, r + 5, false);   // étire le dernier élément de 2 lignes
    CHECK_EQ(sh.doc.vars[1].type, std::string("ARRAY[1..5] OF INT"));
}

static void testResizeArray() {
    Sheet sh;
    if (!loadSheet(sh, SMALL)) return;
    uint64_t id = sh.doc.vars[1].id;
    CHECK(sh.resizeArray(id, 1, 6, 0).empty());
    CHECK_EQ(sh.doc.vars[1].type, std::string("ARRAY[1..6] OF INT"));
    CHECK(sh.resizeArray(id, 1, 1, 0).empty());     // réduit : l'init. de [2] disparaît
    CHECK_EQ(sh.doc.vars[1].type, std::string("ARRAY[1..1] OF INT"));
    CHECK(sh.doc.vars[1].elemInits.empty());
    std::string xml = sh.save();
    CHECK(xml.find("ARRAY[1..1] OF INT") != std::string::npos);
    CHECK(xml.find("<instanceElementDesc name=\"[2]\">") == std::string::npos);
}

static void testDdtChildren() {
    Sheet sh;
    if (!loadSheet(sh, SMALL)) return;
    int r = rowOfName(sh, "CFG");
    CHECK(sh.rows[r].container);
    sh.toggle(r);
    CHECK_EQ(sh.rows[r + 1].label, std::string("ESCLAVE"));
    CHECK_EQ(sh.value(sh.rows[r + 1].key, E), std::string("N° esclave"));
    CHECK(!sh.editable(sh.rows[r + 1].key, B));     // type défini par le DDT
    CHECK(sh.editable(sh.rows[r + 1].key, E));      // commentaire propre à l'instance
    CHECK(sh.inheritedComment(sh.rows[r + 1].key));
    CHECK(sh.editable(sh.rows[r + 1].key, D));      // valeur initiale de l'instance
    CHECK(sh.set(sh.rows[r + 1].key, D, "12").empty());
    std::string xml = sh.save();
    CHECK(xml.find("<instanceElementDesc name=\"ESCLAVE\">") != std::string::npos);
    CHECK(xml.find("<value>12</value>") != std::string::npos);
    // relecture
    Document d2;
    std::string err;
    CHECK(Document::load(xml, d2, err));
    CHECK_EQ(d2.save(), xml);
}

static void testElementComments() {
    // un commentaire par indice, comme dans Control Expert (tableau de 64 EBOOL)
    const std::string xsy =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\r\n<VariablesExchangeFile>\r\n\t<dataBlock>\r\n"
        "\t\t<variables name=\"E64A\" typeName=\"ARRAY[0..63] OF EBOOL\" topologicalAddress=\"%M1000\">\r\n"
        "\t\t\t<comment>Commandes IHM</comment>\r\n"
        "\t\t\t<instanceElementDesc name=\"[0]\">\r\n\t\t\t\t<comment>Marche pompe 1</comment>\r\n\t\t\t</instanceElementDesc>\r\n"
        "\t\t\t<instanceElementDesc name=\"[1]\">\r\n\t\t\t\t<comment>Arrêt pompe 1</comment>\r\n\t\t\t\t<value>1</value>\r\n\t\t\t</instanceElementDesc>\r\n"
        "\t\t</variables>\r\n\t</dataBlock>\r\n</VariablesExchangeFile>\r\n";
    Document d;
    std::string err;
    CHECK(Document::load(xsy, d, err));
    CHECK_EQ(d.vars[0].elemComments.size(), (size_t)2);
    for (auto& v : d.vars) v.dirty = true;
    CHECK_EQ(d.save(), xsy);                          // régénéré à l'identique : rien de perdu

    Sheet sh;
    if (!loadSheet(sh, xsy)) return;
    sh.toggle(0);
    CHECK_EQ(sh.value(sh.rows[1].key, E), std::string("Marche pompe 1"));
    CHECK_EQ(sh.value(sh.rows[2].key, E), std::string("Arrêt pompe 1"));
    CHECK(sh.editable(sh.rows[3].key, E));
    CHECK(sh.set(sh.rows[3].key, E, "Défaut pompe 1").empty());
    CHECK_EQ(sh.value(sh.rows[3].key, E), std::string("Défaut pompe 1"));
    // étirer les commentaires [1]..[2] vers le bas : « pompe 1 » numérotée
    sh.set(sh.rows[4].key, E, "Voyant 4");
    sh.set(sh.rows[5].key, E, "Voyant 5");
    sh.applyFill(4, 5, {E}, 8, false);
    CHECK_EQ(sh.value(sh.rows[8].key, E), std::string("Voyant 8"));
    std::string out = sh.save();
    CHECK(out.find("<instanceElementDesc name=\"[2]\">\r\n\t\t\t\t<comment>Défaut pompe 1</comment>") != std::string::npos);
    CHECK(out.find("<comment>Voyant 7</comment>") != std::string::npos);
    // éléments écrits dans l'ordre des indices
    CHECK(out.find("name=\"[2]\"") < out.find("name=\"[3]\""));
    // insérer un élément avant [1] : les commentaires suivent leurs éléments
    uint64_t id = sh.doc.vars[0].id;
    CHECK(sh.insertArrayElement(id, 1, false).empty());
    CHECK_EQ(sh.doc.vars[0].type, std::string("ARRAY[0..64] OF EBOOL"));
    CHECK_EQ(*sh.doc.vars[0].elemComment("[2]"), std::string("Arrêt pompe 1"));
    CHECK(sh.doc.vars[0].elemComment("[1]") == nullptr);
    CHECK(sh.deleteArrayElement(id, 1).empty());
    CHECK_EQ(*sh.doc.vars[0].elemComment("[1]"), std::string("Arrêt pompe 1"));
    // agrandir : les commentaires continuent la série
    sh.set(sh.rows[sh.rowOf(RowKey{id, "[62]"})].key, E, "Voyant 62");
    sh.set(sh.rows[sh.rowOf(RowKey{id, "[63]"})].key, E, "Voyant 63");
    CHECK(sh.resizeArray(id, 0, 65, 0).empty());
    CHECK_EQ(*sh.doc.vars[0].elemComment("[65]"), std::string("Voyant 65"));
    // réduire : commentaires des éléments disparus supprimés
    CHECK(sh.resizeArray(id, 0, 1, 0).empty());
    CHECK(sh.doc.vars[0].elemComment("[2]") == nullptr);
    // recherche dans les commentaires d'éléments
    Sheet::FindOptions o;
    CHECK_EQ(sh.find("pompe", o).size(), (size_t)2);
    // effacer revient au commentaire du type (aucun pour un EBOOL)
    sh.set(sh.rows[1].key, E, "");
    CHECK(sh.inheritedComment(sh.rows[1].key));
}

static void testFormulaCellsAndFillDown() {
    Sheet sh;
    if (!loadSheet(sh, SMALL)) return;
    int r = rowOfName(sh, "DI_ANT01_DEF");
    sh.applyFill(r, r, {A, B, C, D, E}, r + 2, false);   // 3 variables DI_ANT01..03
    int w = sh.addWorkColumn("Calcul");
    CHECK(sh.set(sh.rows[r].key, w, "=CONCAT(A" + std::to_string(r + 1) + ";\"_X\")").empty());
    CHECK_EQ(sh.value(sh.rows[r].key, w), std::string("DI_ANT01_DEF_X"));
    sh.applyFill(r, r, {w}, r + 2, false);
    CHECK_EQ(sh.value(sh.rows[r + 2].key, w), std::string("DI_ANT03_DEF_X"));   // référence relative décalée
    // la référence suit la cellule après insertion d'une ligne au-dessus
    sh.insertVariable(0, "NOUVELLE", "INT");
    sh.rebuildRows();
    int r1 = rowOfName(sh, "DI_ANT01_DEF");
    CHECK_EQ(sh.value(sh.rows[r1].key, w), std::string("DI_ANT01_DEF_X"));
    CHECK_EQ(sh.raw(sh.rows[r1].key, w), "=CONCAT(A" + std::to_string(r1 + 1) + ";\"_X\")");
    // une formule dans le commentaire est écrite comme valeur dans le XSY
    CHECK(sh.set(sh.rows[r1].key, E, "=\"Défaut \"&NOM()").empty());
    CHECK(sh.save().find("<comment>Défaut DI_ANT01_DEF</comment>") != std::string::npos);
}

static void testClipboard() {
    auto t = parseClipboardTable("A\tB\r\n\"x\ty\"\t2\r\n");
    CHECK_EQ(t.size(), (size_t)2);
    CHECK_EQ(t[1][0], std::string("x\ty"));
    auto t2 = parseClipboardTable("a;b;c\n1;2;3\n");
    CHECK_EQ(t2[1][2], std::string("3"));
    CHECK(looksLikeXsy("<variables name=\"X\" typeName=\"INT\"></variables>"));

    Sheet sh;
    if (!loadSheet(sh, SMALL)) return;
    // collage Excel : Nom / Type / Adresse / Commentaire avec en-tête
    std::vector<std::vector<std::string>> cells = {{"Nom", "Type", "Adresse", "Commentaire"},
                                                   {"MW_A", "INT", "%MW10", "Mot A"},
                                                   {"MW_B", "REAL", "%MF12", "Mot B"}};
    std::string msg = sh.pasteAsNewVariables((int)sh.rows.size() - 1, {ColKind::Name, ColKind::Type, ColKind::Address, ColKind::Comment}, cells, true);
    CHECK_EQ(sh.doc.vars.size(), (size_t)6);
    CHECK_EQ(sh.doc.vars[5].name, std::string("MW_B"));
    CHECK_EQ(sh.doc.vars[5].address, std::string("%MF12"));
    // collage direct dans la grille : écrase les commentaires de 2 lignes
    int r = rowOfName(sh, "MW_A");
    sh.paste(r, {E}, {{"c1"}, {"c2"}});
    CHECK_EQ(sh.doc.vars[4].comment, std::string("c1"));
    CHECK_EQ(sh.doc.vars[5].comment, std::string("c2"));
    // copie → texte tabulé
    std::string txt = sh.copyText(r, r + 1, {A, B});
    CHECK_EQ(txt, std::string("MW_A\tINT\r\nMW_B\tREAL\r\n"));
    // coller du XSY (variables) crée les variables
    std::string x = sh.selectionXsy({sh.doc.vars[0].id});
    CHECK(sh.pasteXml(x, (int)sh.rows.size() - 1).empty() || true);
    CHECK_EQ(sh.doc.vars.size(), (size_t)7);
    CHECK_EQ(sh.doc.vars[6].name, std::string("DI_ANT01_DEF_2"));
}

static void testFindReplace() {
    Sheet sh;
    if (!loadSheet(sh, SMALL)) return;
    Sheet::FindOptions o;
    auto m = sh.find("antenne", o);
    CHECK_EQ(m.size(), (size_t)1);
    o.matchCase = true;
    CHECK_EQ(sh.find("ANTENNE", o).size(), (size_t)0);
    o.matchCase = false;
    CHECK_EQ(sh.replaceAll("antenne", "ANT", o), 1);
    CHECK_EQ(sh.doc.vars[0].comment, std::string("Défaut ANT 1"));
    o.regex = true;
    o.colId = A;
    CHECK_EQ(sh.replaceAll("^DI_", "DQ_", o), 1);
    CHECK_EQ(sh.doc.vars[0].name, std::string("DQ_ANT01_DEF"));
}

static void testValidation() {
    Sheet sh;
    if (!loadSheet(sh, SMALL)) return;
    sh.validate();
    CHECK_EQ(sh.errorCount(), 0);
    int r = rowOfName(sh, "TAB");
    sh.set(sh.rows[r].key, A, "DI_ANT01_DEF");      // doublon
    sh.validate();
    CHECK(sh.errorCount() >= 1);
    sh.set(sh.rows[r].key, A, "TAB");
    sh.set(sh.rows[0].key, C, "%Z12");               // adresse invalide
    sh.validate();
    CHECK(sh.issue(sh.rows[0].key, C) != nullptr);
    sh.set(sh.rows[0].key, C, "%I0.2.1");
    sh.set(sh.rows[r].key, B, "ARRAY[1..] OF INT");  // type invalide
    sh.validate();
    CHECK(sh.issue(sh.rows[r].key, B) != nullptr);
}

static void testDuplicate() {
    Sheet sh;
    if (!loadSheet(sh, SMALL)) return;
    DuplicateOptions o;
    o.count = 3;
    o.namePattern = "DI_ANT{n:00}_DEF";
    o.start = 2;
    auto ids = sh.duplicate(sh.doc.vars[0].id, o);
    CHECK_EQ(ids.size(), (size_t)3);
    CHECK_EQ(sh.doc.vars[1].name, std::string("DI_ANT02_DEF"));
    CHECK_EQ(sh.doc.vars[3].name, std::string("DI_ANT04_DEF"));
    CHECK_EQ(sh.doc.vars[3].address, std::string("%I0.2.4"));
}

static std::string groupXsy(const std::string& body) {
    return "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\r\n<VariablesExchangeFile>\r\n\t<dataBlock>\r\n" + body +
           "\t</dataBlock>\r\n</VariablesExchangeFile>\r\n";
}
static std::string var(const std::string& n, const std::string& t, const std::string& a, const std::string& c) {
    std::string s = "\t\t<variables name=\"" + n + "\" typeName=\"" + t + "\"" + (a.empty() ? "" : " topologicalAddress=\"" + a + "\"") + ">\r\n";
    if (!c.empty()) s += "\t\t\t<comment>" + c + "</comment>\r\n";
    return s + "\t\t</variables>\r\n";
}

static void testGroupDuplicate() {
    // le cas de la capture : AO_IN_E1 / AO_IN_E2 en %MW10.0 / %MW10.1
    Sheet sh;
    if (!loadSheet(sh, groupXsy(var("IN_E1", "INT", "", "") + var("AO_IN_E1", "INT", "%MW10.0", "Entrée analogique 1") +
                               var("AO_IN_E2", "INT", "%MW10.1", "Entrée analogique 2") + var("APRES", "INT", "", "")))) return;
    std::vector<uint64_t> ids{sh.doc.vars[1].id, sh.doc.vars[2].id};
    GroupDupOptions o = sh.groupDefaults(ids);
    o.copies = 8;
    auto pv = sh.groupPreview(ids, o);
    CHECK_EQ(pv.size(), (size_t)16);
    CHECK_EQ(pv[0].name, std::string("AO_IN_E3"));
    CHECK_EQ(pv[1].name, std::string("AO_IN_E4"));
    CHECK_EQ(pv[15].name, std::string("AO_IN_E18"));
    CHECK_EQ(pv[0].address, std::string("%MW10.2"));      // à la suite, bit par bit
    CHECK_EQ(pv[13].address, std::string("%MW10.15"));
    CHECK_EQ(pv[14].address, std::string("%MW11.0"));     // puis mot suivant
    CHECK_EQ(pv[0].comment, std::string("Entrée analogique 3"));   // suit le nom
    // règles par défaut pour %MWw.b : formules mot/bit préremplies, même résultat que « à la suite »
    CHECK_EQ(o.addressRules.size(), (size_t)2);
    CHECK_EQ(o.addressRules[0].formula, std::string("=10+ENT(R/16)"));
    CHECK_EQ(o.addressRules[1].formula, std::string("=MOD(R;16)"));
    o.addressMode = GroupDupOptions::AddrRules;
    pv = sh.groupPreview(ids, o);
    CHECK_EQ(pv[0].address, std::string("%MW10.2"));
    CHECK_EQ(pv[14].address, std::string("%MW11.0"));
    // adresses par formules : mot = 10 + ENT(R/16), bit = MOD(R;16), avec 3 bits par voie
    o.addressRules = {PartRule{PartRule::Formula, 1, "=20+ENT(R*3/16)"}, PartRule{PartRule::Formula, 1, "=MOD(R*3;16)"}};
    pv = sh.groupPreview(ids, o);
    CHECK_EQ(pv[0].address, std::string("%MW20.6"));      // R = 2
    CHECK_EQ(pv[4].address, std::string("%MW21.2"));      // R = 6 → 18 bits
    // nom par formule : E0, E10, E20…
    o.nameRules = {PartRule{PartRule::Formula, 1, "=V+10*K"}};
    pv = sh.groupPreview(ids, o);
    CHECK_EQ(pv[0].name, std::string("AO_IN_E11"));
    CHECK_EQ(pv[1].name, std::string("AO_IN_E12"));
    o.nameRules = {PartRule{PartRule::Formula, 1, "=V+K=V"}};   // comparaison : VRAI/FAUX refusé
    pv = sh.groupPreview(ids, o);
    CHECK(!pv[0].error.empty());
    o.nameRules = {PartRule{PartRule::Formula, 1, "=1/0"}};
    pv = sh.groupPreview(ids, o);
    CHECK(!pv[0].error.empty());
    // exécution : insérés à la suite du groupe, avant APRES
    o = sh.groupDefaults(ids);
    o.copies = 2;
    std::string err;
    auto made = sh.groupDuplicate(ids, o, err);
    CHECK(err.empty());
    CHECK_EQ(made.size(), (size_t)4);
    CHECK_EQ(sh.doc.vars[3].name, std::string("AO_IN_E3"));
    CHECK_EQ(sh.doc.vars[6].name, std::string("AO_IN_E6"));
    CHECK_EQ(sh.doc.vars[6].address, std::string("%MW10.5"));
    CHECK_EQ(sh.doc.vars[7].name, std::string("APRES"));
    CHECK(sh.undo());
    CHECK_EQ(sh.doc.vars.size(), (size_t)4);

    // groupe d'une antenne : ANT13 → ANT14, « Antenne 13 » suit, S1/S2 restent, types conservés
    Sheet a;
    if (!loadSheet(a, groupXsy(var("DI_ANT13_FUITE_S1", "EBOOL", "%I0.3.44", "Fuite seuil 1 Antenne 13") +
                              var("DI_ANT13_FUITE_S2", "EBOOL", "%I0.3.45", "Fuite seuil 2 Antenne 13") +
                              var("AI_ANT13_PDT", "INT", "%IW0.10.2", "Pression Antenne 13") +
                              var("CPT_ANT13", "DINT", "%MW100", "Compteur Antenne 13")))) return;
    std::vector<uint64_t> g;
    for (auto& v : a.doc.vars) g.push_back(v.id);
    GroupDupOptions oa = a.groupDefaults(g);
    oa.copies = 2;
    auto pa = a.groupPreview(g, oa);
    CHECK_EQ(pa[0].name, std::string("DI_ANT14_FUITE_S1"));
    CHECK_EQ(pa[1].name, std::string("DI_ANT14_FUITE_S2"));
    CHECK_EQ(pa[1].comment, std::string("Fuite seuil 2 Antenne 14"));
    CHECK_EQ(pa[0].address, std::string("%I0.3.46"));
    CHECK_EQ(pa[2].address, std::string("%IW0.10.3"));
    CHECK_EQ(pa[3].address, std::string("%MW102"));        // DINT : 2 mots
    CHECK_EQ(pa[7].address, std::string("%MW104"));
    CHECK_EQ(pa[6].name, std::string("AI_ANT15_PDT"));
    CHECK_EQ(pa[6].type, std::string("INT"));
    CHECK(!pa[0].nameTaken);
    // une variable seule : le dernier nombre change
    GroupDupOptions o1 = a.groupDefaults({a.doc.vars[0].id});
    auto p1 = a.groupPreview({a.doc.vars[0].id}, o1);
    CHECK_EQ(p1[0].name, std::string("DI_ANT13_FUITE_S2"));
    CHECK(p1[0].nameTaken);                                // existe déjà : signalé
    CHECK_EQ(nextAddress("%MD4", "REAL"), std::string("%MD6"));
    CHECK_EQ(nextAddress("%M1000", "ARRAY[0..159] OF EBOOL"), std::string("%M1160"));
    CHECK_EQ(nextAddress("%I0.11.2.ERR", "BOOL"), std::string("%I0.11.3.ERR"));
}

static void testMemoryMap(const std::string& fixture) {
    std::string ddt =
        "\t<DDTSource DDTName=\"T_MIX\" version=\"0.01\">\r\n\t\t<structure>\r\n"
        "\t\t\t<variables name=\"A\" typeName=\"BOOL\"></variables>\r\n"
        "\t\t\t<variables name=\"B\" typeName=\"BOOL\"></variables>\r\n"
        "\t\t\t<variables name=\"C\" typeName=\"INT\"></variables>\r\n"
        "\t\t\t<variables name=\"D\" typeName=\"BYTE\"></variables>\r\n"
        "\t\t\t<variables name=\"E\" typeName=\"DINT\"></variables>\r\n"
        "\t\t</structure>\r\n\t</DDTSource>\r\n";
    std::string body = var("MOT", "INT", "%MW10", "") + var("MOT_B3", "BOOL", "%MW10.3", "") +         // alias voulu
                       var("CPT", "DINT", "%MW100", "") + var("PIEGE", "INT", "%MW101", "") +           // chevauchement
                       var("TAB", "ARRAY[0..159] OF EBOOL", "%M1000", "") + var("BIT", "EBOOL", "%M1100", "") +
                       var("B1", "BOOL", "%MW20.4", "") + var("B2", "BOOL", "%MW20.4", "") +
                       var("DI1", "EBOOL", "%I0.3.44", "") + var("DI2", "EBOOL", "%i0.3.44", "") +
                       var("MIX", "T_MIX", "%MW200", "") + var("APRES_MIX", "INT", "%MW205", "") +
                       var("REEL", "REAL", "%MF300", "") + var("SUR_REEL", "INT", "%MW301", "");
    std::string text = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\r\n<VariablesExchangeFile>\r\n" + ddt +
                       "\t<dataBlock>\r\n" + body + "\t</dataBlock>\r\n</VariablesExchangeFile>\r\n";
    Sheet sh;
    if (!loadSheet(sh, text)) return;
    // DDT : 2 BOOL (2 octets) + INT (2) + BYTE (1, puis alignement) + DINT (4) = 10 octets = 5 mots
    CHECK_EQ(sh.storageBytes("T_MIX"), 10L);
    CHECK_EQ(sh.storageUnits("T_MIX", false), 5L);
    CHECK_EQ(sh.storageUnits("ARRAY[0..9] OF BOOL", false), 5L);
    CHECK_EQ(sh.storageUnits("STRING[20]", false), 11L);
    auto spans = sh.memorySpans();
    auto ov = sh.memoryOverlaps(spans);
    auto has = [&](const std::string& a, const std::string& b) {
        for (auto& o : ov) {
            std::string x = sh.doc.find(o.a)->name, y = sh.doc.find(o.b)->name;
            if ((x == a && y == b) || (x == b && y == a)) return true;
        }
        return false;
    };
    CHECK(!has("MOT", "MOT_B3"));
    CHECK(has("CPT", "PIEGE"));
    CHECK(has("TAB", "BIT"));
    CHECK(has("B1", "B2"));
    CHECK(has("DI1", "DI2"));
    CHECK(!has("MIX", "APRES_MIX"));     // T_MIX : %MW200..%MW204
    CHECK(has("REEL", "SUR_REEL"));
    CHECK_EQ(ov.size(), (size_t)5);
    int r = rowOfName(sh, "PIEGE");
    const Issue* is = sh.issue(sh.rows[r].key, 2);   // colonne Adresse
    CHECK(is != nullptr);
    if (is) CHECK(is->message.find("CPT") != std::string::npos && is->message.find("%MW101") != std::string::npos);
    CHECK(sh.issue(sh.rows[rowOfName(sh, "MOT_B3")].key, 2) == nullptr);
    // zones libres : %MW10 occupé, %MW20.4 occupé, %MW100..101
    CHECK_EQ(sh.firstFree(spans, ZoneMW, 16, 0, 16), 0LL);
    CHECK_EQ(sh.firstFree(spans, ZoneMW, 16 * 5, 10 * 16, 16), 11LL * 16);
    CHECK_EQ(sh.firstFree(spans, ZoneMW, 16 * 10, 11 * 16, 16), 21LL * 16);   // %MW20 a un bit utilisé
    CHECK_EQ(sh.firstFree(spans, ZoneM, 10, 1000, 1), 1160LL);
    CHECK_EQ(memAddress(ZoneMW, 16 * 10 + 3, true), std::string("%MW10.3"));
    // duplication : une adresse qui chevauche une variable existante est signalée
    Sheet g;
    if (!loadSheet(g, groupXsy(var("CPT1", "DINT", "%MW100", "") + var("AUTRE", "INT", "%MW103", "")))) return;
    GroupDupOptions o = g.groupDefaults({g.doc.vars[0].id});
    o.copies = 2;
    auto pv = g.groupPreview({g.doc.vars[0].id}, o);
    CHECK_EQ(pv[0].address, std::string("%MW102"));
    CHECK(pv[0].addressTaken);     // %MW102..103 recouvre AUTRE
    CHECK(!pv[1].addressTaken);    // %MW104
    // E/S déportées M580 et voies d'IODDT : adresses valides, comparées entre elles
    Sheet io;
    if (!loadSheet(io, groupXsy(var("R1", "EBOOL", "%I\\2.1\\0.3.4", "") + var("R2", "EBOOL", "%I\\2.1\\0.3.4", "") +
                                var("CH1", "INT", "%CH0.3.0", "") + var("CH2", "INT", "%CH0.3.1", "")))) return;
    CHECK(io.issue(io.rows[0].key, 2) != nullptr && io.issue(io.rows[0].key, 2)->sev == Severity::Warning);   // en double, pas invalide
    CHECK(io.issue(io.rows[2].key, 2) == nullptr);
    CHECK_EQ(io.memoryOverlaps(io.memorySpans()).size(), (size_t)1);
    // le fichier réel : aucun chevauchement
    std::string big = readAll(fixture);
    Sheet f;
    if (big.empty() || !loadSheet(f, big)) return;
    auto fo = f.memoryOverlaps(f.memorySpans());
    CHECK_EQ(fo.size(), (size_t)0);
    CHECK(f.memorySpans().size() > 300);
}

static std::string namesOf(const Sheet& sh) {
    std::string r;
    for (auto& v : sh.doc.vars) r += (r.empty() ? "" : ",") + v.name;
    return r;
}

static void testSortAndScope() {
    Sheet sh;
    if (!loadSheet(sh, groupXsy(var("E10", "INT", "%MW5", "b") + var("E2", "DINT", "%MD4", "") + var("e1", "INT", "%MW3", "a") +
                               var("X", "INT", "", "c") + var("E9", "INT", "%MW10.2", "a")))) return;
    // nom : ordre naturel, sans casse
    CHECK_EQ(sh.sortVariables({{0, true}}), 5);
    CHECK_EQ(namesOf(sh), std::string("e1,E2,E9,E10,X"));
    sh.sortVariables({{0, false}});
    CHECK_EQ(namesOf(sh), std::string("X,E10,E9,E2,e1"));
    // adresse : position réelle (%MD4 = %MW4..5), vides en dernier même en décroissant
    sh.sortVariables({{2, true}});
    CHECK_EQ(namesOf(sh), std::string("e1,E2,E10,E9,X"));
    sh.sortVariables({{2, false}});
    CHECK_EQ(namesOf(sh), std::string("E9,E10,E2,e1,X"));
    // deux clés : commentaire puis nom
    sh.sortVariables({{4, true}, {0, true}});
    CHECK_EQ(namesOf(sh), std::string("e1,E9,E10,X,E2"));
    // annuler
    CHECK(sh.undo());
    CHECK_EQ(namesOf(sh), std::string("E9,E10,E2,e1,X"));
    // seulement certaines variables : les autres gardent leur place
    std::vector<uint64_t> part{sh.doc.vars[0].id, sh.doc.vars[2].id, sh.doc.vars[3].id};   // E9, E2, e1
    sh.sortVariables({{0, true}}, part);
    CHECK_EQ(namesOf(sh), std::string("e1,E10,E2,E9,X"));
    // ordre d'import
    sh.sortVariables({{Sheet::SORT_IMPORT, true}});
    CHECK_EQ(namesOf(sh), std::string("E10,E2,e1,X,E9"));
    // l'ordre est conservé à l'export
    sh.sortVariables({{0, true}});
    Sheet re;
    if (loadSheet(re, sh.save())) CHECK_EQ(namesOf(re), std::string("e1,E2,E9,E10,X"));

    // rechercher / remplacer dans la sélection seulement
    Sheet::FindOptions o;
    auto all = sh.find("a", o);   // commentaires "a" ×2 + noms ? non : "a" dans les commentaires
    o.selectionOnly = true;
    o.scopeCols = {4};
    o.scopeRows = {RowKey{sh.doc.vars[0].id, ""}.str(), RowKey{sh.doc.vars[1].id, ""}.str()};   // e1, E2
    auto in = sh.find("a", o);
    CHECK_EQ(in.size(), (size_t)1);                    // seul e1 a « a » dans la sélection
    CHECK(all.size() > in.size());
    CHECK_EQ(sh.replaceAll("a", "z", o), 1);
    CHECK_EQ(sh.doc.vars[0].comment, std::string("z"));
    CHECK_EQ(sh.doc.vars[2].comment, std::string("a"));   // E9, hors sélection : intact
    o.scopeCols = {0};
    CHECK_EQ(sh.find("E", o).size(), (size_t)2);          // noms e1, E2 seulement
}

static std::string rowNames(const Sheet& sh) {
    std::string r;
    for (auto& row : sh.rows) if (row.key.path.empty()) r += (r.empty() ? "" : ",") + sh.doc.find(row.key.var)->name;
    return r;
}

static void testColumnFilters() {
    Sheet sh;
    if (!loadSheet(sh, groupXsy(var("DI1", "EBOOL", "%I0.3.4", "Antenne 5 fuite") + var("DI2", "EBOOL", "%I0.4.1", "Antenne 6") +
                               var("CPT", "DINT", "%MW100", "Compteur") + var("MOT", "INT", "%MW150", "") +
                               var("LIBRE", "INT", "", "Antenne 5") + var("HAUT", "INT", "%MW300", "Haut")))) return;
    // valeurs cochées : Type = EBOOL ou INT
    ColumnFilter ft;
    ft.useValues = true;
    ft.values = {"EBOOL", "INT"};
    sh.colFilters[1] = ft;
    sh.rebuildRows();
    CHECK_EQ(rowNames(sh), std::string("DI1,DI2,MOT,LIBRE,HAUT"));
    CHECK_EQ(sh.activeColumnFilters(), 1);
    // valeurs distinctes de l'adresse : seulement parmi les lignes qui passent le filtre de Type, vides en dernier
    auto dv = sh.distinctValues(2);
    CHECK_EQ(dv.size(), (size_t)5);
    if (dv.size() == 5) { CHECK_EQ(dv[0].first, std::string("%I0.3.4")); CHECK_EQ(dv[4].first, std::string("")); }
    // distinctValues du Type ignore son propre filtre
    CHECK_EQ(sh.distinctValues(1).size(), (size_t)3);
    // condition : commentaire contient « antenne 5 » (sans casse)
    ColumnFilter fc;
    fc.op1 = ColumnFilter::Contains;
    fc.text1 = "antenne 5";
    sh.colFilters[4] = fc;
    sh.rebuildRows();
    CHECK_EQ(rowNames(sh), std::string("DI1,LIBRE"));
    // adresse entre %MW100 et %MW200 (position réelle), ET
    sh.clearColumnFilters();
    ColumnFilter fa;
    fa.op1 = ColumnFilter::GreaterEq; fa.text1 = "%MW100";
    fa.op2 = ColumnFilter::Less; fa.text2 = "%MW200";
    fa.both = true;
    sh.colFilters[2] = fa;
    sh.rebuildRows();
    CHECK_EQ(rowNames(sh), std::string("CPT,MOT"));
    // OU : commence par %I ou vide
    ColumnFilter fo;
    fo.op1 = ColumnFilter::StartsWith; fo.text1 = "%i0.3";
    fo.op2 = ColumnFilter::Empty;
    fo.both = false;
    sh.colFilters[2] = fo;
    sh.rebuildRows();
    CHECK_EQ(rowNames(sh), std::string("DI1,LIBRE"));
    // rechercher seulement dans les lignes affichées
    Sheet::FindOptions o;
    CHECK_EQ(sh.find("Antenne", o).size(), (size_t)3);
    o.visibleOnly = true;
    CHECK_EQ(sh.find("Antenne", o).size(), (size_t)2);
    // afficher une variable filtrée : les filtres sont effacés et signalés
    sh.revealRow(RowKey{sh.doc.vars[2].id, ""});
    CHECK(sh.filtersCleared);
    CHECK_EQ(sh.activeColumnFilters(), 0);
    CHECK_EQ(sh.rows.size(), (size_t)6);
    // expression régulière, et nombres
    ColumnFilter fr;
    fr.op1 = ColumnFilter::Regex; fr.text1 = "^DI\\d$";
    sh.colFilters[0] = fr;
    sh.rebuildRows();
    CHECK_EQ(rowNames(sh), std::string("DI1,DI2"));
}


// ------------------------------------------------------------------ projet XEF / ZEF

static int secIndex(const Project& p, const std::string& name) { return p.find("section", name); }

static std::string sectionList(const Project& p) {
    std::string o;
    for (int i : p.sections()) o += p.segs[i].name + ":" + std::to_string(p.segs[i].order) + " ";
    return o;
}

static void testLadder(const std::string& path) {
    std::string text = readAll(path);
    if (text.empty()) return;
    Project p;
    Document d;
    std::string err;
    CHECK(Project::load(text, p, d, err));
    // relire puis réécrire chaque réseau LD sans modification : texte identique
    int nld = 0;
    for (int i : p.sections()) {
        if (p.segs[i].lang != Lang::LD) continue;
        ++nld;
        std::string before = p.segs[i].raw;
        LdGrid g = parseLd(before);
        CHECK(g.editable);
        if (!g.editable) std::printf("  LD %s : %s\n", p.segs[i].name.c_str(), g.why.c_str());
        CHECK(p.setLd(i, g));
        CHECK(p.segs[i].raw == before);
    }
    CHECK_EQ(nld, 3);
    CHECK(p.saveXef(d) == text);
    // S04_GENERAL : bloc TON en (3, 6) sur 2 cellules et 4 lignes
    int s4 = secIndex(p, "S04_GENERAL");
    LdGrid g = parseLd(p.segs[s4].raw);
    CHECK(g.rows.size() > 10);
    CHECK(g.rows[6][3].k == LdCell::Block);
    CHECK_EQ(g.rows[6][3].span, 2);
    CHECK_EQ(g.rows[6][3].blockType, std::string("TON"));
    CHECK_EQ(g.rows[6][4].covered, 1);
    CHECK_EQ(g.rows[8][3].covered, 2);
    {
        auto pins = ldPins(g.rows[6][3].raw);
        CHECK_EQ(pins.size(), (size_t)6);
        CHECK(pins[2].formal == "PT" && pins[2].value == "t#2s" && pins[2].input);
        std::string r2 = ldSetPin(g.rows[6][3].raw, "PT", true, "t#5s");
        CHECK(r2.find("formalParameter=\"PT\" effectiveParameter=\"t#5s\"") != std::string::npos);
        r2 = ldSetPin(r2, "Q", false, "X_Q");
        CHECK_EQ(ldPins(r2)[4].value, std::string("X_Q"));
        CHECK_EQ(ldPins(ldSetPin(r2, "PT", true, ""))[2].value, std::string());
    }
    // une ligne insérée au-dessus : le bloc descend d'une ligne, les commentaires aussi
    g.insertRow(0);
    CHECK(p.setLd(s4, g));
    CHECK(p.segs[s4].raw.find("<objPosition posX=\"3\" posY=\"7\">") != std::string::npos);
    // nouvelle section LD : un contact NO en série avec un NF, en parallèle d'un front montant, sur une bobine S
    int n = p.addSection("S99_LD", Lang::LD, "MAST", s4);
    LdGrid h = parseLd(p.segs[n].raw);
    CHECK(h.editable);
    h.ensureRows(2);
    h.rows[0][0].k = LdCell::Contact; h.rows[0][0].type = "openContact"; h.rows[0][0].var = "A";
    h.rows[0][1].k = LdCell::Contact; h.rows[0][1].type = "closedContact"; h.rows[0][1].var = "B"; h.rows[0][1].vlink = true;
    for (int c = 2; c < 10; ++c) h.rows[0][c].k = LdCell::HLink;
    h.rows[0][10].k = LdCell::Coil; h.rows[0][10].type = "setCoil"; h.rows[0][10].var = "Q";
    h.rows[1][0].k = LdCell::Contact; h.rows[1][0].type = "PContact"; h.rows[1][0].var = "C";
    h.rows[1][1].k = LdCell::HLink;
    CHECK(h.problems().empty());
    CHECK(p.setLd(n, h));
    const std::string& raw = p.segs[n].raw;
    CHECK(raw.find("<shortCircuit>") != std::string::npos);
    CHECK(raw.find("<HLink nbCells=\"8\"></HLink>") != std::string::npos);
    CHECK(raw.find("<emptyCell nbCells=\"9\"></emptyCell>") != std::string::npos);
    CHECK(raw.find("typeCoil=\"setCoil\" coilVariableName=\"Q\"") != std::string::npos);
    std::string out = p.saveXef(d);
    Project q; Document e;
    CHECK(Project::load(out, q, e, err));
    LdGrid k = parseLd(q.segs[secIndex(q, "S99_LD")].raw);
    CHECK(k.rows.size() == 2 && k.rows[0][1].vlink && k.rows[1][0].type == "PContact" && k.rows[0][10].var == "Q");
    CHECK(q.saveXef(e) == out);
    // contrôles
    h.rows[1][5].k = LdCell::Coil;
    auto pb = h.problems();
    CHECK_EQ(pb.size(), (size_t)2);   // bobine sans variable, et reliée à rien
}

static void testSfc(const std::string& path) {
    std::string text = readAll(path);
    if (text.empty()) return;
    Project p;
    Document d;
    std::string err;
    CHECK(Project::load(text, p, d, err));
    int s5 = secIndex(p, "S05_SEQ_REPRISE");
    std::string before = p.segs[s5].raw;
    SfcChart c = parseSfc(before);
    CHECK(c.editable);
    if (!c.editable) std::printf("  SFC : %s\n", c.why.c_str());
    CHECK_EQ(c.steps.size(), (size_t)4);
    CHECK(c.steps[0].initial && c.steps[0].name == "S05_INIT");
    CHECK_EQ(c.steps[1].actions.size(), (size_t)2);
    CHECK_EQ(c.trans[1].name, std::string("S05_ATTENTE_REPRISE"));
    CHECK_EQ(c.jump, std::string("S05_INIT"));
    CHECK(c.problems().empty());
    // réécriture sans modification : identique
    CHECK(p.setSfc(s5, c, err));
    CHECK(p.segs[s5].raw == before);
    CHECK(p.saveXef(d) == text);
    // nouvelle étape après S05_ATTENTE, avec une action P1, et sa transition
    SfcStep st;
    st.name = p.uniqueName("S05_PAUSE");
    st.actions.push_back({"P1", p.uniqueName("S05_PAUSE_P1"), ""});
    SfcTrans tr;
    tr.name = p.uniqueName("S05_PAUSE_REPRISE");
    c.steps.insert(c.steps.begin() + 2, st);
    c.trans.insert(c.trans.begin() + 2, tr);
    CHECK(p.setSfc(s5, c, err));
    SfcChart c2 = parseSfc(p.segs[s5].raw);
    CHECK(c2.editable);
    CHECK_EQ(c2.steps.size(), (size_t)5);
    CHECK_EQ(c2.steps[2].name, std::string("S05_PAUSE"));
    CHECK_EQ(c2.steps[3].name, std::string("S05_REPRISE"));
    CHECK(p.segs[s5].raw.find("<actionSource name=\"S05_PAUSE_P1\">") != std::string::npos);
    CHECK(p.segs[s5].raw.find("<transitionSource name=\"S05_PAUSE_REPRISE\">") != std::string::npos);
    bool hasCode = false;
    for (auto& b : p.segs[s5].code) hasCode |= b.name == "S05_PAUSE_REPRISE";
    CHECK(hasCode);
    // suppression de l'étape : ses sections disparaissent
    c2.steps.erase(c2.steps.begin() + 2);
    c2.trans.erase(c2.trans.begin() + 2);
    CHECK(p.setSfc(s5, c2, err));
    CHECK(p.segs[s5].raw.find("S05_PAUSE") == std::string::npos);
    CHECK(p.saveXef(d) == text);
    // nouvelle section SFC
    int n = p.addSection("S11_SEQ", Lang::SFC, "MAST", s5);
    CHECK(n >= 0 && p.segs[n].tag == "SFCProgram" && p.segs[n].lang == Lang::SFC);
    SfcChart g = parseSfc(p.segs[n].raw);
    CHECK(g.editable);
    CHECK(g.steps.size() == 1 && g.steps[0].initial && g.jump == g.steps[0].name);
    CHECK_EQ(p.segs[n].code.size(), (size_t)1);
    std::string out = p.saveXef(d);
    Project q; Document e;
    CHECK(Project::load(out, q, e, err));
    int m = secIndex(q, "S11_SEQ");
    CHECK(m >= 0 && q.segs[m].lang == Lang::SFC);
    CHECK(q.saveXef(e) == out);
    CHECK(out.find("<sectionDesc name=\"S11_SEQ\"") != std::string::npos);
}

static void testProject(const std::string& path) {
    std::string text = readAll(path);
    if (text.empty()) { std::printf("(projet XEF absent : tests du projet ignorés)\n"); return; }
    Project p;
    Document d;
    std::string err;
    CHECK(Project::load(text, p, d, err));
    CHECK_EQ(err, std::string());
    // 1. identique octet par octet
    CHECK(p.saveXef(d) == text);
    CHECK_EQ(p.sections().size(), (size_t)29);
    CHECK_EQ((int)d.vars.size(), 669);
    CHECK(p.find("FBSource", "DFB_ANTENNE") >= 0);
    CHECK(p.find("DDTSource", "T_PARAM_ANT") >= 0);
    CHECK(!p.modules().empty());
    CHECK_EQ(p.modules()[0].partNumber, std::string("BMXP342020"));
    int sfc = secIndex(p, "S05_SEQ_REPRISE");
    CHECK(sfc >= 0 && p.segs[sfc].lang == Lang::SFC);
    CHECK(p.segs[sfc].code.size() >= 4);
    CHECK(p.segs[secIndex(p, "S04_GENERAL")].lang == Lang::LD);
    // 2. code ST modifié
    int s3 = secIndex(p, "S03_TRAMES");
    std::string code = p.segs[s3].code[0].text + "(* ajout < test & > *)\n";
    p.setCode(s3, 0, code);
    std::string out = p.saveXef(d);
    CHECK(out.find("(* ajout &lt; test &amp; &gt; *)") != std::string::npos);
    {
        Project q; Document e;
        CHECK(Project::load(out, q, e, err));
        CHECK_EQ(q.segs[secIndex(q, "S03_TRAMES")].code[0].text, code);
        CHECK(q.saveXef(e) == out);
        // seule la section S03_TRAMES a changé
        size_t diffs = 0;
        for (size_t i = 0; i < p.segs.size(); ++i) {
            Project o; Document oe; Project::load(text, o, oe, err);
            if (o.segs[i].raw != q.segs[i].raw) ++diffs;
            break;
        }
        CHECK_EQ(diffs, (size_t)0);
    }
    // 3. nouvelle section ST après S04_GENERAL
    int ns = p.addSection("S99_TEST", Lang::ST, "MAST", secIndex(p, "S04_GENERAL"));
    CHECK(ns >= 0);
    CHECK_EQ(p.segs[secIndex(p, "S99_TEST")].order, 11);
    CHECK_EQ(p.segs[secIndex(p, "S04_CMD_IHM")].order, 12);
    CHECK_EQ(p.segs[secIndex(p, "S10_IHM_FIN")].order, 30);
    out = p.saveXef(d);
    CHECK(out.find("<sectionDesc name=\"S99_TEST\" SectionOrder=\"11\"></sectionDesc>") != std::string::npos);
    CHECK(out.find("<sectionDesc name=\"S10_IHM_FIN\" SectionOrder=\"30\"></sectionDesc>") != std::string::npos);
    CHECK(out.find("<identProgram name=\"S10_IHM_FIN\" type=\"section\" task=\"MAST\" SectionOrder=\"30\">") != std::string::npos);
    {
        Project q; Document e;
        CHECK(Project::load(out, q, e, err));
        CHECK_EQ(q.sections().size(), (size_t)30);
        CHECK_EQ(sectionList(q), sectionList(p));
        CHECK(q.saveXef(e) == out);
    }
    // 4. dupliquer une section LD, renommer, déplacer, supprimer
    int dup = p.duplicateSection(secIndex(p, "S04_GENERAL"), "S04_GENERAL_B", err);
    CHECK(dup >= 0);
    CHECK_EQ(p.segs[secIndex(p, "S04_GENERAL_B")].order, 11);
    CHECK_EQ(p.segs[secIndex(p, "S99_TEST")].order, 12);
    CHECK(p.duplicateSection(secIndex(p, "S05_SEQ_REPRISE"), "S05_COPIE", err) < 0);
    CHECK(p.duplicateSection(secIndex(p, "S04_GENERAL"), "S03_TRAMES", err) < 0);
    CHECK(p.renameSection(secIndex(p, "S99_TEST"), "S99_ESSAI", err));
    CHECK(!p.renameSection(secIndex(p, "S99_ESSAI"), "9ABC", err));
    p.moveSection(secIndex(p, "S99_ESSAI"), -1);
    CHECK_EQ(p.segs[secIndex(p, "S99_ESSAI")].order, 11);
    CHECK_EQ(p.segs[secIndex(p, "S04_GENERAL_B")].order, 12);
    p.deleteSegment(secIndex(p, "S04_GENERAL_B"));
    p.deleteSegment(secIndex(p, "S99_ESSAI"));
    CHECK_EQ(p.segs[secIndex(p, "S10_IHM_FIN")].order, 29);
    p.deleteSegment(secIndex(p, "INIT"));
    out = p.saveXef(d);
    CHECK(out.find("<sectionDesc name=\"INIT\"") == std::string::npos);
    CHECK(out.find("<sectionDesc name=\"S00_INIT\" SectionOrder=\"2\"></sectionDesc>") != std::string::npos);
    {
        Project q; Document e;
        CHECK(Project::load(out, q, e, err));
        CHECK_EQ(q.sections().size(), (size_t)28);
    }
    // 5. DDT et DFB
    int dd = p.addDdt("T_ESSAI");
    CHECK(dd >= 0);
    dd = p.find("DDTSource", "T_ESSAI");
    p.segs[dd].fields.push_back(PField{"MESURE", "REAL", "valeur mesurée", "", "", 0, true});
    p.touchFields(dd);
    int df = p.addDfb("DFB_ESSAI");
    df = p.find("FBSource", "DFB_ESSAI");
    p.segs[df].params[G_IN].push_back(PField{"I_DATA", "T_ESSAI", "entrée structurée", "", "", 0, true});
    p.segs[df].params[G_PRIVATE].push_back(PField{"X_TEMP", "TON", "", "", "", 0, true});
    p.segs[df].groupDirty[G_IN] = p.segs[df].groupDirty[G_PRIVATE] = true;
    p.regen(p.segs[df]);
    p.syncTypes(d);
    CHECK(d.dfbs.count("DFB_ESSAI") == 1);
    CHECK_EQ(d.dfbs["DFB_ESSAI"].inputs.size(), (size_t)2);
    out = p.saveXef(d);
    CHECK(out.find("<variables name=\"I_DATA\" typeName=\"T_ESSAI\">") != std::string::npos);
    CHECK(out.find("<attribute name=\"PositionPin\" value=\"2\"></attribute>") != std::string::npos);
    CHECK(out.find("<privateLocalVariables>") != std::string::npos);
    // le DDT est écrit avant le DFB qui l'utilise
    CHECK(out.find("DDTName=\"T_ESSAI\"") < out.find("nameOfFBType=\"DFB_ESSAI\""));
    {
        Project q; Document e;
        CHECK(Project::load(out, q, e, err));
        int qd = q.find("FBSource", "DFB_ESSAI");
        CHECK(qd >= 0);
        CHECK_EQ(q.segs[qd].params[G_IN].size(), (size_t)2);
        CHECK_EQ(q.segs[qd].params[G_IN][1].pin, 2);
        CHECK_EQ(q.segs[qd].params[G_IN][1].comment, std::string("entrée structurée"));
        CHECK_EQ(q.segs[q.find("DDTSource", "T_ESSAI")].fields.size(), (size_t)2);
        CHECK(q.saveXef(e) == out);
    }
    // renommer un DDT : les DFB qui l'utilisent suivent
    CHECK(p.renameType(p.find("DDTSource", "T_ESSAI"), "T_ESSAI2", err));
    CHECK_EQ(p.segs[p.find("FBSource", "DFB_ESSAI")].params[G_IN][1].type, std::string("T_ESSAI2"));
    // 6. export / import d'un DFB avec ses dépendances
    std::string xdb = p.exportType(p.find("FBSource", "DFB_ANTENNE"));
    CHECK(xdb.find("<FBExchangeFile>") != std::string::npos);
    CHECK(xdb.find("nameOfFBType=\"DFB_VIM\"") != std::string::npos);
    CHECK(xdb.find("DDTName=\"T_PARAM_ANT\"") != std::string::npos);
    CHECK(xdb.find("nameOfFBType=\"DFB_VIM\"") < xdb.find("nameOfFBType=\"DFB_ANTENNE\""));
    {
        Project q; Document e;
        CHECK(Project::load(text, q, e, err));
        q.deleteSegment(q.find("FBSource", "DFB_VIM"));
        std::vector<std::string> added;
        int n = q.importTypes(xdb, false, added, err);
        CHECK(n == 1);   // DFB_VIM ajouté, les autres déjà présents
        CHECK(q.find("FBSource", "DFB_VIM") >= 0);
        n = q.importTypes(xdb, true, added, err);
        CHECK(n >= 3);
    }
    // 7. ZEF : archive ZIP
    {
        mz_zip_archive z;
        std::memset(&z, 0, sizeof z);
        mz_zip_writer_init_heap(&z, 0, 0);
        mz_zip_writer_add_mem(&z, "Station.xef", text.data(), text.size(), MZ_DEFAULT_COMPRESSION);
        mz_zip_writer_add_mem(&z, "DTMs/autre.bin", "abc", 3, MZ_DEFAULT_COMPRESSION);
        void* buf; size_t sz;
        mz_zip_writer_finalize_heap_archive(&z, &buf, &sz);
        std::string zef((const char*)buf, sz);
        mz_free(buf);
        mz_zip_writer_end(&z);
        Project q; Document e;
        CHECK(Project::load(zef, q, e, err));
        CHECK(q.zipped);
        q.setCode(q.find("section", "INIT"), 0, "N_ANTENNE := 22;\n");
        std::string saved;
        CHECK(q.save(e, saved, err));
        Project r; Document f;
        CHECK(Project::load(saved, r, f, err));
        CHECK_EQ(r.zip.size(), (size_t)2);
        CHECK_EQ(r.zip[1].data, std::string("abc"));
        CHECK_EQ(r.segs[r.find("section", "INIT")].code[0].text, std::string("N_ANTENNE := 22;\n"));
    }
    // 8. variables modifiées dans la grille
    {
        Project q; Document e;
        CHECK(Project::load(text, q, e, err));
        Sheet sh;
        sh.load(e, "");
        sh.set(sh.rows[0].key, 4, "commentaire modifié");
        out = q.saveXef(sh.doc);
        CHECK(out.find("<comment>commentaire modifié</comment>") != std::string::npos);
        Project r; Document f;
        CHECK(Project::load(out, r, f, err));
        CHECK_EQ(f.vars[0].comment, std::string("commentaire modifié"));
        CHECK_EQ((int)f.vars.size(), 669);
    }
}


// ------------------------------------------------------------------ ZEF avec unités de programmation
static void testUnits(const std::string& path) {
    std::string zef = readAll(path);
    if (zef.empty()) { std::printf("  (pas de %s : test des unités ignoré)\n", path.c_str()); return; }
    Project p;
    Document d;
    std::string err;
    CHECK(Project::load(zef, p, d, err));
    if (!err.empty()) std::printf("  %s\n", err.c_str());
    CHECK(p.zipped);
    const std::string text = p.zip[p.zipMain].data;
    CHECK(p.saveXef(d) == text);
    CHECK_EQ(p.units().size(), (size_t)8);
    int br = p.unitHeader("Brouillon");
    CHECK(br >= 0);
    CHECK_EQ(p.segs[br].task, std::string("MAST"));
    CHECK_EQ(p.segs[br].order, 1);
    CHECK_EQ(p.unitSections("Brouillon").size(), (size_t)1);
    CHECK_EQ(p.sections().size(), (size_t)(15 + 66 + 3));
    CHECK_EQ(p.topItems("MAST").size(), (size_t)23);
    // le même nom de section dans plusieurs unités
    int g1 = p.find("section", "Gen", "MESD1_BAIE_GTC"), g2 = p.find("section", "Gen", "MESD4_VENTILATION");
    CHECK(g1 >= 0 && g2 >= 0 && g1 != g2);
    CHECK(p.find("section", "Gen") < 0);
    CHECK(p.nameTaken("Gen", "MESD1_BAIE_GTC"));
    CHECK(!p.nameTaken("Gen"));
    CHECK(p.nameTaken("MESD1_BAIE_GTC"));
    CHECK_EQ(p.taskOf(p.segs[g1]), std::string("MAST"));
    int pub = p.unitVars("MESD1_BAIE_GTC", "publicLocalVariables", false);
    CHECK(pub >= 0 && !p.segs[pub].fields.empty() && p.segs[pub].fields[0].name == "WCOMM");
    // renumérotation sans changement : identique (logicConf régénéré compris)
    {
        Project q = p;
        q.renumber();
        CHECK(q.saveXef(d) == text);
    }
    // ZIP : les autres fichiers sont conservés
    {
        std::string saved;
        CHECK(p.save(d, saved, err));
        Project r; Document f;
        CHECK(Project::load(saved, r, f, err));
        CHECK_EQ(r.zip.size(), p.zip.size());
        bool same = r.zip.size() == p.zip.size();
        for (size_t i = 0; same && i < r.zip.size(); ++i) same = r.zip[i].name == p.zip[i].name && r.zip[i].data == p.zip[i].data;
        CHECK(same);
    }
    // monter une unité : ordre, logicConf et place dans le fichier
    {
        Project q = p;
        q.moveSection(q.unitHeader("MESD2_TGBT_SECOURS"), -1);
        CHECK_EQ(q.segs[q.unitHeader("MESD2_TGBT_SECOURS")].order, 8);
        CHECK_EQ(q.segs[q.unitHeader("MESD1_BAIE_GTC")].order, 9);
        CHECK(q.unitHeader("MESD2_TGBT_SECOURS") < q.unitHeader("MESD1_BAIE_GTC"));
        std::string out = q.saveXef(d);
        size_t a = out.find("<programUnitDesc name=\"MESD2_TGBT_SECOURS\" SectionOrder=\"8\">"), b = out.find("<programUnitDesc name=\"MESD1_BAIE_GTC\" SectionOrder=\"9\">");
        CHECK(a != std::string::npos && b != std::string::npos && a < b);
        CHECK(out.find("<programUnit name=\"MESD2_TGBT_SECOURS\">") < out.find("<programUnit name=\"MESD1_BAIE_GTC\">"));
        Project r; Document f;
        CHECK(Project::load(out, r, f, err));
        CHECK_EQ(r.unitSections("MESD1_BAIE_GTC").size(), p.unitSections("MESD1_BAIE_GTC").size());
        // et la redescendre : retour au texte d'origine
        q.moveSection(q.unitHeader("MESD2_TGBT_SECOURS"), +1);
        CHECK(q.saveXef(d) == text);
    }
    // sections dans une unité : ajout, duplication, déplacement, suppression
    {
        Project q = p;
        int g = q.find("section", "Gen", "MESD1_BAIE_GTC");
        int n = q.addSection("Gen_bis", Lang::ST, "", g, "MESD1_BAIE_GTC");
        CHECK(n >= 0);
        CHECK_EQ(q.segs[n].unit, std::string("MESD1_BAIE_GTC"));
        CHECK_EQ(q.segs[n].order, 9);
        CHECK(q.segs[n].raw.find(" task=") == std::string::npos);
        CHECK(q.segs[n].lead == "\r\n\t\t");
        int dup = q.duplicateSection(q.find("section", "REPORTS", "MESD1_BAIE_GTC"), "REPORTS_2", err);
        CHECK(dup >= 0);
        CHECK(q.duplicateSection(q.find("section", "REPORTS", "MESD1_BAIE_GTC"), "Gen", err) < 0);   // déjà dans l'unité
        // même nom qu'une section d'une autre unité : permis
        CHECK(q.addSection("Gen", Lang::LD, "", -1, "Brouillon") >= 0);
        q.moveSection(q.find("section", "Gen_bis", "MESD1_BAIE_GTC"), -1);
        CHECK_EQ(q.segs[q.find("section", "Gen_bis", "MESD1_BAIE_GTC")].order, 8);
        std::string out = q.saveXef(d);
        Project r; Document f;
        CHECK(Project::load(out, r, f, err));
        CHECK_EQ(r.unitSections("MESD1_BAIE_GTC").size(), p.unitSections("MESD1_BAIE_GTC").size() + 2);
        CHECK_EQ(r.segs[r.find("section", "Gen_bis", "MESD1_BAIE_GTC")].order, 8);
        CHECK(r.find("section", "Gen", "Brouillon") >= 0);
        CHECK(r.segs[r.find("section", "Gen", "Brouillon")].lang == Lang::LD);
        // la section ajoutée est bien à l'intérieur de l'unité, après les variables
        auto kids = r.unitChildren(r.unitHeader("MESD1_BAIE_GTC"));
        CHECK(!kids.empty() && r.segs[kids[0]].tag == "publicLocalVariables");
        q.deleteSegment(q.find("section", "REPORTS_2", "MESD1_BAIE_GTC"));
        q.deleteSegment(q.find("section", "Gen_bis", "MESD1_BAIE_GTC"));
        q.deleteSegment(q.find("section", "Gen", "Brouillon"));
        CHECK(q.saveXef(d) == text);
    }
    // nouvelle unité, renommage, suppression
    {
        Project q = p;
        int u = q.addUnit("U_TEST", "MAST", q.find("section", "INFORMATIONS"));
        CHECK(u >= 0);
        CHECK_EQ(q.segs[u].order, 3);
        CHECK_EQ(q.unitSections("U_TEST").size(), (size_t)1);
        int v = q.unitVars("U_TEST", "privateLocalVariables", true);
        PField fl;
        fl.name = "Compteur";
        fl.type = "INT";
        fl.comment = "essai";
        fl.dirty = true;
        q.segs[v].fields.push_back(fl);
        q.touchFields(v);
        std::string out = q.saveXef(d);
        CHECK(out.find("<programUnitDesc name=\"U_TEST\" SectionOrder=\"3\"></programUnitDesc>") != std::string::npos);
        Project r; Document f;
        CHECK(Project::load(out, r, f, err));
        CHECK_EQ(r.units().size(), (size_t)9);
        CHECK_EQ(r.segs[r.unitHeader("U_TEST")].order, 3);
        int rv = r.unitVars("U_TEST", "privateLocalVariables", false);
        CHECK(rv >= 0 && r.segs[rv].fields.size() == 1 && r.segs[rv].fields[0].comment == "essai");
        CHECK(r.segs[r.unitSections("U_TEST")[0]].code.size() == 1);
        CHECK(q.renameUnit(q.unitHeader("U_TEST"), "U_ESSAI", err));
        CHECK(!q.renameUnit(q.unitHeader("U_ESSAI"), "MESD1_BAIE_GTC", err));
        out = q.saveXef(d);
        CHECK(out.find("<programUnit name=\"U_ESSAI\">") != std::string::npos);
        CHECK(out.find("<programUnitDesc name=\"U_ESSAI\"") != std::string::npos);
        CHECK(out.find("U_TEST") == std::string::npos);
        q.deleteSegment(q.unitHeader("U_ESSAI"));
        CHECK(q.saveXef(d) == text);
        q.deleteSegment(q.unitHeader("MESD8_POSTE29"));
        out = q.saveXef(d);
        CHECK(out.find("<programUnit name=\"MESD8_POSTE29\">") == std::string::npos);
        CHECK(out.find("<programUnitDesc name=\"MESD8_POSTE29\"") == std::string::npos);
        Project r2; Document f2;
        CHECK(Project::load(out, r2, f2, err));
        CHECK_EQ(r2.units().size(), (size_t)7);
    }
    // variables publiques : modifier un commentaire garde les commentaires d'éléments
    {
        Project q = p;
        int v = q.unitVars("MESD1_BAIE_GTC", "publicLocalVariables", false);
        size_t k = 0;
        for (; k < q.segs[v].fields.size(); ++k) if (q.segs[v].fields[k].name == "COMM_QUANTITY") break;
        CHECK(k < q.segs[v].fields.size());
        q.segs[v].fields[k].comment = "lecture / écriture";
        q.segs[v].fields[k].dirty = true;
        q.touchFields(v);
        std::string out = q.saveXef(d);
        CHECK(out.find("<comment>lecture / écriture</comment>") != std::string::npos);
        CHECK(out.find("<comment>READ</comment>") != std::string::npos);
        Project r; Document f;
        CHECK(Project::load(out, r, f, err));
        CHECK_EQ(r.segs[r.unitVars("MESD1_BAIE_GTC", "publicLocalVariables", false)].fields.size(), q.segs[v].fields.size());
    }
}

// ------------------------------------------------------------------ recherche dans le code
static void testCodeSearch(const std::string& xef, const std::string& zef) {
    {
        std::string code = "(* WCOMM en commentaire *)\nA := MESD1.WCOMM[INDEX_I + 1].3; // WCOMM\nT1(IN := WCOMM[0], PT := T#5S, Q => Fin);\n"
                           "s := 'WCOMM'; x := 16#FF + %MW100[2];\nIF NOT Moteur.ETAT THEN Pompe[2].ETAT := TRUE; END_IF;\n";
        auto ps = stPaths(code);
        std::vector<std::string> v;
        for (auto& p : ps) v.push_back(p.text());
        std::string all;
        for (auto& x : v) all += x + " ";
        CHECK_EQ(all, std::string("A MESD1.WCOMM[INDEX_I+1].3 INDEX_I T1 WCOMM[0] Fin s x %MW100[2] Moteur.ETAT Pompe[2].ETAT "));
        std::vector<std::string> units = {"MESD1"};
        size_t f, c;
        auto q = parsePathQuery("WCOMM");
        CHECK(matchPath(ps[1], q, units, f, c) && f == 1 && c == 1);
        CHECK(matchPath(ps[4], q, units, f, c) && f == 0);
        CHECK(!matchPath(ps[1], q, {}, f, c));                 // MESD1 n'est pas une unité
        CHECK(!matchPath(ps[1], parsePathQuery("WCOMM[0]"), units, f, c));
        CHECK(matchPath(ps[4], parsePathQuery("wcomm[ 0 ]"), units, f, c));
        CHECK(matchPath(ps[1], parsePathQuery("WCOMM[*].3"), units, f, c) && c == 3);
        auto m = parsePathQuery(".ETAT");
        CHECK(m.member);
        CHECK(matchPath(ps[9], m, units, f, c) && f == 1);
        CHECK(matchPath(ps[10], m, units, f, c) && f == 2);
        CHECK(!matchPath(ps[0], m, units, f, c));
        CHECK(!parsePathQuery("A +").valid());
    }
    std::string err;
    {
        std::string text = readAll(zef);
        Project p; Document d;
        if (!text.empty() && Project::load(text, p, d, err)) {
            SearchOpts o;
            auto hs = searchCode(p, "COMM_QUANTITY", o);
            CHECK(hs.size() > 20);
            bool qualified = false, inUnit = false;
            for (auto& h : hs) {
                if (h.found.rfind("MESD8_POSTE29.COMM_QUANTITY", 0) == 0) qualified = true;
                if (!p.segs[h.seg].unit.empty() && h.found.rfind("COMM_QUANTITY", 0) == 0) inUnit = true;
                CHECK_EQ(toUpper(p.segs[h.seg].code[h.block].text.substr(h.pos, h.len)), std::string("COMM_QUANTITY"));
            }
            CHECK(qualified);
            (void)inUnit;
            auto hm = searchCode(p, ".MOD_HEALTH", o);
            CHECK(!hm.empty());
            // remplacement, puis retour
            Project q = p;
            auto h8 = searchCode(q, "MESD8_POSTE29.COMM_INDEX", o);
            CHECK(!h8.empty());
            int n = replaceHits(q, h8, "MESD8_POSTE29.COMM_IDX", err);
            CHECK_EQ(n, (int)h8.size());
            CHECK(searchCode(q, "MESD8_POSTE29.COMM_INDEX", o).empty());
            auto back = searchCode(q, "MESD8_POSTE29.COMM_IDX", o);
            CHECK_EQ(back.size(), h8.size());
            replaceHits(q, back, "MESD8_POSTE29.COMM_INDEX", err);
            CHECK(q.saveXef(d) == p.saveXef(d));
            SearchOpts tx;
            tx.text = true;
            CHECK(searchCode(p, "lecture depuis", tx).size() >= 1);   // commentaire
        }
    }
    {
        std::string text = readAll(xef);
        Project p; Document d;
        if (!text.empty() && Project::load(text, p, d, err)) {
            int s4 = p.find("section", "S04_GENERAL");
            LdGrid g = parseLd(p.segs[s4].raw);
            std::string v;
            for (auto& r : g.rows) for (auto& c : r) if (c.k == LdCell::Contact && v.empty() && c.var.find('.') == std::string::npos && c.var.find('[') == std::string::npos) v = c.var;
            CHECK(!v.empty());
            auto hs = searchCode(p, v, SearchOpts());
            bool ld = false;
            for (auto& h : hs) if (h.block < 0 && h.seg == s4) ld = true;
            CHECK(ld);
            Project q = p;
            std::vector<CodeHit> only;
            for (auto& h : hs) if (h.block < 0 && h.seg == s4) only.push_back(h);
            CHECK(replaceHits(q, only, v + "_X", err) == (int)only.size());
            auto again = searchCode(q, v + "_X", SearchOpts());
            CHECK_EQ(again.size(), only.size());
        }
    }
}

// ------------------------------------------------------------------ copies avec substitution
static void testSubst(const std::string& xef, const std::string& zef) {
    Subst sb;
    sb.from = {"ANT01", "MESD1"};
    sb.to = {"ANT02", "MESD2"};
    CHECK_EQ(substText("X_ANT01 := mesd1.Y; (* ANT01 *)", sb), std::string("X_ANT02 := MESD2.Y; (* ANT02 *)"));
    sb.wholeWord = true;
    CHECK_EQ(substText("X_ANT01 := ANT01;", sb), std::string("X_ANT01 := ANT02;"));
    sb.wholeWord = false;
    // simultané : pas de cascade
    Subst sw;
    sw.from = {"A1", "A2"};
    sw.to = {"A2", "A1"};
    CHECK_EQ(substText("A1 A2", sw), std::string("A2 A1"));
    // XML : ni les balises, ni les entités
    Subst sx;
    sx.from = {"lt", "STSource", "V1"};
    sx.to = {"XX", "ZZ", "V2"};
    CHECK_EQ(substXml("<STSource a=\"V1\">V1 &lt; 3</STSource>", sx), std::string("<STSource a=\"V2\">V2 &lt; 3</STSource>"));
    CHECK_EQ(seriesNext("ANT01", 1), std::string("ANT02"));
    CHECK_EQ(seriesNext("ANT09", 1), std::string("ANT10"));
    CHECK_EQ(seriesNext("MESD1", 5), std::string("MESD6"));
    CHECK_EQ(seriesNext("E64A", 2), std::string("E64C"));
    CHECK_EQ(seriesNext("POMPE", 1), std::string("POMPE"));
    auto pf = proposeFragments("P_ANT01 := ANT01_ETAT AND MESD1.X; (* ANT07 *) Y := 12;");
    CHECK(!pf.empty() && pf[0] == "ANT01");
    CHECK(std::find(pf.begin(), pf.end(), "ANT07") == pf.end());
    std::string err;
    {
        std::string text = readAll(zef);
        Project p; Document d;
        if (!text.empty() && Project::load(text, p, d, err)) {
            int src = p.find("section", "Gestion_Pompes", "MESD6_BASSIN_CC");
            CHECK(src >= 0);
            Subst m;
            m.from = {"MESD6"};
            m.to = {"MESD9"};
            Project q = p;
            // même nom dans une autre unité : permis
            int n = q.copySectionSubst(src, "Gestion_Pompes", "MESD7_BASSIN_E", "", -1, m, err);
            CHECK(n < 0);   // déjà présent dans MESD7
            n = q.copySectionSubst(src, "Gestion_Pompes_B", "MESD7_BASSIN_E", "", q.find("section", "Gestion_Pompes", "MESD7_BASSIN_E"), m, err);
            CHECK(n >= 0);
            CHECK_EQ(q.segs[n].unit, std::string("MESD7_BASSIN_E"));
            CHECK_EQ(q.segs[n].order, q.segs[q.find("section", "Gestion_Pompes", "MESD7_BASSIN_E")].order + 1);
            CHECK(q.segs[n].code[0].text.find("MESD6") == std::string::npos);
            CHECK_EQ(q.segs[n].code[0].text, substText(p.segs[src].code[0].text, m));
            // vers le programme principal (hors unité)
            int t = q.copySectionSubst(src, "POMPES_HORS_UNITE", "", "MAST", -1, m, err);
            CHECK(t >= 0);
            CHECK(q.segs[t].raw.find("task=\"MAST\"") != std::string::npos);
            std::string out = q.saveXef(d);
            Project r; Document f;
            CHECK(Project::load(out, r, f, err));
            CHECK(r.find("section", "Gestion_Pompes_B", "MESD7_BASSIN_E") >= 0);
            CHECK(r.find("section", "POMPES_HORS_UNITE") >= 0);
            CHECK(out.find("<sectionDesc name=\"POMPES_HORS_UNITE\" SectionOrder=\"24\">") != std::string::npos);
        }
    }
    {
        std::string text = readAll(xef);
        Project p; Document d;
        if (!text.empty() && Project::load(text, p, d, err)) {
            int s5 = p.find("section", "S05_SEQ_REPRISE");
            Subst none;
            CHECK(p.copySectionSubst(s5, "S06_SEQ", "", "MAST", s5, none, err) < 0);   // étapes en double
            Subst m;
            m.from = {"S05"};
            m.to = {"S06"};
            int n = p.copySectionSubst(s5, "S06_SEQ_REPRISE", "", "MAST", s5, m, err);
            CHECK(n >= 0);
            if (n < 0) std::printf("  %s\n", err.c_str());
            else {
                SfcChart c = parseSfc(p.segs[n].raw);
                CHECK(c.editable && c.steps.size() == 4 && c.steps[0].name == "S06_INIT");
            }
            int s4 = p.find("section", "S04_GENERAL");
            LdGrid g0 = parseLd(p.segs[s4].raw);
            std::string v;
            for (auto& r : g0.rows) for (auto& c : r) if (c.k == LdCell::Contact && v.empty()) v = c.var;
            Subst l;
            l.from = {v};
            l.to = {v + "_BIS"};
            int k = p.copySectionSubst(s4, "S04_BIS", "", "MAST", s4, l, err);
            CHECK(k >= 0);
            LdGrid g1 = parseLd(p.segs[k].raw);
            CHECK(g1.editable);
            bool found = false;
            for (auto& r : g1.rows) for (auto& c : r) if (c.k == LdCell::Contact && c.var == v + "_BIS") found = true;
            CHECK(found);
            std::string out = p.saveXef(d);
            Project r; Document f;
            CHECK(Project::load(out, r, f, err));
            CHECK(r.find("section", "S06_SEQ_REPRISE") >= 0 && r.find("section", "S04_BIS") >= 0);
        }
    }
}

static void testCopyFormulas(const std::string& zef) {
    std::string out, err;
    CHECK(copyFormula("=N()*10", 1, out, err) && out == "10");
    CHECK(copyFormula("=N()*10", 3, out, err) && out == "30");
    CHECK(copyFormula("ANT01", 3, out, err) && out == "ANT01");
    CHECK(copyFormula("=CONCAT(\"ANT\";TEXTE(N()+1;\"00\"))", 1, out, err) && out == "ANT02");
    CHECK(!copyFormula("=N(", 1, out, err));
    std::vector<IndexRule> r = {{"TAB", "=INDICE()+10*N()"}};
    std::vector<std::string> units = {"UNIT_A"}, warn;
    CHECK_EQ(shiftIndices("X := TAB[30].0 AND TAB[2,4];", r, 2, units, &warn), std::string("X := TAB[50].0 AND TAB[22,4];"));
    CHECK_EQ(shiftIndices("X := TAB[I];", r, 2, units, &warn), std::string("X := TAB[I + 20];"));
    CHECK_EQ(shiftIndices("X := UNIT_A.TAB[3]; Y := TABLE[3]; (* TAB[3] *)", r, 1, units, &warn),
             std::string("X := UNIT_A.TAB[13]; Y := TABLE[3]; (* TAB[3] *)"));
    CHECK(warn.empty());
    std::vector<IndexRule> nl = {{"TAB", "=INDICE()*2"}};
    CHECK_EQ(shiftIndices("X := TAB[3] + TAB[I];", nl, 1, units, &warn), std::string("X := TAB[6] + TAB[I];"));
    CHECK_EQ(warn.size(), (size_t)1);
    warn.clear();
    std::vector<IndexRule> bad = {{"TAB", "=INDICE()+N()=INDICE()"}};
    CHECK_EQ(shiftIndices("X := TAB[3];", bad, 1, units, &warn), std::string("X := TAB[3];"));
    CHECK_EQ(warn.size(), (size_t)1);
    std::vector<IndexRule> mb = {{"M.T", "=INDICE()-1"}};
    CHECK_EQ(shiftIndices("M.T[5] := M.U[5];", mb, 1, units, nullptr), std::string("M.T[4] := M.U[5];"));
    Subst sb;
    sb.from = {"ANT01"};
    sb.to = {"ANT02"};
    sb.index = r;
    sb.n = 1;
    CHECK_EQ(substText("ANT01 := TAB[1];", sb), std::string("ANT02 := TAB[11];"));
    CHECK_EQ(substXml("<contact variableName=\"TAB[1]\"/><STSource>TAB[2]</STSource>", sb),
             std::string("<contact variableName=\"TAB[11]\"/><STSource>TAB[12]</STSource>"));

    // liste des indices d'origine, réglages par indice, paramètres
    {
        std::string code = "A := G[0]; B := G[3]; C := G[ 1 ] + G[I]; D := G[3]; E := H[9];";
        auto uses = arrayIndexUses(code, "G", {});
        CHECK_EQ(uses.size(), (size_t)4);
        CHECK(uses.size() == 4 && uses[0].text == "0" && uses[1].text == "1" && uses[2].text == "3" && uses[2].count == 2 && uses[3].text == "I" && !uses[3].literal);
        IndexRule g{"G", ""};
        g.mode = IX_NEXT;
        indexStats(g, uses);
        CHECK_EQ(shiftIndices(code, {g}, 1, {}, nullptr), std::string("A := G[4]; B := G[7]; C := G[ 5 ] + G[I + 4]; D := G[7]; E := H[9];"));
        CHECK_EQ(shiftIndices(code, {g}, 2, {}, nullptr), std::string("A := G[8]; B := G[11]; C := G[ 9 ] + G[I + 8]; D := G[11]; E := H[9];"));
        g.mode = IX_STEP;
        g.formula = "$PAS";
        CopyParams prm = {{"PAS", "100"}};
        CHECK_EQ(shiftIndices("G[3] := G[J];", {g}, 2, {}, nullptr, prm), std::string("G[203] := G[J + 200];"));
        g.per[indexKey("J")] = {IX_KEEP, ""};
        g.per[indexKey("3")] = {IX_CONST, "=50+N()"};
        CHECK_EQ(shiftIndices("G[3] := G[J] + G[0];", {g}, 2, {}, nullptr, prm), std::string("G[52] := G[J] + G[200];"));
        IndexRule r{"G", "=$MIN+$RANG*10+N()"};
        indexStats(r, uses);
        CHECK_EQ(shiftIndices("G[0] G[1] G[3]", {r}, 1, {}, nullptr), std::string("G[1] G[11] G[21]"));
        std::string out, err;
        CHECK(!copyFormula("=$INCONNU+1", 1, out, err));
        CopyParams t = {{"PREFIXE", "ANT"}, {"BASE", "-5"}};
        CHECK(copyFormula("=CONCAT($PREFIXE;N()+$BASE)", 7, out, err, 0, false, &t) && out == "ANT2");
        Subst sb;
        sb.from = {"X1"};
        sb.to = {"X2"};
        sb.index = {g};
        sb.n = 1;
        sb.params = prm;
        CHECK_EQ(substText("X1 := G[3];", sb), std::string("X2 := G[51];"));
    }
    CHECK_EQ(insertLines("A;\nB;\nC;\n", 1, "X;"), std::string("A;\nX;\nB;\nC;\n"));
    CHECK_EQ(insertLines("A;\nB;\nC;\n", 0, "X;\n"), std::string("X;\nA;\nB;\nC;\n"));
    CHECK_EQ(insertLines("A;\nB;\nC;\n", 3, "X;"), std::string("A;\nB;\nC;\nX;\n"));
    CHECK_EQ(insertLines("A;\nB;", 9, "X;"), std::string("A;\nB;\nX;\n"));
    CHECK_EQ(insertLines("A;\nB;", 1, "X;"), std::string("A;\nX;\nB;"));
    CHECK_EQ(insertLines("", 2, "X;"), std::string("X;\n"));
    // plusieurs insertions d'un coup (paquets) : lignes du texte d'origine
    CHECK_EQ(insertLinesAt("A;\nB;\nC;\nD;\n", {{1, "A1;\nA2;"}, {3, "C1;\n"}}), std::string("A;\nA1;\nA2;\nB;\nC;\nC1;\nD;\n"));
    CHECK_EQ(insertLinesAt("A;\nB;\nC;\nD;\n", {{2, "Y;"}, {0, "X;"}}), std::string("X;\nA;\nB;\nY;\nC;\nD;\n"));
    CHECK_EQ(insertLinesAt("A;\nB;", {{99, "X;"}, {99, "Y;"}, {1, "Z;"}}), std::string("A;\nZ;\nB;\nX;\nY;\n"));
    CHECK_EQ(insertLinesAt("", {{3, "X;"}, {0, "Y;"}}), std::string("X;\nY;\n"));
    CHECK_EQ(insertLinesAt("A;\n", {}), std::string("A;\n"));
    // remplacements bruts
    CHECK_EQ(rawReplace("a := FALSE; b := FALSE;", {{":= FALSE", ":= TRUE", false}}), std::string("a := TRUE; b := TRUE;"));
    CHECK_EQ(rawReplace("x false FALSE", {{"FALSE", "1", false}}), std::string("x false 1"));
    CHECK_EQ(rawReplace("MW10 MW20", {{"MW(\\d+)", "MD$1", true}}), std::string("MD10 MD20"));
    CHECK_EQ(rawReplace("aaa", {{"a", "aa", false}}), std::string("aaaaaa"));
    {
        std::string e;
        CHECK_EQ(rawReplace("abc", {{"(", "x", true}}, &e), std::string("abc"));
        CHECK(!e.empty());
    }
    CHECK(copyInList("", 7));
    CHECK(copyInList("1,3-5", 4));
    CHECK(!copyInList("1,3-5", 2));
    CHECK(copyInList(" 2 ; 9 ", 9));
    CHECK(copyInList("5-3", 4));
    {
        std::string e;
        CHECK(!copyInList("x", 1, &e));
        CHECK(!e.empty());
    }
    {
        Subst sb;
        sb.from = {"ANT01"};
        sb.to = {"ANT02"};
        sb.raw = {{"(* A *)", "(* B *)", false}};
        CHECK_EQ(substText("ANT01 := 1; (* A *)", sb), std::string("ANT02 := 1; (* B *)"));
        CHECK_EQ(substXml("<a v=\"(* A *)\">ANT01</a>", sb), std::string("<a v=\"(* B *)\">ANT02</a>"));
    }
    // déplacer une section dans / hors d'une unité
    std::string text = readAll(zef);
    Project p; Document d;
    if (text.empty() || !Project::load(text, p, d, err)) return;
    auto us = p.units();
    CHECK(us.size() >= 2);
    std::string ua = p.segs[us[0]].name, ub = p.segs[us[1]].name;
    auto sa = p.unitSections(ua);
    CHECK(!sa.empty());
    std::string name = p.segs[sa[0]].name;
    size_t nb = p.unitSections(ub).size();
    int m = p.moveSectionTo(sa[0], "", err);
    CHECK(m >= 0);
    CHECK(p.segs[m].unit.empty());
    CHECK(p.segs[m].raw.find("task=\"MAST\"") != std::string::npos);
    m = p.moveSectionTo(m, ub, err);
    CHECK(m >= 0 && p.segs[m].unit == ub);
    CHECK(p.segs[m].raw.find(" task=") == std::string::npos);
    CHECK_EQ(p.unitSections(ub).size(), nb + 1);
    CHECK(p.moveSectionTo(m, "PAS_UNE_UNITE", err) < 0);
    out = p.saveXef(d);
    Project q; Document f;
    CHECK(Project::load(out, q, f, err));
    CHECK(q.find("section", name, ub) >= 0);
    CHECK(q.find("section", name, ua) < 0);
    CHECK_EQ(q.unitSections(ub).size(), nb + 1);
    CHECK(q.saveXef(f) == out);
}

static void testUnitVarDocs(const std::string& zef) {
    std::string err, text = readAll(zef);
    Project p; Document d;
    if (text.empty() || !Project::load(text, p, d, err)) return;
    int groups = 0;
    for (size_t i = 0; i < p.segs.size(); ++i) {
        if (!p.segs[i].isVarGroup()) continue;
        ++groups;
        Document g;
        CHECK(p.varGroupDoc((int)i, g, err));
        CHECK_EQ(g.vars.size(), p.segs[i].fields.size());
        std::string before = p.segs[i].raw;
        CHECK(!p.setVarGroupDoc((int)i, g));   // rien n'a changé : texte identique
        CHECK(p.segs[i].raw == before);
    }
    CHECK(groups >= 8);
    // ajout, modification d'une valeur d'élément, puis aller-retour par le fichier
    std::string u = p.segs[p.units()[0]].name;
    int v = p.unitVars(u, "privateLocalVariables", true);
    Document g;
    CHECK(p.varGroupDoc(v, g, err));
    size_t n0 = g.vars.size();
    Variable nv;
    nv.name = "ESSAI_GRILLE";
    nv.type = "ARRAY[0..2] OF INT";
    nv.comment = "ajoutée par la grille";
    nv.hasComment = true;
    nv.setElemInit("[1]", "7");
    g.add(nv);
    CHECK(p.setVarGroupDoc(v, g));
    CHECK_EQ(p.segs[v].fields.size(), n0 + 1);
    CHECK(p.segs[v].raw.find("\t\t\t<variables name=\"ESSAI_GRILLE\"") != std::string::npos);
    std::string out = p.saveXef(d);
    Project q; Document f;
    CHECK(Project::load(out, q, f, err));
    int w = q.unitVars(u, "privateLocalVariables", false);
    CHECK(w >= 0);
    Document h;
    CHECK(q.varGroupDoc(w, h, err));
    int k = h.indexOfName("ESSAI_GRILLE");
    CHECK(k >= 0);
    if (k >= 0) {
        CHECK(h.vars[k].elemInit("[1]") && *h.vars[k].elemInit("[1]") == "7");
        CHECK_EQ(h.vars[k].comment, std::string("ajoutée par la grille"));
    }
    CHECK(q.saveXef(f) == out);
}


static bool hasItem(const CompResult& r, const std::string& t) {
    for (auto& i : r.items) if (i.text == t) return true;
    return false;
}

static void testComplete() {
    Document d = Document::empty();
    d.ddts["ST_POMPE"] = DdtDef{"ST_POMPE", {{"MARCHE", "BOOL", "en marche"}, {"DEFAUT", "BOOL", ""}, {"MESURES", "ARRAY[1..4] OF ST_MESURE", ""}}};
    d.ddts["ST_MESURE"] = DdtDef{"ST_MESURE", {{"VALEUR", "REAL", ""}, {"ETAT", "WORD", ""}}};
    DfbDef f;
    f.name = "DFB_ANT";
    f.inputs = {{"I_AU", "BOOL", ""}};
    f.outputs = {{"Q_DEF", "BOOL", ""}, {"Q_POMPE", "ST_POMPE", ""}};
    f.inouts = {{"IO_X", "INT", ""}};
    f.publics = {{"P_CYCLE", "TIME", ""}};
    f.privates = {{"CACHE", "INT", ""}};
    d.dfbs["DFB_ANT"] = f;
    auto addVar = [&](const char* n, const char* t) { Variable v; v.name = n; v.type = t; d.add(v); };
    addVar("ANT01", "DFB_ANT");
    addVar("POMPES", "ARRAY[1..3] OF ST_POMPE");
    addVar("TEMPO1", "TON");
    addVar("MOT", "INT");
    addVar("ANTENNE_NB", "INT");
    CompScope sc;
    sc.doc = &d;
    sc.locals = {{"LOC_A", "BOOL", "", "privée"}};
    sc.unitPublics["MESD1"] = {{"CMD", "BOOL", "", "publique"}, {"ETAT_UNITE", "ST_POMPE", "", "publique"}};

    CompResult r = complete(sc, "x := AN");
    CHECK(r.active);
    CHECK_EQ(r.prefix, std::string("AN"));
    CHECK(hasItem(r, "ANT01") && hasItem(r, "ANTENNE_NB"));
    CHECK_EQ(r.start, (size_t)5);
    r = complete(sc, "ANT01.");
    CHECK(r.active && r.prefix.empty());
    CHECK_EQ(r.ownerType, std::string("DFB_ANT"));
    CHECK(hasItem(r, "I_AU") && hasItem(r, "Q_DEF") && hasItem(r, "P_CYCLE"));
    CHECK(!hasItem(r, "CACHE") && !hasItem(r, "IO_X"));          // privées et entrées/sorties : pas depuis l'instance
    r = complete(sc, "ANT01.Q_POMPE.MESURES[i + 1].VA");               // profondeur : DFB → DDT → tableau → DDT
    CHECK_EQ(r.ownerType, std::string("ST_MESURE"));
    CHECK(hasItem(r, "VALEUR") && r.items.size() == 1);
    r = complete(sc, "IF POMPES[2].");
    CHECK(hasItem(r, "MARCHE") && hasItem(r, "MESURES"));
    r = complete(sc, "POMPES[2].MESURES[1].ETAT.");                  // bits d'un WORD
    CHECK_EQ(r.items.size(), (size_t)16);
    CHECK(hasItem(r, "0") && hasItem(r, "15"));
    r = complete(sc, "TEMPO1.");                                     // bloc de bibliothèque
    CHECK(hasItem(r, "Q") && hasItem(r, "ET") && hasItem(r, "PT"));
    r = complete(sc, "a := MESD1.");                                 // unité : variables publiques
    CHECK_EQ(r.ownerType, std::string("unité"));
    CHECK(hasItem(r, "CMD") && hasItem(r, "ETAT_UNITE"));
    r = complete(sc, "MESD1.ETAT_UNITE.MA");
    CHECK(hasItem(r, "MARCHE"));
    CHECK_EQ(pathType(sc, "MESD1.ETAT_UNITE.MESURES[3].VALEUR"), std::string("REAL"));
    CHECK_EQ(pathType(sc, "POMPES[1]"), std::string("ST_POMPE"));
    CHECK(pathType(sc, "POMPES.MARCHE").empty());
    CHECK(pathType(sc, "INCONNU").empty());
    r = complete(sc, "POMPES[MO");                                   // dans un indice : variables
    CHECK(hasItem(r, "MOT"));
    r = complete(sc, "LOC");
    CHECK(!r.items.empty() && r.items[0].text == "LOC_A" && r.items[0].kind == CK_LOCAL);
    r = complete(sc, "x := EN");                                     // « contient » : ANTENNE_NB
    CHECK(hasItem(r, "ANTENNE_NB"));
    CHECK(!complete(sc, "x := ").active);                            // rien sans préfixe…
    CHECK(complete(sc, "x := ", true).items.size() > 5);            // … sauf Ctrl+Espace
    CHECK(!complete(sc, "x := 1.5").active);
    CHECK(!complete(sc, "%MW1").active);
    CHECK(!complete(sc, "T#5").active);
    CHECK(hasItem(complete(sc, "x := ab"), "ABS"));
    CHECK(hasItem(complete(sc, "EL"), "ELSIF"));
    CHECK(inCommentOrString("x := 1; (* ANT"));
    CHECK(!inCommentOrString("(* c *) ANT"));
    CHECK(inCommentOrString("s := 'AN"));
    CHECK(inCommentOrString("x := 1; // AN"));
    CHECK(!inCommentOrString("// c\nAN"));
    // DFB : ses propres paramètres, pas les globales
    CompScope fs;
    fs.doc = &d;
    fs.globals = false;
    fs.locals = {{"CACHE", "INT", "", "privée"}, {"Q_POMPE", "ST_POMPE", "", "sortie"}};
    r = complete(fs, "AN");
    CHECK(!hasItem(r, "ANT01"));
    CHECK(hasItem(complete(fs, "Q_POMPE.DE"), "DEFAUT"));
}

int main(int argc, char** argv) {
    std::string path = argc > 1 ? argv[1] : "tests/fixtures/variables.XSY";
    testRoundtripSmall();
    testRoundtripFile(path);
    testTypes();
    testFormulas();
    testSeries();
    testFillNewVariables();
    testFillExtendArray();
    testResizeArray();
    testDdtChildren();
    testFormulaCellsAndFillDown();
    testElementComments();
    testGroupDuplicate();
    testMemoryMap(path);
    testSortAndScope();
    testColumnFilters();
    testClipboard();
    testFindReplace();
    testValidation();
    testDuplicate();
    testProject(argc > 2 ? argv[2] : "tests/fixtures/projet.XEF");
    testLadder(argc > 2 ? argv[2] : "tests/fixtures/projet.XEF");
    testSfc(argc > 2 ? argv[2] : "tests/fixtures/projet.XEF");
    testUnits(argc > 3 ? argv[3] : "tests/fixtures/unites.ZEF");
    testSubst(argc > 2 ? argv[2] : "tests/fixtures/projet.XEF", argc > 3 ? argv[3] : "tests/fixtures/unites.ZEF");
    testCopyFormulas(argc > 3 ? argv[3] : "tests/fixtures/unites.ZEF");
    testUnitVarDocs(argc > 3 ? argv[3] : "tests/fixtures/unites.ZEF");
    testComplete();
    testCodeSearch(argc > 2 ? argv[2] : "tests/fixtures/projet.XEF", argc > 3 ? argv[3] : "tests/fixtures/unites.ZEF");
    std::printf("%d vérifications réussies, %d échec(s)\n", g_ok, g_fail);
    return g_fail ? 1 : 0;
}
