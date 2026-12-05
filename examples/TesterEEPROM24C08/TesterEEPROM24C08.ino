/*
  EnergyStorage - TesterEEPROM24C08
  Test autonome de la memoire AT24C08 / 24LC08 sur Arduino Uno.
  Requiert uniquement Wire.h ; aucun RTC, PZEM ou LCD.
  
  24C08 : 1024 octets, quatre blocs I2C 0x50..0x53 (A2 = GND)
          ou 0x54..0x57 (A2 = VCC).
  Arduino Uno : SDA=A4, SCL=A5, WP=GND, VCC/GND selon la puce.
  Moniteur serie 115200 bauds, envoyer :
    D : verifier les 4 adresses I2C et les limites des blocs (LECTURE)
    L : lire les 16 derniers octets, adresses 1008..1023 (LECTURE)
    T : tester ecriture/lecture et RESTAURER l'octet 1009
    P : ecrire 0xA5 a l'adresse 1008 (persiste apres redemarrage)
    ? : afficher cette aide

  IMPORTANT :
  Aucune ecriture au demarrage.
  T et P modifient UNIQUEMENT les adresses 1008 et 1009, reservees
  mais non utilisees par EnergyStorage v0.1.0. Ne jamais ecrire dans
  les emplacements 64..863 : ils contiennent l'historique et les
  sauvegardes de reprise. Ne pas utiliser ce diagnostic et le compteur
  en meme temps sur la meme EEPROM.
*/

#include <Arduino.h>
#include <Wire.h>

const bool A2_HIGH = false; // false = A2 sur GND ; true = A2 sur VCC
const uint16_t EEPROM_SIZE = 1024;
const uint16_t TEST_PERSISTENT = 1008;
const uint16_t TEST_TEMPORAIRE = 1009;
const uint8_t MARQUEUR = 0xA5;

uint8_t adresseI2C(uint16_t adresseMemoire) {
  return (uint8_t)(0x50 | (A2_HIGH ? 0x04 : 0x00) |
                   ((adresseMemoire >> 8) & 0x03));
}

void imprimerHex(uint8_t valeur) {
  if (valeur < 16) Serial.print('0');
  Serial.print(valeur, HEX);
}

bool peripheriquePresent(uint8_t adresse) {
  Wire.beginTransmission(adresse);
  return Wire.endTransmission() == 0;
}

// Adressage AT24C08 : 1 octet interne + 2 bits de bloc dans l'adresse I2C.
// Une lecture aleatoire realise un positionnement puis un repeated START.
bool lireOctet(uint16_t position, uint8_t &valeur) {
  if (position >= EEPROM_SIZE) return false;

  const uint8_t puce = adresseI2C(position);
  Wire.beginTransmission(puce);
  Wire.write((uint8_t)(position & 0xFF));

  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(puce, (uint8_t)1) != 1) return false;
  if (!Wire.available()) return false;

  valeur = (uint8_t)Wire.read();
  return true;
}

// Ecrit un octet, attend la fin du cycle interne et verifie par relecture.
bool ecrireOctet(uint16_t position, uint8_t valeur) {
  if (position >= EEPROM_SIZE) return false;

  const uint8_t puce = adresseI2C(position);
  Wire.beginTransmission(puce);
  Wire.write((uint8_t)(position & 0xFF));
  Wire.write(valeur);

  if (Wire.endTransmission(true) != 0) return false;

  // ACK polling : l'EEPROM ne repond pas pendant son cycle d'ecriture.
  bool pret = false;
  unsigned long debut = millis();
  do {
    Wire.beginTransmission(puce);
    if (Wire.endTransmission() == 0) {
      pret = true;
      break;
    }
    delay(1);
  } while (millis() - debut < 20UL);

  if (!pret) return false;
  uint8_t relu = 0;
  return lireOctet(position, relu) && relu == valeur;
}

void afficherAide() {
  Serial.println(F("=== TEST EEPROM 24C08 (1 Ko) ==="));
  Serial.println(F("D : diagnostic I2C et blocs"));
  Serial.println(F("L : lire 1008..1023 (aucune ecriture)"));
  Serial.println(F("T : test ecriture + restauration sur 1009"));
  Serial.println(F("P : ecrire marqueur 0xA5 sur 1008 (persistant)"));
  Serial.println(F("? : afficher l'aide"));
  Serial.println(F("Aucun effacement global. Aucune ecriture automatique."));
}

