
#include <WiFi.h>
#include <Firebase_ESP_Client.h>
#include <time.h>

// --- KONFIGURASI WIFI & FIREBASE (Halaman 8) --- 
// Ganti dengan nama WiFi dan Password kamu
const char* ssid = "Xiaomi14T"; 
const char* password = "mintawifidong";

// Ganti dengan API Key dan URL Project Firebase kamu
#define API_KEY "AIzaSyCUJ1L8H9XxpmNYRHLyX1fAxWLEiR"
#define DATABASE_URL "https://tugas-m11-133ad-default-rtdb.firebaseio.com/" // Contoh: https://project-id.firebasedatabase.app/

// Ganti dengan Email dan Password Authentication di Firebase
#define USER_EMAIL "admin@gmail.com"
#define USER_PASSWORD "123456"

// --- DEFINISI PIN SENSOR (Halaman 8 & 9) --- [cite: 82, 93-99]
// Catatan: Pastikan pin yang kamu gunakan sesuai dengan rangkaian kabel
#define DHT_PIN 23
#define LDR_PIN 34    // Disarankan pakai Pin 34/35/36/39 untuk Analog di ESP32 saat WiFi aktif
#define SOIL_PIN 35   // Disarankan pakai Pin 34/35/36/39 untuk Analog di ESP32 saat WiFi aktif
#define PIR_PIN 19    
#define FLAME_PIN 18  
#define OBJECT_PIN 5  

// Objek Firebase
FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;

// Variable Helper
unsigned long lastSensorUpdate = 0;
const long sensorInterval = 2000; // Kirim data setiap 2 detik
String uid;

// NTP Server untuk waktu
const char* ntpServer = "pool.ntp.org";
const long  gmtOffset_sec = 7 * 3600; // WIB (GMT+7)
const int   daylightOffset_sec = 0;

// --- FUNGSI MENDAPATKAN WAKTU (Halaman 11) --- [cite: 160-181]
unsigned long getTimestamp() {
  time_t now;
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo)) {
    Serial.println("Gagal mendapat waktu NTP");
    return 0;
  }
  time(&now);
  return (unsigned long)now * 1000; // Convert ke milliseconds
}

// --- FUNGSI KONEKSI WIFI (Halaman 10) --- [cite: 141-155]
void connectWiFi() {
  WiFi.begin(ssid, password);
  Serial.print("Menghubungkan ke WiFi");
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED) {
    Serial.print(".");
    delay(500);
    if (millis() - start > 20000) { // Timeout 20 detik
       Serial.println("\nGagal terhubung WiFi, restart...");
       ESP.restart();
    }
  }
  Serial.println();
  Serial.println("WiFi Terhubung!");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());
}

void setup() {
  // --- BAGIAN SETUP (Halaman 9) --- [cite: 87-124]
  Serial.begin(115200);
  delay(100);
  Serial.println("\n=== SMART PLANT GREENHOUSE ===");
  
  // Setup Pin Mode
  pinMode(LDR_PIN, INPUT);
  pinMode(SOIL_PIN, INPUT);
  pinMode(PIR_PIN, INPUT);
  pinMode(FLAME_PIN, INPUT);
  pinMode(OBJECT_PIN, INPUT);
  
  // Connect WiFi
  connectWiFi();
  
  // Setup NTP Time
  configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);
  
  // Firebase Config
  config.api_key = API_KEY;
  config.database_url = DATABASE_URL;
  auth.user.email = USER_EMAIL;
  auth.user.password = USER_PASSWORD;
  
  // Token Status Callback
  config.token_status_callback = tokenStatusCallback;
  
  // Init Firebase
  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(true);
}

