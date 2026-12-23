# Ocarina of Time 3D Online sur 3DS

Paquet de test pour une console équipée de Luma3DS, avec le jeu européen
`0004000000033600`, révision interne `0000` (version 1.0). Le manifeste
contient le SHA-256 de l'exécutable d'origine. Le numéro de titre seul ne
distingue pas les révisions du jeu.

1. Éteins la console. Rallume-la en maintenant **SELECT**, active **Enable game
   patching**, puis enregistre avec **START**.
2. Copie le dossier `luma` de ce paquet à la racine de la carte SD. Les deux
   fichiers doivent se retrouver dans `/luma/titles/0004000000033600/`.
   Sauvegarde les fichiers de patch déjà présents dans ce dossier avant de les
   remplacer. S'il contient un autre patch exécutable, retire-le pour ce test.
3. Lance le `Server.exe` de ModRelay sur ton PC, puis démarre le jeu sur la
   console. Dans l'écran des trois sauvegardes, sélectionne **Connexion** et
   saisis l'adresse IPv4 locale du PC suivie du port TCP, par exemple
   `192.168.1.83:8000`. Choisis le salon 1 côté Hub si tu joues avec un client PC.
4. Quand le bouton affiche **Déconnexion**, charge ta sauvegarde. Les joueurs
   apparaissent lorsqu'ils sont dans la même zone.

Pour retirer le mod, retire ses deux fichiers du dossier du titre, puis
restaure les fichiers sauvegardés si tu en avais.

[Documentation Luma3DS](https://github.com/LumaTeam/Luma3DS/wiki/Optional-features)
