#include <WiFi.h>
#include <FirebaseESP32.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <LiquidCrystal_I2C.h>
#include <UniversalTelegramBot.h>
#include <WiFiClientSecure.h>

// Konfigurasi WiFi
const char* ssid = "NAMA_WIFI";
const char* password = "PASSWORD_WIFI";

// Konfigurasi Firebase
#define FIREBASE_HOST "kolam-koi-27f35-default-rtdb.firebaseio.com"
#define FIREBASE_AUTH "API_KEY_FIREBASE"
FirebaseData firebaseData;

// Konfigurasi MQTT
const char* mqtt_server = "q051f088.ala.dedicated.gcp.emqxcloud.com";
const int mqtt_port = 8883;
const char* mqtt_user = "admin1";
const char* mqtt_pass = "admin1";
WiFiClient espClient;
PubSubClient client(espClient);

// Konfigurasi Telegram
#define BOT_TOKEN "TELEGRAM_BOT_TOKEN"
#define CHAT_ID "TELEGRAM_CHAT_ID"
WiFiClientSecure secured_client;
UniversalTelegramBot bot(BOT_TOKEN, secured_client);

// Konfigurasi Sensor
#define ONE_WIRE_BUS 15
#define PH_PIN 34
#define TDS_PIN 35
#define TURBIDITY_PIN 32
#define RELAY_PIN 13
#define BUZZER_PIN 19

OneWire oneWire(ONE_WIRE_BUS);
DallasTemperature sensors(&oneWire);
LiquidCrystal_I2C lcd(0x27, 20, 4);

// Variabel Kalibrasi
const float PH_NEUTRAL_VOLTAGE = 2.5;
const float PH_SLOPE = -3.5;
const float TDS_FACTOR = 0.5;
const float TEMP_COEFFICIENT = 0.02;
const float CLEAR_WATER_VOLTAGE = 2.5;
const float NTU_FACTOR = 1.0;

// Variabel Global
float temperature = 0;
float pHValue = 7.0;
float tdsValue = 0;
float turbidityValue = 0;
float salinityValue = 0;
float oxygenValue = 0;
bool relayState = false;

