#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <ESP32Servo.h>

#define PIN_SERVO      18
#define PIN_POT        34
#define PIN_RELAY      26
#define PIN_LED_GREEN   2
#define PIN_LED_RED     4
#define PIN_LED_BLUE   13
#define PIN_BUZZER     14
#define LIMIAR         70

const char* WIFI_SSID   = "Wokwi-GUEST";
const char* WIFI_PASS   = "";
const char* MQTT_BROKER = "6b2cbf03ac7a47509ad4878be7c0f97f.s1.eu.hivemq.cloud";
const int   MQTT_PORT   = 8883;
const char* MQTT_USER   = "gelykgg";
const char* MQTT_PASS   = "237Vino@";
const char* MQTT_TOPIC  = "fiap/iot/incendio/TAG-SETOR-B01/telemetria";
const char* MQTT_ALERT  = "fiap/iot/incendio/TAG-SETOR-B01/alerta";

const char* TAG   = "TAG-SETOR-B01";
const char* NOME  = "Sistema Anti-Incendio Industrial";
const char* TIPO  = "Detector Rotativo com Supressao";
const char* SETOR = "Linha de Producao - Setor B";
const char* LOCAL = "Planta Industrial SP";

WiFiClientSecure wifiClient;
PubSubClient     mqtt(wifiClient);
Servo servo;

int  ang = 0, dir = 1, pct = 0;
bool alarme = false, wifiOk = false, mqttOk = false;
unsigned long tSerial = 0, tServo = 0, tBuz = 0, tMQTT = 0;
static bool buzAlto = false;

void handleWifi() {
  static bool started = false;
  static unsigned long t0 = 0;
  if (wifiOk) return;
  if (!started) { WiFi.begin(WIFI_SSID, WIFI_PASS); started = true; t0 = millis(); return; }
  if (WiFi.status() == WL_CONNECTED) { wifiOk = true; Serial.println("[WiFi] Conectado!"); return; }
  if (millis() - t0 > 8000) { started = false; }
}

void handleMqtt() {
  static unsigned long last = 0;
  if (!wifiOk || mqttOk) return;
  if (millis() - last < 5000) return;
  last = millis();
  String id = "ESP32-Fire-" + String(random(0xffff), HEX);
  if (mqtt.connect(id.c_str(), MQTT_USER, MQTT_PASS)) {
    mqttOk = true;
    Serial.println("[MQTT] Conectado ao HiveMQ Cloud!");
  } else {
    Serial.println("[MQTT] Falhou rc=" + String(mqtt.state()));
  }
}

void publicar() {
  if (!mqttOk || !mqtt.connected()) { mqttOk = false; return; }
  StaticJsonDocument<300> doc;
  doc["tag"]    = TAG;
  doc["nome"]   = NOME;
  doc["tipo"]   = TIPO;
  doc["setor"]  = SETOR;
  doc["local"]  = LOCAL;
  doc["status"] = alarme ? "ALERTA" : "NORMAL";
  JsonObject m = doc.createNestedObject("medicoes");
  m["nivel_pct"]  = pct;
  m["limiar_pct"] = LIMIAR;
  m["servo_ang"]  = ang;
  m["bomba"]      = alarme;
  m["alarme"]     = alarme;
  char buf[300];
  serializeJson(doc, buf);
  const char* topic = alarme ? MQTT_ALERT : MQTT_TOPIC;
  bool ok = mqtt.publish(topic, buf);
  Serial.println(ok ? "[MQTT] Publicado!" : "[MQTT] Falha!");
  Serial.println(buf);
}

void setup() {
  Serial.begin(115200);
  Serial.println("\n========================================");
  Serial.println("  SISTEMA ANTI-INCENDIO - FIAP Sprint 1");
  Serial.println("========================================");
  pinMode(PIN_LED_GREEN, OUTPUT);
  pinMode(PIN_LED_RED,   OUTPUT);
  pinMode(PIN_LED_BLUE,  OUTPUT);
  pinMode(PIN_RELAY,     OUTPUT);
  pinMode(PIN_BUZZER,    OUTPUT);
  servo.attach(PIN_SERVO);
  servo.write(0);
  wifiClient.setInsecure();
  mqtt.setServer(MQTT_BROKER, MQTT_PORT);
  mqtt.setBufferSize(400);
  digitalWrite(PIN_LED_GREEN, HIGH); delay(300);
  digitalWrite(PIN_LED_RED,   HIGH); delay(300);
  digitalWrite(PIN_LED_BLUE,  HIGH); delay(300);
  digitalWrite(PIN_LED_GREEN, LOW);
  digitalWrite(PIN_LED_RED,   LOW);
  digitalWrite(PIN_LED_BLUE,  LOW);
  Serial.println("[Setup] Hardware OK! Monitorando...\n");
}

void loop() {
  handleWifi();
  handleMqtt();
  if (mqttOk) mqtt.loop();

  unsigned long t = millis();
  pct = map(analogRead(PIN_POT), 0, 4095, 0, 100);
  bool acima = (pct >= LIMIAR);

  if (acima && !alarme) {
    alarme = true;
    Serial.println(">>> ALERTA! Nivel: " + String(pct) + "% - BOMBA ATIVADA!");
    publicar();
  }
  if (!acima && alarme) {
    alarme = false;
    noTone(PIN_BUZZER);
    Serial.println(">>> Normal. Bomba desligada.");
  }

  if (t - tServo > 20) {
    tServo = t;
    ang += dir * 2;
    if (ang >= 180) { ang = 180; dir = -1; }
    if (ang <= 0)   { ang = 0;   dir =  1; }
    servo.write(ang);
  }

  digitalWrite(PIN_LED_GREEN, !alarme ? (t/600)%2 : LOW);
  digitalWrite(PIN_LED_RED,    alarme ? (t/150)%2 : LOW);
  digitalWrite(PIN_LED_BLUE,   alarme ? HIGH : LOW);
  digitalWrite(PIN_RELAY, alarme ? HIGH : LOW);

  if (alarme && t - tBuz > 300) {
    tBuz = t; buzAlto = !buzAlto;
    tone(PIN_BUZZER, buzAlto ? 1200 : 600);
  }
  if (!alarme) noTone(PIN_BUZZER);

  if (t - tSerial > 2000) {
    tSerial = t;
    Serial.println("----------------------------");
    Serial.println("TAG    : " + String(TAG));
    Serial.println("Nivel  : " + String(pct) + "%");
    Serial.println("Servo  : " + String(ang) + " graus");
    Serial.println("Alarme : " + String(alarme ? "SIM!" : "nao"));
    Serial.println("Bomba  : " + String(alarme ? "LIGADA" : "off"));
    Serial.println("WiFi   : " + String(wifiOk ? "OK" : "conectando..."));
    Serial.println("MQTT   : " + String(mqttOk ? "OK" : "offline"));
    Serial.println("----------------------------");
  }

  if (t - tMQTT > 4000) {
    tMQTT = t;
    publicar();
  }
}