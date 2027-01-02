# Consoles en fenêtres séparées : plan

Plan du 2027-01-02. À relire avant de commencer. Rien de ce qui suit n'est codé, sauf les « Préalables ».

Les points marqués **(proposé)** n'ont pas été validés par l'utilisateur. Les questions à trancher sont à la fin.

## But

Sortir les consoles (F10 et F12) du système de documents, et les afficher chacune dans une fenêtre, comme les agents.

Ce qu'on y gagne :

- Le document actif est toujours un fichier. F11, Ctrl+P, Ctrl+Shift+F et l'outil `get_editor_context` ne perdent plus leur contexte parce qu'une console est active.
- Un vrai fichier `.console` s'ouvre en texte par tous les chemins.
- « Enregistrer » et « Enregistrer sous », qui n'écrivent rien mais signalent un succès, disparaissent.
- Plus de menus à désactiver un par un (`ConsoleView::OnUpdate`).

Ce qu'on y perd :

- Ctrl+Tab entre le code et la console : il faut Alt+Tab.
- La vue partagée des onglets (console à côté du code dans la même fenêtre).
- La barre de menus dans la console : les raccourcis utiles sont à remettre un par un.
- Les consoles ne sont plus dans `app.documents` (Lua), et n'envoient plus les événements de document.

Écartés : agents en onglets, et choix entre onglet et fenêtre pour chaque console ou agent. Le contenu de la console sera tout de même dans un panneau indépendant de sa fenêtre, ce qui garde la deuxième possibilité ouverte.

## Préalables

Corrigés séparément, avant la conversion, car elle ne les aurait pas fait disparaître :

- Fin d'une commande : toute la sortie est affichée, et aucun objet détruit n'est plus utilisé.
- Fermeture d'une console dont la commande n'est pas terminée : question (arrêter, laisser continuer, ne pas fermer).
- Fermeture de l'application pendant qu'un agent travaille : question.
- Session : les documents jamais enregistrés n'y sont plus notés, et les chemins contenant `\n`, `\r`, `\t` ou des accents sont relus correctement.

À ne pas corriger à part, car la conversion les supprime : fichiers `.console` et faux enregistrement.

## Comportement

1. F10 demande une commande, puis ouvre une fenêtre dont le titre est la commande. Le focus est dans la zone de texte.
2. F12 ouvre la console Lua. Il n'y en a qu'une : si elle existe déjà, sa fenêtre est restaurée, passe devant et prend le focus.
3. Chaque console apparaît dans la barre des tâches, donc dans Alt+Tab.
4. La saisie, l'historique (Alt+Haut / Alt+Bas), l'effacement et les annonces ne changent pas.
5. Ctrl+Entrée sur un nom de fichier ouvre ce fichier **et met la fenêtre principale devant**.
6. Échap ne fait rien, comme dans les agents. Alt+F4 ferme, et Ctrl+F4 aussi **(proposé)**.
7. Une console dont la commande est terminée se ferme sans question. Sinon, même question qu'aujourd'hui.
8. Une erreur Lua (`App::OnLuaMessage`) s'écrit dans la console Lua si elle est ouverte. Aujourd'hui, elle passe aussi devant : à garder ou non, voir la question 3.

### Raccourcis de la fenêtre

| Raccourci | Action |
| --- | --- |
| Ctrl+Shift+L | Effacer |
| Ctrl+F4 | Fermer **(proposé)** |
| Ctrl+S | Enregistrer le texte dans un fichier **(proposé, question 2)** |
| F10, F11, Shift+F11, F12, Ctrl+J | Mêmes actions que dans la fenêtre principale **(proposé)** |

Ctrl+C, Ctrl+X, Ctrl+V et Ctrl+A sont gérés par la zone de texte elle-même : à vérifier, puisqu'il n'y a plus de menu Édition. Les autres actions (effacer, enregistrer, fermer) sont aussi dans le menu contextuel **(proposé)**, sinon elles ne seraient visibles nulle part.

### Quitter l'application

Une console ouverte ne compte plus comme un document. Avec `exit_on_last_close`, fermer le dernier fichier quitte donc l'application même s'il reste des consoles **(proposé)**, comme pour les agents. La condition est que rien ne soit en cours :

