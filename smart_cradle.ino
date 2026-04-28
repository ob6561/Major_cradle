#include <DHT.h>
#include <ESP32Servo.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <ESPmDNS.h>

/* -------- PIN DEFINITIONS -------- */
#define DHTPIN        4
#define DHTTYPE       DHT11
#define MOISTURE_PIN  32
#define SOUND_PIN     33
#define SERVO_PIN     18

/* -------- WIFI CONFIG -------- */
const char* WIFI_SSID     = "OnePlus 10R 5G";
const char* WIFI_PASSWORD = "12345678";
String SERVER_URL = "";

/* -------- OBJECTS -------- */
DHT dht(DHTPIN, DHTTYPE);
Servo cradleServo;

/* -------- CONFIG -------- */
const int SAMPLE_WINDOW_MS = 50;
const int CRY_AMPLITUDE    = 300;
bool crying    = false;
bool wasCrying = false;

/* -------- HELPER: Peak-to-peak amplitude -------- */
int readSoundAmplitude() {
  unsigned long start = millis();
  int maxVal = 0, minVal = 4095;
  while (millis() - start < SAMPLE_WINDOW_MS) {
    int sample = analogRead(SOUND_PIN);
    if (sample > maxVal) maxVal = sample;
    if (sample < minVal) minVal = sample;
  }
  return (maxVal - minVal);
}

/* -------- HELPER: Resolve server IP via mDNS -------- */
void resolveMDNS() {
  Serial.println("Resolving cradle.local via mDNS...");

  if (!MDNS.begin("esp32-cradle")) {
    Serial.println("mDNS init failed — will retry in loop");
    return;
  }

  IPAddress serverIP;
  int attempts = 0;

  while (attempts < 10) {
    serverIP = MDNS.queryHost("cradle");
    if (serverIP != INADDR_NONE) {
      SERVER_URL = "http://" + serverIP.toString() + ":3000/data";
      Serial.println("Server resolved: " + SERVER_URL);
      return;
    }
    Serial.print("mDNS lookup attempt ");
    Serial.print(attempts + 1);
    Serial.println("/10 failed, retrying...");
    delay(1000);
    attempts++;
  }

  Serial.println("Could not resolve cradle.local — is the Node.js server running?");
}

/* -------- HELPER: Send data to server -------- */
void postData(float temp, int moisture, int amplitude, bool crying, bool servoActive) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi disconnected — skipping POST");
    return;
  }

  if (SERVER_URL == "") {
    Serial.println("Server URL not resolved — retrying mDNS...");
    resolveMDNS();   // auto-retry if URL was never resolved
    return;
  }

  HTTPClient http;
  http.begin(SERVER_URL);
  http.addHeader("Content-Type", "application/json");

  StaticJsonDocument<200> doc;
  doc["temperature"] = temp;
  doc["moisture"]    = moisture;
  doc["amplitude"]   = amplitude;
  doc["crying"]      = crying;
  doc["servoActive"] = servoActive;

  String body;
  serializeJson(doc, body);

  int responseCode = http.POST(body);
  if (responseCode > 0) {
    Serial.println("POST OK: " + String(responseCode));
  } else {
    Serial.println("POST failed: " + http.errorToString(responseCode));
    SERVER_URL = "";   // force mDNS re-resolve on next loop
  }
  http.end();
}

void setup() {
  Serial.begin(9600);
  dht.begin();

  cradleServo.attach(SERVO_PIN);
  cradleServo.write(90);

  /* ---- Connect WiFi ---- */
  Serial.print("Connecting to WiFi");
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi Connected! IP: " + WiFi.localIP().toString());

  /* ---- Resolve server via mDNS ---- */
  resolveMDNS();

  Serial.println("Smart Cradle System Started");
}

void loop() {
  float temperature   = dht.readTemperature();
  int   moistureValue = analogRead(MOISTURE_PIN);
  int   amplitude     = readSoundAmplitude();

  crying = (amplitude > CRY_AMPLITUDE);
  bool servoActive = false;

  /* ---- Serial Monitor ---- */
  Serial.print("Temperature: "); Serial.print(temperature);
  Serial.print(" °C | Moisture: "); Serial.print(moistureValue);
  Serial.print(" | Amplitude: "); Serial.print(amplitude);
  Serial.print(" | Crying: "); Serial.println(crying ? "YES" : "NO");

  /* ---- Servo Control ---- */
  if (crying) {
    servoActive = true;
    Serial.println("Crying Detected! Swinging Cradle...");
    cradleServo.write(30);  delay(250);
    cradleServo.write(180); delay(150);
    cradleServo.write(105); delay(300);
    cradleServo.write(90);
  }

  /* ---- Send to Dashboard ---- */
  postData(temperature, moistureValue, amplitude, crying, servoActive);

  delay(2000);
}
