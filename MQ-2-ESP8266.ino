#include <ESP8266WiFi.h>
#include <PubSubClient.h>

#define MQ2_PIN A0

#define LED_GREEN 5     // GPIO5  (D1)
#define LED_RED   4     // GPIO4  (D2)
#define BUZZER    14    // GPIO14 (D5)

#define LEVEL_SAFE     300
#define LEVEL_WARNING  500
#define LEVEL_DANGER   700

unsigned long lastBlink = 0;
bool blinkState = false;

// ---------- MQTT + WiFi ----------
const char* ssid = "localhost";
const char* password = "sandra0505";
const char* mqtt_server = "broker.hivemq.com";
const int   mqtt_port = 1883;
const char* mqtt_topic = "gasleak/florida/1532";

WiFiClient espClient;
PubSubClient client(espClient);

void reconnectMQTT() {
  while (!client.connected()) {
    Serial.print("Conectando MQTT... ");
    String clientId = "ESP8266-" + String(random(0xffff), HEX);

    if (client.connect(clientId.c_str())) {
      Serial.println("OK");
    } else {
      Serial.print("Error rc=");
      Serial.print(client.state());
      Serial.println(" reintento en 3s");
      delay(3000);
    }
  }
}

void setup() {
  Serial.begin(115200);

  pinMode(LED_GREEN, OUTPUT);
  pinMode(LED_RED, OUTPUT);
  pinMode(BUZZER, OUTPUT);

  digitalWrite(LED_GREEN, HIGH);
  digitalWrite(LED_RED, LOW);
  digitalWrite(BUZZER, LOW);

  delay(3000); // calentamiento inicial del MQ-2

 // WiFi
  WiFi.begin(ssid, password);
  Serial.print("Conectando WiFi");

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println("\nWiFi conectado");
  Serial.println(WiFi.localIP());

  // MQTT
  client.setServer(mqtt_server, mqtt_port);
}

void loop() {

  // ---------- MEDICIÓN SIEMPRE ----------
  int gas = analogRead(MQ2_PIN);

  Serial.print("Gas: ");
  Serial.println(gas);

  // ---------- LÓGICA LOCAL (CRÍTICA) ----------
  if (gas < LEVEL_SAFE) {
    digitalWrite(LED_GREEN, HIGH);
    digitalWrite(LED_RED, LOW);
    digitalWrite(BUZZER, LOW);
  }
  else if (gas < LEVEL_WARNING) {
    digitalWrite(LED_GREEN, LOW);

    if (millis() - lastBlink > 1000) {
      lastBlink = millis();
      blinkState = !blinkState;
      digitalWrite(LED_RED, blinkState);
      digitalWrite(BUZZER, blinkState);
    }
  }
  else {
    digitalWrite(LED_GREEN, LOW);
    digitalWrite(LED_RED, HIGH);

    if (millis() - lastBlink > 200) {
      lastBlink = millis();
      blinkState = !blinkState;
      digitalWrite(BUZZER, blinkState);
    }
  }

  // ---------- MQTT (NO BLOQUEANTE) ----------
  if (WiFi.status() == WL_CONNECTED) {

    if (!client.connected()) {
      reconnectMQTT();   // intenta, pero no bloquea seguridad
    }

    client.loop();

    static unsigned long lastPublish = 0;
    if (millis() - lastPublish > 1000) {
      lastPublish = millis();

      char payload[8];
      snprintf(payload, sizeof(payload), "%d", gas);
      client.publish(mqtt_topic, payload);
    }
  }

  delay(50); // respuesta rápida al gas
}