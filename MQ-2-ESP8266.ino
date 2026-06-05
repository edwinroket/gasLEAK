#include <ESP8266WiFi.h>
#include <PubSubClient.h>

#define MQ2_PIN A0

#define LED_GREEN 5     // GPIO5  (D1)
#define LED_RED   4     // GPIO4  (D2)
#define BUZZER    14    // GPIO14 (D5)

#define LEVEL_SAFE     300
#define LEVEL_WARNING  500
#define LEVEL_DANGER   700

// Variables para parpadeo local
unsigned long lastBlink = 0;
bool blinkState = false;

// Variables para control de tiempo no bloqueante
unsigned long lastMQTTAttempt = 0;
unsigned long lastPublish = 0;

// ---------- MQTT + WiFi ----------
const char* ssid = "localhost";
const char* password = "sandra0505";
const char* mqtt_server = "broker.hivemq.com";
const int   mqtt_port = 1883;
const char* mqtt_topic = "gasleak/florida/1532";

WiFiClient espClient;
PubSubClient client(espClient);

// RECONEXIÓN NO BLOQUEANTE: Se evalúa de manera asíncrona
bool reconnectMQTTNonBlocking() {
  if (!client.connected()) {
    if (millis() - lastMQTTAttempt > 5000) { // Reintenta cada 5 segundos máximo
      lastMQTTAttempt = millis();
      Serial.print("Intentando conexión MQTT asíncrona... ");
      String clientId = "ESP8266-" + String(random(0xffff), HEX);
      
      if (client.connect(clientId.c_str())) {
        Serial.println("Conectado con éxito");
        return true;
      } else {
        Serial.print("Falló, rc=");
        Serial.println(client.state());
      }
    }
    return false; // No se pudo conectar pero no congeló el loop
  }
  return true;
}

void setup() {
  Serial.begin(115200);

  pinMode(LED_GREEN, OUTPUT);
  pinMode(LED_RED, OUTPUT);
  pinMode(BUZZER, OUTPUT);

  // Estado inicial seguro
  digitalWrite(LED_GREEN, HIGH);
  digitalWrite(LED_RED, LOW);
  digitalWrite(BUZZER, LOW);

  // NOTA: Para producción real con el MQ2, considera omitir las lecturas 
  // en el loop durante los primeros 30-60 segundos de encendido de la placa.

  // Conexión WiFi inicial
  WiFi.begin(ssid, password);
  Serial.print("Conectando WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi conectado");

  client.setServer(mqtt_server, mqtt_port);
}

void loop() {
  // ---------- RF01 y RF02: LECTURA Y FILTRADO ACUMULATIVO ----------
  static int lecturasConsistentes = 0;
  int lecturaCruda = analogRead(MQ2_PIN);
  static int gasEstabilizado = 0;

  // Lógica de filtrado de picos: el gas debe mantenerse arriba para cambiar el estado global
  if (lecturaCruda >= LEVEL_WARNING) {
    lecturasConsistentes++;
    if (lecturasConsistentes >= 5) { // Requiere 5 lecturas consecutivas altas (aprox 250ms)
      gasEstabilizado = lecturaCruda;
    }
  } else {
    lecturasConsistentes = 0;
    gasEstabilizado = lecturaCruda; // Si baja, cae de inmediato por seguridad
  }

  Serial.print("Gas Crudo: "); Serial.print(lecturaCruda);
  Serial.print(" | Gas Filtrado: "); Serial.println(gasEstabilizado);

  // ---------- LÓGICA LOCAL (CRÍTICA - NUNCA SE DETIENE) ----------
  if (gasEstabilizado < LEVEL_SAFE) {
    digitalWrite(LED_GREEN, HIGH);
    digitalWrite(LED_RED, LOW);
    digitalWrite(BUZZER, LOW);
  }
  else if (gasEstabilizado < LEVEL_WARNING) {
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

  // ---------- MQTT ASÍNCRONO (GESTIÓN DE RED SEPARADA) ----------
  if (WiFi.status() == WL_CONNECTED) {
    
    // Si se conecta, ejecuta su ciclo interno, si falla no interrumpe el loop
    if (reconnectMQTTNonBlocking()) {
      client.loop();

      if (millis() - lastPublish > 1000) {
        lastPublish = millis();

        char payload[8];
        snprintf(payload, sizeof(payload), "%d", gasEstabilizado);
        client.publish(mqtt_topic, payload);
      }
    }
  }

  delay(50); // Mantiene una tasa de muestreo veloz
}
