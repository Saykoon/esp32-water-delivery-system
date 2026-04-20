/*
 * =============================================================================
 * ESP32 - STEROWANIE POMPĄ WODNĄ
 * System doprowadzania wody 2 - Wersja porcjowa
 * =============================================================================
 *
 * OPIS:
 * Ten moduł steruje pompą wodną na podstawie danych z czujnika poziomu.
 * Używa systemu PORCJOWEGO - oblicza ile porcji potrzeba aby osiągnąć
 * poziom docelowy i pompuje przez odpowiedni czas.
 *
 * ALGORYTM PORCJOWANIA:
 * 1. Odbierz poziom wody z czujnika przez MQTT
 * 2. Oblicz deficyt: LEVEL_TARGET - aktualny_poziom
 * 3. Oblicz liczbę porcji: ceil(deficyt / PORTION_UNITS)
 * 4. Pompuj przez: liczba_porcji × PORTION_DURATION
 *
 * KOMUNIKACJA MQTT:
 * - Subskrybuje: water/sensor/level (poziom wody od czujnika)
 * - Publikuje: water/pump/status (ON/OFF/ready)
 *
 * HARDWARE:
 * - GPIO27: Wyjście na przekaźnik sterujący pompą
 * - GPIO25: Niebieska LED - sygnalizacja pracy pompy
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
const char* mqtt_server = "broker.hivemq.com";       // Publiczny broker MQTT
const int mqtt_port = 1883;                           // Port MQTT (bez SSL)
const char* mqtt_topic_subscribe = "water/sensor/level";  // Topic z poziomem wody
const char* mqtt_topic_pump_status = "water/pump/status"; // Topic statusu pompy

// =============================================================================
// KONFIGURACJA PINÓW
// =============================================================================
const int PUMP_PIN = 27;       // Pin sterujący przekaźnikiem pompy
const int LED_PUMP_PIN = 25;   // Niebieska LED - sygnalizacja pracy pompy

// =============================================================================
// PARAMETRY PORCJOWANIA
// =============================================================================
// 1 porcja = 5 sekund pompowania = 1000 jednostek wody
// (czujnik symuluje +200 jednostek/s, więc 5s × 200 = 1000)
const unsigned long PORTION_DURATION = 5000;  // Czas jednej porcji w ms
const int PORTION_UNITS = 1000;               // Ile jednostek wody dodaje 1 porcja

// =============================================================================
// PROGI POZIOMÓW WODY (muszą być zsynchronizowane z czujnikiem!)
// =============================================================================
const int LEVEL_LOW = 1000;      // Niski poziom - sygnalizacja alarmu
const int LEVEL_TARGET = 1900;   // Poziom docelowy - pompuj do tego poziomu

// =============================================================================
// ZMIENNE STANU POMPY
// =============================================================================
bool pumpRunning = false;              // Czy pompa aktualnie pracuje
unsigned long pumpStartTime = 0;       // Kiedy pompa została włączona
unsigned long totalPumpTime = 0;       // Ile czasu ma pompować (suma porcji)
int currentWaterLevel = 0;             // Ostatni odebrany poziom wody

WiFiClient espClient;
PubSubClient client(espClient);

// =============================================================================
// DEKLARACJE FUNKCJI (forward declarations)
// =============================================================================
void addPortions(int count);
void startPump();
void stopPump();
int calculatePortionsNeeded(int currentLevel);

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
// FUNKCJA: Oblicz ile porcji potrzeba do osiągnięcia poziomu docelowego
// =============================================================================
int calculatePortionsNeeded(int currentLevel) {
  // Oblicz ile jednostek brakuje do poziomu docelowego
  int deficit = LEVEL_TARGET - currentLevel;

  // Jeśli już osiągnięto poziom - nie potrzeba porcji
  if (deficit <= 0) return 0;

  // Zaokrąglij w górę: ceil(deficit / PORTION_UNITS)
  // Wzór: (a + b - 1) / b daje ceiling dla liczb całkowitych
  int portions = (deficit + PORTION_UNITS - 1) / PORTION_UNITS;

  return portions;
}

// =============================================================================
// FUNKCJA: Dodaj porcje do pompowania
// =============================================================================
void addPortions(int count) {
  if (count <= 0) return;

  // Ustaw całkowity czas pompowania
  totalPumpTime = count * PORTION_DURATION;

  Serial.print(">>> Obliczono porcji: ");
  Serial.print(count);
  Serial.print(" | Laczny czas pompowania: ");
  Serial.print(totalPumpTime / 1000);
  Serial.println(" sekund");

  // Uruchom pompę jeśli nie pracuje
  if (!pumpRunning) {
    startPump();
  }
}

// =============================================================================
// FUNKCJA: Włącz pompę
// =============================================================================
void startPump() {
  if (!pumpRunning) {
    pumpRunning = true;
    pumpStartTime = millis();

    // Włącz przekaźnik i LED
    digitalWrite(PUMP_PIN, HIGH);
    digitalWrite(LED_PUMP_PIN, HIGH);

    Serial.println(">>> POMPA WLACZONA - pompowanie porcjowe");

    // Poinformuj czujnik przez MQTT
    if (client.connected()) {
      client.publish(mqtt_topic_pump_status, "ON");
    }
  }
}

// =============================================================================
// FUNKCJA: Wyłącz pompę
// =============================================================================
void stopPump() {
  if (pumpRunning) {
    pumpRunning = false;
    totalPumpTime = 0;

    // Wyłącz przekaźnik i LED
    digitalWrite(PUMP_PIN, LOW);
    digitalWrite(LED_PUMP_PIN, LOW);

    Serial.println(">>> POMPA WYLACZONA");

    // Poinformuj czujnik przez MQTT
    if (client.connected()) {
      client.publish(mqtt_topic_pump_status, "OFF");
    }
  }
}

// =============================================================================
// FUNKCJA: Sprawdź timer pompowania
// =============================================================================
void checkPumpTimer() {
  if (!pumpRunning) return;

  unsigned long elapsed = millis() - pumpStartTime;

  // Sprawdź czy czas pompowania minął
  if (elapsed >= totalPumpTime) {
    Serial.println(">>> Zakonczono pompowanie");
    stopPump();
  }
}

// =============================================================================
// FUNKCJA: Callback MQTT - odbiera poziom wody od czujnika
// =============================================================================
void callback(char* topic, byte* payload, unsigned int length) {
  // Konwertuj payload na String
  String message = "";
  for (int i = 0; i < length; i++) {
    message += (char)payload[i];
  }

  Serial.print("MQTT [");
  Serial.print(topic);
  Serial.print("]: ");
  Serial.println(message);

  // Obsłuż poziom wody z czujnika
  if (String(topic) == mqtt_topic_subscribe) {
    currentWaterLevel = message.toInt();

    Serial.print(">>> Aktualny poziom wody: ");
    Serial.println(currentWaterLevel);

    // Jeśli poziom niski i pompa NIE pracuje - oblicz i dodaj porcje
    // Gdy pompa już pracuje - ignoruj nowe wiadomości (czekaj na zakończenie)
    if (currentWaterLevel < LEVEL_TARGET && !pumpRunning) {
      int portionsNeeded = calculatePortionsNeeded(currentWaterLevel);

      Serial.print(">>> Deficyt: ");
      Serial.print(LEVEL_TARGET - currentWaterLevel);
      Serial.print(" jednostek | Potrzebne porcje: ");
      Serial.println(portionsNeeded);

      addPortions(portionsNeeded);
    }
  }
}

// =============================================================================
// FUNKCJA: Reconnect do brokera MQTT
// =============================================================================
void reconnect() {
  while (!client.connected()) {
    Serial.print("Laczenie z MQTT brokerem...");

    // Generuj unikalny ID klienta
    String clientId = "ESP32_WaterPump_";
    clientId += String(random(0xffff), HEX);

    if (client.connect(clientId.c_str())) {
      Serial.println("polaczono");

      // Subskrybuj topic z poziomem wody
      client.subscribe(mqtt_topic_subscribe);

      // Poinformuj że pompa jest gotowa
      client.publish(mqtt_topic_pump_status, "ready");
      Serial.println("Oczekiwanie na komunikat z czujnika poziomu wody...");
    } else {
      Serial.print("blad, rc=");
      Serial.print(client.state());
      Serial.println(" ponowna proba za 5s");
      delay(5000);
    }
  }
}

// =============================================================================
// FUNKCJA: Setup - inicjalizacja systemu
// =============================================================================
void setup() {
  Serial.begin(115200);

  // Konfiguracja pinów
  pinMode(PUMP_PIN, OUTPUT);
  pinMode(LED_PUMP_PIN, OUTPUT);

  // Wyłącz pompę i LED na start
  digitalWrite(PUMP_PIN, LOW);
  digitalWrite(LED_PUMP_PIN, LOW);

  Serial.println("========================================");
  Serial.println("ESP32 - Sterowanie pompa wodna");
  Serial.println("System doprowadzania wody 2");
  Serial.println("Wersja: PORCJOWA");
  Serial.println("========================================");

  // Połącz z siecią i MQTT
  setup_wifi();
  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(callback);

  Serial.println("System sterowania pompa gotowy");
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

  // Sprawdzaj timer pompowania (włącznie z wysyłaniem statusu)
  checkPumpTimer();

  // Mały delay dla stabilności
  delay(50);
}
