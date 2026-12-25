# Mid Recover

Plugin M/S 3 bandes pour restaurer du mid sur des sources trop larges et sécuriser la compatibilité mono.
Width (jusqu'à 200 %, pour rétrécir ou élargir) / Recover (jusqu'à 200 %) / Phantom center par bande, Mono Guard, Gain match, modes Zero latency
(transparent au bit près au neutre) et Linear phase (FIR + phantom center, latence déclarée au DAW), Tips.

## Télécharger

Dernière version vérifiée (liens fixes) : [MidRecover Windows](https://github.com/V1ancy/mid-recover/releases/latest/download/MidRecover-Windows.zip), [MidRecover Mac](https://github.com/V1ancy/mid-recover/releases/latest/download/MidRecover-Mac.zip), [manuel](https://github.com/V1ancy/mid-recover/releases/latest/download/MidRecover_Manuel.pdf).

## Compiler
Pousser ce dossier dans un dépôt GitHub : l'onglet Actions compile Windows (VST3) et macOS (VST3 + AU,
universel) et met les fichiers en téléchargement (Artifacts).

En local : `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release`

## Installer
Windows : copier `Mid Recover.vst3` dans `C:\Program Files\Common Files\VST3`.
macOS : copier le `.vst3` dans `~/Library/Audio/Plug-Ins/VST3` (et le `.component` dans `Components`),
puis, le plugin n'étant pas signé : `xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Mid\ Recover.vst3`

## Validation
Chaque build passe pluginval (niveau 10) sur Windows et macOS, et auval pour la version AU. La version macOS est signée ad hoc.

## Tests du moteur
`c++ -O2 -std=c++17 -ISource tests/engine_test.cpp -o engine_test && ./engine_test`

Manuel : `docs/MidRecover_Manuel.pdf` (aussi inclus dans les artifacts de chaque build).

La version JSFX d'origine est dans `jsfx/` (ancienne version, plus maintenue).

## Police
L'interface utilise Outfit (The Outfit Project Authors), sous licence SIL Open Font License 1.1 : voir `Resources/fonts/OFL.txt`.
