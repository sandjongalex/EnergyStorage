/*
  InitialiserDS3231 : regler le RTC depuis l'heure de compilation
  Compilation : __DATE__ et __TIME__ (heure locale de l'ordinateur).
  Arduino Uno : DS3231 SDA=A4, SCL=A5 ; RTClib (Adafruit), Wire.

  L'horloge est mise a l'heure uniquement si :
    - le RTC a perdu l'heure (OSF), ou
    - sa date est invalide, ou
    - elle est anterieure a l'heure de compilation,
    - ou si FORCER_REGLAGE = true (maintenance ponctuelle).

  IMPORTANT : contrairement a rtc.adjust() sans condition, ce code
  ne remet PAS le RTC en arriere a chaque reset de l'Arduino.
  Les registres sont lus et ecrits un par un (pause 5 ms), en raison
  des defauts I2C constates pendant les tests avec ce module.
  Les lectures instables necessitent aussi une verification materielle.
*/

#include <Wire.h>
#include <RTClib.h>
#include <stdio.h>

const uint8_t RTC_ADDR = 0x68;
RTC_DS3231 rtc;
// Passer a true UNE SEULE FOIS pour corriger un RTC avance ou mal regle,
// puis revenir a false et reteleverser. Sinon chaque reset pourrait
// remettre l'heure a celle de l'ancienne compilation.
const bool FORCER_REGLAGE = false;
unsigned long dernierAffichage = 0;

bool lireOctet(uint8_t reg, uint8_t &valeur) {
  Wire.beginTransmission(RTC_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(true) != 0) return false;
  if (Wire.requestFrom((uint8_t)RTC_ADDR, (uint8_t)1) != 1 ||
      !Wire.available()) return false;
  valeur = (uint8_t)Wire.read();
  delay(5);
  return true;
}

bool ecrireOctet(uint8_t reg, uint8_t valeur) {
  Wire.beginTransmission(RTC_ADDR);
  Wire.write(reg);
  Wire.write(valeur);
  if (Wire.endTransmission(true) != 0) return false;
  delay(5);
  uint8_t controle;
  return lireOctet(reg, controle) && controle == valeur;
}

uint8_t versBCD(uint8_t n) { return (uint8_t)((n / 10) * 16 + (n % 10)); }
uint8_t versDecimal(uint8_t n) {
  return (uint8_t)((n >> 4) * 10 + (n & 15));
}
bool bcdValide(uint8_t n) {
  return (n & 15) <= 9 && (n >> 4) <= 9;
}

bool dateCivileValide(uint16_t a, uint8_t m, uint8_t j) {
  if (m < 1 || m > 12 || j < 1) return false;
  const uint8_t jours[] = {31,28,31,30,31,30,31,31,30,31,30,31};
  uint8_t maxJ = jours[m - 1];
  if (m == 2 && (a % 4 == 0) && (a % 100 != 0 || a % 400 == 0)) maxJ++;
  return j <= maxJ;
}

bool lireDate(DateTime &sortie) {
  for (uint8_t essai = 0; essai < 3; ++essai) {
    uint8_t r[7], secondsAgain;
    bool ok = true;
    for (uint8_t i = 0; i < 7; ++i) {
      if (!lireOctet(i, r[i])) { ok = false; break; }
    }
    if (!ok || !lireOctet(0, secondsAgain) || r[0] != secondsAgain)
      continue;

    if ((r[0] & 0x80) || (r[1] & 0x80) || (r[2] & 0xC0) ||
        (r[4] & 0xC0) || (r[5] & 0xE0) || r[3] < 1 || r[3] > 7)
      continue;

    uint8_t s = r[0] & 0x7F, mi = r[1] & 0x7F, h = r[2] & 0x3F;
    uint8_t j = r[4] & 0x3F, m = r[5] & 0x1F, a = r[6];
    if (!bcdValide(s) || !bcdValide(mi) || !bcdValide(h) ||
        !bcdValide(j) || !bcdValide(m) || !bcdValide(a)) continue;
    s = versDecimal(s); mi = versDecimal(mi); h = versDecimal(h);
    j = versDecimal(j); m = versDecimal(m); a = versDecimal(a);
    if (s > 59 || mi > 59 || h > 23 ||
        !dateCivileValide((uint16_t)(2000 + a), m, j)) continue;

    DateTime dt((uint16_t)(2000 + a), m, j, h, mi, s);
    if (!dt.isValid()) continue;
    sortie = dt;
    return true;
  }
  return false;
}

