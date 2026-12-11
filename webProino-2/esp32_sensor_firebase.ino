#include <WiFi.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>
#include <DHT.h>

// ====== KONFIGURASI WIFI & FIREBASE ======
const char* WIFI_SSID     = "DESKTOP-I9LBUVF 7223";
const char* WIFI_PASSWORD = "w2J52,86";

const char* FIREBASE_HOST = "https://sahabat-udara-bersih-b3629-default-rtdb.asia-southeast1.firebasedatabase.app";
const char* FIREBASE_AUTH = ""; // Kosongkan jika Database Rules public
// =========================================

// --- Konfigurasi OLED SH1106 ---
#define i2c_Address 0x3c
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1
Adafruit_SH1106G display = Adafruit_SH1106G(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// --- Konfigurasi DHT11 & MQ-135 ---
#define DHTPIN 4
#define DHTTYPE DHT11
DHT dht(DHTPIN, DHTTYPE);

#define MQ135_PIN 34
const float RL = 10.0;
const float VC = 5.0;
const float DIVIDER = 3.0;
const float R0 = 29.417; // Hasil kalibrasi udara bersih terkunci

const unsigned long INTERVAL_MS = 3000;
unsigned long lastSend = 0;
unsigned long lastPageSwap = 0;
bool currentPage = 0;

float getAveragedMilliVolts(int pin) {
  long sum = 0;
  for (int i = 0; i < 50; i++) {
    sum += analogReadMilliVolts(pin);
    delayMicroseconds(100);
  }
  return sum / 50.0;
}

String authQuery() {
  if (strlen(FIREBASE_AUTH) == 0) return "";
  return String("?auth=") + FIREBASE_AUTH;
}

void connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;
  Serial.print("Menghubungkan ke WiFi...");
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(100);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  int retry = 0;
  while (WiFi.status() != WL_CONNECTED && retry < 30) {
    delay(400);
    Serial.print(".");
    retry++;
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWiFi Tersambung! IP: " + WiFi.localIP().toString());
  } else {
    Serial.println("\nWiFi Gagal, lanjut mode lokal sementara...");
  }
}

void putJson(String url, String payload) {
  if (WiFi.status() != WL_CONNECTED) connectWiFi();
  if (WiFi.status() != WL_CONNECTED) return;

  HTTPClient http;
  http.begin(url);
  http.addHeader("Content-Type", "application/json");
  int code = http.PUT(payload);
  Serial.printf("PUT sensor/current -> HTTP %d\n", code);
  http.end();
}

void setup() {
  Serial.begin(115200);
  analogReadResolution(12);
  analogSetPinAttenuation(MQ135_PIN, ADC_11db);

  dht.begin();
  Wire.begin(21, 22);
  delay(250);
  display.begin(i2c_Address, true);

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SH110X_WHITE);
  display.setCursor(10, 15);
  display.println("CONNECTING WIFI...");
  display.display();

  connectWiFi();

  display.clearDisplay();
  display.setCursor(10, 15);
  if (WiFi.status() == WL_CONNECTED) {
    display.println("WIFI CONNECTED!");
  } else {
    display.println("OFFLINE MODE");
  }
  display.setCursor(10, 35);
  display.println("R0 LOCKED: 29.42k");
  display.display();
  delay(1500);
}

void loop() {
  float temp = dht.readTemperature();
  float hum = dht.readHumidity();

  float adcMilliVolts = getAveragedMilliVolts(MQ135_PIN);
  float vAO = (adcMilliVolts / 1000.0) * DIVIDER;

  float ppmCO2 = 400.0;
  float ppmCO  = 0.0;

  if (vAO > 0.05 && vAO < VC) {
  float Rs = RL * (VC - vAO) / vAO;
  float ratio = Rs / R0;
  ppmCO2 = (110.47 * pow(ratio, -2.862)) + 400.0;
  ppmCO  = 55.0 * pow(ratio, -3.937);
}

  float validTemp = isnan(temp) ? 0.0 : temp;
  float validHum  = isnan(hum) ? 0.0 : hum;

  // 1. Kirim ke Firebase (/sensor/current.json) tiap 3 detik
  if (millis() - lastSend > INTERVAL_MS) {
    lastSend = millis();

    String payload = "{";
    payload += "\"co2\":" + String((int)ppmCO2) + ",";
    payload += "\"co\":" + String(ppmCO, 1) + ",";
    payload += "\"temperature\":" + String(validTemp, 1) + ",";
    payload += "\"humidity\":" + String(validHum, 1);
    payload += "}";

    Serial.println("Payload: " + payload);
    putJson(String(FIREBASE_HOST) + "/sensor/current.json" + authQuery(), payload);
  }

  // 2. Ganti Halaman OLED tiap 3 detik
  if (millis() - lastPageSwap > 3000) {
    currentPage = !currentPage;
    lastPageSwap = millis();
  }

  display.clearDisplay();
  display.setTextColor(SH110X_WHITE);

  if (currentPage == 0) {
    display.setTextSize(1);
    display.setCursor(20, 0);
    display.println("[ SUHU & HUMI ]");
    display.drawFastHLine(0, 10, 128, SH110X_WHITE);

    display.setTextSize(2);
    display.setCursor(0, 18);
    display.print("T:");
    if (isnan(temp)) display.print("ERR");
    else { display.print(temp, 1); display.print("C"); }

    display.setCursor(0, 42);
    display.print("H:");
    if (isnan(hum)) display.print("ERR");
    else { display.print(hum, 1); display.print("%"); }
  } else {
    display.setTextSize(1);
    display.setCursor(15, 0);
    display.println("[ AIR QUALITY ]");
    display.drawFastHLine(0, 10, 128, SH110X_WHITE);

    display.setTextSize(2);
    display.setCursor(0, 18);
    display.print("CO2:");
    display.print((int)ppmCO2);

    display.setTextSize(2);
    display.setCursor(0, 42);
    display.print("CO :");
    display.print((int)ppmCO);
  }

  display.display();
  delay(100);
}