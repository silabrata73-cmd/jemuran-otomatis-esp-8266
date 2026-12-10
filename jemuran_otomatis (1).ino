#define BLYNK_TEMPLATE_ID "ISI_TEMPLATE_ID"
#define BLYNK_TEMPLATE_NAME "jemuran otomatis"
#define BLYNK_AUTH_TOKEN "ISI_AUTH_TOKEN"

#include <ESP8266WiFi.h>
#include <BlynkSimpleEsp8266.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <Servo.h>

// Kredensial WiFi
char ssid[] = "NAMA_WIFI";
char pass[] = "PASSWORD_WIFI";

// Alamat LCD I2C (0x27 atau 0x3F)
const uint8_t LCD_ADDR = 0x27;
LiquidCrystal_I2C lcd(LCD_ADDR, 16, 2);

BlynkTimer timer;

// Definisi Pin ESP8266
const int RAIN_PIN  = D5; // GPIO 14 - D0 sensor hujan
const int LDR_PIN   = D6; // GPIO 12 - D0 sensor LDR
const int MOTOR_PIN = D8; // GPIO 15 - HIGH saat tertutup, LOW saat terbuka

// Logika aktif sensor yang sudah terverifikasi
const bool LDR_ACTIVE_LOW  = false; // HIGH saat gelap, LOW saat terang
const bool RAIN_ACTIVE_LOW = true;  // LOW saat hujan, HIGH saat kering

bool isOpenState = false;
bool manualCloseActive = false;

// Debounce sensor (harus konsisten 3 kali baca)
const uint8_t DEBOUNCE_COUNT = 3;
bool stableRaining = false;
bool stableDark    = false;
bool lastReadRaining = false;
bool lastReadDark    = false;
uint8_t rainSameCount = 0;
uint8_t darkSameCount = 0;

// isOpen = true (terbuka) -> D8 LOW (0V)
// isOpen = false (tertutup) -> D8 HIGH (3.3V)
void setMotor(bool terbuka) {
  digitalWrite(MOTOR_PIN, terbuka ? LOW : HIGH);
}

BLYNK_WRITE(V4) {
  manualCloseActive = (param.asInt() == 1);
  Serial.print("[BLYNK] Tutup Manual (V4) -> ");
  Serial.println(manualCloseActive ? "1 (AKTIF)" : "0 (NONAKTIF)");
}

BLYNK_CONNECTED() {
  Blynk.syncVirtual(V4);
  Blynk.virtualWrite(V4, manualCloseActive ? 1 : 0);
}

void prosesKontrolDanKirim() {
  int rainRaw = digitalRead(RAIN_PIN);
  int ldrRaw  = digitalRead(LDR_PIN);

  bool rawRaining = RAIN_ACTIVE_LOW ? (rainRaw == LOW) : (rainRaw == HIGH);
  bool rawDark    = LDR_ACTIVE_LOW  ? (ldrRaw == LOW)  : (ldrRaw == HIGH);

  // Debounce sensor hujan
  if (rawRaining == lastReadRaining) {
    if (rainSameCount < DEBOUNCE_COUNT) rainSameCount++;
  } else {
    lastReadRaining = rawRaining;
    rainSameCount = 1;
  }
  if (rainSameCount >= DEBOUNCE_COUNT) {
    stableRaining = lastReadRaining;
  }

  // Debounce sensor LDR
  if (rawDark == lastReadDark) {
    if (darkSameCount < DEBOUNCE_COUNT) darkSameCount++;
  } else {
    lastReadDark = rawDark;
    darkSameCount = 1;
  }
  if (darkSameCount >= DEBOUNCE_COUNT) {
    stableDark = lastReadDark;
  }

  // Terbuka hanya saat terang (!stableDark), tidak hujan (!stableRaining), dan tidak tutup manual
  isOpenState = (!manualCloseActive && !stableDark && !stableRaining);
  setMotor(isOpenState);

  // Teks baris ke-2 LCD I2C (maks 16 karakter)
  const char* lcdLine2;
  if (manualCloseActive) {
    lcdLine2 = "TUTUP (Manual)  ";
  } else if (isOpenState) {
    lcdLine2 = "BUKA (Terang)   ";
  } else if (stableRaining && stableDark) {
    lcdLine2 = "TUTUP (Hjn+Glp) ";
  } else if (stableDark) {
    lcdLine2 = "TUTUP (Gelap)   ";
  } else {
    lcdLine2 = "TUTUP (Hujan)   ";
  }

  // Kalimat keseluruhan di V3 (tanpa "Mode OTOMATIS")
  String statusCahaya = stableDark ? "GELAP" : "TERANG";
  String statusHujan  = stableRaining ? "HUJAN" : "TIDAK HUJAN";
  String statusServo  = isOpenState ? "TERBUKA" : "TERTUTUP";

  String kalimatKeseluruhan = "Kondisi: Cahaya " + statusCahaya +
                              ", " + statusHujan +
                              ". Servo " + statusServo;

  if (manualCloseActive) {
    kalimatKeseluruhan += " (TUTUP MANUAL).";
  } else {
    kalimatKeseluruhan += ".";
  }

  // 1. Pantau di Serial Monitor
  Serial.print("[MON] ");
  Serial.print(kalimatKeseluruhan);
  Serial.print(" | D8:");
  Serial.print(isOpenState ? "LOW" : "HIGH");
  Serial.print(" | Blynk:");
  Serial.println(Blynk.connected() ? "OK" : "OFFLINE");

  // 2. Pantau di LCD I2C
  lcd.setCursor(0, 0);
  lcd.print("Hjn:");
  lcd.print(stableRaining ? "YA  " : "TDK ");
  lcd.print("Glp:");
  lcd.print(stableDark ? "YA  " : "TDK ");

  lcd.setCursor(0, 1);
  lcd.print(lcdLine2);

  // 3. Kirim ke LED & Label di Blynk
  if (Blynk.connected()) {
    Blynk.virtualWrite(V0, stableRaining ? 1 : 0);
    Blynk.virtualWrite(V1, stableDark ? 1 : 0);
    Blynk.virtualWrite(V2, isOpenState ? 1 : 0);
    Blynk.virtualWrite(V3, kalimatKeseluruhan);
    Blynk.virtualWrite(V4, manualCloseActive ? 1 : 0);
  }
}

void setup() {
  Serial.begin(115200);
  delay(200);

  pinMode(RAIN_PIN, INPUT_PULLUP);
  pinMode(LDR_PIN, INPUT_PULLUP);

  // Pastikan D8 LOW saat awal boot, lalu atur ke kondisi tertutup (HIGH) setelah siap
  pinMode(MOTOR_PIN, OUTPUT);
  digitalWrite(MOTOR_PIN, LOW);

  Wire.begin(D2, D1); // SDA = D2 (GPIO 4), SCL = D1 (GPIO 5)
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("Sistem ESP8266");
  lcd.setCursor(0, 1);
  lcd.print("Konek WiFi/Blynk");

  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);
  setMotor(false); // Kondisi awal tertutup -> D8 HIGH

  lcd.clear();
  timer.setInterval(1000L, prosesKontrolDanKirim);
}

void loop() {
  Blynk.run();
  timer.run();
}
