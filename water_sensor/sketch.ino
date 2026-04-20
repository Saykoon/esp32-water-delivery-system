/*
 * =============================================================================
 * ESP32 - CZUJNIK POZIOMU WODY
 * System doprowadzania wody 2 - Wersja porcjowa
 * =============================================================================
 *
 * OPIS:
 * Ten moduł monitoruje poziom wody w zbiorniku i wysyła dane przez MQTT.
 * Symuluje również zachowanie zbiornika (napełnianie przez pompę, ubywanie wody).
 *
 * KOMUNIKACJA MQTT:
 * - Publikuje: water/sensor/level (poziom wody 0-4095)
 * - Publikuje: water/sensor/status (CRITICAL_LOW, LOW, NORMAL, HIGH)
 * - Subskrybuje: water/pump/status (ON/OFF od pompy)
 *
 * HARDWARE:
 * - GPIO34: Wejście analogowe czujnika (potencjometr w symulacji)
 * - GPIO25: Czerwona LED - sygnalizacja niskiego poziomu
 * - GPIO26: Zielona LED - sygnalizacja normalnego poziomu
 *
 * =============================================================================
 */

#include <WiFi.h>
#include <PubSubClient.h>

// =============================================================================
// KONFIGURACJA SIECI
// =============================================================================
const char* ssid = "Wokwi-GUEST";           // Nazwa sieci WiFi (Wokwi wirtualna sieć)
const char* password = "";                   // Hasło WiFi (puste dla Wokwi)

// =============================================================================
// KONFIGURACJA MQTT
// =============================================================================
const char* mqtt_server = "broker.hivemq.com";  // Publiczny broker MQTT
const int mqtt_port = 1883;                      // Port MQTT (bez SSL)
const char* mqtt_topic_status = "water/sensor/status";  // Topic dla statusu słownego
const char* mqtt_topic_level = "water/sensor/level";    // Topic dla wartości liczbowej

// =============================================================================
// KONFIGURACJA PINÓW
// =============================================================================
const int WATER_SENSOR_PIN = 34;  // Pin ADC dla czujnika poziomu wody
const int LED_LOW_PIN = 25;       // Czerwona LED - niski poziom wody
const int LED_OK_PIN = 26;        // Zielona LED - poziom OK

// =============================================================================
// PROGI POZIOMÓW WODY (wartości ADC 0-4095)
// =============================================================================
const int LEVEL_LOW = 1000;       // Poniżej tego = CRITICAL_LOW
const int LEVEL_TARGET = 1900;    // Poziom docelowy (musi być zsynchronizowany z pompą!)
const int LEVEL_HIGH = 3500;      // Powyżej tego = HIGH

// =============================================================================
// ZMIENNE GLOBALNE
// =============================================================================
WiFiClient espClient;
PubSubClient client(espClient);

unsigned long lastMsg = 0;              // Czas ostatniej publikacji MQTT
int lastWaterLevel = -1;                // Poprzedni poziom (dla histerezy)

// Symulacja poziomu wody (zamiast prawdziwego czujnika)
int simulatedWaterLevel = 1500;         // Aktualny symulowany poziom
bool isPumpRunning = false;             // Czy pompa aktualnie pracuje (z MQTT)
unsigned long lastSimulation = 0;       // Czas ostatniej aktualizacji symulacji

// =============================================================================
// FUNKCJA: Połączenie z WiFi
// =============================================================================
void setup_wifi() {
  delay(10);
  Serial.println();
  Serial.print("Laczenie z WiFi: ");
  Serial.println(ssid);

  WiFi.begin(ssid, password);

  // Czekaj na połączenie
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println("");
  Serial.println("WiFi polaczone");
  Serial.print("Adres IP: ");
  Serial.println(WiFi.localIP());
}

// =============================================================================
// FUNKCJA: Reconnect do brokera MQTT
// =============================================================================
void reconnect() {
  while (!client.connected()) {
    Serial.print("Laczenie z MQTT brokerem...");

    // Generuj unikalny ID klienta
    String clientId = "ESP32_WaterSensor_";
    clientId += String(random(0xffff), HEX);

    if (client.connect(clientId.c_str())) {
      Serial.println("polaczono");

      // Poinformuj że czujnik jest online
      client.publish(mqtt_topic_status, "online");

      // Subskrybuj status pompy żeby wiedzieć kiedy pompuje
      client.subscribe("water/pump/status");
    } else {
      Serial.print("blad, rc=");
      Serial.print(client.state());
      Serial.println(" ponowna proba za 5s");
      delay(5000);
    }
  }
}

// =============================================================================
// FUNKCJA: Określ status słowny na podstawie poziomu wody
// =============================================================================
String getWaterLevelStatus(int level) {
  if (level < LEVEL_LOW) {
    return "CRITICAL_LOW";  // Krytycznie niski - pilne pompowanie
  } else if (level < LEVEL_TARGET) {
    return "LOW";           // Niski - wymaga pompowania
  } else if (level < LEVEL_HIGH) {
    return "NORMAL";        // Normalny - OK
  } else {
    return "HIGH";          // Wysoki - przepełnienie
  }
}