- `App::OnClose` pose déjà la question pour les agents. L'étendre aux consoles dont la commande n'est pas terminée, avec **une seule** question qui cite tout ce qui est en cours.
- Si l'utilisateur renonce alors que le dernier document vient d'être fermé, un document vide est créé. C'est déjà en place dans `App::OnDocumentClosed`.
- Si l'utilisateur confirme, les commandes en cours sont arrêtées.
- Une console sans commande en cours est perdue sans question, comme aujourd'hui.

## Architecture

### Nouveaux fichiers, dans `src/console/`

**`ConsolePanel.*`**, un `wxPanel` qui reprend `ConsoleView` sans rien savoir de sa fenêtre :

- membres : `ConsoleEditor`, `liveAppender1`, `liveAppender2`, `liveSubmitter`, `process`, `history` ;
- méthodes : `ExecuteCommand`, `MakeLuaConsole`, `ClearConsole`, `IsCommandRunning`, `ReleaseCommand`, `CanClose` (la question de `ConsoleDocument::OnSaveModified`) ;
- pas d'appel à `Raise`, `SetTitle`, ni de recherche de la fenêtre parente, sauf comme parent des boîtes de dialogue.

**`ConsoleDialog.*`**, la fenêtre, sur le modèle d'`AgentDialog` :

- `wxDialog` avec `wxRESIZE_BORDER | wxMINIMIZE_BOX | wxMAXIMIZE_BOX | wxDIALOG_NO_PARENT`, parent = fenêtre principale ;
- `SetEscapeId(wxID_NONE)`, table de raccourcis, menu contextuel ;
- `ShowConsole()` : restaurer si réduite, `Show`, `Raise`, focus dans la zone de texte ;
- `OnClose` : `panel->CanClose()`, sinon `Veto` ; puis `Destroy`.

### Fichiers supprimés

`ConsoleDocument.*` et `ConsoleView.*`.

### Fichiers modifiés

- **`ConsoleEditor.*`** : `ConsoleView* view` devient `ConsolePanel* panel` ; `GetDocument` disparaît.
- **`LiveTextAppender.*`** : `LuaConsoleTextAppender` garde un `wxView*`, qui ne sert qu'à `Activate`. Le remplacer par le `ConsolePanel`, la fenêtre étant retrouvée par `GetParentWindow<ConsoleDialog>`.
- **`App.cpp` / `App.hpp`** :
  - `initDocManager` : supprimer le modèle « Console ». C'est ce qui règle le cas des fichiers `.console` ;
  - `CreateLuaConsole` renvoie un `ConsoleDialog*` et non plus un `AbstractDocument*` ;
  - `ShowOrCreateLuaConsole`, `OnLuaMessage` : `ShowConsole()` au lieu de `GetView()->Activate(true)` ;
  - `ExecuteCommand` : créer la fenêtre, et la détruire sans l'avoir montrée si la commande ne démarre pas ;
  - `OnClose` : question commune aux agents et aux consoles ;
  - `DoQuickJump` : mettre la fenêtre principale devant quand l'appel vient d'une autre fenêtre.
- **`constants.hpp`** : `IDM_CLEAR_CONSOLE` reste ; ajouter les identifiants pour enregistrer et fermer.
- **`lang/main_fr.properties`** : libellés du menu contextuel.
- **`src/lua/app/App.cpp`** : commentaire de `execute` (« in a new tab/window »), d'où vient `doc/scripting-reference.md`.

`AgentTools.cpp` n'a rien à changer : il ne connaît que `TextDocument` ou la liste des documents.

## Points délicats