void setup() {
  Serial.begin(115200);
  
  // Inisialisasi Sensor
  sensors.begin();
  pinMode(RELAY_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(RELAY_PIN, LOW);
  
  // Inisialisasi LCD
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("Sistem Monitoring");
  lcd.setCursor(0, 1);
  lcd.print("Kolam Ikan Koi");
  
  // Koneksi WiFi
  connectToWiFi();
  
  // Koneksi MQTT
  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(callback);
  
  // Koneksi Firebase
  Firebase.begin(FIREBASE_HOST, FIREBASE_AUTH);
  Firebase.reconnectWiFi(true);
  
  // Koneksi Telegram
  secured_client.setCACert(TELEGRAM_CERTIFICATE_ROOT);
}

void loop() {
  // Baca sensor
  readSensors();
  
  // Hitung parameter turunan
  calculateDerivedParams();
  
  // Tampilkan di LCD
  displayLCD();
  
  // Kirim data ke Firebase dan MQTT
  sendData();
  
  // Cek notifikasi Telegram
  handleTelegramMessages();
  
  // Cek kondisi kritis
  checkCriticalConditions();
  
  delay(10000); // Delay 10 detik
}

void connectToWiFi() {
  WiFi.begin(ssid, password);
  lcd.setCursor(0, 2);
  lcd.print("Connecting WiFi");
  
  for (int i = 0; i < 20 && WiFi.status() != WL_CONNECTED; i++) {
    delay(500);
    lcd.print(".");
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    lcd.setCursor(0, 3);
    lcd.print("WiFi Connected!   ");
  } else {
    lcd.setCursor(0, 3);
    lcd.print("WiFi Failed!      ");
  }
}

void reconnectMQTT() {
  while (!client.connected()) {
    if (client.connect("ESP32Client", mqtt_user, mqtt_pass)) {
      client.subscribe("Koi/Koi_pond/control");
    } else {
      delay(5000);
    }
  }
}

void callback(char* topic, byte* payload, unsigned int length) {
  // Handle incoming MQTT messages
}

void readSensors() {
  // Baca suhu
  sensors.requestTemperatures();
  temperature = sensors.getTempCByIndex(0);
  
  // Baca pH
  int phRaw = analogRead(PH_PIN);
  float voltage = phRaw * (3.3 / 4095.0);
  pHValue = 7.0 + ((voltage - PH_NEUTRAL_VOLTAGE) / PH_SLOPE);
  
  // Baca TDS
  float tdsRaw = 0;
  for (int i = 0; i < 10; i++) {
    tdsRaw += analogRead(TDS_PIN);
    delay(10);
  }
  float avgVoltage = (tdsRaw / 10) * (3.3 / 4095.0);
  float compensationCoeff = 1.0 + TEMP_COEFFICIENT * (temperature - 25.0);
  float compensationVoltage = avgVoltage / compensationCoeff;
  tdsValue = (133.42 * pow(compensationVoltage, 3) - 255.86 * pow(compensationVoltage, 2) + 857.39 * compensationVoltage) * TDS_FACTOR;
  
  // Baca kekeruhan
  float turbidityRaw = 0;
  for (int i = 0; i < 10; i++) {
    turbidityRaw += analogRead(TURBIDITY_PIN);
    delay(10);
  }
  float turbidityVoltage = (turbidityRaw / 10) * (3.3 / 4095.0);
  turbidityValue = abs((turbidityVoltage - CLEAR_WATER_VOLTAGE) * NTU_FACTOR * 1000);
}

void calculateDerivedParams() {
  // Hitung salinitas (ppt)
  salinityValue = tdsValue * 0.0005;
  
  // Hitung kadar oksigen terlarut (mg/L)
  float T = temperature + 273.15;
  float A = 139.34411;
  float B = 1.575701e5;
  float C = 6.642308e7;
  float D = 1.243800e10;
  float lnDO = A - (B/T) + (C * log(T)/T) - (D/T/T);
  oxygenValue = exp(lnDO);
}

void displayLCD() {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Suhu: " + String(temperature, 1) + "C pH: " + String(pHValue, 1));
  
  lcd.setCursor(0, 1);
  lcd.print("TDS: " + String(tdsValue, 0) + "ppm NTU: " + String(turbidityValue, 0));
  
  lcd.setCursor(0, 2);
  lcd.print("Salinitas: " + String(salinityValue, 2) + "ppt");
  
  lcd.setCursor(0, 3);
  lcd.print("Oksigen: " + String(oxygenValue, 2) + "mg/L");
}

void sendData() {
  // Kirim ke Firebase
  if (Firebase.ready()) {
    Firebase.setFloat(firebaseData, "/sensor_data/suhu", temperature);
    Firebase.setFloat(firebaseData, "/sensor_data/pH", pHValue);
    Firebase.setFloat(firebaseData, "/sensor_data/tds", tdsValue);
    Firebase.setFloat(firebaseData, "/sensor_data/turbidity", turbidityValue);
    Firebase.setFloat(firebaseData, "/sensor_data/salinity", salinityValue);
    Firebase.setFloat(firebaseData, "/sensor_data/oxygen", oxygenValue);
  }
  
  // Kirim ke MQTT
  if (!client.connected()) {
    reconnectMQTT();
  }
  
  String payload = "{\"suhu\":" + String(temperature) + 
                  ",\"pH\":" + String(pHValue) + 
                  ",\"tds\":" + String(tdsValue) + 
                  ",\"turbidity\":" + String(turbidityValue) + 
                  ",\"salinity\":" + String(salinityValue) + 
                  ",\"oxygen\":" + String(oxygenValue) + "}";
  
  client.publish("Koi/Koi_pond/data", payload.c_str());
}

void handleTelegramMessages() {
  int newMessages = bot.getUpdates(bot.last_message_received + 1);
  
  for (int i = 0; i < newMessages; i++) {
    String chat_id = String(bot.messages[i].chat_id);
    String text = bot.messages[i].text;
    
    if (text == "/start") {
      String welcome = "Selamat datang di Sistem Monitoring Kolam Koi\n";
      welcome += "Gunakan perintah berikut:\n";
      welcome += "/status - Lihat status terkini\n";
      welcome += "/relay_on - Nyalakan pompa\n";
      welcome += "/relay_off - Matikan pompa\n";
      welcome += "/help - Bantuan";
      bot.sendMessage(chat_id, welcome);
    }
    else if (text == "/status") {
      String statusMsg = "Status Kolam Koi:\n";
      statusMsg += "Suhu: " + String(temperature, 1) + "°C\n";
      statusMsg += "pH: " + String(pHValue, 1) + "\n";
      statusMsg += "TDS: " + String(tdsValue, 0) + " ppm\n";
      statusMsg += "Kekeruhan: " + String(turbidityValue, 0) + " NTU\n";
      statusMsg += "Salinitas: " + String(salinityValue, 2) + " ppt\n";
      statusMsg += "Oksigen: " + String(oxygenValue, 2) + " mg/L";
      bot.sendMessage(chat_id, statusMsg);
    }
    else if (text == "/relay_on") {
      digitalWrite(RELAY_PIN, HIGH);
      relayState = true;
      bot.sendMessage(chat_id, "Pompa diaktifkan");
    }
    else if (text == "/relay_off") {
      digitalWrite(RELAY_PIN, LOW);
      relayState = false;
      bot.sendMessage(chat_id, "Pompa dimatikan");
    }
    else if (text == "/help") {
      bot.sendMessage(chat_id, "Hubungi admin untuk bantuan lebih lanjut");
    }
  }
}

void checkCriticalConditions() {
  // Cek pH tinggi
  if (pHValue > 8.0) {
    digitalWrite(BUZZER_PIN, HIGH);
    digitalWrite(RELAY_PIN, HIGH); // Aktifkan pompa untuk menurunkan pH
    delay(10000); // Pompa aktif selama 10 detik
    digitalWrite(RELAY_PIN, LOW);
    
    // Kirim notifikasi Telegram
    String alertMsg = "⚠️ PERINGATAN! pH Tinggi ⚠️\n";
    alertMsg += "pH saat ini: " + String(pHValue, 1) + "\n";
    alertMsg += "Pompa telah diaktifkan selama 10 detik";
    bot.sendMessage(CHAT_ID, alertMsg);
  }
  
  // Cek suhu tinggi
  if (temperature > 30.0) {
    digitalWrite(BUZZER_PIN, HIGH);
    delay(1000);
    digitalWrite(BUZZER_PIN, LOW);
    
    // Kirim notifikasi Telegram
    String alertMsg = "⚠️ PERINGATAN! Suhu Tinggi ⚠️\n";
    alertMsg += "Suhu saat ini: " + String(temperature, 1) + "°C";
    bot.sendMessage(CHAT_ID, alertMsg);
  }
  
  digitalWrite(BUZZER_PIN, LOW);
}