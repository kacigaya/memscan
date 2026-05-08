# memscan - Fouille mémoire en C

Depot GitHub: <https://github.com/kacigaya/memscan>

## Objectif

`memscan` est une application en C pour la fouille mémoire et l'analyse forensic simple. Le programme lit une image binaire, charge une liste de mots-clés, recherche chaque mot-clé octet par octet, puis affiche les offsets et le contexte autour de chaque occurrence.

Le projet répond aux objectifs du sujet:

- lecture de fichiers binaires avec `fopen`, `fread`, `fseek`, `ftell` et `fclose`;
- stockage dynamique des mots-clés avec une liste chaînée;
- stockage dynamique des résultats avec une liste chaînée;
- utilisation de pointeurs, d'arithmétique de pointeurs, de `memcmp` et de `memcpy`;
- gestion mémoire complète avec libération des listes et des buffers;
- compilation stricte et tests automatisés.

## Fichiers importants

- `memscan.c`: code source principal de l'application.
- `Makefile`: commandes de compilation, exécution, tests et nettoyage.
- `wordlist.txt`: liste de mots-clés fournie.
- `usb.img`: image binaire de test de 1 MiB.
- `disk.img`: image ext2 de test.
- `exercise.pdf`: énoncé pratique.

Le fichier `c.c` est conservé comme brouillon initial, mais l'application finale est `memscan.c`.

## Compilation

Compiler l'application:

```sh
make
```

La compilation utilise:

```sh
gcc -std=c17 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wstrict-prototypes \
    -Wnull-dereference -Wdouble-promotion -Wformat=2 -Wcast-align -Werror -O2 -g
```

Compiler avec AddressSanitizer et UndefinedBehaviorSanitizer:

```sh
make asan
```

## Utilisation

Syntaxe:

```sh
./memscan <image> <wordlist> [--context N] [--hex]
```

Exemple avec l'image USB:

```sh
./memscan usb.img wordlist.txt --context 16 --hex
```

Exemple avec l'image disque:

```sh
./memscan disk.img wordlist.txt --context 16 --hex
```

Options:

- `--context N`: nombre d'octets affichés avant et après chaque match. Valeur par défaut: `16`.
- `--hex`: affiche aussi le contexte en hexadécimal.

### Mode interactif (TUI)

Lancer `./memscan` sans aucun argument déclenche un mode interactif texte qui pose chaque option à l'écran. Appuyer sur `Entrée` sans rien saisir conserve la valeur par défaut affichée entre crochets.

```text
$ ./memscan
memscan — interactive mode
Image path [usb.img]:
Wordlist path [wordlist.txt]:
Context length [16]:
Hex output? (y/N):
[*] Scanning 'usb.img' with 'wordlist.txt' (context=16, hex=no)...
```

Champs demandés:

- `Image path`: chemin vers l'image binaire (défaut `usb.img`).
- `Wordlist path`: chemin vers la liste de mots-clés (défaut `wordlist.txt`).
- `Context length`: nombre d'octets de contexte avant/après (défaut `16`, max `4096`).
- `Hex output?`: `y` ou `Y` pour activer l'affichage hexadécimal, sinon désactivé.

Une saisie de `Context length` invalide ou un chemin trop long provoque une erreur explicite et l'arrêt du programme.

## Fonctionnement

1. `KeywordLoad` ouvre `wordlist.txt`, ignore les lignes vides et les commentaires, puis insère chaque mot-clé dans une liste chaînée.
2. `OpenImage` ouvre l'image en mode binaire, mesure sa taille et replace le curseur au début.
3. `ScanImage` lit l'image par blocs de 1 MiB.
4. Pour chaque position du buffer, le programme parcourt la liste des mots-clés.
5. `memcmp` compare les octets du buffer avec le mot-clé courant.
6. Si un match est trouvé, `MatchPush` copie le contexte avant/après dans un noeud de résultat.
7. `MatchPrintReport` affiche le rapport.
8. `KeywordFree` et `MatchFree` libèrent toute la mémoire allouée.

Les offsets affichés sont absolus dans le fichier. Ils sont calculés avec:

```c
Offset = FilePos + (Ptr - Buf);
```

`Ptr - Buf` donne la position locale dans le bloc en cours, et `FilePos` donne l'offset du début du bloc dans l'image.

## Tests

Lancer les tests automatisés:

```sh
make test
```

La cible `test` vérifie:

- compilation stricte de `memscan`;
- exécution ASan/UBSan sur `usb.img`;
- `24` matches dans `usb.img`;
- présence des offsets principaux attendus:
  - `admin` à `0x00000200`;
  - `password` à `0x00015748`;
  - `secret` à `0x0002AC90`;
  - `token` à `0x000401D8`;
  - `passwd` à `0x000801B0`;
  - `login` à `0x000956F8`;
- `1` match dans `disk.img`;
- `password` à `0x00100400` dans `disk.img`.

Si Valgrind est installé:

```sh
make valgrind
```

Sur cette machine, Valgrind n'était pas disponible au moment du rendu. Les tests ASan/UBSan ont été exécutés.

## Nettoyage

```sh
make clean
```

Supprime les binaires et fichiers temporaires de test.

## Sécurité mémoire

Le code évite les fonctions interdites comme `strcpy`, `strcat`, `sprintf`, `scanf("%s")` et `atoi`. Les allocations sont vérifiées, les tailles de buffers sont bornées et les listes chaînées sont libérées à la fin du programme.

Chaque `MatchNode` possède ses propres copies de `ContextBefore` et `ContextAfter`, car le buffer de lecture est réutilisé à chaque chunk. Stocker seulement un pointeur vers ce buffer rendrait les résultats invalides après la prochaine lecture.

## Création du git bundle

Après commit:

```sh
git bundle create memscan_project.bundle --all
```

Pour vérifier le bundle:

```sh
git bundle verify memscan_project.bundle
```

Pour l'extraire ailleurs:

```sh
git clone memscan_project.bundle memscan_project
```
