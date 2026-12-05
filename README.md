# EnergyStorage — bibliothèque Arduino (v0.1.0)

Bibliothèque de **stockage énergétique local** pour un compteur intelligent **ATmega328P + PZEM-004T V1.0 + RTC DS3231 + EEPROM 24C08**.

Cette bibliothèque est **séparée** de `PZEM004T_V1` : celle-ci continue de mesurer l'électricité, tandis que `EnergyStorage` ne reçoit et ne sauvegarde **que l'énergie cumulée en Wh**, la date, l'heure et les informations techniques de reprise. **Tension, courant, puissance, fréquence, facteur de puissance et alarme ne sont jamais archivés.**

## Fonctions de la version 0.1.0

- Historique circulaire des **7 derniers jours clôturés** : un relevé par journée, remplacé après rotation.
- Points de reprise persistants toutes les **15 minutes**, répartis sur **24 emplacements** (wear leveling simple).
- Calcul de la consommation **du jour** et **du mois** à partir du compteur d'énergie cumulé du PZEM.
- Relecture automatique du dernier point de reprise valide après redémarrage.
- CRC16 sur les enregistrements et relecture après écriture (détection de coupures pendant l'écriture).
- Détection de retour arrière de date/heure et de remise à zéro du compteur PZEM.
- Jours partiels signalés (`ES_DAY_PARTIAL`) ; aucune consommation inconnue n'est attribuée artificiellement à un autre jour.
- **Pas de client réseau** : le code Cloud reste dans le firmware de communication.

## Matériel et câblage

| Signal | Arduino Uno / ATmega328P |
|---|---|
| 24C08 SDA | A4 (SDA) |
| 24C08 SCL | A5 (SCL) |
| 24C08 VCC / GND | 5V / GND, si conforme à la référence du composant |
| 24C08 A2 | GND (`a2High=false`) |
| 24C08 WP | GND pour autoriser les écritures |
| DS3231 SDA / SCL | A4 / A5, même bus I²C |
| PZEM TX / RX / GND | D10 / D11 / GND selon le montage existant validé |

Vérifier le câblage des autres broches suivant la **fiche technique de la référence exacte** (plusieurs fabricants existent), ainsi que les résistances de tirage I²C. **Ne pas connecter directement un bus I²C à 5 V sur un ESP32 à 3,3 V** ; utiliser un convertisseur de niveau lorsque nécessaire.

Le code utilise la famille AT24C08/24LC08 avec mémoire de **1024 octets**, pages d'écriture de **16 octets** et adressage I²C par **4 blocs de 256 octets** (`0x50` à `0x53` quand A2 = 0). Ce n'est **pas** le protocole d'adressage à deux octets des 24C256/512.

## Carte mémoire EEPROM (1024 octets)

| Adresses | Allocation | Volume |
|---|---|---:|
| 0–63 | Réservé | 64 octets |
| 64–287 | 7 enregistrements journaliers × 32 octets | 224 octets |
| 288–863 | 24 points de reprise × 24 octets | 576 octets |
| 864–1023 | Réservé | 160 octets |
| **Total** | | **1024 octets** |

Les emplacements journaliers sont identifiés par le nombre de jours écoulés depuis le 01/01/2000 et sont réutilisés modulo 7. **Sept jours clôturés** peuvent être conservés, tandis que le jour courant reste dans l'état de reprise.

Les points de reprise circulent sur 24 emplacements. À 96 sauvegardes/jour, chaque emplacement reçoit en moyenne 4 écritures par jour (soit ~7 300 sur cinq ans), hors redémarrages et transitions. L'endurance reste à vérifier pour **la référence précise** et la température d'utilisation.

## Installation

Dans Arduino IDE : **Croquis > Inclure une bibliothèque > Ajouter la bibliothèque .ZIP…**, choisir `EnergyStorage_v0.1.0.zip`.

Pour exécuter `MonitoringAvecPZEM`, installer également :

- La bibliothèque existante **PZEM004T_V1 v0.1.0** ;
- **RTClib (Adafruit)**, via le gestionnaire de bibliothèques ;
- La bibliothèque **Wire**, fournie par Arduino.

L'horloge DS3231 doit être réglée avec une date et une heure correctes et conserver l'heure lors des coupures. L'exemple bloque les sauvegardes si `rtc.lostPower()` indique une horloge potentiellement non fiable. L'API `EnergyStorage` reste indépendante de RTClib : le programme lui transmet simplement date, heure et énergie.

## Utilisation minimale

```cpp
#include <Wire.h>
#include <EnergyStorage.h>

EnergyStorage energy;  // 24C08 avec A2=GND

void setup() {
  Serial.begin(115200);
  if (energy.begin() != ES_OK) {
    Serial.println("Erreur EEPROM");
  }
}

void loop() {
  // Exemple : valeurs qui doivent provenir du PZEM et du DS3231 réels.
  // energy.update(2026, 11, 14, 10, 30, totalWh);
  // Serial.println(energy.todayWh());
}
```

Pour une intégration complète avec le module PZEM réel, voir `examples/MonitoringAvecPZEM/MonitoringAvecPZEM.ino`.

### Interface utile

| Méthode | Utilité |
|---|---|
| `begin()` | Lecture de la mémoire et récupération du dernier point valide |
| `update(année, mois, jour, heure, minute, totalWh)` | Acquisition énergétique et sauvegarde périodique |
| `todayWh()` | Énergie consommée pendant la période suivie du jour |
| `monthWh()` | Énergie consommée depuis le début de la période mensuelle suivie |
| `totalWh()` | Dernier compteur cumulé lu |
| `todayPartial()` | Vrai si le début de journée ou la continuité sont incomplets |
| `getHistory(records, 7)` | Jours clôturés de la fenêtre de 7 jours, du plus ancien au plus récent |
| `decodeDayKey(key, y, m, d)` | Convertit un index de jour en date civile |

Les appels à `update` doivent se faire avec une date fiable et des valeurs issues d'une **lecture PZEM réussie**. La bibliothèque suppose que l'énergie cumulée PZEM est monotone et conservée pendant les coupures. Elle renvoie `ES_COUNTER_RESET` si cette hypothèse est violée et **n'invente pas** de consommation.

## Synchronisation Cloud prévue (à réaliser dans le firmware ESP32)

- Afficher en direct toutes les grandeurs mesurées par le PZEM (ex. toutes les 1–5 secondes), **sans les conserver dans l'historique**.
- Envoyer l'énergie cumulée en temps réel et, en différé ou après retour de connexion, les 7 enregistrements journaliers de `getHistory()`.
- Côté serveur, utiliser la **clé unique `(device_id, date)`** pour accepter plusieurs envois du même jour sans duplication (`UPSERT`). Préserver le statut de qualité du jour (`COMPLETE` / `PARTIAL`).
- Calculer et archiver les consommations **mensuelles** dans le Cloud à partir des journées disponibles. En cas de journées manquantes, signaler un mois incomplet.
- Le firmware peut renvoyer les sept relevés à chaque reconnexion : l'EEPROM ne stocke **aucun accusé de réception**, ce qui évite de les perdre si l'acquittement arrive juste au moment d'une coupure.

Exemple de message **illustratif**, non émis par cette bibliothèque :

```json
{
  "device_id": "compteur-001",
  "date": "2026-11-13",
  "energy_wh": 4500,
  "quality": "COMPLETE"
}
```

## Limites importantes

1. **Après sept jours hors connexion**, les relevés les plus anciens sont remplacés même s'ils n'ont pas atteint le Cloud. Cela correspond à la limite demandée : un réseau indisponible plus d'une semaine peut donc provoquer une perte irréversible d'historique quotidien.
2. Si l'ATmega328P ne fonctionne pas pendant qu'une consommation continue, le PZEM peut connaître l'énergie cumulée au retour, mais **ne permet pas de répartir rétroactivement cette énergie sur chaque jour**. Le relevé est alors partiel et des journées peuvent manquer.
3. Les démarrages en cours de journée ou de mois donnent des totaux **partiels** jusqu'au prochain début de période. Un RTC mal réglé ne doit pas être accepté.
4. Une erreur CRC peut rendre un dernier enregistrement indisponible ; la rotation évite qu'une écriture incomplète détruise systématiquement la sauvegarde précédente, mais **l'électronique et l'alimentation doivent être correctement conçues**.
5. Si le PZEM est remis à zéro ou remplacé, la continuité énergétique n'est plus automatique : intervention de maintenance et procédure de réassociation sont nécessaires.
6. `PZEM004T_V1 v0.1.0` expose l'énergie via un `float` ; la précision au Wh près diminue lorsque le cumul augmente. Cette première bibliothèque de stockage ne corrige pas la précision de la source.
7. Le système Cloud (Wi-Fi, API, serveur, tableau de bord) et la validation sur matériel restent à réaliser. L'exemple fourni ne fait **aucun appel réseau**.

## Vérifications de développement

Code C++11 validé par `g++` avec **simulation du bus I²C et de l'EEPROM** : conservation des données au redémarrage, fenêtre glissante de 7 jours, changement de mois, horloge en retard, remise à zéro du compteur, puce absente et écriture corrompue.

**Non encore testé** : compilation AVR effective dans Arduino IDE et essais sur 24C08 physique. Aucune évolution de `PZEM004T_V1` n'a été réalisée.

## Sécurité

Le PZEM-004T mesure des circuits raccordés au secteur. Toute intervention sur la partie 230 V doit être faite hors tension par une personne qualifiée, dans un boîtier adapté avec isolation électrique appropriée.

## Licence

MIT — Copyright (c) 2026 sandjongalex.

## Nouvel exemple : compteur avec afficheur LCD I2C 20×4

Ouvrir `examples/CompteurLCD20x4/CompteurLCD20x4.ino` depuis Arduino IDE (ou **Fichier > Exemples > EnergyStorage > CompteurLCD20x4** si la bibliotheque est installee).

### Bibliotheques a installer

- [PZEM004T_V1](https://github.com/sandjongalex/PZEM-004T-V1.0) — mesures electriques ;
- **EnergyStorage** — cette bibliotheque, pour EEPROM 24C08 ;
- **RTClib** d'Adafruit — lecture de la date et de l'heure DS3231 ;
- **LiquidCrystal_I2C** — utiliser l'interface `#include <LiquidCrystal_I2C.h>` avec `lcd.init()` et `lcd.backlight()` pour le LCD 20×4 ;
- **Wire** et **SoftwareSerial** — incluses avec Arduino Uno/AVR.

### Connexions (Arduino Uno / ATmega328P)

| Module | Raccordement Arduino |
|---|---|
| PZEM TX | D10 (RX logiciel) |
| PZEM RX | D11 (TX logiciel) |
| PZEM GND | GND commun, **uniquement si l'interface du module le permet** |
| DS3231 SDA | A4 |
| DS3231 SCL | A5 |
| EEPROM 24C08 SDA | A4 (bus partage) |
| EEPROM 24C08 SCL | A5 (bus partage) |
| EEPROM WP | GND (ecriture autorisee) |
| EEPROM A2 | GND (`EnergyStorage(Wire, false)`) |
| LCD I2C SDA | A4 (bus partage) |
| LCD I2C SCL | A5 (bus partage) |

L'exemple configure `LiquidCrystal_I2C lcd(0x27, 20, 4)` : **0x27 est une adresse par defaut, pas une adresse garantie**. Si l'afficheur utilise `0x3F`, modifier `LCD_ADDR` dans le croquis. La bibliotheque `LiquidCrystal_I2C` existe en plusieurs variantes ; cet exemple est concu pour les versions exposees avec `lcd.init()` et `lcd.backlight()`. Si l'IDE affiche une erreur pour `init()`, verifier la variante installee et son API (certaines demandent `begin()`). L'adresse I2C n'est pas detectee automatiquement avec cette bibliotheque.

Verifier VCC, GND, resistance de tirage I2C, pile RTC et brochage des **references exactes** (LCD, EEPROM, RTC et PZEM). Ne pas raccorder directement la partie secteur par un non-professionnel.

### Ce qui apparait sur le LCD

Le LCD bascule automatiquement **toutes les 7 secondes** entre deux pages de 20 colonnes × 4 lignes, actualisees toutes les secondes.

Page 1 : date, heure, **tension**, **courant**, **puissance**, **frequence**, **facteur de puissance**, **alarme**.

```text
05/12/26 09:52:11 P1
U:235.9V I:1.250A
P:294.9W F:50.0Hz
PF:1.00 AL:OFF
```

Page 2 : date, heure, **energie totale**, **energie du jour**, **energie du mois**.

```text
05/12/26 09:52:11 P2
Tot:125.450 kWh
Jour:2.350 kWh
Mois:45.120 kWh
```

Ces valeurs sont fictives, pour illustrer l'affichage. Le code nettoie chaque ligne avant de la mettre a jour.

### Initialisation du RTC DS3231 depuis l'heure de compilation

**Exemple :** \`examples/InitialiserDS3231/InitialiserDS3231.ino\`.

Cet exemple utilise directement **\`__DATE__\` et \`__TIME__\`**, les valeurs de date et d'heure de compilation fournies par l'IDE Arduino. **Aucune saisie manuelle dans le Moniteur serie** n'est necessaire.

1. Verifier l'heure et le **fuseau horaire du PC** (Cameroun : UTC+1).
2. Brancher le DS3231 : SDA=A4, SCL=A5 sur Arduino Uno, et alimentation adaptee au module ; en cas d'anomalies I2C, tester le RTC seul.
3. Installer RTClib d'Adafruit et televerser \`InitialiserDS3231\`.
4. Ouvrir le Moniteur serie a **115200 bauds**. Si l'horloge a perdu l'heure (drapeau OSF), si la date est invalide ou si l'heure RTC est plus ancienne que l'heure de compilation, l'exemple tente un reglage et une verification. Sinon, il conserve l'heure existante.
5. Laisser le programme afficher l'heure chaque seconde. Apres validation, televerser le programme normal du compteur.

**Protection essentielle :** \`__DATE__\` et \`__TIME__\` restent figes a la derniere compilation. Pour eviter de remettre l'horloge en arriere au redemarrage, le programme ne regle pas le RTC si celui-ci presente deja une date valide au moins aussi recente que la compilation. Si le RTC est incorrectement avance, activer \`FORCER_REGLAGE = true\` pendant **un seul televersement**, verifier le resultat, puis retablir \`false\` et reteleverser.

L'heure prise est celle du **moment de compilation**, pas exactement celle de televersement : un retard de quelques secondes peut subsister. L'heure du PC doit etre correcte. La date n'est pas synchronisee automatiquement depuis Internet.

En raison d'erreurs \`FF\` observees avec le module RTC de test, les registres sont lus et ecrits individuellement, avec une pause de 5 ms, avant verification. Ce contournement ne resout pas une eventuelle panne I2C materielle. **Le programme \`CompteurLCD20x4\` utilise encore \`rtc.now()\`** : il faudra fiabiliser sa lecture avant d'archiver l'energie avec ce RTC.

### Date du DS3231

**Regler le RTC au prealable** avec l'exemple de reglage fourni avec RTClib, puis retirer tout `rtc.adjust(...)` utilise uniquement pour le reglage. L'exemple bloque les sauvegardes si la date est invalide ou si `rtc.lostPower()` detecte une perte de fiabilite de l'heure.

### Fonctionnement et limites

Le programme lit le PZEM toutes les secondes. En cas de lecture valide, il appelle `EnergyStorage.update(...)` avec la date DS3231 et l'energie totale en **Wh**. **EnergyStorage ecrit les points de reprise toutes les 15 minutes** et archive jusqu'a sept journees cloturees dans la 24C08.

**Seule l'energie est enregistree** : les autres grandeurs sont seulement affichees sur le LCD/moniteur serie. Aucun transfert Cloud n'est implemente.

Le moniteur serie fonctionne a **115200 bauds** et signale notamment les erreurs du RTC, de l'EEPROM, du PZEM et la journee partielle. La sauvegarde est suspendue si les lectures de date ou d'energie sont invalides.

**Attention :** la consommation d'une journee demarree en cours de journee peut etre partielle. Une interruption traversant minuit ne peut pas etre repartie exactement entre les deux jours avec le seul compteur cumulatif. Ne pas remettre l'energie PZEM a zero pendant le suivi : `EnergyStorage` signalera `ES_COUNTER_RESET`.

**Validation :** syntaxe C++11 du croquis verifiee avec interfaces Arduino simulees, y compris l'API LiquidCrystal_I2C ; compilation reelle AVR et essais des quatre modules physiques restant a faire.

## Exemple autonome de diagnostic EEPROM 24C08

**Fichier :** \`examples/TesterEEPROM24C08/TesterEEPROM24C08.ino\`.

Cet exemple teste la **24C08 seule**, sans DS3231, PZEM ni LCD. Il utilise uniquement \`Wire.h\` sur Arduino Uno/ATmega328P, ce qui permet de diagnostiquer la memoire avant d'utiliser \`EnergyStorage\`.

### Branchement

| 24C08 | Arduino Uno |
|---|---|
| SDA | A4 |
| SCL | A5 |
| VCC | 5 V uniquement si la reference exacte est compatible |
| GND | GND |
| A2 | GND par defaut (mettre \`A2_HIGH=true\` dans le code si A2 est sur VCC) |
| WP | GND pour autoriser les ecritures |

Les broches A0/A1 n'ont pas l'usage habituel des autres EEPROM : **la famille AT24C08 utilise quatre adresses I2C par puce** (0x50..0x53 avec A2 a GND, 0x54..0x57 avec A2 a VCC). Verifier le brochage de la reference exacte.

### Mode d'emploi

Dans Arduino IDE, installer la version la plus recente de la bibliotheque, puis aller a **Fichier > Exemples > EnergyStorage > TesterEEPROM24C08**. Televerser et ouvrir le Moniteur serie a **115200 bauds**.

L'exemple ne fait aucune ecriture au demarrage et propose les commandes suivantes (lettres a envoyer dans le Moniteur serie) :

| Commande | Effet |
|---|---|
| \`D\` | Detecter les quatre adresses I2C et lire les extremites des quatre blocs de 256 octets ; **aucune ecriture** |
| \`L\` | Lire les 16 octets de la zone reservee 1008..1023 ; **aucune ecriture** |
| \`T\` | Sauvegarder l'octet 1009 en RAM, tester une ecriture et sa relecture, puis **restaurer la valeur initiale** |
| \`P\` | Ecrire **0xA5 dans l'octet reserve 1008** et verifier ; redemarrer la carte puis taper \`L\` pour confirmer la persistance |
| \`?\` | Afficher l'aide |

**Protection des donnees :** les seules adresses susceptibles d'etre modifiees sont **1008 et 1009**, qui appartiennent a la **zone reservee 864..1023** dans \`EnergyStorage\` v0.1.0. Les enregistrements journaliers (64..287) et les points de reprise (288..863) ne sont pas ecrits par ce diagnostic. La commande \`P\` remplace definitivement la valeur precedente de l'octet 1008 ; **ne pas l'utiliser si cet octet contient des donnees que vous souhaitez conserver**. La restauration de \`T\` peut echouer si l'alimentation est coupee ou si le bus I2C se bloque pendant le test.

L'ecriture est effectuee **octet par octet**, avec attente d'acquittement de fin de cycle (ACK polling) et relecture de verification. **Aucun effacement global** n'est propose. Des reponses I2C aux quatre adresses ne prouvent pas a elles seules la capacite ou l'authenticite de la puce. Verifier les tensions, la broche WP et les resistances de tirage I2C si une transaction echoue.

**Validation :** code concu pour la famille AT24C08/24LC08 a adresses par blocs de 256 octets. Les essais reels sur la 24C08 physique et la compilation effective sur Arduino Uno restent a effectuer.

## Parcours de test conseille avant la premiere installation

Les exemples sont accessibles apres installation dans **Fichier > Exemples > EnergyStorage**. Tester chaque module individuellement AVANT \`CompteurLCD20x4\`.

| Ordre | Exemple Arduino | Materiel necessaire | Resultat a verifier |
|---|---|---|---|
| 1 | \`ScannerI2C\` | Arduino Uno, modules I2C | Adresse 0x68 du DS3231, LCD (souvent 0x27/0x3F), 24C08 sur 4 adresses |
| 2 | \`InitialiserDS3231\` | DS3231 | Heure correcte, pile valide, lectures stables |
| 3 | \`TesterEEPROM24C08\` | 24C08 | Detection des blocs, test d'ecriture controle |
| 4 | \`TesterLCD20x4\` | LCD 20x4 + interface I2C | Quatre lignes lisibles et compteur de secondes |
| 5 | \`TesterPZEMSeul\` | PZEM-004T V1.0 | Tension, courant, puissance, energie, frequence, PF, alarme |
| 6 | \`CompteurLCD20x4\` | Tous les modules | Mesures, date/heure, calcul et sauvegarde energetique |
| 7 | \`LireHistorique24C08\` | 24C08 deja utilisee par EnergyStorage | Journaux energetiques termines et etat du jour, sans ecriture |

### Nouvel exemple : ScannerI2C

**Fichier :** \`examples/ScannerI2C/ScannerI2C.ino\`

Scanne les adresses 0x08..0x77, liste les peripheriques repondant sur le bus I2C, et affiche les adresses attendues du DS3231 (0x68), du LCD (souvent 0x27 ou 0x3F) et de la 24C08. **Aucune ecriture de donnees**, mais un acquittement I2C ne prouve pas le modele exact. Attention aux EEPROM auxiliaires presentes sur certains modules DS3231.

### Nouvel exemple : TesterLCD20x4

**Fichier :** \`examples/TesterLCD20x4/TesterLCD20x4.ino\`

Test de l'afficheur seul avec \`LiquidCrystal_I2C.h\` : quatre lignes, caracteres sur 20 colonnes et compteur de secondes. Par defaut \`LCD_ADDR=0x27\`, a adapter a l'adresse relevee par \`ScannerI2C\`. Aucun PZEM, RTC ni EEPROM necessaire.

### Nouvel exemple : TesterPZEMSeul

**Fichier :** \`examples/TesterPZEMSeul/TesterPZEMSeul.ino\`

Test du capteur seul, via \`PZEM004T_V1\` et \`SoftwareSerial\` D10/D11. Affiche tension, courant, puissance, energie cumulee, frequence, PF et code brut d'alarme toutes les deux secondes ; pas de remise a zero de l'energie. Le raccordement au secteur 230 V doit etre effectue hors tension, avec les protections et qualifications requises.

### Nouvel exemple : LireHistorique24C08

**Fichier :** \`examples/LireHistorique24C08/LireHistorique24C08.ino\`

Lecture **sans ecriture** de la 24C08 par \`EnergyStorage.begin()\`, \`totalWh()\`, \`todayWh()\`, \`monthWh()\` et \`getHistory()\`. Affiche les sept derniers jours clotures disponibles, leurs dates et la qualite COMPLETE/PARTIELLE. Une EEPROM neuve affiche qu'aucun point de reprise n'existe encore. Aucun \`update()\` n'est appele ; ce programme ne simule **aucune consommation inventee** et ne detruit pas l'historique existant.

### Fiabilisation RTC dans CompteurLCD20x4

En raison des valeurs \`FF\` relevees sur le module DS3231 de test, l'exemple principal utilise desormais une **lecture individuelle avec pause de 5 ms**, validation des chiffres BCD, de la date, du statut OSF et du sens du temps. Il essaie jusqu'a trois fois en cas de seconde changee ou d'erreur de communication. Si la lecture echoue, **aucune consommation n'est enregistree dans la 24C08**.

Cette protection logicielle **ne repare pas un defaut I2C materiel**. Pour un compteur destine a fonctionner de facon autonome, stabiliser la communication et confirmer la conservation de l'heure apres coupure. Les appareils I2C partagent A4/A5 : verifier l'alimentation, la masse et les resistances de tirage.

**Validation de livraison :** les fichiers et sources publies sont verifies sur GitHub. Les essais materiels et la compilation AVR avec les bibliotheques Arduino effectivement installees restent a effectuer avant de conclure a une mise en service fiable.