1. **Raccourcis et menu de la fenêtre principale.** `App::OnMenuAction` envoie ce qu'il ne connaît pas à la vue active. Ne mettre dans la table de la console que des identifiants traités directement par `App` (F10, F11, F12, Ctrl+J), sinon ils agiraient sur le document caché derrière. Vérifier que ces événements, émis depuis un `wxDialog`, arrivent bien à `App`.
2. **Parent des boîtes de dialogue.** F10 et Ctrl+J utilisent `GetTopWindow()`, c'est-à-dire la fenêtre principale. Depuis une console, celle-ci passerait devant à la fermeture de la boîte. Utiliser la fenêtre active.
3. **Ctrl+Entrée et saut rapide.** `doc->Activate()` ne met pas la fenêtre principale devant. `App::DoQuickJump` est aussi appelé par l'IPC et par Lua : ne mettre devant que pour Ctrl+Entrée et Ctrl+J, pas dans tous les cas. Attention au mode SDI, où la fenêtre principale est cachée : c'est la fenêtre du document qu'il faut mettre devant.
4. **Chemins relatifs.** Ctrl+Entrée cherche un chemin relatif depuis le répertoire courant, puis dans l'espace de travail du document actif. Ce document sera désormais un fichier et non la console : la recherche aboutira plus souvent. Ce changement est voulu.
5. **Destruction avec la fenêtre principale.** La console est détruite sans passer par `OnClose`. Le destructeur de `ConsolePanel` doit donc libérer la commande (`ReleaseCommand`), et la question doit avoir été posée avant, dans `App::OnClose`.
6. **Ordre de destruction.** Les objets qui lisent la sortie gardent un pointeur vers la zone de texte. Dans le destructeur du panneau, les libérer avant les contrôles enfants.
7. **`LuaConsoleTextAppender::instance`** est remis à nul par son destructeur : F12 pendant la fermeture de la fenêtre (`Destroy` est différé) ne doit pas réutiliser la fenêtre mourante. Tester `IsBeingDeleted`, comme `FindAgentByFile`.
8. **Modes SDI et MDI.** En SDI, les consoles sont déjà dans des fenêtres, mais avec une barre de menus et une barre d'outils : elles les perdent. En MDI, elles sortent de la fenêtre principale.
9. **Scripts existants.** Un script qui cherche une console dans `app.documents` (type `consoleDoc`) ne la trouvera plus. `app.execute` garde sa signature. À signaler dans les notes de version.

## Étapes

Chaque étape se compile et peut faire l'objet d'un commit.

1. **Extraire `ConsolePanel`.** `ConsoleView` ne fait plus que le contenir. Rien ne change pour l'utilisateur. C'est l'étape à tester le plus soigneusement : elle déplace tout le code des commandes.
2. **`ConsoleDialog` pour F10 et F12.** `App` crée des fenêtres. Supprimer `ConsoleDocument`, `ConsoleView` et le modèle de document.
3. **Raccourcis, menu contextuel, retour à la fenêtre principale** (points délicats 1 à 3).
4. **Question commune à la fermeture** de l'application, pour les agents et les consoles.
5. **Enregistrement du texte** de la console, si la question 2 est acceptée.
6. **Documentation** : `scripting-reference`, `configuration.md` (`exit_on_last_close`), notes de version.

## Tests

Par script, sur un bureau Windows séparé, pour ne pas gêner l'écran ni le lecteur d'écran :

- commande courte ; sortie sans retour à la ligne final ; sortie très longue ; sortie d'erreur ; saisie envoyée à la commande ;
- fermeture pendant une commande, avec chacune des trois réponses, puis fin de la commande ;
- commande qui laisse un programme en arrière-plan ;
- F12 deux fois ; F12 après fermeture ; erreur Lua avec et sans console ;
- fermeture du dernier document avec une commande ou un agent en cours, avec oui et non ;
- fichier `.console` par la ligne de commande, Ctrl+J, les fichiers récents et Ctrl+O ;
- modes `auinotebook`, `notebook`, `sdi` et `mdi`.

À l'écoute, avec JAWS et NVDA :

- titre de la fenêtre et focus à l'ouverture, lecture de la sortie pendant que la console est active ou non ;
- Alt+Tab entre la console, l'éditeur et un agent ;
- Ctrl+Entrée sur une erreur de compilation, puis retour à la console au même endroit ;
- fenêtre active après la fermeture d'une console.

## Questions à trancher

1. **Faut-il convertir aussi la console Lua ?** Proposition : oui, les deux partagent tout leur code, et un seul cas resterait sinon dans le système de documents.
2. **Ctrl+S doit-il enregistrer le texte de la console ?** Proposition : oui, avec un simple « Enregistrer sous » en UTF-8. Aujourd'hui, la commande existe mais n'écrit rien.
3. **Une erreur Lua doit-elle mettre la console Lua devant ?** Proposition : non, seulement l'écrire et l'annoncer. Avec une fenêtre séparée, un plugin qui échoue pendant la frappe volerait le focus.
4. **Fermer le dernier fichier doit-il quitter l'application s'il reste une console sans commande en cours ?** Proposition : oui, comme pour les agents.
5. **F10 doit-il réutiliser une console dont la commande est terminée ?** Proposition : non, une fenêtre par commande comme aujourd'hui. À revoir si Alt+Tab devient encombré.
