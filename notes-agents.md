# Agents IA : plan et décisions

Notes de travail pour l'ajout d'agents IA dans l'éditeur. À relire avant de reprendre le travail.

## Scénario utilisateur

1. F11 ou menu Outils > Agent IA... → `App::OnOpenAgentDialog()`.
2. La racine est celle du document actif (`App::ChooseAgentRoot()`).
3. Choix de l'agent parmi ceux configurés (SingleChoiceDialog ; sauté s'il n'y en a qu'un), puis ouverture d'un dialogue non modal (`AgentDialog`). Titre = « Nom de l'agent (dossier) », modifiable par `/title`. F11 ouvre **toujours** une nouvelle conversation, même s'il y en a déjà pour la même racine.
4. L'utilisateur tape son prompt et l'envoie avec Ctrl+Enter (`AgentDialog::SendInput()` → `AgentDialog::Send()`).
5. Requête HTTP via `HttpStream` (streaming) ou `WebRequester` (`"stream": false`), réponse ajoutée par `AgentDialog::AddEntry()`.
6. Échap ne fait rien (supprimé pour éviter les fermetures accidentelles). La fermeture de la fenêtre (Alt+F4, « Fermer la conversation ») détruit le dialogue ; la conversation est déjà sauvegardée automatiquement. Confirmation si l'agent travaille.
7. Plusieurs conversations possibles par racine, chacune dans sa fenêtre, avec ses propres autorisations de session. Passage de l'une à l'autre par Alt+Tab (barre des tâches).
8. Conversations enregistrées (`.chat.json`) : Ctrl+S / Ctrl+Shift+S / Ctrl+O dans le dialogue, Shift+F11 depuis la fenêtre principale, sauvegarde automatique après chaque échange (voir « Sauvegarde des conversations »).

## Décisions prises