// =============================================================================
// FUNKCJA: Callback MQTT - odbiera wiadomości od pompy
// =============================================================================
void callback(char* topic, byte* payload, unsigned int length) {
  // Konwertuj payload na String
  String message = "";
  for (int i = 0; i < length; i++) {
    message += (char)payload[i];
  }

  // Obsłuż status pompy
  if (String(topic) == "water/pump/status") {
    // Reaguj tylko na konkretne komendy ON/OFF
    // Ignoruj inne wiadomości (np. "ready") żeby nie zakłócać symulacji
    if (message == "ON") {
      isPumpRunning = true;
      Serial.println("Status pompy: ON - rozpoczeto pompowanie");
    } else if (message == "OFF") {
      isPumpRunning = false;
      Serial.println("Status pompy: OFF - zakonczono pompowanie");
    }
  }
}

// =============================================================================
// FUNKCJA: Setup - inicjalizacja systemu
// =============================================================================
void setup() {
  Serial.begin(115200);

  // Konfiguracja pinów
  pinMode(WATER_SENSOR_PIN, INPUT);
  pinMode(LED_LOW_PIN, OUTPUT);
  pinMode(LED_OK_PIN, OUTPUT);

  // Wyłącz LEDy na start
  digitalWrite(LED_LOW_PIN, LOW);
  digitalWrite(LED_OK_PIN, LOW);

  Serial.println("========================================");
  Serial.println("ESP32 - Czujnik poziomu wody");
  Serial.println("System doprowadzania wody 2");
  Serial.println("========================================");

  // Połącz z siecią i MQTT
  setup_wifi();
  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(callback);

  // Ustaw początkowy poziom z potencjometru
  simulatedWaterLevel = analogRead(WATER_SENSOR_PIN);
  lastSimulation = millis();

  Serial.println("Czujnik gotowy do pracy");
  Serial.println("========================================");
}

// =============================================================================
// FUNKCJA: Główna pętla programu
// =============================================================================
void loop() {
  // Utrzymuj połączenie z MQTT
  if (!client.connected()) {
    reconnect();
  }
  client.loop();

  unsigned long now = millis();

  // ---------------------------------------------------------------------------
  // SYMULACJA: Aktualizuj poziom wody co 1 sekundę
  // ---------------------------------------------------------------------------
  if (now - lastSimulation >= 1000) {
    lastSimulation = now;

    if (isPumpRunning) {
      // Pompa włączona - poziom wody rośnie
      // 200 jednostek/s oznacza że 1 porcja (5s) = 1000 jednostek
      simulatedWaterLevel += 200;
    } else {
      // Pompa wyłączona - woda powoli ubywa (symulacja zużycia)
      simulatedWaterLevel -= 50;
    }

    // Ogranicz do zakresu ADC (0-4095)
    if (simulatedWaterLevel < 0) simulatedWaterLevel = 0;
    if (simulatedWaterLevel > 4095) simulatedWaterLevel = 4095;
  }

  // ---------------------------------------------------------------------------
  // PUBLIKACJA: Wysyłaj dane co 1 sekundę
  // ---------------------------------------------------------------------------
  if (now - lastMsg > 1000) {
    lastMsg = now;

    int waterLevel = simulatedWaterLevel;
    String status = getWaterLevelStatus(waterLevel);

    // Wyświetl na Serial Monitor
    Serial.print("Poziom wody: ");
    Serial.print(waterLevel);
    Serial.print(" | Status: ");
    Serial.print(status);
    Serial.print(" | Pompa: ");
    Serial.println(isPumpRunning ? "ON" : "OFF");

    // -------------------------------------------------------------------------
    // STEROWANIE LED: Sygnalizacja wizualna
    // -------------------------------------------------------------------------
    if (status == "CRITICAL_LOW" || status == "LOW") {
      digitalWrite(LED_LOW_PIN, HIGH);   // Czerwona LED ON
      digitalWrite(LED_OK_PIN, LOW);     // Zielona LED OFF
    } else {
      digitalWrite(LED_LOW_PIN, LOW);    // Czerwona LED OFF
      digitalWrite(LED_OK_PIN, HIGH);    // Zielona LED ON
    }

    // -------------------------------------------------------------------------
    // MQTT: Publikuj poziom wody
    // -------------------------------------------------------------------------
    // Gdy poziom niski - publikuj zawsze (pompa musi reagować)
    // Gdy poziom OK - publikuj tylko przy znaczącej zmianie (histereza > 50)
    if (status == "CRITICAL_LOW" || status == "LOW") {
      String levelMsg = String(waterLevel);
      client.publish(mqtt_topic_level, levelMsg.c_str());
      client.publish(mqtt_topic_status, status.c_str());
      lastWaterLevel = waterLevel;
    } else if (lastWaterLevel == -1 || abs(waterLevel - lastWaterLevel) > 50) {
      String levelMsg = String(waterLevel);
      client.publish(mqtt_topic_level, levelMsg.c_str());
      client.publish(mqtt_topic_status, status.c_str());
      lastWaterLevel = waterLevel;
    }
  }
}