void afficherHeure() {
  DateTime date(2000, 1, 1, 0, 0, 0);
  if (!lireDate(date)) {
    Serial.println(F("ERREUR RTC : lecture date rejetee / I2C instable"));
    return;
  }
  char texte[24];
  snprintf(texte, sizeof(texte), "%02u/%02u/%04u %02u:%02u:%02u",
           (unsigned)date.day(), (unsigned)date.month(),
           (unsigned)date.year(), (unsigned)date.hour(),
           (unsigned)date.minute(), (unsigned)date.second());
  Serial.print(F("RTC : "));
  Serial.println(texte);
}

bool effacerOSF() {
  uint8_t statut;
  if (!lireOctet(0x0F, statut)) return false;
  Wire.beginTransmission(RTC_ADDR);
  Wire.write((uint8_t)0x0F);
  Wire.write((uint8_t)(statut & 0x7F));
  if (Wire.endTransmission(true) != 0) return false;
  delay(5);
  return lireOctet(0x0F, statut) && (statut & 0x80) == 0;
}

bool reglerDate(const DateTime &dt) {
  // Ecrire annees/mois/jour/jour de semaine puis heure/minute/seconde.
  const uint8_t reg[] = {6, 5, 4, 3, 2, 1, 0};
  const uint8_t val[] = {
    versBCD((uint8_t)(dt.year() - 2000)),
    versBCD(dt.month()), versBCD(dt.day()),
    (uint8_t)(dt.dayOfTheWeek() + 1),
    versBCD(dt.hour()), versBCD(dt.minute()), versBCD(dt.second())
  };
  for (uint8_t i = 0; i < sizeof(reg); i++) {
    if (!ecrireOctet(reg[i], val[i])) {
      Serial.print(F("ERREUR ecriture/verification registre 0x"));
      Serial.println(reg[i], HEX);
      return false;
    }
  }
  if (!effacerOSF()) {
    Serial.println(F("ERREUR effacement drapeau OSF"));
    return false;
  }
  DateTime verifie(2000, 1, 1, 0, 0, 0);
  if (!lireDate(verifie)) return false;
  // Controle complet, tolerance de 5 secondes pour les operations I2C.
  uint32_t demande = dt.unixtime();
  uint32_t recu = verifie.unixtime();
  return recu >= demande && recu - demande <= 5UL;
}

void setup() {
  Serial.begin(115200);
  Wire.begin();
  Wire.setClock(100000);
#if defined(WIRE_HAS_TIMEOUT)
  Wire.setWireTimeout(25000, true);
#endif

  if (!rtc.begin()) {
    Serial.println(F("ERREUR : DS3231 introuvable (0x68)"));
    while (true) delay(1000);
  }

  Serial.println(F("=== INITIALISATION AUTOMATIQUE DS3231 ==="));
  DateTime compilation(F(__DATE__), F(__TIME__));
  if (!compilation.isValid() || compilation.year() < 2000 ||
      compilation.year() > 2099) {
    Serial.println(F("ERREUR : date de compilation incorrecte"));
    return;
  }

  Serial.println(F("Source : date/heure de compilation du PC"));
  Serial.println(F("Attention : verifier le fuseau horaire du PC."));
  Serial.println(F("Le televersement peut ajouter quelques secondes de retard."));

  // Evite une decision fondee sur un statut OSF lu incorrectement.
  uint8_t statut1 = 0, statut2 = 0;
  if (!lireOctet(0x0F, statut1) || !lireOctet(0x0F, statut2) ||
      ((statut1 ^ statut2) & 0x80)) {
    Serial.println(F("ERREUR lecture statut RTC : aucun reglage"));
    return;
  }

  DateTime actuelle(2000, 1, 1, 0, 0, 0);
  bool dateLisible = lireDate(actuelle);
  bool osf = (statut1 & 0x80) != 0;

  if (FORCER_REGLAGE || osf || !dateLisible ||
      actuelle.unixtime() < compilation.unixtime()) {
    Serial.println(F("Reglage RTC depuis date/heure de compilation..."));
    if (reglerDate(compilation)) {
      Serial.println(F("SUCCES : heure RTC mise a jour et verifiee."));
    } else {
      Serial.println(F("ERREUR : reglages non verifies, controler le bus I2C."));
    }
  } else {
    Serial.println(F("RTC deja a l'heure ou plus recent : conserve."));
    Serial.println(F("Pour forcer un reglage ponctuel : FORCER_REGLAGE=true."));
  }

  afficherHeure();
}

void loop() {
  if (millis() - dernierAffichage >= 1000UL) {
    dernierAffichage = millis();
    afficherHeure();
  }
}