- **Dialogue non modal plutôt qu'onglet** (décision révisée ; l'agent était d'abord un type de document comme la console). Le document actif de la fenêtre principale reste celui que l'utilisateur regarde, ce qui servira à `get_editor_context` : on pourra le lire à chaque envoi.
- **Racine fixe** pour toute la durée de vie d'une conversation : `GetWorkspaceRoot()` du document actif s'il a un nom de fichier, sinon sélecteur de répertoire. (Décision révisée le 2026-11-21 : il y avait d'abord un seul agent par racine, retrouvé par `App::FindAgent()` ; supprimé, F11 crée toujours une nouvelle conversation. `App::FindAgentByFile()` sert seulement à ne pas ouvrir deux fois le même fichier de conversation.)
  - Le modèle ne voit que des chemins relatifs à la racine, avec `/` comme séparateur. En entrée on accepte aussi `\`, un `/` initial (= racine de l'espace de travail, jamais la racine du disque) et les chemins absolus situés sous la racine. Tout ce qui sort de la racine est refusé (canonicalisation, `..`).
- **Écritures** : confirmation à **chaque** écriture pour l'instant. Prochaine grande étape : les autorisations (conception terminée, voir la section « Autorisations »).
- **Fichier déjà ouvert** : lecture ET écriture dans le contenu de l'éditeur (`FindEditor()`, `ReplaceAndPushUndoState`), sans enregistrement automatique. Fichier fermé : lecture / écriture sur disque (`LoadFile` / `SaveFile` + editorconfig). La confirmation indique lequel des deux cas s'applique.
- **Messages de l'assistant gardés tels quels** dans l'historique (tous les champs renvoyés, dont le raisonnement), pour les renvoyer sans perte. Raisonnement non affiché. Voir « Avancement ».
- **Streaming** par défaut depuis le 2026-12-30, désactivable (`"stream": false`). Voir l'étape 8 de la refonte.
- **Markdown** affiché tel quel. Vue web prévue (voir « Prochaines étapes », point 5b).
- **Configuration** dans `config/agents.json` (application portable). Plus tard éventuellement : recherche dans %APPDATA% d'abord, et variables d'environnement dans la config avec la syntaxe `${env:NOM}`. Pas prioritaire tant qu'on n'utilise pas de vraies clés API.
- API : format OpenAI `chat/completions` (champ `api` prévu pour d'autres formats plus tard, ex. Anthropic).
- JSON : nlohmann (déjà présent dans le projet).

## Points d'attention

- Serveur de test : http://localhost:1235/v1/ (modèle `mistralai/ministral-3-3b`), **très lent**. Le délai de réception WinHTTP par défaut (30 s) est trop court → délai configurable (`timeout`).
- Pendant une requête : état « en cours », Shift+Enter bloqué, annonces `SayText` au départ et à l'arrivée (même si le dialogue est masqué), annulation par Shift+Échap (Échap seul masque le dialogue).
- Agent fermé pendant une requête : ne pas toucher à un dialogue détruit (annuler la requête ou vérifier la validité).
- Confirmation d'écriture alors que le dialogue est masqué : il est réaffiché avant la question.
- Boucle d'outils : un prompt peut produire plusieurs requêtes ; limiter le nombre de tours (`maxToolIterations`) et afficher chaque appel d'outil en une ligne.
- Petit modèle (3B) : peu d'outils (~5), schémas simples.
- `edit_file` (remplacement exact) est préférable à `write_file` : moins de tokens, et échoue proprement si l'utilisateur a modifié le passage entre-temps.

## Format de configuration (`config/agents.json`)

Tableau d'objets, ou (prévu avec les autorisations) objet `{"defaults": {...}, "agents": [...]}` :

```json
{
  "defaults": {
    "allowedCommands": ["git status", "git diff", "git log", "make *"],
    "readablePaths": ["C:/MinGW/include/"]
  },
  "agents": [{
    "name": "Local test agent",
    "api": "openai-chat",
    "url": "http://localhost:1235/v1/",
    "model": "mistralai/ministral-3-3b",
    "headers": {},
    "systemPrompt": "...",
    "temperature": 0.2,
    "maxTokens": 4096,
    "timeout": 600,
    "tools": { "*": "ask", "edit_file": "allow", "run_lua": "deny" },
    "allowedCommands": ["npm test"],
    "writablePaths": ["../shared/"],
    "maxToolIterations": 15,
    "effort": "medium",
    "extraBody": { "reasoning": { "enabled": true, "effort": "${effort}" } }
  }]
}
```

Seuls `name` et `url` sont obligatoires. Voir la section « Autorisations » pour `tools`, `allowedCommands`, `readablePaths`, `writablePaths` et `defaults`.

## Outils prévus

| Outil | Rôle | Réutilise |
|---|---|---|
| `list_files(glob, root?)` | chemins relatifs, nombre limité, ignore `.git`, `obj`... | `FindAllFiles` |
| `read_file(path, start?, end?)` | numéros de ligne, tronqué au-delà d'une limite | `FindEditor` / `LoadFile` |
| `search(pattern, glob, regex?)` | résultats `fichier:ligne:texte` | `FindReplaceInfo::FindAllMultiple` |
| `edit_file(path, old_text, new_text, replace_all?)` | remplacement exact | `ReplaceAndPushUndoState` |
| `write_file(path, content)` | créer / écraser | `SaveFile` |

### Fiches détaillées (brouillon à valider)

Règles communes :
- Chemins relatifs à la racine, séparateur `/`. Répertoires ignorés : liste configurable dans `config.ini` (ex. `agent_ignored_dirs=.git, .svn, .hg, node_modules, obj, objd, __pycache__`). Fichiers binaires ignorés (`search_files`) ou refusés (`read_file`).
- Masques : `*`, `?`, `**` via `GlobToRegEx` (déjà en place). Chemins normalisés en `/` avant comparaison, sinon un masque contenant `/` ne correspond jamais aux chemins Windows.
- Un succès ne commence **jamais** par `Error:` ; une erreur commence **toujours** par `Error: ` et indique quoi faire ensuite. Résultat vide = phrase explicite, jamais une chaîne vide.
- Toutes les limites sont configurables par agent (valeurs par défaut ci-dessous), plus une limite globale de taille appliquée à tout résultat d'outil, y compris aux futurs outils Lua :
  `"limits": { "readMaxLines": 500, "listMaxEntries": 500, "searchMaxResults": 100, "searchMaxLineLength": 200, "maxResultChars": 50000 }`

**list_files(path?, recursive?)**
- Description : "List files and directories in the workspace. Directories end with '/'. Paths are relative to the workspace root. Not recursive unless recursive is true or the pattern contains '**'."
- `path` (string, optionnel, défaut `""` = racine) : répertoire, éventuellement suivi d'un masque : `src/`, `src/*.cpp`, `src/**/*.hpp`.
- `recursive` (boolean, optionnel, défaut false) ; devient vrai automatiquement si le masque contient `**`.
- Retour : une entrée par ligne, répertoires d'abord puis fichiers, tri alphabétique insensible à la casse. En mode récursif, seulement les fichiers. Troncature : `[Truncated: N more entries not shown. Use a more specific path or pattern.]`. Vide : `No files match: <path>`.

**read_file(path, start_line?, end_line?)**
- Description : "Read a text file from the workspace. Returns a header line followed by the requested lines, each prefixed by its line number and a tab. Line numbers are not part of the file content. Long files are truncated: use start_line and end_line to read other parts."
- `path` (string, obligatoire).
- `start_line`, `end_line` (integer, optionnels) : numérotés à partir de 1, `end_line` inclus, négatif = depuis la fin (-1 = dernière ligne). Bornes au-delà de la fin ramenées à la fin.
- Lecture via le contenu de l'éditeur si le fichier est ouvert, sinon `LoadFile` (détection d'encodage). Retour toujours en UTF-8.
- Retour : `File: src/app/App.cpp (lines 1-500 of 1534)` puis `1\t...`. Troncature : `[Truncated at 500 lines. Use start_line=501 to continue.]`. Fichier vide : `File: <path> (empty)`.
- Erreurs : introuvable, répertoire, hors racine, binaire, `start_line` au-delà de la fin.

**search_files(pattern, path?, regex?)**
- Description : "Search for text in workspace files, case-insensitively. The search is always recursive. Returns one line per match in the form path:line: text."
- `pattern` (string, obligatoire).
- `path` (string, optionnel, défaut `""`) : même syntaxe que `list_files`.
- `regex` (boolean, optionnel, défaut false) : expression régulière PCRE.
- Réutilise `FindReplaceInfo::FindAllMultiple` (contenu de l'éditeur pour les fichiers ouverts), avec `FRI_ICASE`.
- Retour : `src/app/App.cpp:92: texte`, lignes coupées à `searchMaxLineLength` avec `…`. Ligne finale `[42 matches in 7 files]`. Troncature : `[N more matches not shown. Use a more specific path or pattern.]`. Vide : `No matches for '<pattern>' in <path>`.

**edit_file(path, old_text, new_text, replace_all?)**
- Remplacement exact (comparaison sur le texte normalisé en `\n`, aucune tolérance sur les espaces). Une seule occurrence exigée sauf `replace_all: true` (convention établie : Claude Code, Codex, Aider) ; 0 occurrence ou plusieurs sans `replace_all` = erreur. `old_text` vide → erreur renvoyant vers `write_file`.
- Pas d'option `regex` en v1 ; à ajouter plus tard (même booléen que `search_files`, substitutions `$1`…`$9`, même règle d'unicité).
- Retour : `Edited <path>: N replacement(s).`

**write_file(path, content)**
- Fichier ouvert : tout le contenu de l'éditeur est remplacé (annulable). Fichier fermé existant : encodage et fins de ligne conservés (`LoadFile` + editorconfig). Nouveau fichier : editorconfig puis `default_charset` / `default_line_ending` de `config.ini` ; répertoires manquants créés ; pas d'ouverture dans un onglet.
- Retour : `Wrote <path>: N line(s).`

Communs aux deux outils d'écriture :
- Le modèle ne sait pas si le fichier est ouvert ou non (lecture et recherche lisent déjà l'éditeur, donc vue cohérente).
- Confirmation : `wxMessageDialog` Autoriser / Refuser / Arrêter l'agent ; le message donne le fichier et l'endroit (éditeur sans enregistrer / disque). Pas de `SayText`. Refuser → erreur renvoyée au modèle, la boucle continue. Arrêter (ou Échap dans la confirmation) → comme une annulation : l'échange est retiré de l'historique, les appels restants abandonnés (les modifications déjà autorisées restent dans les fichiers).
- Dans la conversation, seul l'argument `path` est affiché (`AgentTool::modifiesFiles`). Chaque appel d'outil est écrit en entier dans `debug.txt` via `println`.

**get_editor_context()**
- Outil seul, pas d'injection automatique dans les messages (décision : éviter le bruit dans l'historique ; VS Code / Cursor injectent le fichier actif mais de façon visible et désactivable). Une phrase du prompt système invite à l'appeler quand l'utilisateur parle du fichier courant, de la sélection, du curseur ou de « ici » (seulement si l'outil est actif).
- Retour : `Active file:`, `Unsaved changes: yes/no`, `Cursor: line L, column C`, `Selection: none` ou les bornes suivies du texte sélectionné (tronqué à `readMaxLines` lignes), puis les autres fichiers ouverts sous la racine (`(unsaved changes)` le cas échéant).
- Document sans nom : « untitled » ; hors de la racine : « outside the workspace », sans chemin ni contenu.

**open_in_editor(path, position?)**
- Ouvre (ou active) le fichier, puis `TextDocument::DoQuickJump(position)`. Pas de confirmation. Le focus n'est pas géré spécialement : c'est l'éditeur qui décide (à ajuster si ça gêne).
- `position` est un **sous-ensemble** de la syntaxe du saut rapide (`IsAllowedPosition`) : `12`, `12:5`, `[12,5]`, `12-15`, `12:5-15:20`, `/regex/` (sans `/` dans l'expression, options `i`/`s` tolérées), `#marqueur`. Exclus volontairement : `=expr` (évaluation Lua qui écrit dans le document), `$commande`, `+n`/`-n`, `^^n`, et la partie `?clé=valeur` (on appelle directement le `DoQuickJump` du document, pas celui d'`App`).
- Retour : `Opened <path> in the editor.` puis curseur et sélection résultants, ce qui permet au modèle de savoir si une recherche `/regex/` a déplacé le curseur (en cas d'échec, le saut rapide ne fait qu'un bip).

**move_file(path, new_path)**
- Fichier ou répertoire. Destination existante refusée (sauf simple changement de casse). Répertoires manquants de la destination créés. Déplacement d'un répertoire dans lui-même refusé, racine refusée.
- Les onglets ouverts suivent (`SetFilename`), y compris avec des modifications non enregistrées.

**delete_file(path)**
- Fichier ou répertoire (avec tout son contenu), toujours mis à la corbeille via `wxMoveToTrash` (wxWidgets ≥ 3.3, Windows / macOS / GTK, macro `wxHAS_MOVE_TO_TRASH` ; sinon l'outil renvoie une erreur). Racine refusée.
- Les onglets concernés sont fermés sans demander d'enregistrer ; la confirmation indique leur nombre et combien ont des modifications non enregistrées qui seront perdues. Si cela fermerait tous les documents, un document vide est créé d'abord (sinon `exit_on_last_close` fermerait l'application, et l'agent avec).
- Confirmation avec **Refuser** comme bouton par défaut (`ToolContext::Confirm(message, denyByDefault)`).

`create_directory` abandonné : `write_file` crée déjà les répertoires manquants ; un répertoire vide pourra se créer avec l'outil d'exécution de commande.

**replace_in_files(pattern, replacement, path?, regex?, ignore_case?)**
- Même sélection de fichiers que `search_files` (répertoires ignorés, binaires et extensions exclues sautés). Remplacement **sensible à la casse par défaut**, alors que `search_files` est insensible par défaut : les deux outils ont le même paramètre `ignore_case` avec des valeurs par défaut différentes, indiquées explicitement dans chaque description (chercher trop large est sans risque, remplacer trop large l'est moins ; Claude Code et Codex font la même distinction).
- Ne réutilise pas `FindAllMultiple` / `ReplaceAllMultiple` tels quels : ils se limitent à la sélection quand l'éditeur en a une, et ignorent les répertoires exclus. Réutilise `FindAllInText` (exemples avant/après) et `ReplaceAllInText`, avec la lecture/écriture communes aux autres outils.
- Hors regex, `$` et `\` du remplacement sont échappés (`pcre2_substitute` les interpréterait).
- Une seule confirmation : fichiers avec nombre de remplacements et emplacement (éditeur / disque), plus 5 exemples.
- Retour : `Replaced N occurrences in M files:` puis `path: n` par fichier.

**run_command(command, cwd?, timeout?)**
- Ligne de commande construite avec `shell` (config par agent, défaut `cmd /s /c "${command}"` ; sans `${command}`, la commande est ajoutée à la fin). Peut servir à passer par un filtre de sortie du genre rtk, si l'outil accepte la commande en arguments.
- `cwd` relatif à la racine, contrôlé par `ResolvePath` (la commande elle-même peut évidemment tout faire : ce n'est pas un bac à sable).
- API wxWidgets uniquement (une première version en Win32 direct a été abandonnée). `wxExecute` asynchrone doit être appelé sur le thread principal : lancement via `RunEDTSync` avec un `wxProcess` redirigé (`wxEXEC_HIDE_CONSOLE`, `wxExecuteEnv::cwd`), entrée fermée aussitôt (`CloseOutput`). `wxEVT_END_PROCESS` (thread principal) met à jour un état partagé (fin, code de sortie). Le thread des outils lit stdout et stderr sans bloquer (`CanRead` / `Read`, comme `LiveTextAppender` pour la console). Délai ou annulation : `wxProcess::Kill(pid, wxSIGKILL, wxKILL_CHILDREN)` sur le thread principal. Fin : `delete` du `wxProcess` sur le thread principal si la fin a été notifiée, sinon `Detach()` (il se supprime à la fin du processus).
  - stdout et stderr sont deux tubes séparés : l'ordre relatif des deux est approximatif (lus alternativement). Si ça gêne : `2>&1` dans `shell`.
  - Un programme lancé en arrière-plan par la commande n'est pas attendu : on s'arrête dès la notification de fin et quand plus rien n'est disponible dans les tubes.
- Délai : `limits.commandTimeout` (60 s) par défaut, plafonné par `limits.commandMaxTimeout` (600 s).
- Retour : `Exit code: N` en première ligne (convention de Codex et Claude Code ; c'est aussi la ligne affichée dans la conversation), puis la sortie. Décodage : UTF-8 si valide (`wxConvUTF8` est strict), sinon page de code OEM (`GetLocalOemDefaultEncoding`) ; toujours de l'UTF-8 valide vers le modèle. Troncature au milieu (`OutputBuffer` garde le début et la fin).

**run_lua(code)**
- État Lua partagé de l'application (accès à toute l'API), mais environnement propre à l'agent (`_ENV` dont `__index` = `_G`, référencé dans le registre par `LuaEnvironment`) : les globales du script persistent pendant la conversation, ne polluent pas `_G`, et `/clear` les oublie.
- Comme `LuaSimpleEval` (console) : essai en `return <code>`, sinon en instructions. Valeurs renvoyées converties avec `luaL_tolstring`, séparées par des tabulations. `print` de l'environnement capture la sortie dans une table (remis à nil après l'exécution, pour ne jamais intercepter les `print` des plugins). Erreurs avec traceback (`luaL_call`).
- Exécuté dans le thread des outils en tenant le verrou Lua ; les bindings `SYNC` passent au thread principal en relâchant le verrou. L'état Lua est créé sur le thread principal (`GetLuaState` via `RunEDTSync`).
- **À faire plus tard** : protection contre les boucles infinies (hook d'instructions `lua_sethook` qui vérifie l'annulation et un délai). Pour l'instant rien : à voir si ça pose réellement problème. Un script qui ne se termine pas garde le verrou Lua, et Shift+Échap ne l'interrompt pas.
- **À faire plus tard** : donner au modèle la référence de l'API (option B) : outil ou ressource renvoyant `scripting-reference` par section. Pour l'instant le modèle n'a qu'une description brève et l'introspection (`pairs`).

Option utilisateur pour choisir corbeille ou suppression définitive (où et comment : à décider).

## Autorisations (prochaine grande étape)

Avec `run_command` et `run_lua`, l'agent peut sortir complètement de la racine : la confirmation est le seul garde-fou. Mais confirmer chaque action devient vite pénible et pousse à cliquer « Autoriser » sans lire, ce qui est pire qu'une politique explicite.

Conception discutée et validée le 2026-11-20.

### Permissions des outils (clé `tools`)
- Valeurs : `allow` (sans confirmation), `ask` (confirmer), `deny` (outil absent), `default` (permission intégrée de l'outil).
- Chaque outil a une **permission intégrée** (déduite de `AgentTool::readOnly`) : `allow` pour les outils sans effet (`list_files`, `read_file`, `search_files`, `get_editor_context`, `open_in_editor`), `ask` pour les autres.
- Une seule clé `tools` (pas de clé `permissions` séparée), trois formes :
  - **absente** : tous les outils, permission intégrée ;
  - **tableau de noms** : seulement ces outils, permission intégrée (`[]` = aucun outil) ;
  - **objet** : chaque outil listé reçoit la valeur donnée. La clé `"*"` désigne les outils non listés : ceux qui ont des effets prennent sa valeur, ceux sans effet gardent toujours leur permission intégrée (`allow`), donc `{"*": "deny"}` = agent en lecture seule. Sans `"*"`, les outils non listés sont absents (liste fermée).
- Vocabulaire : `"*"` est toujours un **sélecteur** (clé = « tous les autres outils »), `default` toujours une **valeur** (« permission intégrée »). Le `"all"` de l'étape 5 est supprimé (absent = tous). Pas de compatibilité à préserver.
- `deny` ne sert qu'avec `"*"` (exclure un outil d'un ensemble) : sinon il suffit de ne pas lister l'outil.
- Un outil `deny` ou absent n'est pas envoyé au modèle ; s'il est appelé quand même : `Error:` indiquant qu'il est désactivé par la configuration. Les messages de refus distinguent toujours « refusé par la configuration » et « refusé par l'utilisateur » (pour que le modèle ne réessaie pas en boucle).

### Garde-fous (même en `allow`)
- **`run_command`** : une commande qui correspond à `allowedCommands` s'exécute sans confirmation ; les autres demandent toujours confirmation. Seul un `allow` **sur la clé `run_command` elle-même** lève ce garde-fou (`"*": "allow"` ne suffit pas). À expliquer clairement dans la doc (usage prévu : VM, bac à sable).
- **`run_lua`** : même règle (toujours confirmer, sauf `allow` explicite sur sa propre clé). Pas de liste blanche possible : le code est arbitraire et a accès à `os.execute`, `io.open`...
- **Chemins hors racine** : aujourd'hui refusés ; désormais :
  - dans la racine, ou couverts par `readablePaths` (lecture) / `writablePaths` (lecture et écriture) : permission normale de l'outil ;
  - sinon : confirmation **toujours** demandée, quelle que soit la permission de l'outil.
  - S'applique à tous les outils qui prennent un chemin, y compris `cwd` de `run_command`.
- Refuser reste le bouton par défaut pour `delete_file`, `run_command`, `run_lua`. Pas d'autre garde-fou fixe.

### Liste blanche de commandes (`allowedCommands`)
- Style glob : `*` = n'importe quels caractères (espaces compris), `?` = un caractère. Casse ignorée.
- Ancrage au début implicite, fin ouverte, mais coupure sur une limite de mot : `git status` correspond à `git status -s`, pas à `git statusx`.
- Comparée à la commande donnée par le modèle (espaces de début et de fin retirés), pas à la ligne construite avec `shell`.
- **Jamais d'approbation automatique** si la commande contient `&`, `|`, `<`, `>`, `^`, `%` ou un saut de ligne (sinon `git status & del /s /q *` passerait). Plus tard : découper sur `&&`, `||`, `&`, `|` et vérifier chaque partie.

### Chemins hors racine (`readablePaths`, `writablePaths`)
- Globs (`GlobToRegEx`) ; une entrée sans joker ou finissant par `/` = le dossier et tout son contenu. Entrée relative = résolue depuis la racine de l'agent (ex. `../shared/`). `writablePaths` implique la lecture.
- Comparaison après canonicalisation (`..`), normalisation en `/`, casse ignorée.
- Le modèle voit **toujours** `/` : relatif dans la racine (`src/App.cpp`), absolu en dehors (`C:/MinGW/include/stdio.h`), UNC en `//serveur/partage/...`. En entrée, `/` et `\` acceptés (arguments des outils et config). Attention : un `/` initial seul reste la racine de l'espace de travail, mais `//` (UNC) et `X:/` sont absolus.
- `list_files` / `search_files` sur un dossier hors racine renvoient des chemins absolus.
- `ResolvePath` passe de deux états (accepté / refusé) à trois : dans la racine, hors racine autorisé, hors racine à confirmer (avec distinction lecture / écriture).

### Dialogue de confirmation
- Boutons : **Autoriser** (une fois), **Autoriser pour la session**, **Toujours autoriser**, **Refuser**, **Arrêter l'agent**.
- Portée de « session » / « toujours » selon la raison de la demande :

| Raison | Portée | « Toujours » écrit dans |
|---|---|---|
| outil en `ask` (`edit_file`...) | l'outil entier | `tools` de l'agent (`"outil": "allow"`) |
| commande hors liste blanche | motif **modifiable** dans le dialogue, pré-rempli avec le programme et la sous-commande (`git diff`) | `allowedCommands` de l'agent |
| chemin hors racine | dossier concerné, modifiable | `readablePaths` ou `writablePaths` de l'agent |
| `run_lua`, `delete_file` | « Autoriser » une fois seulement (pas de session ni de toujours) | — |

- Autorisations de session gardées dans `AgentSession` jusqu'à la fermeture de la fenêtre (`/clear` ne les oublie pas). Une par fenêtre de conversation ; jamais enregistrées dans les fichiers de conversation.
- « Toujours » écrit dans l'entrée de l'agent dans `agents.json` (retrouvée par son nom), jamais dans `defaults`. Réécriture avec `nlohmann::ordered_json` pour garder l'ordre des clés ; les commentaires sont perdus (à dire dans la doc). Si `tools` est un tableau ou absent, il est d'abord converti en objet (`["a","b"]` → `{"a":"default","b":"default"}`, absent → `{"*":"default"}`).
- Un motif de commande créé par « session » / « toujours » suit les mêmes règles que `allowedCommands` (une commande composée demande toujours).

### Valeurs communes (`defaults`)
- `agents.json` accepte un tableau (comme aujourd'hui) ou `{"defaults": {...}, "agents": [...]}`. Toute clé d'agent est permise dans `defaults` (`shell`, `limits`, `timeout`...).
- Fusion (petite fonction maison : `merge_patch` de nlohmann remplace les tableaux au lieu de les concaténer) :
  - objets (`limits`, `headers`, `tools` objet) : fusion récursive, la valeur de l'agent gagne ;
  - `allowedCommands`, `readablePaths`, `writablePaths` : concaténation ;
  - tout le reste, y compris `tools` sous forme de tableau : la valeur de l'agent remplace.

### Plan d'implémentation
1. `defaults` et fusion dans `AgentConfig`.
2. Nouvelle forme de `tools`, `AgentTool::defaultPermission`, calcul de la permission effective, outils absents non envoyés.
3. `allowedCommands` : correspondance glob, limite de mot, refus des métacaractères.
4. `ResolvePath` à trois états, `readablePaths` / `writablePaths`, chemins absolus en `/` dans les sorties.
5. Dialogue de confirmation à 5 boutons, champ de motif modifiable, autorisations de session.
6. « Toujours autoriser » : réécriture d'`agents.json`.
7. Doc `doc/agents.md` et `config/agents.example.json`.

Pistes pour plus tard :
- Découpage des commandes composées pour la liste blanche.
- Chemins interdits même dans la racine (`.git/`, `.env`...).

## Sauvegarde des conversations

Conçue et implémentée le 2026-11-21. Buts : reprendre une conversation après fermeture ou plantage de NGPad, et voir le détail des messages échangés (débogage).

### Format (`AgentConversation.*`)
- Extension définie à un seul endroit : `AGENT_CONVERSATION_EXT` (`.chat.json`) dans `AgentConversation.hpp`. Le filtre des boîtes de dialogue est construit à partir d'elle (`GetConversationFileFilter`, traduction `AgentConversationFilter` avec `{0}`).
- JSON indenté (tabulations), `ordered_json` pour garder l'ordre des clés : `format` (`ngpad-agent-conversation`), `version` (1), `title` (titre personnalisé, vide sinon), `preview` (début du premier message, une ligne, 200 octets au plus), `agent` (nom), `api`, `root`, `rootRelative` (seulement si le fichier est sous la racine), `model`, `autoSaved`, `systemPrompt` (figé au premier message et réutilisé à l'ouverture depuis le 2026-12-11), `usage` (totaux de `/tokens`, `TokenUsage::ToJson`), `messages` (historique au format de l'API, tel quel), `transcript` (journal d'affichage).
- Écriture par `.tmp` puis renommage (`WriteConversationFile`) : un plantage ne laisse jamais de fichier tronqué. Lecture : contrôle de `format`, `version`, `messages` (`ReadConversationFile`).
- Pendant un échange, seuls les échanges terminés sont enregistrés : `AgentSession::GetMessages(true)` coupe à `exchangeStart`, `AgentTranscript::GetCompletedEntries()` aux entrées qui précèdent l'échange en cours.

### Journal d'affichage (`AgentTranscript`, séparé d'`AgentEditor` le 2026-12-29)
- `AgentDialog::AddEntry` ajoute une entrée au journal et la fait afficher (`AgentWebView::ShowEntry`) : `{kind, text, stats?}` : `prompt` (texte envoyé, y compris les commandes), `answer` (+ ligne de tokens dans `stats`), `error`, `info` (sorties de commandes), `tool`. Le journal désigne les entrées par leur numéro et retient les échanges (`exchangeStarts`, `pendingStart`). Dans la page, chaque entrée est un enfant de `#messages` : son numéro est sa position (`TruncateFrom` pour `/undo` et `/retry`).
- À l'ouverture, `AgentTranscript::Restore` relit les entrées et retrouve les échanges (dernier prompt avant chaque `answer`), puis `AgentWebView::ShowTranscript` les affiche en une fois. Fichier sans `transcript` (écrit à la main) : affichage reconstruit à partir des messages (`user` et réponses sans appels d'outils seulement).
- Non restauré, volontairement : autorisations de session, variables Lua de `run_lua`.

### Fichier courant et sauvegarde automatique (`AgentDialog`)
- `filePath` + `autoFile`. `AutoSave()` est appelé à la fin de chaque échange (succès ou échec), après chaque commande, changement de modèle, chargement, et à la fermeture. Rien n'est écrit tant qu'il n'y a pas eu d'échange réussi (historique vide et pas de fichier).
- Premier enregistrement automatique : `MakeAutoConversationPath` → `AAAA-MM-JJ_HH-MM-SS_<espace de travail>.chat.json` (suffixe `-2`... si le nom existe) dans `GetConversationsDir`. Le drapeau `autoSaved` est enregistré dans le fichier, pour qu'un fichier automatique rouvert le reste.
- Échec de l'enregistrement automatique : message une seule fois par conversation, puis seulement `println`.
- Ctrl+S : fichier courant s'il a été choisi par l'utilisateur, sinon comme Ctrl+Shift+S. Ctrl+Shift+S : `wxFileDialog` avec Conversation / Markdown / Texte / Tous ; Markdown ou texte = export du journal (`AgentTranscript::ToText`, non rattaché). Extension ajoutée si absente (avec confirmation de remplacement si le nom complété existe). Après un enregistrement ailleurs, le fichier automatique est supprimé définitivement (`wxRemoveFile`) et l'enregistrement automatique continue dans le fichier choisi.
- `/clear` : enregistre, puis repart sans fichier (nouvelle conversation, nouveau fichier automatique). Le titre personnalisé est gardé.
- Répertoire (`GetConversationsDir`) : clé `conversationsDir` (par agent ou dans `defaults`). Absente : `conversations/` à côté du répertoire `config` où `agents.json` a été trouvé (APPDATA ou dossier de l'exécutable). Relative (y compris `.`) : depuis la racine de l'espace de travail. Créée au besoin.

### Ouverture (`App::OpenAgentConversation`)
- Ctrl+O dans le dialogue (refusé pendant une requête) ou Shift+F11 / Outils > Ouvrir une conversation d'agent (répertoire proposé : celui du premier agent, pour la racine du document actif).
- Fichier déjà ouvert dans une fenêtre (`FindAgentByFile`) → cette fenêtre est affichée (deux fenêtres écraseraient le même fichier).
- Toujours ouvert dans la racine de la conversation (`GetConversationRoot` : `rootRelative`, sinon `root` ; cas des anciens fichiers à l'étape 5 de la refonte), pas celle du document actif. Racine inexistante → proposition d'en choisir une autre. Agent introuvable par son nom → choix d'un agent.
- Depuis Ctrl+O : même agent et même racine que le dialogue → remplace sa conversation (la conversation courante est enregistrée d'abord) ; sinon nouvelle fenêtre.
- Le modèle enregistré est rétabli tel quel (pas de vérification auprès du serveur).

## Commandes et menus prévus (étape 2)

`/clear`, `/model [nom]` (sans argument : liste via `GET /models`), `/retry`, `/undo`, `/stop`, `/system`, `/roots`, `/tokens`, `/save`, `/help`.
Menu contextuel (pas de barre de menus dans le dialogue) : copier, tout sélectionner, enregistrer (Ctrl+S), effacer (Ctrl+Shift+L), changer de modèle (Ctrl+M), annuler (Shift+Échap), fermer l'agent. Pas de raccourci pour passer d'un message à l'autre : touche H du lecteur d'écran.

## Prochaines étapes (décidées le 2026-11-28)

Discutées le 2026-11-28, dans cet ordre (4 et 5 éventuellement inversés). Chacune fera l'objet d'une discussion séparée. 1, 2 et 3 faits le 2026-12-11 (voir « Avancement ») ; 4 et 5 pas commencés.

**Ordre décidé le 2026-12-29** (chaque étape dans un nouveau contexte séparé) :
1. **5a** : `App::SayText` par notification UI Automation (petite étape indépendante). **Fait et validé le 2026-12-29** avec NVDA et JAWS.
2. **5b** : plan détaillé de la refonte de la fenêtre d'agent avec la vue web Edge (discussion d'abord, pas de code avant validation). **Plan écrit le 2026-12-29** : section « Refonte de la fenêtre d'agent ».
3. Refonte elle-même, selon ce plan. Le point 4 (images) sera replacé à ce moment-là.

### 1. Variables de conversation et `contextFiles`
- Deux moments de substitution :
  - **au chargement** (inchangé) : `${env:NOM}`, `${file:chemin}` (relatif au dossier de `agents.json`, erreur si illisible : sert aussi aux clés API) ;
  - **à la création de la conversation** (nouveau) : `${date}`, `${date:format}`, `${lang}`, `${os}`, `${root}`, laissées intactes par `ExpandVariables` (les `${...}` inconnues le sont déjà).
- `${date}` : format ISO (`2026-11-28`) ; `${date:format}` : `wxDateTime::Format` (`%d.%m.%Y`...).
- `${lang}` : code de la langue de l'interface (`fr`, ou `fr-CH` si l'application connaît la région ; tiret BCP 47 plutôt que `_`). Un code suffit, les modèles le comprennent.
- `${os}` : nom et version du système (ex. `Windows 10`), utile pour que `run_command` reçoive des commandes cmd et non bash.
- `${root}` : chemin absolu de la racine de l'espace de travail, avec `/` comme séparateur (comme les chemins hors racine vus par le modèle).
- Clé `contextFiles` (tableau, ex. `["AGENTS.md", "CLAUDE.md"]`) : chemins relatifs à la **racine** ; fichier absent ignoré sans erreur ; chaque fichier trouvé est ajouté au prompt système sous un en-tête `Contents of AGENTS.md:` ; taille plafonnée (limite à définir dans `limits`). Concaténée avec `defaults` comme les autres listes.
  - Décision : **pas** de `${file:}` relatif à la racine ni de priorité « répertoire de travail d'abord » : un dépôt cloné pourrait remplacer un fichier de la config (prompt système, en-têtes). Les deux sources restent séparées.
- **Prompt système figé** : calculé une fois au premier message (variables + `contextFiles`), enregistré dans le `.chat.json` et **réutilisé** à la réouverture (aujourd'hui il est recalculé à l'ouverture, champ `systemPrompt` « à titre d'information »). Préfixe stable pour le cache, conversation reproductible. `/clear` : recalculé (décidé le 2026-11-28), comme pour une conversation toute neuve.
- Écartés : `${config:clé}` (pas de cas d'usage), `${cmd:...}`. Possible plus tard : `${lua:expr}` (le parseur actuel s'arrête au premier `}` : il faudrait compter les accolades), `${agent}`, `${model}`.

### 2. Outils définis en Lua
- Fonction d'enregistrement simple, par exemple :
  ```lua
  app.addAgentTool {
    name = "fetch_url",
    description = "...",
    parameters = { url = {type="string", required=true} }, -- converti en schéma JSON
    readOnly = true,  -- permission intégrée allow, sinon ask
    handler = function (args, ctx) return "texte" end, -- error() → "Error: ..."
  }
  ```
- Même registre que les outils intégrés (`AgentTools::Register`) : `tools`, `allow` / `ask` / `deny`, `maxResultChars`, « Arrêter l'agent » s'appliquent sans changement.
- Exécution comme `run_lua` : thread des outils, verrou Lua tenu, bindings `SYNC` sur le thread principal.
- `ctx` : racine, résolution des chemins (pour respecter `readablePaths` / `writablePaths`), `confirm`.
- À décider : conflit de nom avec un outil intégré (refus), rechargement des scripts (désenregistrement), délai / boucles infinies (même hook que pour `run_lua`).
- Les outils discutables restent à l'utilisateur, sous forme de scripts (éventuellement fournis en exemples dans la doc) : lecture/écriture binaire, `fetch_url`, recherche web avec une clé d'API.
- **Pas en v1** : invoquer un agent depuis Lua et récupérer sa réponse (`app.runAgent{...}`). Fonctionnalité séparée et plus lourde (asynchrone avec callback, sous-agents, risque d'interblocage si appelé depuis un handler d'outil qui tient le verrou Lua pendant que l'agent appelé attend ses propres outils). À reconsidérer plus tard.

### 3. Recherche web côté serveur : documentation seulement
- Rien à coder : les recherches exécutées par le fournisseur se configurent dans `extraBody` (ex. OpenRouter `"plugins": [{"id": "web"}]`) ou par le choix du modèle. Les citations éventuelles sont déjà gardées dans les messages (champs conservés tels quels).
- Dans `doc/agents.md` : expliquer qu'un modèle ne cherche jamais sur le web sans outil déclaré ou sans modèle prévu pour ; l'utilisateur se renseigne auprès de son fournisseur pour la configuration exacte. Signaler qu'un outil `fetch_url` côté client (Lua) est un canal d'exfiltration en cas d'injection de prompt : `ask` recommandé.
- Abandonnés : paramètre `raw` de `read_file` / `write_file`, outils binaires intégrés.

### 4. Images jointes
**Fait le 2026-12-30, élargi à tous les fichiers : voir l'étape 9 de la refonte.** Ci-dessous, le plan d'origine.
- Format OpenAI : `content` devient un tableau de parts (`text`, `image_url` avec `data:image/...;base64,...`). Nécessite un modèle avec vision (à vérifier pour le serveur de test).
- À adapter (tout suppose aujourd'hui que `content` est une chaîne) : affichage, `transcript`, `Restore` sans transcript, `/retry`, `/undo`, export Markdown, tokens.
- Taille : base64 enregistré dans le `.chat.json` → plafond et redimensionnement (`wxImage`).
- Fichiers texte joints : insérés comme texte avec un en-tête (fonctionne avec tous les modèles). PDF (part `file`) : pas pour l'instant.
- Interface : commande « Joindre... », collage d'image depuis le presse-papiers, annonce du nombre de pièces jointes, liste / retrait avant l'envoi.
- Plus tard : images renvoyées par un outil (non acceptées dans un message `tool` au format chat ; contournement habituel : message utilisateur ajouté).

### 5a. `App::SayText` par notification UI Automation (fait et validé le 2026-12-29)
- Fait : `RaiseUiaNotification` (`common/UiaNotification.hpp`, `WinUiaNotification.cpp`), labels cachés supprimés. Fenêtre émettrice : `GetActiveWindow()` (vaut aussi pour les dialogues natifs, inconnus de wx), sinon `GetTopWindow()` quand NGPad est en arrière-plan. `interrupt` → `ImportantMostRecent`, sinon `All`. Texte vide ignoré. `SayText` passe par `RunEDT`, donc peut être appelée de n'importe quel thread (plugins, messages Lua émis pendant un outil).
- Premier essai de l'utilisateur (2026-12-29) : JAWS parle, NVDA muet. Cause : un événement émis avec le fournisseur par défaut (`UiaHostProviderFromHwnd`) renvoie `S_OK`, mais n'arrive pas aux clients UI Automation ordinaires. Il faut à la fois :
  - émettre avec notre propre `IRawElementProviderSimple` (`WindowProvider`), rattaché à la fenêtre active ;
  - avoir dans le processus une fenêtre qui répond à `WM_GETOBJECT` (`UiaRootObjectId`) : petite fenêtre dédiée de taille nulle (`EnableUiaNotifications`). Elle doit être visible (cachée, elle n'est jamais interrogée), et affichée par `SW_SHOWNOACTIVATE` (créée visible, elle devient la fenêtre active).
  - Lecteur d'écran lancé après NGPad : il ne regarde la fenêtre que lorsqu'elle s'affiche, donc `EVENT_OBJECT_SHOW` est renvoyé à chaque `wxEVT_ACTIVATE_APP`. Une annonce faite dans les premiers instants (environ 0,5 s) peut se perdre.
  - Vérifié par script avec un client ordinaire (arrière-plan, autre fenêtre active, fenêtre principale cachée, 200 annonces de suite reçues dans l'ordre). **Validé à l'écoute par l'utilisateur : NVDA et JAWS parlent tous les deux.**
- Ce qui suit est le plan d'origine.
- But : annonces entendues quelle que soit la fenêtre active de NGPad et le contrôle qui a le focus, vue web comprise. Aujourd'hui, `SayText` modifie un label caché de la fenêtre principale : rien n'est entendu quand une autre fenêtre (agent) est active.
- Remplacer partout, sans option de configuration. **Supprimer les deux labels cachés** `liveRegionPolite` / `liveRegionAssertive` (`App.hpp`, `App::OnInit`, `App::SayText`) ; pas de zone live en repli (sans l'API, avant Windows 10 1709 : pas d'annonce).
- **Garder** `LiveRegion.hpp` / `WinLiveRegion.cpp` : `FindReplaceDialog` s'en sert pour son label de résultat, qui est visible. Seul l'include d'`App.cpp` devient inutile.
- Code qui marche, à reprendre : `RaiseUiaNotification` dans la branche `test-agent-webview` (`git show test-agent-webview:src/agent/AgentWebViewTest.cpp`). `UiaHostProviderFromHwnd` + `UiaRaiseNotificationEvent`, cherchées à l'exécution dans `uiautomationcore.dll` (pas de bibliothèque d'import dans MinGW).
- À régler :
  - fenêtre émettrice : dans le test, c'était le dialogue actif lui-même. Prendre la fenêtre active de NGPad, sinon la fenêtre principale ; vérifier le cas des dialogues modaux et celui où NGPad n'est pas au premier plan ;
  - `interrupt` : `NotificationProcessing_ImportantMostRecent` (1) si vrai, sinon `NotificationProcessing_All` (2, seule valeur essayée). Ne pas perdre de texte dans la console, qui envoie beaucoup de morceaux à la suite (`LiveTextAppender::Append`) ;
  - signature inchangée (`PluginInterface.hpp`, `app.sayText` en Lua) ; vérifier de quels threads `SayText` est appelée.
- À écouter ensuite, avec JAWS et NVDA : fenêtre d'agent (départ, outils, réponse après Maj+Entrée), console Lua et commandes, éditeur (`TextEditor.cpp`, `TextView.cpp`), script Lua avec et sans `interrupt`.

### 5b. Vue web pour les messages
Plan détaillé : section « Refonte de la fenêtre d'agent ». Ce qui suit garde les essais et les raisons.
- **Décidé** : moteur Edge (WebView2) ; IE seulement quand WebView2 manque (révisé le 2026-12-29, il était d'abord écarté). À préciser dans le plan :
  - WebView2 absent : vue web IE, pas de contrôle texte de remplacement (décidé le 2026-12-29) ;
  - emplacement et distribution de `WebView2Loader.dll`, et effet voulu ou non sur `WebViewDialog` ;
  - relais des raccourcis depuis la page (accélérateurs, Alt+lettre, Maj+Échap...), sortie par Tab, F6 ;
  - HTML brut désactivé dans md4c, liens ouverts dans le navigateur ;
  - streaming, avec option pour le désactiver ; annoncer le début et la fin, pas chaque morceau ; revérifier la position de lecture ;
  - prompt dans un contrôle séparé : ce que deviennent `AgentEditor`, la navigation entre messages et les conversations enregistrées.
- Acquis (tests précédents de l'utilisateur) : vue web IE et Edge (WebView2, paquets déjà téléchargés) utilisables avec les lecteurs d'écran, quand elle occupe toute la fenêtre.
- **À tester d'abord** avec un dialogue bidon (zone de prompt `wxTextCtrl` + vue web + bouton qui ajoute un faux message avec titres, liste, tableau, code), avec NVDA et JAWS :
  - passage du focus entre la vue web et les contrôles natifs de la même fenêtre (Tab / Shift+Tab, F6, raccourci explicite), dans les deux sens ; avec WebView2, Tab peut rester piégé dans la page ;
  - retour au bon endroit après Alt+Tab ;
  - ajout de contenu par `RunScript` (jamais `SetPage`, qui ramène en haut) : le tampon virtuel du lecteur d'écran est-il mis à jour, la position de lecture conservée ? Annonce par `SayText` ou région `aria-live`.
- Dialogue de test en place le 2026-12-29 (`AgentWebViewTest.cpp`, compilation debug seulement), **conservé dans la branche `test-agent-webview`, à ne pas fusionner** : menu « ? » de `NGPadd.exe`, Ctrl+Shift+F11 (Edge) et Ctrl+Shift+F12 (IE). Constaté par script (UI Automation, sans juger le lecteur d'écran) :
  - Edge : les touches tapées dans la page n'arrivent jamais à wxWidgets ; la page doit les signaler (`postMessage`), y compris pour sortir avec Tab. Avec cela, F6, Ctrl+1 / Ctrl+2, Tab / Shift+Tab et le retour après changement de fenêtre fonctionnent ; l'ajout par script ne déplace pas le focus.
  - IE : `SetFocus` s'arrête à la fenêtre hôte ; il faut le donner directement à la fenêtre `Internet Explorer_Server`. Tab sort tout de suite de la page, sans passer par les liens.
  - `WebView2Loader.dll` à côté de l'exécutable ferait passer `WebViewDialog` (`Dialogs.webViewBox`) d'IE à Edge (moteur par défaut de wx) ; il est donc dans `webview2/` (ignoré par git, copié de `WXWidgets/3rdparty/WebView2/build/native/x64`) et chargé seulement par le test. Une fois chargé, il vaut pour tout le processus.
- Premiers essais de l'utilisateur avec JAWS (2026-12-29) :
  - **IE** : rien n'est lisible avant un clic dans la zone → moteur à écarter pour les agents.
  - **Edge** : lecture et touches de navigation (H, T, L...) normales ; F6 conserve le curseur virtuel ; Alt+Tab restaure le focus sans aide de notre part (case retirée du test) ; Tab / Maj+Tab passent entre liens et contrôles natifs.
  - Tab sans script sort aussi de la page ; il y a seulement un arrêt de plus, sur le document lui-même. Le script l'évite.
  - Les raccourcis Alt+lettre et les accélérateurs ne marchent pas depuis la page : il faudra les relayer.
  - Aucune annonce entendue, ni `App::SayText` (zone live dans la fenêtre principale, qui n'est pas active : les annonces actuelles d'`AgentDialog` sont donc probablement muettes aussi), ni aria-live.
- Deuxième série d'essais de l'utilisateur (lecteur d'écran non précisé ; NVDA à confirmer) :
  - Position du curseur virtuel globalement conservée à l'arrivée d'un message. Le **streaming** devient envisageable, avec une option de configuration pour le désactiver.
  - Zone live native : entendue seulement si le focus est dans un contrôle natif. aria-live : seulement s'il est dans la page. **Notification UI Automation et `ariaNotify` : entendues dans tous les cas.**
  - Décidé : notification UI Automation native partout, sans option de choix (voir 5a).
  - Non expliqué : « Réponse reçue » entendu avec Alt+5 mais jamais avec Ctrl+3 (même code ensuite). Bip de 60 ms jamais entendu.
- Rendu : Markdown → HTML côté C++ avec **md4c** (petit, MIT, CommonMark + tableaux GFM) plutôt qu'une bibliothèque JS.
- Le `transcript` garde la source : enregistrement et export `.md` inchangés ; `/undo` / `/retry` = retrait de nœuds DOM ; navigation entre messages = un titre par message (touche H en mode navigation) ; commande « copier en Markdown ».
- Étape intermédiaire possible : garder le `wxTextCtrl` et ajouter « afficher ce message en HTML » dans le `WebViewDialog` existant.

## Refonte de la fenêtre d'agent (plan du 2026-12-29)

Discutée le 2026-12-29, étapes 1 à 9 faites (branche `agent-window`), les étapes 3 et 4 écoutées par l'utilisateur. Remplace les points « à préciser » de 5b. Les points marqués **(proposé)** n'ont pas été explicitement validés par l'utilisateur.

### Disposition
- À gauche, la liste des conversations ; à droite, la vue web avec la conversation en cours ; en bas, le prompt sur toute la largeur ; dessous, une ligne de boutons.
- Ordre de Tab : liste, page, prompt, boutons. F6 / Shift+F6 : liste, page, prompt. Focus dans le prompt à l'ouverture et après un envoi. Pas de raccourci pour masquer la liste (idée abandonnée pour le moment, 2026-12-30).
- Boutons **(proposé)** : Envoyer, Arrêter, Menu (contenu de l'actuel menu contextuel). Envoyer et Arrêter sont distincts : un bouton qui change de nom sous le focus est déroutant avec un lecteur d'écran. Ne pas laisser le focus sur un bouton qu'on désactive. « Joindre » viendra avec les images (point 4).
- Ctrl+Entrée envoie (Shift+Entrée jusqu'au 2026-12-29, à cause du saut rapide, qui a disparu), Entrée insère une ligne, Shift+Échap annule ; Échap seul ne fait rien. Le prompt reste modifiable pendant une requête, seul l'envoi est bloqué **(proposé)**.

### Liste des conversations
- **Révisé le 2026-12-30 (demandé par l'utilisateur)**, prioritaire sur la suite de cette section : liste filtrée par racine **et par agent** ; Maj+Entrée (et non Ctrl+Entrée) ou Maj+double-clic pour une nouvelle fenêtre ; tri par date du dernier message. Voir l'étape 6.
- Contenu : conversations de l'agent de la fenêtre dont la racine est celle de la fenêtre, dans son `GetConversationsDir`. Les fichiers enregistrés ailleurs s'ouvrent avec Ctrl+O, qui garde le sélecteur de fichiers.
- Colonnes : titre personnalisé, sinon début du premier message ; date du dernier message. Plus récente en premier.
- **Les flèches ne chargent rien.** Entrée ou double-clic ouvre dans la fenêtre, Maj+Entrée ou Maj+double-clic dans une autre fenêtre. F2 renomme, Suppr met à la corbeille après confirmation.
- Contrôle : `wxListView` avec `wxLC_EDIT_LABELS` (décidé par l'utilisateur le 2026-12-29). Le titre se modifie directement dans la liste, sans boîte de dialogue ; il est donc seul dans la première colonne, la date dans la suivante.
- Entrée :
  - refusée avec une annonce si l'agent travaille ; Maj+Entrée reste possible ;
  - conversation déjà ouverte dans une autre fenêtre (`FindAgentByFile`) : cette fenêtre passe devant ;
  - un prompt commencé n'est jamais perdu : il reste dans la zone de saisie **(proposé)**.
- Les autorisations de session ne suivent pas : nouvelle session, nouvelles autorisations. Vaut aussi quand l'agent est le même (`AgentSession::Restore`, fait à l'étape 6).
- Suppr sur la conversation affichée : refusée si l'agent travaille, sinon la fenêtre repart sur une conversation vide, sans que l'enregistrement automatique recrée le fichier.
- Renommer une conversation ouverte dans une autre fenêtre passe par cette fenêtre, sinon elle écraserait le nouveau titre.
- Mise à jour : après chaque enregistrement automatique, et quand la fenêtre redevient active (les autres fenêtres et programmes écrivent aussi). Garder la sélection ; ne pas reconstruire la liste si rien n'a changé (le lecteur d'écran relirait).
- Lecture rapide : ne pas analyser les fichiers en entier (l'un des deux fichiers actuels fait 230 Ko, dont 31 Ko de prompt système). Écrire les métadonnées, avec le début du premier message (nouvelle clé `preview`), **avant** `systemPrompt`, et arrêter la lecture là. Anciens fichiers sans `preview` : lecture complète, gardée en mémoire selon la date du fichier. Un fichier illisible est ignoré, avec un `println`.

### Stockage par projet ou global
- Le choix existe déjà : `conversationsDir`, par agent ou dans `defaults` (l'agent l'emporte, une chaîne vide = global). Relatif = dans le projet, par exemple `.agents/conversations`. Le défaut reste global. Pas de choix projet par projet.
- À corriger :
  - **racine relative** : `root` est absolue. Projet déplacé : la racine est redemandée pour chaque conversation ; projet copié : l'agent travaille dans l'**ancien** dossier s'il existe encore. Quand le fichier est sous la racine, écrire aussi `rootRelative` (du dossier du fichier vers la racine, avec `/`), prioritaire à l'ouverture si le dossier existe. Le filtre de la liste utilise la racine ainsi calculée ;
  - anciens fichiers placés dans le projet, sans `rootRelative` : si le dossier de la conversation est celui de la fenêtre, prendre la racine de la fenêtre ;
  - **outils** : exclure le dossier des conversations de `list_files`, `search_files` et `replace_in_files` (chemin complet, pas seulement le nom). `conversationsDir: "."` place les fichiers à la racine : exclure alors `*.chat.json`.
- Limite connue : le prompt système figé peut contenir l'ancien chemin (`${root}`, chemins autorisés).
- Documentation : ces fichiers contiennent des résultats d'outils (extraits de fichiers, sorties de commandes) et le prompt système avec `${env:}` / `${file:}` remplacés. À savoir avant de les mettre dans git. NGPad n'ajoute rien à git ni à `.gitignore`.

### Journal séparé de l'affichage
- Nouvelle classe `AgentTranscript` : les entrées `{kind, text, stats?}` actuelles, sans position de texte. `/undo`, `/retry` et l'enregistrement pendant un échange utilisent des **numéros d'entrée** au lieu de positions (`exchangeStarts`, `pendingStart`, `transcriptStarts`, `messageMarks`).
- `AgentWebView` affiche le journal : ajouter une entrée, retirer à partir d'une entrée, vider, donner le focus. Pas de version `wxTextCtrl` (décidé).
- `AgentEditor` disparaît ; le prompt est un simple `wxTextCtrl`. Ctrl+Entrée (saut rapide sur le texte sous le curseur) disparaît avec lui ; à remplacer plus tard par des liens vers les fichiers dans la page.
- Format de fichier : `version` reste à 1, car les clés ajoutées sont facultatives. Les anciens fichiers restent lisibles.
- Export Markdown / texte (Ctrl+Shift+S) : construit depuis le journal, et non depuis le contrôle.

### Vue web
- `WebView2Loader.dll` est à la racine, avec les autres DLL (déplacé le 2026-12-29) : wx le charge lui-même, et `z.bat` le prend. Sa licence est dans `licenses/`, jointe à l'archive (étape 7).
- `WebViewDialog` (`webViewBox` en Lua) utilise aussi Edge s'il est disponible, IE sinon (décidé le 2026-12-29 ; il était d'abord prévu d'y garder IE).
- Données d'Edge : emplacement par défaut de wx, `GetUserLocalDataDir()` (`%LOCALAPPDATA%\NGPad`), sans `SetDataPath` (décidé le 2026-12-29).
- Page chargée une seule fois par `SetPage`, puis modifiée par `RunScriptAsync` (jamais `SetPage` ensuite, qui ramène en haut). Rien n'est envoyé avant le message `ready` de la page : garder une file d'attente. Textes passés par JSON.
- Un titre `h1` par message (navigation avec H) ; les titres du modèle sont décalés pour rester sous ce niveau. Outils : une ligne par appel, comme aujourd'hui.
- Raccourcis : la page les signale par `postMessage`, C++ décide. À relayer : F6, Tab aux extrémités, Shift+Échap, Ctrl+S, Ctrl+Shift+S, Ctrl+O, Ctrl+M, Ctrl+Shift+L, Alt+lettre des boutons. Une seule table de raccourcis, partagée avec les accélérateurs de la fenêtre. Désactiver ceux du navigateur (`EnableBrowserAcceleratorKeys`), en vérifiant que copier et tout sélectionner marchent encore.
- `AcceleratorKeyPressed` serait plus direct, mais il est sur le contrôleur, et `GetNativeBackend` ne donne que `ICoreWebView2`.
- Menu contextuel d'Edge désactivé ; Shift+F10 / touche Menu ouvre le nôtre, avec « Copier le message en Markdown » (clic droit) ou « Copier la dernière réponse » (clavier).
- Repris du test : redonner le focus quand la fenêtre hôte l'a déjà, `CallAfter` pour toute commande reçue de la page.

### Edge absent : IE
- Décidé : si WebView2 (runtime ou `WebView2Loader.dll`) manque, la même fenêtre utilise le moteur IE. Aucune option de configuration.
- Limite connue : avec JAWS, rien n'était lisible avant un clic dans la page. `WebViewDialog::DoMagicClick` simule déjà ce clic (déplace la souris) : à essayer ici, à la première entrée dans la page. Fait à l'étape 4 ; peu fiable, mais accepté par l'utilisateur.
- Différences, reprises du test :
  - pas de `postMessage` : la page navigue vers `ngpad:commande`, refusée côté C++ ;
  - `RunScript` synchrone au lieu de `RunScriptAsync` ;
  - les accélérateurs de la fenêtre fonctionnent depuis la page, sans relais (sauf ceux qu'IE garde pour lui, voir étape 4) ;
  - focus à donner directement à la fenêtre `Internet Explorer_Server` ;
  - appeler `WebViewDialog::initialize()` (mode IE11) avant la création.
- Le script de la page doit rester en JavaScript ES5, sans fonction propre à Edge non testée.
- À tester en empêchant le chargement de `WebView2Loader.dll`.

### Markdown
- **md4c** : `md4c.c`, `md4c-html.c`, `entity.c` et leurs en-têtes, dans `src/md4c/`, avec la licence. Version **0.6.0** (étiquette `v0.6.0`, dernière version publiée au 2026-12-29), téléchargée par Claude à l'étape 2 depuis https://github.com/mity/md4c, pas la branche `master`. Le makefile ne compile que des `.cpp` : ajouter une règle pour les `.c`. Compilation à essayer. Vérifier dans cette version les options utilisées, relevées dans `master`.
- Options : tableaux, texte barré, cases à cocher, liens automatiques, et `MD_FLAG_NOHTML`. Vérifier le résultat des blocs de code avec tabulations et lignes vides.
- **Pas de filtrage des liens ni des images** (décidé par l'utilisateur le 2026-12-29) : l'IA configurée et les fichiers choisis sont supposés non malveillants. Les images s'affichent normalement, y compris distantes.
- Le HTML brut reste affiché comme du texte (`MD_FLAG_NOHTML`), pour la lisibilité : une balise citée par le modèle ne doit ni disparaître ni casser la page.
- Un lien activé s'ouvre dans le navigateur : la page elle-même ne navigue jamais, sinon la conversation affichée serait perdue.
- Seules les réponses passent par md4c ; prompts, outils, erreurs et informations sont échappés comme du texte.

### Streaming (plan d'origine ; réalisation : étape 8)
- `wxWebRequest::Storage_None` et `wxEVT_WEBREQUEST_DATA` donnent les données au fur et à mesure (**faux sous Windows**, voir l'étape 8) ; `WebRequester` ne gère que les changements d'état. Lire les événements SSE, reconstruire les appels d'outils morceau par morceau, garder tous les champs de l'assistant, demander `usage`.
- md4c n'est pas incrémental : reconvertir la réponse en cours à intervalles réguliers, en ne remplaçant que ce message.
- Option pour le désactiver ; annoncer le début et la fin, pas chaque morceau ; vérifier la position de lecture avec NVDA et JAWS.

### Étapes
Chacune compile et se teste seule :
1. **Fait le 2026-12-29.** `AgentTranscript` : journal séparé des positions, sans changement visible. L'export Markdown / texte part encore du contrôle ; à construire depuis le journal à l'étape 3, quand `AgentEditor` disparaît.
2. **Fait le 2026-12-29.** Téléchargement de md4c 0.6.0, règle `.c` dans le makefile, conversion ; essais hors application.
   - `AgentMarkdown.*` (sans wx) : `MarkdownToHtml` (`md_html`, puis titres décalés d'un niveau, `h6` au maximum) et `EscapeHtml` pour tout ce qui n'est pas une réponse.
   - Limites de md4c : une tabulation en début de ligne de code devient des espaces (la source Markdown reste intacte dans le journal) ; un lien automatique garde la ponctuation finale de la phrase (`https://a.b/c.`), à retirer à l'étape 3 quand le lien est activé, si son texte est l'adresse elle-même.
3. **Fait et écouté par l'utilisateur le 2026-12-29.** Nouvelle fenêtre avec `AgentWebView` (Edge), prompt séparé, boutons, raccourcis, focus. `AgentEditor` supprimé.
   - La page et son script sont dans `AgentWebView.cpp`. Messages de la page en JSON (`command`), traités par `CallAfter`, puis transmis au dialogue par `AgentWebViewListener`. Après le message `ready`, toute navigation est refusée ; clic, clic du milieu et glisser-déposer sont interceptés dans la page.
   - Une seule table de raccourcis, `AgentDialog::InitShortcuts` : accélérateurs de la fenêtre, et liste envoyée à la page, complétée par les Alt+lettre lus dans les libellés. Tout passe par `DoAction(id, fromPage)`.
   - Ajustements après l'écoute : pas de Ctrl+Haut / Ctrl+Bas (JAWS et NVDA les gardent dans la page, H suffit) ; Ctrl+Entrée envoie ; titres `h1` « Vous » / « Agent » / « Erreur » suivis de la date et de l'heure. Heure enregistrée en UTC dans le journal (clé `time`, facultative : les anciennes conversations n'en ont pas), affichée selon `agent_date_format` de config.ini (`wxDateTime::Format`, défaut `%x %H:%M`, vide = pas de date).
   - Après une erreur ou une annulation, le texte envoyé revient dans le prompt, sauf si un autre a été commencé (`RestorePrompt`).
   - Ne pas mettre `tabindex="-1"` sur les titres : JAWS s'y arrête aussi avec Tab.
   - `pre` passe à la ligne au lieu de défiler : Edge rend les zones défilantes accessibles par Tab.
   - Confirmation d'un outil : le focus n'est plus déplacé dans le prompt (`ShowAgent(false)`), la lecture reprend où elle était.
   - Envoyer désactivé pendant une requête, Arrêter sinon (`UpdateButtons`) ; si le bouton a le focus, il passe d'abord au prompt.
   - Copie en Markdown : bouton « Copier ce message » à la fin de chaque réponse. La page ne connaît pas la position du curseur virtuel : seul un clic droit désigne un message ; au clavier et avec le bouton Menu, le menu propose « Copier la dernière réponse ». Le début du texte copié est annoncé.
   - Liens : la ponctuation finale est retirée si le texte est l'adresse elle-même. Lien relatif ou ancre : bip, rien ne s'ouvre.
   - Pas de `lang` sur la page : le lecteur d'écran garde sa voix.
   - Tests par script hors dépôt : fonctions de la conversation (vrai dialogue, faux serveur) et clavier (bureau Windows invisible, touches envoyées par le protocole DevTools). Maj+Tab : passer par `Navigate`, car l'état de Maj se perd sur ce bureau. Un passage de la fenêtre à l'arrière-plan, vu avec des Maj+F10 simulés et JAWS actif, n'a pas été retrouvé par l'utilisateur au clavier.
4. **Fait le 2026-12-29, écouté et validé par l'utilisateur.** Moteur IE quand WebView2 manque (`AgentWebView::edge`, choisi à la création). Message `AgentNoWebView` supprimé : le moteur IE fait partie de Windows.
   - Messages de la page : gardés dans une liste (`outbox`) ; la navigation vers `ngpad:message`, toujours refusée, signale seulement qu'il y en a, et C++ les prend tous (`ngpad.takeMessages`). Rien ne se perd s'ils se suivent de près, et leur longueur n'est pas limitée par celle d'une adresse.
   - Raccourcis : `wxEVT_CHAR_HOOK` sur la vue web, avant IE et avant les accélérateurs ; la touche s'arrête là, donc jamais de double exécution. Nécessaire aussi parce que `wxWebViewIE` bloque Ctrl+O et Ctrl+L. La page ne reçoit pas la table avec IE.
   - Tab : la page n'en est pas informée avec IE et l'on en sortait sans passer par les liens ; C++ appelle `ngpad.tab`. Ctrl+A : IE sélectionnait aussi le source du script, ou rien si un bouton avait le focus ; remplacé par `SelectAll`.
   - Focus : donné à la fenêtre `Internet Explorer_Server`, y compris quand wx le donne à ses propres fenêtres (Tab, retour dans la fenêtre). `lastFocus` vient du message `focus` de la page, comme avec Edge, donc aussi après un clic.
   - Menu : au clavier, IE donne le bouton 2 et la position 0,0 ; seul un clic avec une position désigne un message. Clic du milieu : `mousedown`, car IE n'a pas `auxclick`.
   - **`SetPage` de wx laisse le document ouvert avec IE** : `readyState` reste à `loading`. `document.close()` est maintenant appelé après. C'est peut-être la cause du « rien n'est lisible avant un clic » de JAWS ; non vérifié. `WebViewDialog` a le même défaut, pas corrigé.
   - Clic simulé (`ClickPage`) : une seule fois par fenêtre, à la première entrée dans la page, dans la marge en haut à gauche ; pas si une autre fenêtre recouvre cet endroit, ni si un lien ou un bouton s'y trouve. Il déplace la souris. Si `document.close()` suffit, il pourra être retiré.
     Retour de l'utilisateur : le clic n'est pas fiable, mais accepté tel quel, car Windows 10 et 11 ont normalement Edge.
   - Thème sombre : `color-scheme` est inconnu d'IE, couleurs ajoutées dans le style (non vérifié à l'écran).
   - Vérifié par script sur un bureau invisible, avec IE et avec Edge. Non vérifiable ainsi : le clic simulé lui-même et les lecteurs d'écran. Le crochet clavier de wx est simulé par un événement `wxEVT_CHAR_HOOK`.
   - Pour essayer IE : renommer `WebView2Loader.dll`, relancer NGPad, puis remettre le nom.
   - **Edge aussi dans `WebViewDialog`** (`WebViewDialog::IsEdgeAvailable`, commun aux deux fenêtres). Vérifié par script avec Edge, sans runtime et sans DLL ; pas encore écouté.
     - Échap et Ctrl+N sont signalés par la page (script ajouté à chaque document, cadres compris). Pas de clic simulé avec Edge.
     - Edge n'accepte que des adresses complètes : `CompleteURL` ajoute `http://` ou transforme un chemin de fichier en `file:`, comme IE le faisait.
     - Limite d'Edge : le HTML donné directement ne peut pas dépasser 2 Mo.
   - **Plantage de wx corrigé** : détruire une vue Edge pendant sa création (fenêtre fermée aussitôt ouverte) plantait. `WebViewDialog::DestroyWebView` la garde dans une fenêtre cachée jusqu'à la fin de sa création.
5. **Fait le 2026-12-29, pas encore essayé par l'utilisateur.** Stockage : `rootRelative`, `preview`, exclusion du dossier dans les outils.
   - Racine à l'ouverture (`GetConversationRoot`, à utiliser aussi pour le filtre de la liste) : `rootRelative` si le dossier existe ; sinon, pour un ancien fichier (sans `preview`), la racine de la fenêtre si le fichier est dans le `conversationsDir` **relatif** d'un des agents pour cette racine ; sinon `root`. Le dossier global et les chemins absolus sont exclus de cette règle : ils mélangent les projets, même quand ils se trouvent sous la racine de la fenêtre (cas de ce dépôt). Avec Shift+F11, il n'y a pas de fenêtre : la racine du document actif est utilisée.
   - Limite : déplacer à la main un fichier de conversation dans un autre dossier change la racine calculée, puisque `rootRelative` part du dossier du fichier.
   - `ReadConversationInfo` : lecture SAX, arrêt à `systemPrompt` ou au premier objet ou tableau. Donc **toute nouvelle métadonnée doit être une valeur simple, écrite avant `systemPrompt`**. Résultat gardé en mémoire selon la date du fichier, y compris pour un fichier invalide (un seul `println`). Fil principal seulement.
   - Outils (`ToolContext::IsConversationPath`) : le dossier est refusé même s'il est donné explicitement, avec un message au modèle ; `read_file`, `edit_file` et les commandes ne sont pas concernés. Si le dossier contient la racine (`"."`, `".."`), seuls les `*.chat.json` sont exclus. Seul le dossier de l'agent en cours est exclu, pas celui d'un autre agent qui aurait un autre `conversationsDir`.
   - **Défaut corrigé dans `MakeAbsolutePath`** : un `.` ou `..` final restait dans le chemin. `list_files` avec `..` listait donc le dossier parent de la racine sans demander, et `.` aurait contourné l'exclusion.
6. **Fait le 2026-12-30, pas encore écouté par l'utilisateur.** Liste des conversations (`AgentConversationList`) : ouvrir, renommer, supprimer.
   - Filtre par agent : la conversation d'un autre agent s'ouvrirait avec les outils et les droits de cet autre agent, sans que rien ne le signale dans la fenêtre. Conséquence : pas de changement d'agent dans une fenêtre, pas de colonne agent. Les autres conversations s'ouvrent avec Ctrl+O, dans une nouvelle fenêtre. Celles d'un agent renommé ou supprimé de la configuration ne sont dans aucune liste.
   - Tri : nouvelle métadonnée `lastMessage` (UTC), date du dernier prompt (commandes exclues) ou de la dernière réponse. La date du fichier ne convenait pas : il est réécrit en fermant la fenêtre, en ouvrant une autre conversation, en renommant et en changeant de modèle. Anciens fichiers : dates du journal, sinon date du fichier, conservée ensuite dans `lastMessage`. Une conversation remonte à la fin de l'échange, quand elle est enregistrée.
   - Mise à jour ligne par ligne (`Update`), après chaque enregistrement et à l'activation de la fenêtre. La conversation affichée est sélectionnée quand elle change, sauf si le focus est dans la liste.
   - F2 sur une conversation sans titre propose le début du premier message ; vider le titre l'enlève. Une conversation ouverte ailleurs est renommée par sa fenêtre.
   - Suppr : refusé si la conversation est ouverte dans une autre fenêtre, ou si l'agent y travaille. Conversation affichée supprimée : la fenêtre repart à vide, titre compris.
   - Ouvrir une conversation oublie les autorisations de session, et reprend le modèle et l'effort de la configuration si le fichier n'en contient pas (avant : ceux de la conversation précédente).
   - Ordre de Tab et F6 : liste, page, prompt. Alt+C : liste. Maj+Tab au début de la page va dans la liste.
   - À savoir : `/clear` garde le titre personnalisé (décidé auparavant), donc deux conversations de la liste peuvent porter le même titre.
   - Vérifié par script sur un bureau invisible, avec Edge et un faux serveur. Non vérifié : lecteurs d'écran, double-clic et Maj+double-clic, moteur IE, crochet clavier réel (`wxEVT_CHAR_HOOK` simulé : les touches postées par `PostMessage` ne le déclenchent pas).
   - Compilé en debug seulement (`NGPadd.exe`) ; `NGPad.exe` ne contient pas encore la liste.
   - Pour refaire un tel test hors dépôt : un objet de test en plus, lié avec ceux d'`objd/` (sans `AgentEditor.o` ni `AgentWebViewTest.o`, restes d'anciennes sources), dans une copie du dossier de l'application. Les compilations debug exigent un `testplugin.lua`, même vide, sinon une erreur bloque le démarrage. `wxModalDialogHook` répond aux boîtes de message. Changer `APPDATA` n'a pas d'effet sur le répertoire utilisateur.
   - Modifier `App.hpp` recompile presque tout (7 minutes avec `-j4`).
6b. **Fait le 2026-12-30, pas encore écouté par l'utilisateur.** Modèles et raisonnement : section « Modèles et raisonnement », dont voici la réalisation.
   - Réponses de l'utilisateur : pas de bouton « Actualiser », car `SingleChoiceDialog` est générique (utilisée à cinq autres endroits), seulement `/refresh` ; serveur muet : effort grisé sauf si `extraBody` contient `${effort}` ; sans liste d'efforts : `low`, `medium`, `high` si `reasoning_effort` est annoncé, sinon grisé ; `/effort default` n'envoie rien.
   - `AgentModels.*` : liste par URL en mémoire et dans `agent-models.json` (`GetUserLocalDir()`), avec sa date. Une URL qui contient `@` ou `?` n'est pas écrite sur le disque (mot de passe ou clé possible). Une seule requête quand plusieurs fenêtres la demandent. Clé de configuration `modelCacheHours`.
   - `AgentRequest.*` : création d'une requête et lecture de la réponse, communes à la conversation et à la liste.
   - `AgentSession::UpdateModels` demande la liste en arrière-plan à l'ouverture, sans bloquer. `ListModels` (demandée par l'utilisateur) laisse la session occupée et peut s'annuler ; seul le résultat est ignoré, la requête continue. Liste périmée et serveur en panne : l'ancienne liste sert, sauf pour `/refresh`, qui affiche l'erreur et la garde.
   - **Défaut corrigé** : pendant la demande de la liste, l'enregistrement automatique omettait le dernier échange jusqu'à l'enregistrement suivant.
   - Effort : `GetEffort` = choix, `GetActiveEffort` = ce qui est envoyé (vide si le modèle n'a pas ce niveau ou si ses capacités sont inconnues), affiché par le bouton. Les libellés sont mis à jour par `UpdateButtons` (événement idle), donc aussi quand la liste arrive dans une autre fenêtre. Boutons : Alt+O et Alt+F.
   - Dans la réponse d'OpenRouter du 2026-12-30, aucun des 103 modèles à raisonnement sans liste d'efforts n'annonce `reasoning_effort` : ils sont tous grisés. La règle sert à six autres modèles, dont `openrouter/free` et `openrouter/auto`.
   - Raisonnement : clé `reasoning` de l'entrée `answer`. Converti par md4c, comme la réponse. Tab saute le contenu d'un bloc fermé. Les anciennes conversations n'ont pas de bloc.
   - Vérifié par script sur un bureau invisible, avec un faux serveur, avec Edge et avec IE (49 vérifications chacun). Non vérifié : lecteurs d'écran, vrai serveur, clavier réel. Compilé en debug seulement.
7. **Fait le 2026-12-30.** Documentation (`doc/agents.md`), traductions, `z.bat`.
   - `doc/agents.md` : section « Conversation window » réécrite (disposition, raccourcis, lecture de la page, liste, moteur IE) ; stockage dans le projet, exclusion du dossier des conversations dans les outils, autorisations oubliées en ouvrant une autre conversation. Lien ajouté dans `readme.md`. `webViewBox` : commentaire de `Dialogs.cpp`, d'où vient `scripting-reference.md`.
   - Traductions : toutes les clés du code existent en français ; `AgentErrorReceived`, inutilisée, retirée ; `/help` complété (F6, touches de la liste).
   - `licenses/` : licences de WebView2Loader et de md4c, jointes à l'archive par `z.bat` (exception à `*.txt` dans `.gitignore`).
   - `conversations/` est dans `.gitignore`.
   - `config/find-replace-history.ini` (historique personnel) exclu de l'archive par `z.bat` ; `UniversalSpeechd.dll`, que rien ne charge, supprimée. `zip -u` n'enlève jamais une entrée : pour retirer un fichier, `zip -d` ou recréer l'archive.
   - Archive essayée sous un autre nom, avec l'ancien `NGPad.exe` : reste à compiler en release avant de publier.
8. **Streaming : fait le 2026-12-30, pas encore écouté par l'utilisateur.**
   - **`wxWebRequest` ne convient pas** : avec `Storage_None`, il appelle `WinHttpReadData` avec un tampon de 64 Ko, qui n'est rendu que plein ou à la fin de la réponse (mesuré). `HttpStream` (`common/HttpStream.hpp`, `WinHttpStream.cpp`) utilise WinHTTP en mode asynchrone avec `WinHttpQueryDataAvailable` ; bibliothèque `-lwinhttp` dans le makefile. `"stream": false` et la liste des modèles passent toujours par `WebRequester`.
   - **Garder `HttpStream` pour l'instant** (décidé par l'utilisateur le 2026-12-30), mais revenir à wxWidgets s'il intègre le correctif :
     - Ce qui bloque : `wxEVT_WEBREQUEST_DATA` fonctionne, mais seulement tous les 64 Ko et à la fin de la réponse (testé avec l'événement lui-même, en HTTP et HTTPS, version 3.3.3). Toujours pas corrigé dans `master` au 2026-12-13 (3.9.0). Seul WinHTTP (Windows) est concerné.
     - `GetNativeHandle()` ne suffit pas : la taille lue est fixée dans wxWidgets, et aucune option WinHTTP (numéros 1 à 230 essayés) n'y change rien.
     - Correctif : `WinHttpQueryDataAvailable` avant de lire, avec `Storage_None`. Plan en anglais, patch et programmes de test dans `C:\MinGW\ProgQ\wx-webrequest-streaming\` (hors du dépôt). PR à proposer dans une conversation à part, si wxWidgets accepte le code généré par IA. Ne pas modifier wxWidgets d'ici là.
     - Pour revenir à wxWidgets : vérifier que la version utilisée contient le correctif, ajouter `Storage_None` et l'événement de données à `WebRequester`, y brancher `ChatStream`, puis supprimer `HttpStream.hpp`, `WinHttpStream.cpp` et `-lwinhttp`. Refaire les tests d'annulation, de coupure et d'erreur HTTP.
   - `ChatStream` (`AgentStream.*`, sans wx) : lit les événements SSE et reconstitue le message, avec tous ses champs (appels d'outils, `reasoning_details`). Un serveur qui ignore `stream` et répond en un seul JSON est accepté. Fin sans `finish_reason` ni `[DONE]` : erreur « interrompue ». `stream_options` demandé pour les tokens ; `null` dans `extraBody` l'enlève.
   - Page : `ngpad.update` compare l'ancien et le nouveau contenu et ne touche qu'à ce qui change ; un texte qui s'allonge est complété. Au plus une mise à jour par seconde (`PARTIAL_ANSWER_INTERVAL`). La réponse finale prend la place du même bloc.
   - Annonces : message envoyé, réponse en cours (une fois par échange), réponse reçue.
   - Raisonnement : affiché seulement à la fin, dans le bloc unique.
   - Deux nouvelles sortes d'entrées **(proposé)** : `step`, texte écrit avant un appel d'outil (il n'était pas affiché avant, même sans streaming) ; `partial`, début d'une réponse annulée ou en erreur, gardé à l'écran, inconnu du modèle.
   - Annuler n'attend plus la fin annoncée par la requête (`WebRequester::Abort`). `WebRequester` traite aussi `State_Unauthorized` : une erreur 401 « Basic » bloquait la requête pour toujours.
   - Vérifié par script sur un bureau invisible, avec un faux serveur, avec Edge et avec IE (54 vérifications chacun, et les 49 de l'étape 6b) : nœuds déjà lus et sélection conservés, coupures, erreurs, 25 annulations de suite, fermeture en cours de réponse. Non vérifié : lecteurs d'écran, vrai serveur, HTTPS. Compilé en debug seulement.
   - Tests avec Edge en parallèle : un `WEBVIEW2_USER_DATA_FOLDER` par processus, sinon la page ne se charge pas sur un autre bureau.
9. **Pièces jointes : fait le 2026-12-30, essayé par l'utilisateur avec une image et un vrai serveur (DeepSeek Flash).** Bouton « Joindre », pour n'importe quel fichier et pas seulement les images (demandé par l'utilisateur).
   - **Pas de contrôle des capacités du modèle avant l'envoi** (idée de l'utilisateur) : les serveurs ne les annoncent pas tous. C'est en général le serveur, et non le modèle, qui refuse, par une erreur HTTP : le message et ses fichiers reviennent alors dans la zone de saisie. Certains serveurs ignorent sans rien dire ce qu'ils ne connaissent pas : le nom du fichier est donc toujours envoyé aussi comme texte.
   - `AgentAttachment.*` : `content` devient un tableau ; la première partie est toujours le texte de l'utilisateur, puis chaque pièce jointe commence par une partie texte `Attached file: nom`. C'est ainsi que `/retry` et une conversation rouverte les retrouvent (`GetContentText`, `GetContentAttachments`). Un message sans texte n'est donc pas envoyé.
   - Texte : lu comme par `read_file` (contenu de l'éditeur si le fichier est ouvert). Image : `image_url` ; son : `input_audio` ; vidéo : `video_url` (OpenRouter) ; reste : `file`. PNG, JPEG, GIF, WebP et PDF reconnus à leur contenu, les autres types à leur extension. BMP converti en PNG ; pas de redimensionnement.
   - S'il n'y a que du texte, la requête contient une seule chaîne (`SimplifyContent`), pour les serveurs qui n'acceptent pas les tableaux. L'historique garde le tableau.
   - Seule limite : `limits.attachmentMaxBytes` (20 Mo par fichier), car tout est enregistré en base64 dans le `.chat.json` et renvoyé à chaque requête.
   - Journal : clé facultative `attachments` (noms seulement) de l'entrée `prompt`, affichée sous le message et exportée.
   - Interface **(proposé)** : le bouton indique le nombre de fichiers ; s'il y en a, il ouvre un menu pour en ajouter ou en retirer. Ctrl+V dans le prompt joint les fichiers ou l'image du presse-papiers, sauf s'il contient aussi du texte. Les commandes laissent les pièces jointes pour le message suivant.
   - Vérifié par script avec un faux serveur, avec Edge et avec IE (48 et 49 vérifications) : types de fichiers, requêtes, refus du serveur, `/undo`, `/retry`, réouverture, menu au clavier, collage. Non vérifié : autres types de fichiers avec un vrai serveur. Compilé en debug seulement.
   - Pour tester sans toucher à l'écran ni au presse-papiers de l'utilisateur : lancer l'application dans une station de fenêtres à part (`CreateWindowStation`), et non seulement sur un autre bureau, qui partage le presse-papiers. Edge y fonctionne aussi. Le test écrit son adresse dans `agent-models.json` : la retirer ensuite.

### Modèles et raisonnement (étape 6b)
Plan d'origine ; pour ce qui a été décidé ensuite et réalisé, voir l'étape 6b ci-dessus.

Demandé par l'utilisateur le 2026-12-30. Vérifié le même jour dans la réponse de `https://openrouter.ai/api/v1/models` (491 modèles).
- **Cache** : 24 heures (décidé), durée configurable dans `defaults` ou par agent, par exemple `modelCacheHours` **(nom proposé)** ; 0 = pas de cache.
  - Aujourd'hui, `modelListCache` (par URL, partagé entre les fenêtres) est seulement en mémoire et n'expire jamais. Pour que 24 heures aient un sens, l'enregistrer sur le disque avec sa date, dans `GetUserLocalDataDir()` **(proposé)**. N'y mettre que la liste, jamais les en-têtes (clés API).
  - La clé est l'URL seule : deux agents avec la même URL partagent la liste, chacun lui appliquant sa propre durée.
  - Réactualisation manuelle, à confirmer **(proposé)** : bouton « Actualiser » dans la boîte de Ctrl+M, qui recharge la liste en gardant la sélection et annonce le nombre de modèles ; et commande `/refresh` (pas `/model refresh`, qui serait pris pour un nom de modèle). `ListModels` a déjà `forceRefresh`. En cas d'échec, garder l'ancienne liste.
- **Tri** alphabétique sans tenir compte de la casse, dans Ctrl+M et `/model`.
- **Filtre** : `architecture.input_modalities` et `output_modalities` doivent contenir `text`. Champs absents (serveur local, OpenAI) : modèle gardé. OpenRouter ne renvoie déjà que des modèles texte avec cette adresse : le filtre n'y masque rien aujourd'hui. Le modèle en cours reste toujours affiché, et `/model nom` doit accepter un modèle masqué.
- **Bouton du modèle** : son libellé contient le modèle en cours, il ouvre la même boîte que Ctrl+M. Doubler les `&` du nom.
- **Bouton de l'effort**, séparé (décidé) : son libellé contient l'effort en cours ; **grisé si le modèle en cours ne le permet pas** (décidé). À mettre à jour à chaque changement de modèle ou de conversation, sans griser un bouton qui a le focus (même précaution que `UpdateButtons`).
  - Choix : « Par défaut », puis les niveaux annoncés par le modèle. OpenRouter donne `reasoning.supported_efforts`, `default_effort` et `mandatory` ; 381 modèles ont `reasoning`, dont 103 sans liste d'efforts. Le niveau `max` y est courant et manque dans `AGENT_EFFORT_LEVELS`.
  - **Envoi automatique dès qu'un autre choix que « Par défaut » est sélectionné** (décidé) ; « Par défaut » n'envoie rien. Format d'OpenRouter : `reasoning: {"effort": ...}`, fusionné avec un éventuel objet `reasoning` d'`extraBody`. Si `extraBody` contient `${effort}`, garder le mécanisme actuel et ne rien ajouter **(proposé)**. Aujourd'hui, sans `${effort}`, l'effort n'est jamais envoyé.
  - Nouveau modèle qui n'a pas le niveau choisi : revenir à « Par défaut » et l'annoncer **(proposé)**.
  - Les capacités doivent être connues dès l'ouverture de la fenêtre : si le cache est vide ou périmé, demander la liste en arrière-plan. `ListModels` passe par `StartRequest`, qui met la session en `busy` et bloquerait l'envoi d'un message : il faut une requête indépendante.
- **Raisonnement affiché** : **un seul bloc par réponse** (décidé), `<details>` fermé, avant la réponse, qui réunit le raisonnement de toutes les étapes de l'échange. **Exclu de « Copier ce message » et de l'export Markdown** (décidé), et de l'export texte par cohérence. Sources : `reasoning`, `reasoning_content`, sinon les textes de `reasoning_details` (parfois chiffrés ou résumés) ; pas de bloc s'il n'y a pas de texte. Nouvelle clé facultative de l'entrée `answer` du journal. IE ne connaît pas `<details>` : bouton avec `aria-expanded` pour ce moteur.

Points tranchés le 2026-12-30 (réponses à l'étape 6b) :
- la réactualisation manuelle proposée ci-dessus (bouton « Actualiser » et `/refresh`) ;
- serveur qui n'annonce rien sur le raisonnement (serveur local, OpenAI) : bouton grisé, sauf si `extraBody` contient `${effort}` **(proposé)** ;
- modèle avec `reasoning` mais sans liste d'efforts : proposer `low`, `medium`, `high` si `supported_parameters` contient `reasoning_effort`, sinon griser **(proposé)** ;
- `/effort default` revient aujourd'hui au niveau de la configuration, alors que « Par défaut » n'envoie rien : à harmoniser.

## Architecture

- `AgentConfig` : lecture de `config/agents.json`.
- `AgentSession` : historique (JSON), modèle courant, envoi des requêtes, boucle d'outils et annulation. Appartient au dialogue.
- `AgentTools` (étape 3) : registre nom + schéma JSON + handler, avec un contexte (racines, callback de confirmation). **Registre dynamique, pas une liste figée** : beaucoup plus tard, l'utilisateur pourra ajouter ses propres outils en Lua ; les outils intégrés s'enregistrent par le même mécanisme. Un handler renvoie un résultat {erreur oui/non, texte} indépendant du format d'API.
- Conventions des outils : noms et paramètres en anglais, snake_case, de la forme verbe_nom (`read_file`, `list_files`, `search_files`...), mêmes noms de paramètres d'un outil à l'autre (`path` partout). Descriptions et prompt système en anglais ; consigne explicite de répondre dans la langue de l'utilisateur (éventuellement ajouter la langue de l'interface au prompt système).
- Le modèle d'embedding listé par `/models` reste visible (pas de filtrage par nom ; à l'étape 6b, filtrage seulement d'après les modalités annoncées par le serveur).
- Interface (`AgentDialog`, `AgentWebView`) séparée de la logique.

## Étapes

1. **Conversation simple sans outils** : config, choix de l'agent, requête `chat/completions`, timeout, état en cours, annonces, erreurs affichées, protection fermeture d'onglet.
2. Commandes, menus, annulation, navigation entre messages.
3. Outils en lecture seule : `list_files`, `read_file`, `search`.
4. Outils d'écriture avec confirmation : `edit_file`, `write_file`.
5. Compléments (outils supplémentaires, variables d'environnement, recherche de config avancée, permissions configurables).

## Avancement

- [x] Étape 1 (compilée, requête vérifiée avec curl ; test dans l'interface à faire par l'utilisateur)
  - `src/agent/AgentConfig.*` : lecture de `config/agents.json` via `App::FindAppFile` (cherche déjà dans le dossier utilisateur %APPDATA% puis à côté de l'exécutable). Commentaires autorisés dans le JSON.
  - `src/agent/AgentSession.*` : historique, `POST {url}chat/completions`, timeout (`SetTimeouts`), erreurs HTTP/JSON, retrait du prompt sans réponse de l'historique. Un `shared_ptr<bool>` (`alive`) protège le callback si l'onglet est fermé pendant la requête.
  - `AgentView` possède la session ; pendant une requête la saisie est bloquée (bip + annonce « L'agent n'a pas encore répondu »).
  - `config/agents.json` est ignoré par git ; `config/agents.example.json` est versionné.
- [x] Étape 2 (compilée ; test dans l'interface à faire par l'utilisateur)
  - Menus spécifiques dans `AgentDocument::AddSpecificMenus` (menu Édition) : effacer (Ctrl+Shift+L), choisir le modèle (Ctrl+M, SingleChoiceDialog), annuler la requête (Échap). Traités dans `AgentView::OnMenuAction`.
  - Commandes : `/clear`, `/model` (liste), `/model <nom>` (OK / non trouvé + liste), `/help`. Le résultat d'une commande s'écrit sans en-tête, dans le bloc du message qui la contient. Pas de boîte de dialogue pour `/model`.
  - Liste des modèles (`GET {url}models`) en cache par URL, partagée entre les onglets.
  - Navigation Ctrl+Haut/Bas : début du contenu du message précédent/suivant (ligne après l'en-tête). Ctrl+Shift+Bas sélectionne jusqu'à la fin du message (lignes vides finales exclues), Ctrl+Shift+Haut jusqu'au début du précédent. Les en-têtes sont mémorisés par position (`messageMarks`), pas détectés par le texte.
  - Effacer pendant une requête : la requête est abandonnée sans écrire « Requête annulée » dans la nouvelle conversation.
  - Écartés : `/stop` (inutile car la saisie est bloquée pendant une requête ; Échap le remplace) et « copier la dernière réponse » (Ctrl+Shift+Bas puis Ctrl+C suffit).
  - `/undo` : retire le dernier échange réussi (message + réponse) de l'historique ET de la zone de texte, ainsi que tout ce qui a été écrit après (sorties de commandes, erreurs, la commande `/undo` elle-même). Répétable. La vue mémorise la position de début de chaque échange réussi (`exchangeStarts`).
  - `/retry` : comme `/undo`, puis réécrit le même message dans la zone de saisie et le renvoie.
  - Pas d'items de menu pour `/undo` et `/retry` pour l'instant.
- [x] Étape 3 (compilée ; format des requêtes/réponses avec outils vérifié avec curl contre le serveur local ; outils eux-mêmes à tester dans l'interface)
  - Choix de la racine : `App::ChooseAgentRoot()`. Titre de l'onglet : « Nom de l'agent (dossier) ».
  - `src/agent/AgentTools.*` : registre (`AgentTools::Register`, outils intégrés enregistrés au premier accès), `ToolContext` (racine, limites, résolution et contrôle des chemins), `list_files`, `read_file`, `search_files`. Les handlers C++ s'appellent `ToolListFiles`, etc. (`ReadFile` entre en conflit avec l'API Windows).
  - `AgentSession` : boucle d'outils (`HandleToolCalls`), au plus `maxToolIterations` tours ; en cas d'échec ou d'annulation, tout l'échange (message utilisateur, appels et résultats d'outils) est retiré de l'historique. Une phrase indiquant le nom de la racine est ajoutée au prompt système quand des outils sont actifs.
  - Config : `tools` (absent = tous les outils), `maxToolIterations`, `limits` ; `agent_ignored_dirs` dans `config.ini` ; `workspace_file_list_exclude_exts` (déjà existant) est réutilisé pour ignorer des fichiers dans `search_files`.
  - Chaque appel d'outil est écrit sur une ligne dans la conversation (« Outil read_file (path: ...): première ligne du résultat ») et annoncé brièvement (« Outil read_file »).
  - Les outils s'exécutaient d'abord sur le thread principal ; ils ont un thread à eux depuis l'étape 5 (voir plus bas).
  - Attention : dans `FindReplaceInfo`, `FRI_ICASE` signifie en fait « sensible à la casse » (sans ce drapeau, la recherche est insensible).
  - Corrigé au passage : `GlobToRegEx` testait `glob[i]` au lieu de `glob[i+1]` pour `[!...]`.
- [x] Étape 4 (compilée ; à tester dans l'interface)
  - `edit_file` et `write_file` dans `AgentTools.cpp` (`ToolEditFile`, `ToolWriteFile`, écriture commune `WriteTextFile`).
  - `ToolContext::confirm` (callback fourni par `AgentView` via `AgentSession::SetConfirmCallback` ; absent = refus). `ToolResult::stop` interrompt la boucle d'outils (`FailExchange`).
  - Corrigé au passage : `SaveFile` lisait `text[-1]` sur un texte vide avec `insert_final_newline`.
- [x] Passage en dialogue non modal (compilé ; à tester dans l'interface)
  - `AgentView` / `AgentDocument` remplacés par `AgentDialog` (`wxDIALOG_NO_PARENT`, parent = fenêtre principale) ; le modèle de document « Agent » est supprimé.
  - Raccourcis par table d'accélérateurs du dialogue (Ctrl+Shift+L, Ctrl+M, Ctrl+S) ; Échap et Shift+Échap dans `AgentDialog::OnCharHook`.
  - Enregistrement de la conversation : Ctrl+S, menu contextuel ou `/save` (UTF-8, `.md` par défaut, proposé dans la racine).
  - F6 (`IDM_SWITCH_PANE`) ne sert qu'à passer de l'éditeur au panneau latéral dans `TextView` : rien pour passer d'une fenêtre flottante à l'autre. Le dialogue apparaît dans la barre des tâches, donc Alt+Tab fonctionne.
- [ ] Étape 5
  - [x] `get_editor_context`, `open_in_editor`, `move_file`, `delete_file` (compilés ; à tester dans l'interface).
  - Dans la conversation, les outils qui modifient des fichiers n'affichent que `path` et `new_path`.
  - À vérifier en test : en mode SDI/MDI, `GetCurrentDocument()` pourrait être nul quand le dialogue de l'agent a le focus (la fenêtre enfant désactive sa vue). En mode onglets (défaut) ça devrait aller. Sinon, mémoriser le dernier document actif.
    Si aucun document actif n'est trouvé, `get_editor_context` le dit simplement (pas d'erreur) et la boucle continue.
  - Corrigé dans le saut rapide (`qjFind`) : l'option `i` rendait la recherche sensible à la casse (`FRI_ICASE` = sensible). Désormais `/x/` est sensible et `/x/i` insensible, comme dans `doc/quickJump.md`.
  - `tools` accepte `"all"` (chaîne, ou tableau contenant `"all"`) ; absent = tous les outils, `[]` = aucun. (`"all"` sera supprimé avec les autorisations, voir cette section.) Un outil non activé appelé quand même par le modèle est refusé (`AgentSession::HandleToolCalls`), pas exécuté.
  - [x] Documentation utilisateur : `doc/agents.md` (→ `agents.html` via `make doc`, inclus dans le zip par `z.bat`, ainsi que `config/agents.example.json`). **À compléter à chaque nouvel outil ou paramètre de configuration** ; n'y décrire que ce qui est implémenté.
  - [x] Statistiques de tokens (compilé ; à tester dans l'interface) : champ `usage` standard de `chat/completions` (`prompt_tokens`, `completion_tokens`, `prompt_tokens_details.cached_tokens` ; acceptés aussi : `input_tokens`/`output_tokens`, `prompt_cache_hit_tokens` de DeepSeek). Cumul sur toutes les requêtes d'un échange (`TokenUsage`, `AgentSession::GetLastUsage`), ligne « Tokens: … » après la réponse. Rien n'est affiché si le serveur ne renvoie pas `usage` ; la partie cache seulement si le serveur la fournit. Pas affiché en cas d'erreur ou d'annulation. Commande `/tokens` : totaux depuis le début de la conversation (`AgentSession::GetTotalUsage`), y compris les échanges échoués, annulés ou retirés par `/undo` (tokens réellement consommés), remis à zéro par `/clear` ; plus la taille du contexte à la dernière requête (`TokenUsage::lastInput`).
  - [x] `replace_in_files`, `run_command`, `run_lua` (compilés ; à tester dans l'interface). Voir les fiches ci-dessus.
  - [x] Outils exécutés dans un thread séparé (compilé ; à tester) :
    - Un `std::thread` détaché par lot d'appels d'outils d'une réponse (`AgentSession::HandleToolCalls`), plutôt que le worker : le worker est unique et partagé (aperçu de Rechercher/Remplacer, marqueurs), une commande de 2 minutes le bloquerait.
    - `ToolContext` est copié dans le thread (limites par valeur, plus de référence vers la session). Annulation par `std::shared_ptr<std::atomic<bool>> cancelled`, nouveau pour chaque échange ; Shift+Échap le met à vrai : le thread s'arrête après l'outil en cours (une commande en cours est tuée). Les résultats reviennent par `CallAfter`, seulement si `alive` est toujours vrai ; `OnToolCallsDone` poursuit la boucle.
    - `AgentSession::IsBusy()` = requête HTTP en cours ou outils en cours.
    - Accès aux documents et à l'éditeur uniquement sur le thread principal : `IsOpenInEditor`, `GetOpenFiles` (un seul aller-retour pour `search_files` / `replace_in_files`), `ReadTextFile`, `WriteTextFile` passent par `RunEDTSync`. Les outils surtout graphiques (`get_editor_context`, `open_in_editor`, `move_file`, `delete_file`) ont `AgentTool::mainThread` et s'exécutent entièrement via `RunEDTSync`.
    - Confirmations via `RunEDTSync` ; le callback vérifie que la session existe encore (sinon « Arrêter »).
    - Confirmation avec texte long (`ShowConfirmDetailsDialog` dans `AgentDialog.cpp`) : message, zone de texte en lecture seule qui a le focus, Autoriser / Refuser / Arrêter l'agent. Refuser par défaut pour `run_command` et `run_lua`.
  - `search_files` a maintenant un paramètre `ignore_case` (défaut true).
  - Corrigé au passage : `luabinding.hpp` utilisait `std::variant` sans inclure `<variant>`.
- [x] Autorisations : conception validée (section « Autorisations »), implémentation selon le plan en 7 points.
  - [x] 1. `defaults` et fusion (`MergeDefaults` dans `AgentConfig.cpp`, compilé ; à tester). La concaténation des trois listes blanches est déjà en place ; la doc ne la décrira qu'avec les listes elles-mêmes.
  - [x] 2. Nouvelle forme de `tools` (compilé ; à tester).
    - `AgentConfig` : `toolSettings` (map nom → `ToolPermission`), `toolsListClosed`, `otherToolsSetting` (`"*"`). Valeur invalide ou `tools` qui n'est ni tableau ni objet → erreur de chargement de la config. `IsToolEnabled` supprimé.
    - `AgentTool::readOnly` et `AgentTool::requiresExplicitAllow` (`run_command`, `run_lua`), fixés après l'enregistrement des outils intégrés.
    - `AgentTools::GetPermission` calcule la permission effective (jamais `Default`) ; `AgentTools::IsEnabled`. Les permissions sont calculées sur le thread principal dans `HandleToolCalls` et passées à `Execute`, qui copie le contexte et y met `ToolContext::permission`.
    - `ToolContext::Confirm` renvoie directement `Allow` si la permission est `allow` : les handlers n'ont pas changé. À revoir aux étapes 3-4 : un chemin hors racine devra demander même en `allow` (paramètre de `Confirm` qui force la demande).
    - Outil appelé mais `deny` : « The tool X is disabled by the configuration » ; outil inconnu : message inchangé, sans liste des outils.
  - [x] 3. `allowedCommands` (compilé ; édition de liens à refaire, l'exe était ouvert ; à tester dans l'interface).
    - `AgentConfig::allowedCommands` (motifs sans espaces de début et de fin ; élément non chaîne → erreur de config), copié dans `ToolContext`.
    - `IsAllowedCommand` dans `AgentCommand.cpp` : correspondance glob par programmation dynamique sur les octets UTF-8 (`?` = un caractère UTF-8, casse ignorée pour l'ASCII seulement), fin de motif sur la fin de la commande ou un espace/tabulation. Refus si la commande contient `& | < > ^ % ; $`, un accent grave, `\r` ou `\n` (métacaractères de cmd, PowerShell et des shells Unix, puisque `shell` est configurable). Testé hors application (26 cas).
    - `%` bloque aussi des commandes innocentes (`git log --format=%h`) : elles demandent confirmation, c'est voulu.
  - [x] 4. Chemins hors racine (compilé ; à tester dans l'interface).
    - `AgentConfig::readablePaths` / `writablePaths` (chaînes brutes, `ReadStringList` commun avec `allowedCommands`). `ToolContext::SetAllowedPaths` les convertit en `AllowedPath` (absolu, `/`, sans `/` final, `isPattern` si `* ? [ {`) ; relatif = depuis la racine (`MakeAbsolutePath`, partagé avec `ResolvePath`). Motifs comparés par `MatchGlob` (`GlobToRegEx`, insensible à la casse), sinon préfixe de répertoire (`IsUnder`).
    - `ResolvePath(input, abs, error, PathAccess)` : `RootOnly` (`get_editor_context` : jamais hors racine, sans demander), `Read` (couvert par l'une des deux listes, sinon demande immédiate via `ToolContext::Ask`, qui ignore la permission), `Write` (couvert par `writablePaths`, sinon `outsideWorkspace = true` : `Confirm` demande toujours, Refuser par défaut, avec l'avertissement `AgentOutsideWorkspace`). `cwd` de `run_command` = `Write` ; hors racine non couvert, même une commande de la liste blanche demande.
    - État par appel dans le contexte copié par `Execute` (membres `mutable`) : `outsideWorkspace`, `stopped` (« Arrêter » dans une demande de lecture → `ToolResult::Stop` après le handler), `approvedReads` (lectures acceptées pendant l'appel ; les autorisations de session de l'étape 5 viendront ici).
    - `GetRelativePath` renvoyait déjà le chemin absolu avec `/` hors racine : rien à changer pour les sorties.
    - Prompt système : liste des chemins autorisés (résolus en absolu) quand il y en a.
    - Limites connues : seul le répertoire de base de `list_files` / `search_files` / `replace_in_files` est contrôlé, pas chaque fichier trouvé (un motif `C:/x/*` autorise donc à lister `C:/x/sub` en entier) ; `edit_file` / `replace_in_files` lisent le fichier hors racine avant la confirmation (rien n'est renvoyé au modèle sans accord, sauf « aucune correspondance »).
    - Traductions ajoutées dans `lang/main_fr.properties` : `AgentConfirmReadOutside`, `AgentOutsideWorkspace`.
  - [x] 5. Dialogue à 5 boutons et autorisations de session (compilé ; à tester dans l'interface). « Toujours autoriser » fait pour l'instant la même chose que « pour la session » : l'écriture dans `agents.json` est l'étape 6.
    - `ConfirmRequest` (message, détails, Refuser par défaut, `GrantKind` None / Tool / Command / ReadPath / WritePath, `grantValue` modifiable) remplace les trois paramètres du callback de confirmation. `ToolConfirmation` a deux valeurs de plus, `AllowSession` et `AllowAlways`, que seul le callback renvoie : `ToolContext::Ask` enregistre l'autorisation (`AddGrant`) et renvoie `Allow` aux outils, qui n'ont pas changé.
    - `SessionGrants` (mutex, outils, motifs de commandes, chemins en lecture / écriture) : `shared_ptr` dans `AgentSession`, copié dans le contexte, gardé par `/clear`. Consulté par `Confirm` (outil autorisé, via `ToolContext::toolName` fixé dans `Execute`), `IsCommandAllowed` (motifs de la config + session) et `IsAllowedOutside`.
    - `Confirm(message, denyByDefault, details, grant = Tool, grantValue)` : `run_command` → `Command` avec `ProposeCommandPattern` (programme + sous-commande si le 2e mot est un mot simple) ; `run_lua` et `delete_file` → `None` (une fois seulement). Hors racine en écriture : `WritePath` sur le répertoire du premier chemin hors racine (`outsidePath`), sauf `None` qui reste `None`. Lecture hors racine : `ReadPath` sur le répertoire du fichier.
    - `ShowConfirmDialog` (`AgentDialog.cpp`) remplace `wxMessageDialog` et `ShowConfirmDetailsDialog` : message (`wxStaticText` coupé à 600 DIP), détails éventuels (focus), champ modifiable pour une commande ou un chemin, boutons Autoriser / pour la session / Toujours (absents pour `None`) / Refuser / Arrêter. Champ vide + session/toujours → bip. Pour un outil, une phrase précise que l'autorisation vaut pour toutes ses utilisations.
    - Traductions : `AgentAllowSession`, `AgentAllowAlways`, `AgentGrantTool`, `AgentGrantCommand`, `AgentGrantPath`.
  - [x] 6. « Toujours autoriser » écrit dans `agents.json` (compilé ; transformations JSON testées hors application ; à tester dans l'interface).
    - `AgentConfig::UpdateEntry(nom, updater, error)` : relit le fichier trouvé par `FindAppFile` en `ordered_json` (commentaires acceptés, perdus à l'écriture), retrouve l'entrée par son nom exact, applique l'updater (qui reçoit aussi `defaults`), écrit avec `dump(0)` (sans indentation, comme les fichiers écrits à la main), garde les CRLF s'il y en avait, passe par un `.tmp` puis renomme, et copie l'ancien fichier en `.bak`.
    - `SavePermanentGrant` (`AgentSession.cpp`) est appelé dans l'enveloppe du callback de confirmation (thread principal) quand la réponse est `AllowAlways` ; l'autorisation de session est enregistrée en plus par `ToolContext::Ask`. Erreur → `wxMessageBox` (`AgentConfigSaveError`), l'autorisation reste valable pour la session.
    - Outil : `tools` de l'agent mis à `"outil": "allow"` ; tableau converti en objet de `default` ; sans `tools` dans l'agent : copie convertie du tableau de `defaults`, ou `{outil: allow}` seul si `defaults.tools` est un objet (fusion récursive), sinon `{"*": "default", outil: "allow"}`. Commandes et chemins : ajoutés à la liste de l'agent sans doublon, tels que saisis dans le dialogue.
    - Non fait : la config en mémoire des autres agents ouverts n'est pas mise à jour (il faut les rouvrir).
- [x] Autorisations : les 7 points du plan sont faits (le 7, doc et exemple, au fil des étapes). Reste à tester l'ensemble dans l'interface.
- [x] Conversations enregistrées, plusieurs conversations par racine, `/title` (2026-11-21 ; à tester dans l'interface). Voir la section « Sauvegarde des conversations ».
  - Nouveaux fichiers `src/agent/AgentConversation.*`. `AgentSession` : `GetMessages`, `Restore`, `GetSystemPrompt` (`BuildSystemPrompt` extrait de `BuildRequestBody`), `TokenUsage::ToJson` / `FromJson`.
  - `IDM_AGENT_SAVE_AS` (Ctrl+Shift+S), `IDM_AGENT_OPEN` (Ctrl+O), `IDM_OPEN_AGENT_CONVERSATION` (Shift+F11, menu Outils).
  - Échap seul ne fait plus rien (`SetEscapeId(wxID_NONE)` + `OnCharHook`) ; Shift+Échap annule toujours. `wxMINIMIZE_BOX` ajouté ; `ShowAgent` restaure une fenêtre réduite (confirmations).
  - `/title texte` (sans texte : titre par défaut), enregistré dans le fichier et proposé comme nom de fichier par Ctrl+Shift+S.
- [x] Raisonnement, `/effort`, variables de configuration (2026-11-21 ; compilé, à tester dans l'interface).
  - Messages de l'assistant gardés tels que renvoyés par le serveur (`MakeAssistantMessage`) : tous les champs en plus (`reasoning`, `reasoning_details`, `reasoning_content`, signatures...) sont renvoyés sans perte dans les requêtes suivantes et enregistrés dans le `.chat.json`. Seuls les champs `null` sont retirés, `role` forcé à `assistant`, `content` toujours une chaîne (vide si absent / null). Le texte du raisonnement n'est pas affiché.
  - Risque connu : un serveur strict pourrait refuser un champ inconnu dans l'historique (ex. DeepSeek et `reasoning_content` selon les versions de son API). Si ça arrive : liste de champs à retirer dans la config (pas fait).
  - `effort` (config, valeur initiale) et `/effort [niveau|default]` ; niveaux fixes `AGENT_EFFORT_LEVELS` (none, minimal, low, medium, high, xhigh). Envoyé seulement via `${effort}` dans les valeurs de `extraBody` (`SubstituteEffort`, sur une copie à chaque requête) ; sans niveau, une valeur égale à `${effort}` est retirée avec sa clé. Enregistré dans la conversation (clé `effort`).
  - `${env:NOM}` et `${file:chemin}` (relatif au dossier de `agents.json`) remplacés au chargement dans toutes les valeurs chaînes, après fusion des `defaults` (`AgentConfig::ExpandVariables`). Remplacement sur le JSON déjà analysé, donc pas d'injection possible, et en une seule passe (le contenu substitué n'est pas réinterprété). Fichier : BOM UTF-8 et fins de ligne finales retirés. Variable non définie / fichier illisible : erreur de chargement. Les autres `${...}` sont laissés pour plus tard. Pas de syntaxe d'échappement.
  - `UpdateEntry` (Toujours autoriser) relit le fichier brut : les `${...}` y sont conservés.
  - `shell` : `{command}` devient `${command}` (ancienne syntaxe plus reconnue ; `agents.json` et l'exemple mis à jour).
- [x] Prochaines étapes 1 à 3 (2026-12-11 ; compilé, à tester dans l'interface). Doc dans `doc/agents.md` (sections « System prompt and context files », « Tools defined by scripts », « Web search »), exemple mis à jour.
  - 1. `AgentConfig::ExpandConversationVariables` (`${date}`, `${date:format}`, `${lang}`, `${os}` = `wxGetOsDescription()`, `${root}`) ; même analyseur que `${env:}` / `${file:}` (`SubstituteVariables` avec un résolveur). Appliqué à `headers` et `extraBody` dans le constructeur d'`AgentSession` (copie de la config), et à `systemPrompt` quand il est calculé.
    - `contextFiles` (concaténé avec `defaults`), lu par `ReadWorkspaceTextFile` (contenu de l'éditeur si ouvert, sinon disque ; absent ou binaire = ignoré), coupé à `limits.contextFileMaxChars` (20000 octets), ajouté après la phrase des outils sous `Contents of <nom>:`.
    - Prompt système figé : `AgentSession::GetSystemPrompt()` le calcule au premier appel (premier envoi) puis le garde ; `Clear` l'oublie ; `Restore(messages, usage, systemPrompt)` reprend celui du fichier s'il y en a un (y compris les anciens fichiers, où il était « à titre d'information »), sinon il sera recalculé.
  - 2. `app:addAgentTool{name, description, parameters, readOnly, confirm, handler}` et `app:removeAgentTool(name)` (`AgentLua.cpp`, liés dans `src/lua/app/App.cpp`). Décisions :
    - Nom d'un outil intégré refusé (erreur Lua) ; même nom qu'un outil de script = remplacement (permet de recharger un script). `removeAgentTool` ne retire que les outils de scripts.
    - `parameters` simplifié (`{nom = {type=..., description=..., required=true}}`, ou une chaîne = le type, `string` par défaut) ou schéma JSON complet (`type = "object"`). Tables vides converties en objets, sauf `required` / `enum`.
    - Confirmation automatique avant l'appel (nom de l'outil + arguments JSON en détails) si `confirm` (défaut : `not readOnly`), via `ToolContext::Confirm` (donc permission `allow` et autorisations de session respectées). `confirm = false` : le handler demande lui-même avec `ctx.confirm`.
    - `ctx` : `root`, `toolName`, `resolvePath(path, "read"|"write")` (écriture hors racine non couverte → confirmation immédiate, clé `AgentConfirmToolWrite`), `relativePath`, `confirm(message, details)`, `isCancelled()`. Fonctions liées à une boîte vidée au retour du handler (un `ctx` gardé par le script ne pointe jamais sur un contexte détruit). Le verrou Lua est relâché pendant les confirmations (`LuaUnlocker`).
    - Résultat : chaîne / nombre / booléen, table → JSON, `nil, message` ou `error()` → `Error: ...`. Pas de métaméthode appelée hors appel protégé (pas de `luaL_tolstring`).
    - Handlers rangés dans une table du registre Lua par identifiant unique (`ngpad.agentToolHandlers`), jamais réutilisé : un outil remplacé ou retiré pendant son exécution ne peut pas appeler une autre fonction, et rien à libérer à la fermeture de l'état Lua.
    - Registre d'outils rendu sûr entre threads : `AgentToolPtr` (`shared_ptr<const AgentTool>`) sous mutex ; `GetAll` renvoie une copie ; `HandleToolCalls` résout les outils sur le thread principal et les passe au thread (`Execute(const AgentTool&, ...)`).
    - Toujours pas de protection contre les boucles infinies (comme `run_lua`). Pas d'option `requiresExplicitAllow` pour les outils de scripts (`"*": "allow"` les autorise).
  - 3. Doc seulement (recherche côté fournisseur par `extraBody`, outil `fetch_url` en script, risque d'exfiltration → `ask`).
