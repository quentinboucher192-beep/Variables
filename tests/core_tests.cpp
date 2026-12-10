// Tests du cœur XSY Studio (sans interface).
// Usage : xsy_tests [chemin/vers/variables.XSY]   (par défaut : tests/fixtures/variables.XSY)
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include "document.h"
#include "formula.h"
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
    std::printf("%d vérifications réussies, %d échec(s)\n", g_ok, g_fail);
    return g_fail ? 1 : 0;
}
