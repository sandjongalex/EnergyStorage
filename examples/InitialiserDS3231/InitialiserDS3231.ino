/*
  InitialiserDS3231 : reglage manuel par Moniteur serie
  Arduino Uno / DS3231 : SDA=A4, SCL=A5
  Bibliotheques : Wire et RTClib (Adafruit).
  Moniteur serie : 115200 bauds, fin de ligne "Nouvelle ligne"
  Envoyer : 2026-12-05 12:30:00  (heure locale exacte)
  Envoyer : L pour lire l'heure.

  L'horloge n'est JAMAIS reglee automatiquement au demarrage.
  En raison des erreurs I2C observees sur le module de test,
  les registres sont lus/ecrits un par un, avec une pause de 5 ms.
*/

#include <Wire.h>
#include <RTClib.h>
#include <stdio.h>
#include <string.h>

const uint8_t RTC_ADDR = 0x68;
RTC_DS3231 rtc;
char ligne[24];
uint8_t taille = 0;
bool depassement = false;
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

int deuxChiffres(const char *p) {
  if (p[0] < '0' || p[0] > '9' || p[1] < '0' || p[1] > '9')
    return -1;
  return (p[0] - '0') * 10 + p[1] - '0';
}

bool analyserDate(const char *s, DateTime &sortie) {
  if (strlen(s) != 19 || s[4] != '-' || s[7] != '-' ||
      s[10] != ' ' || s[13] != ':' || s[16] != ':') return false;
  int ab = deuxChiffres(s), ac = deuxChiffres(s + 2);
  int m = deuxChiffres(s + 5), j = deuxChiffres(s + 8);
  int h = deuxChiffres(s + 11), mi = deuxChiffres(s + 14);
  int sec = deuxChiffres(s + 17);
  if (ab < 0 || ac < 0 || m < 0 || j < 0 || h < 0 ||
      mi < 0 || sec < 0) return false;

  uint16_t a = (uint16_t)(ab * 100 + ac);
  if (a < 2000 || a > 2099 || h > 23 || mi > 59 || sec > 59 ||
      !dateCivileValide(a, m, j)) return false;
  DateTime dt(a, m, j, h, mi, sec);
  if (!dt.isValid()) return false;
  sortie = dt;
  return true;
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
  return verifie.year() == dt.year() &&
         verifie.month() == dt.month() &&
         verifie.day() == dt.day() &&
         verifie.hour() == dt.hour() &&
         verifie.minute() == dt.minute();
}

void executer(const char *commande) {
  if ((commande[0] == 'L' || commande[0] == 'l') && !commande[1]) {
    afficherHeure();
    return;
  }
  DateTime dt(2000, 1, 1, 0, 0, 0);
  if (!analyserDate(commande, dt)) {
    Serial.println(F("Format invalide. Exemple : 2026-12-05 12:30:00"));
    return;
  }
  Serial.println(F("Reglage RTC et verification..."));
  if (reglerDate(dt)) {
    Serial.println(F("SUCCES : RTC initialise. Aucun reglage auto."));
    afficherHeure();
  } else {
    Serial.println(F("ECHEC : ne pas utiliser l'heure pour EnergyStorage."));
  }
}

void setup() {
  Serial.begin(115200);
  Wire.begin();
  Wire.setClock(100000);
#if defined(WIRE_HAS_TIMEOUT)
  Wire.setWireTimeout(25000, true);
#endif
  if (!rtc.begin()) {
    Serial.println(F("RTC DS3231 non detecte a 0x68"));
    while (true) delay(1000);
  }
  Serial.println(F("INITIALISATION RTC DS3231"));
  Serial.println(F("Moniteur serie 115200 bauds + Nouvelle ligne"));
  Serial.println(F("Envoyer AAAA-MM-JJ HH:MM:SS pour regler"));
  Serial.println(F("Envoyer L pour lire. Pas de reglage automatique."));
  afficherHeure();
}

void loop() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      if (depassement) Serial.println(F("Commande trop longue"));
      else if (taille) {
        ligne[taille] = '\0';
        executer(ligne);
      }
      taille = 0;
      depassement = false;
    } else if (!depassement) {
      if (taille < sizeof(ligne) - 1) ligne[taille++] = c;
      else depassement = true;
    }
  }
  if (millis() - dernierAffichage >= 1000UL) {
    dernierAffichage = millis();
    afficherHeure();
  }
}
