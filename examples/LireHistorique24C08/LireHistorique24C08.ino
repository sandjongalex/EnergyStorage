/*
  LireHistorique24C08 : consultation du suivi EnergyStorage SANS ECRITURE.
  Arduino Uno : 24C08 SDA=A4, SCL=A5, A2=GND (par defaut).
  Requiert EnergyStorage et Wire uniquement. Aucun RTC ni PZEM.
  Si la puce est neuve et ne contient pas de point de reprise valide,
  ready() est faux : aucun historique exploitable n'est encore disponible.
  Moniteur serie 115200 bauds. Ce programme n'appelle JAMAIS update().
*/
#include <Arduino.h>
#include <Wire.h>
#include <EnergyStorage.h>

EnergyStorage memoire(Wire, false); // A2=GND

void afficherKwh(uint32_t wh) {
  Serial.print(wh / 1000UL);
  Serial.print('.');
  uint16_t decimales = (uint16_t)(wh % 1000UL);
  if (decimales < 100) Serial.print('0');
  if (decimales < 10) Serial.print('0');
  Serial.print(decimales);
  Serial.print(F(" kWh"));
}

void afficherHistorique() {
  Serial.println(F("\n=== HISTORIQUE 24C08 (LECTURE SEULE) ==="));
  if (!memoire.ready()) {
    Serial.println(F("Aucun point de reprise valide trouve."));
    Serial.println(F("Si la puce est neuve, c'est normal."));
    Serial.println(F("Ce programme ne cree pas de donnees."));
    return;
  }

  Serial.print(F("Dernier cumul PZEM : "));
  afficherKwh(memoire.totalWh()); Serial.println();
  Serial.print(F("Jour suivi         : "));
  afficherKwh(memoire.todayWh());
  if (memoire.todayPartial()) Serial.print(F(" (partiel)"));
  Serial.println();
  Serial.print(F("Mois suivi         : "));
  afficherKwh(memoire.monthWh()); Serial.println();

  EnergyDayRecord archives[7];
  uint8_t n = memoire.getHistory(archives, 7);
  Serial.print(F("Jours clotures : "));
  Serial.println(n);

  for (uint8_t i = 0; i < n; ++i) {
    uint16_t annee = 0;
    uint8_t mois = 0, jour = 0;
    if (!EnergyStorage::decodeDayKey(archives[i].dayKey, annee, mois, jour)) {
      Serial.println(F("Date archive invalide"));
      continue;
    }
    char date[12];
    snprintf(date, sizeof(date), "%02u/%02u/%04u",
             (unsigned)jour, (unsigned)mois, (unsigned)annee);
    Serial.print(date);
    Serial.print(F(" | "));
    afficherKwh(archives[i].energyWh);
    Serial.print(F(" | "));
    Serial.println(archives[i].quality == ES_DAY_COMPLETE
      ? F("COMPLETE") : F("PARTIELLE"));
  }
  if (n == 0) Serial.println(F("Aucune journee cloturee encore disponible."));
  Serial.println(F("Aucune ecriture EEPROM realisee."));
}

void setup() {
  Serial.begin(115200);
  Wire.begin();
  Wire.setClock(100000);
#if defined(WIRE_HAS_TIMEOUT)
  Wire.setWireTimeout(25000, true);
#endif

  EnergyStorageStatus etat = memoire.begin();
  if (etat != ES_OK) {
    Serial.print(F("ERREUR EnergyStorage.begin() : code "));
    Serial.println((int)etat);
    Serial.println(F("Verifier presence 24C08 et cablage I2C."));
    return;
  }
  afficherHistorique();
  Serial.println(F("Taper L puis Envoyer pour relire sans ecrire."));
}

void loop() {
  if (Serial.available()) {
    char commande = (char)Serial.read();
    if (commande == 'L' || commande == 'l') afficherHistorique();
  }
}
