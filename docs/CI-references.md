# Environnements de référence de Converse

## Utilisation

Le workflow CI reste le seul contrôle automatique des pushs ordinaires sur main et des pull requests. Il ne consulte aucune référence. DSP conserve son fonctionnement indépendant de JUCE. Chaque nuit, DSP et Portability passent sur main, Portability sur les trois plateformes. La nuit ne publie aucune référence : si l’une manque, par exemple après une mise à jour des images GitHub, Portability échoue et indique laquelle ; lancer Environment.

1. Après publication des fichiers de workflow, choisir **Actions → Environment → Run workflow** sur `main`. Sélectionner la plateforme ou `all` pour initialiser les trois. Cette opération est manuelle. Elle nécessite les droits d’écriture GitHub Releases et Packages, ainsi que l’autorisation de créer les tags `ref-*`.
2. Choisir **Actions → Portability** pour tester les produits. Sur un tag `v*`, les trois plateformes sont sélectionnées. Avant de créer ce tag, préparer les références du même code sur main.
3. Si une référence manque, Portability indique son identifiant et s’arrête. Lancer Environment sur la plateforme concernée, puis reprendre la validation. Une exécution d’Environment réutilise les références déjà présentes.

Les runners sont gérés par GitHub et restent éphémères. Les références sont indépendantes du Mac de développement. Un nouvel environnement n’est pas créé lors d’un simple checkout.

## Contenu et invalidation

| Référence | Stockage et identité |
| --- | --- |
| Linux x86_64 | Dockerfile basé sur Ubuntu 26.04 épinglé par digest. L’image est publiée dans GHCR et son adresse par digest enregistrée dans une archive GitHub Releases. Le Dockerfile détermine sa clé. Modifier la recette pour actualiser les paquets. |
| Windows x64 et macOS arm64 | Archives de Ninja et ccache par système et architecture. La recette fixe les versions et les SHA-256 des fichiers officiels. Les compilateurs et SDK restent fournis par les images GitHub. |
| juceaide | Révision du sous-module JUCE, configuration CMake et identité de la plateforme. Sous Windows, Visual Studio 18, versions de MSVC et du SDK. Sous macOS, version et build Xcode et version du SDK. Sous Linux, digest de l’image. |
| Hôte CLAP | Identité de juceaide, règles CMake communes, révision des extensions CLAP et source du test CLAP. |
| Hôte VST3 | Identité de juceaide, règles CMake communes, source de SessionHost et table de paramètres utilisée par l’hôte. |

Les deux hôtes ont des clés distinctes. Si un hôte acquiert une nouvelle dépendance, ajouter ses sources à `HOSTS` dans `.github/environment/reference.py` et compléter `test_reference.py`. Un changement de configuration partagé peut invalider plusieurs références. La mise à jour des images natives par GitHub peut demander une nouvelle préparation même si le code produit reste inchangé.

Chaque clé donne un tag de préversion distinct. Le script ne remplace jamais une archive publiée. Portability vérifie le SHA-256 fourni par GitHub et la liste exacte des fichiers avant extraction. Les contrôles protègent l’intégrité du transfert et reposent sur la confiance accordée aux personnes qui publient les références. Conserver les préversions et les images nécessaires aux versions encore testées. Ne pas supprimer un digest GHCR en laissant sa référence active.

## Limites et diagnostic

La configuration CMake et la construction du produit restent nécessaires dans Portability. Le cache ccache accélère les unités de compilation compatibles. Ni les répertoires CMake ni les plugins finis ne sont persistés par ce changement. Les sources sont récupérées avec leurs sous-modules. Les hôtes de test et juceaide sont importés sans recompilation. Le test VST3 utilise le binaire du job, le test CLAP vérifie notamment les bus et le rappel de session. Sur macOS, la signature AU, les tests du processeur et de l’éditeur restent actifs.

Un échec de droits, une archive corrompue ou un fichier inattendu doivent être examinés avant toute republication. Vérifier les permissions du dépôt et du paquet GHCR, puis les empreintes des assets. Une archive de remplacement nécessite une nouvelle clé. Pour une évolution du format, changer la version de la recette ou des entrées de son empreinte.

Contrôles locaux sans accès GitHub depuis la racine du dépôt :

```sh
python3 -B .github/environment/native/test_prepare.py
python3 -B .github/environment/test_reference.py
cmake -S . -B build/hosts -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/hosts --target converse_reference_hosts
cmake -S . -B build/consumer -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCONVERSE_PORTABILITY_TESTS=ON \
  -DCONVERSE_JUCEAIDE="$(cat build/hosts/juceaide-path.txt)" \
  -DCONVERSE_HOST_DIR="$PWD/build/hosts/tests"
cmake --build build/consumer --target converse_portability
ctest --test-dir build/consumer -L '^portability$' --no-tests=error --output-on-failure
```

Sous Linux, exécuter la dernière commande dans un affichage existant ou avec `xvfb-run -a`. Le développement local sans ces options conserve la compilation standard.