void diagnostic() {
  Serial.println(F("--- PRESENCE DES 4 BLOCS I2C ---"));
  bool tousPresents = true;
  const uint8_t base = A2_HIGH ? 0x54 : 0x50;

  for (uint8_t i = 0; i < 4; ++i) {
    uint8_t addr = (uint8_t)(base + i);
    bool ok = peripheriquePresent(addr);
    Serial.print(F("Bloc "));
    Serial.print(i);
    Serial.print(F(" / I2C 0x"));
    imprimerHex(addr);
    Serial.println(ok ? F(" : OK") : F(" : ABSENT"));
    if (!ok) tousPresents = false;
  }

  if (!tousPresents) {
    Serial.println(F("ATTENTION : puce ou adressage non conforme / bus I2C."));
    Serial.println(F("Verifier A2, VCC, GND, SDA et SCL."));
    return;
  }

  Serial.println(F("Quatre adresses detectees ; lecture de leurs limites :"));
  const uint16_t positions[] = {0,255,256,511,512,767,768,1023};
  for (uint8_t i = 0; i < sizeof(positions)/sizeof(positions[0]); ++i) {
    uint8_t valeur = 0;
    Serial.print(F("EEPROM["));
    Serial.print(positions[i]);
    Serial.print(F("] : "));
    if (lireOctet(positions[i], valeur)) {
      Serial.print(F("0x"));
      imprimerHex(valeur);
      Serial.println();
    } else {
      Serial.println(F("ECHEC LECTURE I2C"));
    }
  }
  Serial.println(F("NOTE : 4 reponses I2C ne garantissent pas a elles seules"));
  Serial.println(F("que le composant est une vraie 24C08."));
}

void lireZoneTest() {
  Serial.println(F("--- ZONE RESERVEE 1008..1023 ---"));
  for (uint16_t pos = 1008; pos <= 1023; ++pos) {
    uint8_t valeur = 0;
    Serial.print(F("["));
    Serial.print(pos);
    Serial.print(F("]=0x"));
    if (lireOctet(pos, valeur)) {
      imprimerHex(valeur);
      Serial.println();
    } else {
      Serial.println(F("?? ERREUR LECTURE"));
    }
  }
}

void testEcritureReversible() {
  Serial.println(F("--- TEST TEMPORAIRE SUR 1009 ---"));
  uint8_t ancien = 0;
  if (!lireOctet(TEST_TEMPORAIRE, ancien)) {
    Serial.println(F("ERREUR : sauvegarde de la valeur initiale impossible."));
    return;
  }
  uint8_t test = (uint8_t)(ancien ^ 0x5A);
  Serial.print(F("Avant : 0x")); imprimerHex(ancien); Serial.println();
  Serial.print(F("Test  : 0x")); imprimerHex(test); Serial.println();

  bool ecrit = ecrireOctet(TEST_TEMPORAIRE, test);
  Serial.println(ecrit ? F("Ecriture/lecture : OK")
                       : F("ERREUR ecriture/lecture (WP, I2C, puce ?)"));

  // Restauration meme si l'ecriture de test a signale une erreur :
  // la transaction pourrait avoir eu lieu avant l'erreur.
  bool restaure = ecrireOctet(TEST_TEMPORAIRE, ancien);
  Serial.println(restaure ? F("Valeur initiale RESTAUREE")
                          : F("ATTENTION : restauration NON CONFIRMEE !"));
}

void marqueurPersistant() {
  Serial.println(F("--- TEST PERSISTANCE SUR 1008 ---"));
  Serial.println(F("Cette commande MODIFIE l'octet reserve 1008."));
  uint8_t ancien = 0;
  if (!lireOctet(TEST_PERSISTENT, ancien)) {
    Serial.println(F("ERREUR : impossible de lire 1008."));
    return;
  }
  Serial.print(F("Avant : 0x")); imprimerHex(ancien); Serial.println();

  if (ancien == MARQUEUR) {
    Serial.println(F("Marqueur 0xA5 deja present. Aucune ecriture."));
    return;
  }
  if (!ecrireOctet(TEST_PERSISTENT, MARQUEUR)) {
    Serial.println(F("ERREUR : ecriture ou verification 0xA5."));
    return;
  }
  Serial.println(F("Marqueur 0xA5 ecrit et relu avec succes."));
  Serial.println(F("Redemarrer l'Arduino puis envoyer L : [1008] = 0xA5."));
}

void setup() {
  Serial.begin(115200);
  Wire.begin();
  Wire.setClock(100000);
#if defined(WIRE_HAS_TIMEOUT)
  Wire.setWireTimeout(25000, true);
#endif
  Serial.println();
  afficherAide();
  diagnostic(); // Lecture et detection uniquement, aucune ecriture.
}

void loop() {
  if (Serial.available()) {
    char cmd = (char)Serial.read();
    if (cmd == '\r' || cmd == '\n' || cmd == ' ') return;
    switch (cmd) {
      case 'D': case 'd': diagnostic(); break;
      case 'L': case 'l': lireZoneTest(); break;
      case 'T': case 't': testEcritureReversible(); break;
      case 'P': case 'p': marqueurPersistant(); break;
      case '?': afficherAide(); break;
      default: Serial.println(F("Commande inconnue. Taper ?")); break;
    }
#if defined(WIRE_HAS_TIMEOUT)
    if (Wire.getWireTimeoutFlag()) {
      Serial.println(F("TIMEOUT I2C detecte."));
      Wire.clearWireTimeoutFlag();
    }
#endif
  }
}
