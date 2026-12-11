# XSY Studio

Éditeur de fichiers **XSY** (variables exportées de **Schneider Control Expert**) et de projets **XEF / ZEF**, en C++.
La liste des variables est une grande grille façon Excel, en arborescence dépliable à l'infini
(tableaux, instances de DDT, instances de DFB), avec formules, étirement, copier-coller depuis
Excel / Bloc-notes, recherche-remplacement et export fidèle du fichier.

Thème ISA-101 : gris neutres, angles droits, couleur réservée aux erreurs et aux alertes.

## Utilisation

1. Lancer `XSYStudio.exe` (aucune installation, aucune DLL à fournir).
2. **Importer un fichier XSY…** (ou glisser le fichier sur la fenêtre / sur l'exe).
   Dans Control Expert : *Outils › Éditeur de données*, clic droit › *Exporter*, format `.XSY`.
3. Modifier dans la grille, puis **Exporter XSY…** (Ctrl+S) ou **Copier le XSY** (presse-papier).
4. Réimporter le fichier dans Control Expert.

Aide complète dans l'application : **F1** (raccourcis, formules avec exemples, étirement, tableaux, presse-papier).

### Ce que l'on peut faire

- **Arborescence** : triangle à gauche du nom (ou Ctrl+→ / Ctrl+←) ; chaque élément de tableau et chaque
  champ de DDT / DFB a sa ligne. Le type d'un élément est fixé (grisé) ; sa valeur initiale et son
  **commentaire** se modifient élément par élément (`instanceElementDesc`) : par exemple un tableau
  `ARRAY[0..63] OF EBOOL` avec un texte différent pour chaque indice. Tant qu'un élément n'a pas de commentaire
  propre, celui du type s'affiche en gris ; étirer la colonne Commentaire numérote les textes.
- **Édition directe** : taper dans une cellule, Entrée / F2 / double-clic pour modifier, Échap pour annuler.
- **Étirer** : poignée noire en bas à droite de la sélection.
  - sur des variables (colonne Nom comprise) : crée de nouvelles variables, numéros des noms,
    adresses et commentaires incrémentés (`DI_ANT13_DEF_DISJ` → `DI_ANT14_DEF_DISJ`, `%I0.3.44` → `%I0.3.45`) ;
    si le nom existe déjà, suffixe `_2` (annoncé dans l'aperçu) ;
  - sur le dernier élément d'un tableau : agrandit le tableau (`ARRAY[1..44]` → `ARRAY[1..46]`) ;
  - sinon : remplit les cellules (séries, formules décalées). Ctrl pendant le glissement : copier sans incrémenter.
- **Clic droit** : couper / copier / coller, coller comme nouvelles variables, insérer une ligne ou une colonne
  de travail, dupliquer (le groupe), **dupliquer le groupe × N** (voir plus bas), taille du tableau,
  convertir en tableau, ajouter un attribut, remplir vers le bas, supprimer.
- **Clic droit sur un en-tête de colonne** : afficher / masquer les colonnes, insérer / renommer /
  supprimer une colonne de travail.
- **Presse-papier** : Ctrl+C donne du texte tabulé (collable dans Excel) ; Ctrl+V accepte Excel, Bloc-notes
  (tabulations ou `;`) et des morceaux de XSY. Ctrl+Alt+V : coller comme nouvelles variables en choisissant
  quelle colonne du texte va dans quel champ.
- **Rechercher / remplacer** : Ctrl+F / Ctrl+H (casse, mot entier, expression régulière, colonne, éléments repliés).
- **Contrôles** : noms (format, doublons, longueur), types, adresses (`%I`, `%Q`, `%M`, `%MW`, `%IW…`),
  valeurs initiales (bornes INT, TIME `T#…`, longueur STRING…). Rouge = refusé par Control Expert,
  ambre = à vérifier ; survoler la cellule pour lire le message.
- **Annuler / rétablir** : Ctrl+Z / Ctrl+Y.

### Raccourcis

| Touches | Action |
|---|---|
| Ctrl+O / Ctrl+N | Importer / nouveau fichier |
| Ctrl+S | Exporter le XSY |
| Ctrl+Z / Ctrl+Y | Annuler / rétablir |
| Flèches, Tab, Page↑/↓, Début/Fin | Se déplacer (Maj : étendre la sélection) |
| Ctrl+→ / Ctrl+← | Déplier / replier |
| Entrée, F2, double-clic | Modifier la cellule |
| Ctrl+C / Ctrl+X / Ctrl+V | Copier / couper / coller |
| Ctrl+Maj+V | Coller les valeurs seules |
| Ctrl+Alt+V | Coller comme nouvelles variables |
| Ctrl+M | Carte mémoire |
| Ctrl+Maj+T | Trier (jusqu'à 3 colonnes) |
| Ctrl+Maj+L | Filtrer la colonne courante / effacer tous les filtres |
| Ctrl+D / Ctrl+Maj+D | Dupliquer la sélection (bloc, numéros continués) / dupliquer le groupe × N |
| Ctrl+B | Remplir vers le bas |
| Ctrl++ / Ctrl+- (pavé numérique) | Insérer / supprimer une ligne |
| Ctrl+F / Ctrl+H | Rechercher / remplacer |
| F1 | Aide |

## Dupliquer un groupe de lignes

Sélectionnez une ou plusieurs lignes (par ex. `AO_IN_E1 %MW10.0` et `AO_IN_E2 %MW10.1`), puis
**Ctrl+Maj+D** (ou clic droit → *Dupliquer le groupe × N…*). Le dialogue découpe le **nom**, l'**adresse**
et le **commentaire** en nombres repérés `‹1›`, `‹2›`… (`%MW‹1:10›.‹2:0›`) et donne une règle à chacun :

| Règle | Effet | Exemple |
|---|---|---|
| Suite | le groupe continue | E1, E2 → E3, E4, E5, E6… |
| + pas à chaque copie | + pas × n° de copie | ANT13 → ANT14, ANT15… |
| Identique | recopié tel quel | `_S1` reste `_S1` |
| Formule | formule Excel avec K, I, M, N, R, V | `=V+10*K` |
| Comme le nom | prend la nouvelle valeur du nombre du nom de même valeur | « Antenne 13 » suit ANT13 |

Variables des formules : **K** = n° de copie (1…N), **I** = position dans le groupe (0…M‑1),
**M** = nombre de lignes du groupe, **N** = nombre de copies, **R** = K×M+I (rang global, l'original vaut 0…M‑1),
**V** = valeur d'origine de ce nombre.

Adresses : **À la suite** continue chaque zone selon la taille du type (`%MW10.15` → `%MW11.0`, un DINT occupe
2 mots, `%M1000` d'un `ARRAY[0..159] OF EBOOL` → `%M1160`, `%I0.3.44` → `%I0.3.45`), ou **règle par nombre**
— pour des bits de mots, les formules sont préremplies : mot `=10+ENT(R/16)`, bit `=MOD(R;16)` ; 2 bits par
voie en `%MW20` : `=20+ENT(R*2/16)` et `=MOD(R*2;16)`. L'aperçu signale en ambre les noms déjà pris
(suffixe `_2`) et les adresses déjà utilisées, en rouge les formules invalides. **Ctrl+D** fait une copie du
bloc juste en dessous avec les règles par défaut (E1, E2 → E3, E4) ; Ctrl+Z annule.

## Rechercher dans la sélection, trier, filtrer

- **Ctrl+F / Ctrl+H dans une sélection** : sélectionnez une plage puis Ctrl+F ou Ctrl+H ; « Dans la sélection
  seulement » est coché et la plage est figée (teintée en jaune pâle) pendant qu'on parcourt les résultats.
  *Remplacer tout* ne touche que cette plage. « Reprendre la sélection actuelle » pour en changer.
- **Trier** : triangle à droite de chaque en-tête (croissant / décroissant), clic droit sur l'en-tête
  (toute la liste, seulement la sélection, tri personnalisé, retour à l'ordre d'import), ou **Édition › Trier…**
  (Ctrl+Maj+T) sur 3 colonnes. Ordre naturel (E2 avant E10), nombres comparés comme des nombres, vides en dernier,
  adresses par zone puis position réelle (`%MD4` entre `%MW3` et `%MW5`). L'ordre est repris dans le XSY exporté ;
  Ctrl+Z annule.
- **Filtrer par colonne** (comme le filtre automatique d'Excel) : entonnoir à gauche du triangle de tri, clic
  droit › *Filtrer…*, ou Ctrl+Maj+L sur la colonne courante. Cochez les valeurs à garder (Type = `EBOOL` et `INT`
  seulement, « (Vides) » pour les cellules vides) et/ou posez jusqu'à deux conditions reliées par Et / Ou :
  contient, commence par (adresse commence par `%I0.3.`), supérieur ou égal (adresse ≥ `%MW100`, comparée par zone
  et position), expression régulière, est vide… Les filtres de plusieurs colonnes se combinent ; la colonne
  filtrée est soulignée en bleu et la barre d'état affiche « Filtres : Type, Adresse · 49 / 667 variables » avec
  un bouton *Effacer les filtres* (aussi Affichage › Effacer tous les filtres, ou Ctrl+Maj+L).
  Remplir vers le bas, copier, supprimer et Rechercher / remplacer ne touchent que les lignes affichées (case
  « Seulement les variables affichées », cochée d'office quand un filtre est actif) ; aller à une variable masquée
  efface les filtres. Les filtres ne sont pas enregistrés dans le XSY.

## Carte mémoire et chevauchements

**Affichage › Carte mémoire** (Ctrl+M, ou le bouton de la barre d'outils) montre l'occupation de chaque zone :
`%M` (bits), `%MW` avec `%MD`/`%MF` (2 mots à partir du même numéro), `%KW`, `%S`/`%SW`, et les E/S topologiques.
Une case = un mot (un bit pour `%M`) : libre, occupé, bits `%MWi.j` utilisés, **chevauchement** (ambre).
Survol : variables de la case ; clic : aller à la variable. Les grandes plages vides sont résumées.

- **Tailles** : INT 1 mot, DINT/REAL/TIME 2, LREAL/DT 4, `STRING[n]` (n+1)/2, tableaux = éléments × taille,
  DDT = champs (BOOL/BYTE sur 1 octet, champs ≥ 2 octets alignés sur un mot). Sur M580, l'alignement des DDT peut
  être plus large : la taille calculée est alors un minimum.
- **Chevauchements** (ex. DINT en `%MW100` + INT en `%MW101`, EBOOL dans un tableau de `%M`, même voie d'E/S deux fois) :
  avertissement ambre dans la colonne Adresse, liste cliquable en haut de la carte. Un mot et ses bits
  (`%MW10` et `%MW10.3`) ne sont pas signalés.
- **Liste des variables** (onglet E/S, et bouton dans chaque zone mémoire) : arbre dépliable. E/S regroupées par
  module (`0.3` pour `%I0.3.x` et `%IW0.3.x`, `%I\2.1\0.3.x` en déporté, voies `%CH`), voies dans l'ordre naturel.
  Tableaux et DDT se déplient jusqu'aux éléments avec leur adresse calculée (`[3]` d'un tableau d'INT en `%MW200` →
  `%MW203` ; tableaux de BYTE : octet 0 / 1 ; champs de DDT : adresse estimée « ≈ »). Filtre, tout déplier / replier,
  clic = aller à la ligne dans la grille.
- **Chercher N mots libres à partir de…** : première plage libre assez grande (départ pair en option), surlignée,
  adresse copiable.
- La **duplication de groupe** signale aussi les adresses qui chevauchent des variables existantes.

## Onglet Projet (XEF / ZEF)

Deux onglets : **Variables (XSY)** et **Projet (XEF / ZEF)**. Ouvrir un `.XEF` ou un `.ZEF`
(Control Expert : *Fichier › Exporter le projet*) bascule sur l'onglet Projet. Chaque onglet garde son fichier.

- **Arbre** : configuration matérielle (lecture), variables (même grille que l'onglet XSY), DDT, DFB,
  sections par tâche dans l'ordre d'exécution, fonctions de bibliothèque utilisées.
- **Sections** : créer en ST, LD ou SFC, dupliquer (ST, LD), renommer, supprimer, changer l'ordre (↑ ↓).
  Éditeur ST coloré (survol d'une variable : type, adresse, commentaire). *Copier la sélection vers…* ajoute
  des lignes de code à la fin d'une autre section, d'une action / transition SFC ou d'un DFB.
- **Ladder** : éditeur graphique en grille — contacts NO / NF / P / N, bobines, S, R, liaisons horizontales et
  verticales (branches en parallèle), gomme, insertion / suppression de lignes, propositions de variables.
  Les blocs (TON, TP, DFB…) et commentaires existants sont conservés ; leurs paramètres se modifient.
- **Grafcet** : séquences d'étapes — ajouter / renommer / supprimer une étape, étape initiale, actions
  N / P1 / P0 / S / R, conditions de transition en ST, étape visée par le renvoi. Les Grafcet à divergences
  s'affichent ; leur structure se modifie en XML.
- **DDT** : champs (nom, type, valeur initiale, commentaire). **DFB** : entrées, sorties, entrées/sorties,
  variables publiques et privées, code ST. Créer, renommer (les variables suivent), importer (`.XDD`, `.XDB`,
  `.XEF`, `.ZEF`, `.XSY`), exporter (`.XDD`, ou `.XDB` avec les DDT nécessaires).
- **Unités de programmation** (M580) : dans l'arbre, à leur place dans l'ordre d'exécution de la tâche.
  Variables publiques / privées dans la même grille que la table des variables (formules, étirer, Dupliquer × N,
  filtres, tri, Ctrl+F / Ctrl+H ; commentaires et valeurs d'éléments conservés), sections propres
  à l'unité (un même nom de section peut exister dans plusieurs unités). Créer, renommer, monter / descendre,
  supprimer une unité ; créer, dupliquer, déplacer des sections dedans. Une section peut être dans une
  unité ou hors unité : « Déplacer vers » (clic droit) la fait entrer dans une unité ou en sortir.
- **Chercher dans le code (Ctrl+F)** : variables, éléments de tableaux et membres de DDT dans tout le code
  (ST, SFC, DFB, unités, contacts / bobines / blocs LD), hors commentaires et chaînes. `WCOMM` trouve aussi
  `WCOMM[3]` et `UNITÉ.WCOMM` ; `WCOMM[*].0` le bit 0 de chaque élément ; `.ETAT` ce membre de n'importe quelle
  variable. Clic : aller au code. Remplacer dans les occurrences cochées.
- **Copies ×N avec substitution** : une ligne par copie, une colonne par fragment remplacé (`MESD6 → MESD7`,
  `ANT01 → ANT02`…), remplissage en série, collage depuis Excel. Copier une section entière (ST, LD, SFC)
  vers de nouvelles sections (dans l'unité choisie), ajouter un bout de code à la fin de plusieurs sections,
  ou créer des sections ST. Aperçu avec les noms inconnus créés par la substitution. Choix des variables
  avec recherche ; formules dans les cases (`=CONCAT("ANT";TEXTE(N()+1;"00"))`, `N()` = numéro de la copie) ;
  paramètres `$NOM` réutilisables ; indices de tableaux : liste des indices d'origine, réglage par tableau ou par
  indice (à la suite, pas, constante, formule `=INDICE()+10*N()`, inchangé). Insertion à la fin, au début, à une
  ligne donnée, juste après la sélection ou aux mêmes lignes. **Paquets** : Ctrl + glisser (ou Ctrl + clic) marque
  plusieurs blocs de lignes, copiés ensemble, juste après chaque paquet, aux mêmes lignes ou à la fin.
  **Remplacements bruts** : texte exact (ou regex) remplacé en dernier dans toutes les copies ou certaines (`2`, `1,3-5`).
  Clic droit dans le code ST, les schémas LD et les Grafcet.
- **Aide à la saisie** (code ST, actions / transitions SFC, DFB, variables et broches LD) : variables, puis après
  un point les membres (DDT, entrées / sorties / publiques des DFB, broches TON / CTU…, publiques d'une unité,
  bits d'un entier), à n'importe quelle profondeur (`ANT01.Q_POMPE.MESURES[i].VALEUR`). Tab valide, ↑ ↓, Échap,
  Ctrl+Espace pour ouvrir la liste.
- **Zoom** : Ctrl + molette dans le code, les aperçus, les schémas LD et les Grafcet (Ctrl+0 = 100 %). Sous une
  fenêtre ouverte, le reste devient un peu transparent, selon le nombre de fenêtres empilées.
- **Vue XML (expert)** pour tout élément ; annuler / rétablir sur toutes les opérations.
- **Export** `.XEF` ou `.ZEF` selon l'extension ; ce qui n'est pas modifié est réécrit à l'octet près.

Pas encore : FBD (ni affichage graphique ni création), divergences SFC à la souris, paramètres d'entrée /
sortie des unités (affichés et modifiables s'ils sont présents, non testés faute d'exemple).

## Formules

Une cellule qui commence par `=` contient une formule. Séparateur `;` (ou `,`), références `A14`,
`$A$14`, plages `A2:A10`. Les références suivent la cellule visée quand on déplie, replie ou insère des
lignes ; si la ligne visée est repliée, la référence s'affiche par son chemin (`{GW_REQ[1].ESCLAVE}D`).
Dans les colonnes du XSY (nom, commentaire…), c'est le **résultat** qui est écrit à l'export.
Noms français et anglais acceptés.

**Texte**

| Fonction | Rôle | Exemple |
|---|---|---|
| `&` | Colle deux textes | `="ANT"&"05" → ANT05` |
| `CONCAT(a; b; …)` (CONCATENER, CONCATENATE) | Colle des textes ou une plage | `=CONCAT("DI_"; A2) → DI_ANT05` |
| `TEXTE(n; "00")` (TEXT) | Nombre mis en forme (zéros, décimales) | `=TEXTE(7;"00") → 07` |
| `GAUCHE(t; n)` (LEFT) | n premiers caractères | `=GAUCHE("ANT05";3) → ANT` |
| `DROITE(t; n)` (RIGHT) | n derniers caractères | `=DROITE("ANT05";2) → 05` |
| `STXT(t; début; n)` (MID) | Extrait au milieu | `=STXT("DI_ANT05";4;3) → ANT` |
| `NBCAR(t)` (LEN) | Longueur | `=NBCAR("ANT05") → 5` |
| `MAJUSCULE(t)` (UPPER) | En majuscules | `=MAJUSCULE("ant") → ANT` |
| `MINUSCULE(t)` (LOWER) | En minuscules | `=MINUSCULE("ANT") → ant` |
| `SUPPRESPACE(t)` (TRIM) | Retire les espaces en trop | `=SUPPRESPACE(" a  b ") → a b` |
| `SUBSTITUE(t; ancien; nouveau)` (SUBSTITUTE) | Remplace un texte par un autre | `=SUBSTITUE(A2;"ANT05";"ANT22")` |
| `REMPLACER(t; début; n; nouveau)` (REPLACE) | Remplace n caractères | `=REMPLACER("ANT05";4;2;"22") → ANT22` |
| `TROUVE(quoi; dans)` (FIND) | Position (sensible à la casse) | `=TROUVE("_";"DI_ANT") → 3` |
| `CHERCHE(quoi; dans)` (SEARCH) | Position (sans casse) | `=CHERCHE("ant";"DI_ANT") → 4` |
| `REPT(t; n)` | Répète un texte | `=REPT("0";3) → 000` |
| `NOMBRE_FIN(t)` (LAST_NUMBER) | Dernier nombre d'un texte | `=NOMBRE_FIN("ANT05_PDT") → 5` |
| `VALEUR(t)` (VALUE, CNUM) | Texte → nombre | `=VALEUR("12")+1 → 13` |

**Calcul**

| Fonction | Rôle | Exemple |
|---|---|---|
| `+ - * / ^ %` | Opérations | `=2*(3+4) → 14` |
| `SOMME(…)` (SUM) | Somme d'une plage | `=SOMME(D2:D10)` |
| `MIN(…) / MAX(…)` | Plus petit / plus grand | `=MAX(D2:D10)` |
| `ARRONDI(x; n)` (ROUND) | Arrondi à n décimales | `=ARRONDI(1.256;2) → 1.26` |
| `ENT(x)` (INT) | Partie entière | `=ENT(7.9) → 7` |
| `MOD(a; b)` | Reste de la division | `=MOD(N();4) → 0,1,2,3,0…` |
| `ABS(x)` | Valeur absolue | `=ABS(-3) → 3` |
| `PUISSANCE(a; b)` (POWER) | a puissance b | `=PUISSANCE(2;10) → 1024` |

**Logique**

| Fonction | Rôle | Exemple |
|---|---|---|
| `SI(cond; si_vrai; si_faux)` (IF) | Condition | `=SI(N()<3;"A";"B")` |
| `ET(…) / OU(…) / NON(x)` (AND, OR, NOT) | Opérateurs logiques | `=ET(N()>0;N()<5)` |
| `SIERREUR(x; sinon)` (IFERROR) | Valeur de secours | `=SIERREUR(VALEUR(A2);0)` |
| `ESTVIDE(x)` (ISBLANK) | Cellule vide ? | `=ESTVIDE(D2)` |
| `= <> < > <= >=` | Comparaisons | `=D2>=10` |

**Position**

| Fonction | Rôle | Exemple |
|---|---|---|
| `LIGNE() / COLONNE()` (ROW, COLUMN) | Numéro de ligne / colonne | `=LIGNE() → 14` |
| `N()` | Rang dans la série étirée (0, 1, 2…) | `="ANT"&TEXTE(N()+5;"00")` |
| `INDICE()` (IDX) | Indice de l'élément de tableau de la ligne | `[7] → 7` |
| `NOM()` (NAME) | Nom de la ligne | `=NOM() → ESCLAVE` |
| `CHEMIN()` (PATH) | Chemin complet | `=CHEMIN() → GW_REQ[1].ESCLAVE` |
| `PARENT()` | Nom du parent | `=PARENT() → GW_REQ[1]` |
| `TYPE()` | Type de la ligne | `=TYPE() → INT` |

**Automate**

| Fonction | Rôle | Exemple |
|---|---|---|
| `ADR_INC(adr; n)` (ADDR_INC) | Incrémente le dernier champ d'une adresse | `=ADR_INC("%MW100";5) → %MW105` |
| `TABLEAU(type; a; b)` (ARRAY) | Écrit un type tableau | `=TABLEAU("INT";1;22) → ARRAY[1..22] OF INT` |
| `BORNE_MIN(t) / BORNE_MAX(t)` | Bornes d'un type tableau | `=BORNE_MAX(B2) → 22` |
| `TAILLE(t)` (SIZE) | Nombre d'éléments | `=TAILLE(B2) → 22` |
| `TYPE_ELEM(t)` | Type des éléments | `=TYPE_ELEM(B2) → INT` |
| `DUREE(ms)` (DURATION) | Valeur TIME | `=DUREE(1500) → T#1S500MS` |
| `BOOLEEN(x)` (BOOL) | TRUE ou FALSE | `=BOOLEEN(1) → TRUE` |

Exemple à étirer vers le bas : `=CONCAT("DI_ANT"; TEXTE(N()+5; "00"); "_DEF_DISJ")` → `DI_ANT06_DEF_DISJ`, `DI_ANT07_DEF_DISJ`…

## Fidélité de l'export

- Les variables non modifiées sont réécrites **à l'octet près** (texte d'origine) ; les DDT, les DFB et leur
  code ST sont recopiés tels quels. UTF-8, fins de ligne CRLF, indentation par tabulations, comme Control Expert.
- Les variables modifiées ou créées sont régénérées au format Control Expert (balises `comment`,
  `attribute`, `variableInit`, `instanceElementDesc`).
- Testé sur un export réel de 667 variables, 18 DDT et 9 DFB : relecture puis réécriture identique,
  y compris en forçant la régénération de toutes les variables.
- **À vérifier au premier import** d'un fichier où XSY Studio a ajouté des valeurs initiales : l'ordre des
  balises `variableInit` / `instanceElementDesc` suit la DTD 41 telle que nous la connaissons.

## Compiler

Le code est en C++17, interface [Dear ImGui](https://github.com/ocornut/imgui) 1.91.9 (incluse dans
`third_party/`, licence MIT), [miniz](https://github.com/richgel999/miniz) 3.0.2 pour les ZEF (licence MIT),
[ImGuiColorTextEdit](https://github.com/BalazsJako/ImGuiColorTextEdit) pour l'éditeur ST (licence MIT),
polices IBM Plex intégrées (licence OFL, `resources/fonts/`).

**Windows, Visual Studio 2019/2022** (CMake inclus dans Visual Studio) :

```bat
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

L'exécutable est `build\Release\XSYStudio.exe`.

**Depuis Linux, exécutable Windows autonome** (MinGW-w64) :

```bash
./scripts/build-windows.sh
```

L'exécutable est `dist/XSYStudio.exe` (aucune DLL à joindre : seulement celles de Windows).

**Linux** (SDL2 + OpenGL, pour le développement) :

```bash
cmake -S . -B build-linux && cmake --build build-linux -j && ./build-linux/XSYStudio fichier.XSY
```

**Tests du cœur** (lecture/écriture, formules, séries, étirement, tableaux, DDT, presse-papier,
recherche, contrôles, annuler) :

```bash
cmake --build build-linux --target xsy_tests && ./build-linux/xsy_tests tests/fixtures/variables.XSY
```

## Organisation

| Dossier | Contenu |
|---|---|
| `src/core/` | Sans interface : XML, types IEC, document XSY, formules, grille (étirement, presse-papier, recherche, contrôles, annuler), projet XEF/ZEF et unités (`project`), Ladder (`ladder`), Grafcet (`sfc`), recherche dans le code (`codesearch`) |
| `src/app/app.cpp` | Interface (accueil, grille, dialogues, aide) |
| `src/app/main_win32.cpp` | Lanceur Windows (Direct3D 11, boîtes de dialogue Windows, glisser-déposer) |
| `src/app/main_sdl.cpp` | Lanceur Linux |
| `tests/` | Tests du cœur et fichier d'exemple |