// --- FUNGSI BACA DAN KIRIM DATA (Halaman 11-13) --- [cite: 185-393]
void bacaDanKirimData() {
  Serial.println("\n--- PEMBACAAN SENSOR GREENHOUSE ---");
  
  // 1. Baca LDR (Cahaya)
  int rawLdr = analogRead(LDR_PIN);
  int lightLevel = map(rawLdr, 4095, 0, 0, 100); // 4095 gelap, 0 terang (sesuaikan jika terbalik)
  lightLevel = constrain(lightLevel, 0, 100);
  Serial.printf("Cahaya: %d%% (ADC: %d)\n", lightLevel, rawLdr);
  
  // 2. Baca Soil Moisture
  int rawSoil = analogRead(SOIL_PIN);
  int soilPercent = map(rawSoil, 4095, 0, 0, 100); // 4095 kering, 0 basah (sesuaikan sensor)
  soilPercent = constrain(soilPercent, 0, 100);
  Serial.printf("Kelembaban Tanah: %d%% (ADC: %d)\n", soilPercent, rawSoil);
  
  if (soilPercent < 40) {
    Serial.println("STATUS: KERING - Perlu penyiraman!");
  } else {
    Serial.println("STATUS: Kelembaban cukup");
  }

  // 3. Baca Sensor Digital
  bool motionDetected = digitalRead(PIR_PIN);
  bool flameDetected = digitalRead(FLAME_PIN);
  bool objectDetected = digitalRead(OBJECT_PIN); // Hati-hati object pin sering active LOW
  
  Serial.printf("Gerakan (PIR): %s\n", motionDetected ? "TERDETEKSI" : "Tidak ada");
  Serial.printf("Api: %s\n", flameDetected ? "TERDETEKSI" : "Aman");
  Serial.printf("Objek: %s\n", objectDetected ? "TERDETEKSI" : "Tidak ada");

  // --- KIRIM KE FIREBASE ---
  if (Firebase.ready()) {
    Serial.println("Mengirim data ke Firebase...");
    String basePath = "/greenhouse/sensors";
    bool allSuccess = true;

    // Kirim Light Level
    if (Firebase.RTDB.setInt(&fbdo, basePath + "/lightLevel", lightLevel)) {
      Serial.println(" -> lightLevel terkirim");
    } else {
      Serial.printf(" X lightLevel gagal: %s\n", fbdo.errorReason().c_str());
      allSuccess = false;
    }

    // Kirim Soil Moisture
    if (Firebase.RTDB.setInt(&fbdo, basePath + "/soilMoisture", soilPercent)) {
      Serial.println(" -> soilMoisture terkirim");
    } else {
      Serial.printf(" X soilMoisture gagal: %s\n", fbdo.errorReason().c_str());
      allSuccess = false;
    }

    // Kirim Motion
    if (Firebase.RTDB.setBool(&fbdo, basePath + "/motion", motionDetected)) {
      Serial.println(" -> motion terkirim");
    } else {
      allSuccess = false;
    }
    
    // Kirim Flame
    if (Firebase.RTDB.setBool(&fbdo, basePath + "/flame", flameDetected)) {
      Serial.println(" -> flame terkirim");
    } else {
      allSuccess = false;
    }
    
    // Kirim Object
    if (Firebase.RTDB.setBool(&fbdo, basePath + "/object", objectDetected)) {
      Serial.println(" -> object terkirim");
    } else {
      allSuccess = false;
    }

    // Kirim Timestamp
    unsigned long timestamp = getTimestamp();
    if (Firebase.RTDB.setDouble(&fbdo, basePath + "/timestamp", timestamp)) {
       Serial.println(" -> timestamp terkirim");
    } else {
       allSuccess = false;
    }

    if (allSuccess) {
      Serial.println("SUKSES: Semua data berhasil dikirim!");
    } else {
      Serial.println("GAGAL: Beberapa data gagal dikirim.");
    }
    
  } else {
    Serial.println("X Firebase belum siap, skip pengiriman.");
  }
}

void loop() {
  // --- BAGIAN LOOP (Halaman 10) --- [cite: 128-139]
  // Cek koneksi WiFi
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi terputus! Mencoba reconnect...");
    connectWiFi();
  }

  // Update sensor secara berkala (Non-blocking delay)
  unsigned long now = millis();
  if (now - lastSensorUpdate > sensorInterval) {
    lastSensorUpdate = now;
    bacaDanKirimData();
  }
}