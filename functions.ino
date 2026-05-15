#include <Arduino.h>
#include <time.h>
#include <math.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <LiquidCrystal_I2C.h>
#include <DHTesp.h>
#include <ESP32Servo.h>
#include <ArduinoJson.h>
#include "functions.h"

// Este archivo contiene la mayor parte de la lógica auxiliar del proyecto:
// conectividad, publicación MQTT, simulación de datos de plantas, control de
// actuadores, alarmas, LCD y gestión de botones.

// ======== Externs Definidos En Main.ino ========
extern PubSubClient client;
extern LiquidCrystal_I2C lcd;
extern DHTesp dht;
extern Servo irrigation_servo;
extern Servo roof_servo;

extern const char* ssid;
extern const char* password;

extern const int ldr_pin;
extern const int buzzer_pin;
extern const int led1_pin;
extern const int led2_pin;

extern const int rain_switch_pin;

extern bool irrigation;
extern bool roofOpen;
extern bool rain;
extern int  lastSpotlightPercent;

extern float ambTemp;
extern float ambHum;
extern float ambLight;

extern const int PWM_CH1;
extern const int PWM_CH2;
extern const int PWM_FREQ;
extern const int PWM_RES;

extern const int btnWarnPin;
extern const int btnType;
extern const int btnID;
extern const int btnControlStatePin;
extern const int btnIndividualPin;
extern const int btnAveragePin;

extern unsigned long lcdOverrideUntil;
static String expectedTopic = "";

extern int hour;

// ======= Warnings Codes =======
#define HIGH_TEMP_HUM         1
#define LOW_TEMP_HUM          2
#define RAIN_DETECTED         3
#define WIFI_DISCONNECTED     4
#define MQTT_CONNECTION_LOST  5

// ======= Irrigación automática =======
const unsigned long IRR_PERIOD_MS = 15000UL;    // Duración del ciclo
const unsigned long IRR_ON_MS     = 5000UL;     // Tiempo de riego encendido

// ======= Configuración Wifi =======
unsigned long lastWifiAttempt = 0;              // Momento del ultimo intento de conexión
const unsigned long WIFI_RETRY_INTERVAL = 3000; // Periodo de espera entre intentos

// ===== Configuración Respuestas Del Servidor =====
unsigned long waitingSince = 0;                 // Desde cuando se esta esperando la respuesta del servidor
const unsigned long RESPONSE_TIMEOUT = 3000;    // Tiempo máximo de espera
bool waitingResponse = false;                   // Indica si se esta esperando una respuesta o no

// ======= Caracteristicas Movimiento Techo =======
int roof_current_angle = 0;                 // Angulo actual del servo 
int roof_target_angle  = 0;                 // Angulo objetivo del servo
unsigned long lastRoofMove = 0;             // Momento del ultimo movimiento del servo
const unsigned long ROOF_STEP_MS = 10;      // Tiempo entre pasos 
const int ROOF_STEP_DEG = 2;                // Grados de movimiento en cada paso

// ====== Umbrales Para Día & Noche ======
float TEMP_OPEN_DAY  = 27.0;        // Temperatura máxima de dia  
float TEMP_CLOSE_DAY = 24.0;        // Temperatura mínima de dia

float TEMP_OPEN_NIGHT  = 22.0;      // Temperatura máxima de noche  
float TEMP_CLOSE_NIGHT = 17.0;      // Temperatura mínima de noche

float HUM_OPEN  = 70.0;             // Humedad máxima
float HUM_CLOSE = 50.0;             // Humedad mínima

// ======== Parámetros LDR / FOCOS ========
const int LUX_TRIGGER = 45;       // Umbral a partir del cual se encienden los focos
const float ADC_MAX_F = 4095.0;   // Resolución del ADC

// ==== Estructura Para Guardar Los Warnings Del Sistema ====
struct WarningsInfo { int code; String description; };



// ======== NTP Helpers ========
// Función reservada para inicialización horaria adicional si se quisiera
// separar la configuración NTP del setup principal. Actualmente no realiza
// ninguna acción porque configTime() se llama desde main.ino.
void setupTime() {}      // Obtener hora
// Devuelve la hora local actual obtenida mediante NTP.
// Si la hora todavía no está disponible, devuelve -1.
int getHour() {
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo)) return -1;
  return timeinfo.tm_hour;
}



// ===== Publicar Estados De Control =====
// Construye y publica por MQTT un JSON con el estado actual de actuadores:
// riego, apertura del techo y porcentaje de iluminación de focos.
void publishControlStates() {
  DynamicJsonDocument doc(128);
  doc["irrigation"] = irrigation;
  doc["roofOpen"] = roofOpen;
  doc["spotLights"] = lastSpotlightPercent;
  String out; serializeJson(doc, out);
  bool p = client.publish("javierrdgzrz/System/ControlStates", out.c_str());
}



// ===== Publicar Medidas Ambientales =====
// Publica las condiciones ambientales generales del invernadero.
// Solo incluye temperatura/humedad si la lectura es válida.
void publishAmbient(float temp, float hum, float lux, bool rain) {
  DynamicJsonDocument doc(128);
  if (!isnan(temp)) doc["temp"] = temp;
  if (!isnan(hum))  doc["hum"]  = hum;
  doc["light"] = lux;
  doc["rain"] = rain;
  String out; serializeJson(doc, out);
  bool p = client.publish("javierrdgzrz/GreenHouse/AmbientalCond", out.c_str());
}



// ======= Publicar Datos De Plantas =======
// Publica por MQTT los datos simulados de una planta individual.
// El topic se compone dinámicamente con el tipo de cultivo y su ID.
void publishPlant(const char* type, const char* id, float temp, float hum) {
  DynamicJsonDocument doc(128);
  doc["temp"] = temp;
  doc["hum"]  = hum;

  char buffer[128];
  size_t n = serializeJson(doc, buffer, sizeof(buffer));

  String topic = "javierrdgzrz/GreenHouse/Plants/";
  topic += type;
  topic += "/";
  topic += id;

  bool p = client.publish(topic.c_str(), buffer, n);
}



// ======== Generador De Datos (Simulación De Plantas) ========
// Genera pequeñas variaciones sobre las condiciones generales para simular
// que cada planta tiene una temperatura y humedad ligeramente distintas.
// También tiene en cuenta el estado del techo, el riego y la luz.
CondVariation modConditions(float genTemp, float genHum, float light) {
  CondVariation cv;
  cv.temp = genTemp;
  cv.hum = genHum;

  float tempVariation = random(-70, 71) * 0.01f;
   cv.temp += tempVariation;

  if (roofOpen && light < 70) {
    cv.temp -= random(30, 51) * 0.01f;
    cv.hum  -= random(2, 5);

  } else if (!roofOpen && light > 80) {
    cv.temp += random(70, 101) * 0.01f;
  }

  float humVariation = random(-4, 5);
  cv.hum += humVariation;

  if (irrigation) {
    cv.hum += random(6, 11);
    cv.temp -= random(20, 61) * 0.01f;
    
    if (roofOpen) cv.hum += 3;
  }
  if (cv.temp > 30 && !irrigation && light > 70) cv.hum -= 5;
  if (cv.hum < 0) cv.hum = 0;
  if (cv.hum > 100) cv.hum = 100;
  return cv;
}

// Recorre todos los tipos de plantas definidos y publica datos individuales
// simulados para 10 plantas de cada tipo.
void genData(float genTemp, float genHum, float lightPct) {
  const char* types[6] = {"tomatoes","cucumbers","lettuce","zucchini","peppers","beets"};
  const char prefixes[6] = {'T','C','L','Z','P','B'};

  for (int g=0; g<6; g++) {
    for (int i=0; i<10; i++) {

      // Utilizo modConditions() para simular temperatura y humedad individual 
      // de cada planta mediante pequeños cambios aleatorios
      CondVariation r = modConditions(genTemp, genHum, lightPct);

      char id[4];
      snprintf(id, sizeof(id), "%c%02d", prefixes[g], i);

      publishPlant(types[g], id, r.temp, r.hum);
    }
  }
}



// ===== Lluvia (Simulada Mediante El Switch) =====
void readRainSwitch() {
  int val = digitalRead(rain_switch_pin);
  bool newRain = (val == LOW); 
  if (newRain != rain) {
    rain = newRain;
  }
}

readButtons

// ============== LDR -> Lux & Porcentaje ==============
// Lee el LDR mediante ADC y transforma el valor bruto en un porcentaje de
// iluminación y una estimación de lux.
Luminosity getLuminosity() {
  Luminosity out;
  int raw = analogRead(ldr_pin);

  float pct = (raw / ADC_MAX_F) * 100.0f;   // Cálculo % iluminación ambiental
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  out.percentage = pct;

  out.lux = (pct / 100.0f) * 100000.0f;     // Lúmenes

  return out;
}



// ========== Focos AUTO (Dos LEDs PWM) ==========
// Control automático de los focos: cuando la luminosidad ambiental está por
// debajo del umbral, incrementa el PWM de los LEDs proporcionalmente.
void spotlightsState() {
  Luminosity L = getLuminosity();
  float lightPrctg = L.percentage;
  ambLight = lightPrctg;

  // Cuanta más oscuridad, mayor el % de ilum. de los focos 
  int delta = LUX_TRIGGER - lightPrctg;
  if (delta < 0) delta = 0;
  if (delta > LUX_TRIGGER) delta = LUX_TRIGGER;

  int pwm = map(delta, 0, LUX_TRIGGER, 0, 255);
  pwm = constrain(pwm, 0, 255);

  ledcWriteChannel(PWM_CH1, pwm);
  ledcWriteChannel(PWM_CH2, pwm);

  lastSpotlightPercent = map(pwm, 0, 255, 0, 100);
}



// ======== Declarar Poscición Del Techo (Servo) ========
// Define el objetivo del servo del techo. No mueve el servo de golpe; el
// movimiento progresivo lo realiza roofMotorLoop().
void roofMotorSet(bool open) {
  roof_target_angle = open ? 180 : 0;
  roofOpen = open;
}



// ======== Movimiento Gradual Del Techo (Servo) ========
void roofMotorLoop() {
  unsigned long now = millis();
  if (now - lastRoofMove < ROOF_STEP_MS) return;  // Dar 1 paso cada 10ms
  lastRoofMove = now;

  if (roof_current_angle < roof_target_angle) {  // Mover 2º por paso hasta target_angle
    roof_current_angle += ROOF_STEP_DEG;

    // Asegurar que el servo no se pase del ángulo objetivo
    if (roof_current_angle > roof_target_angle) roof_current_angle = roof_target_angle;
    roof_servo.write(roof_current_angle);

  } else if (roof_current_angle > roof_target_angle) {
    roof_current_angle -= ROOF_STEP_DEG;
    
    if (roof_current_angle < roof_target_angle) roof_current_angle = roof_target_angle;
    roof_servo.write(roof_current_angle);
  }
}



// ========== Control Automático Del Techo ==========
// Decide automáticamente si abrir o cerrar el techo según temperatura,
// humedad, lluvia y si se considera horario de día o de noche.
void roofMotorAuto(float temp, float hum, bool rain) {

  // Umbrales variables de histéresis según sea de dia o de noche
  bool isDay = (hour >= 8 && hour <= 20); 
  float tempOpen  = isDay ? TEMP_OPEN_DAY  : TEMP_OPEN_NIGHT;
  float tempClose = isDay ? TEMP_CLOSE_DAY : TEMP_CLOSE_NIGHT;

  if (rain) {
    roofMotorSet(false); 
  } else {
    if (!roofOpen && (temp > tempOpen || hum > HUM_OPEN)) {
      roofMotorSet(true); 
    }
    else if (roofOpen && (temp < tempClose || hum < HUM_CLOSE)) {
      roofMotorSet(false); 
    }
  }
}



// ===== Riego Automático 15s Ciclo / 5s ON =====
// Control automático del riego mediante ciclo periódico. El servo permanece
// abierto durante IRR_ON_MS y cerrado el resto del periodo IRR_PERIOD_MS.
void irrigationMotor() {
  static unsigned long cycleStart = 0;
  unsigned long now = millis();

  if (cycleStart == 0) {
    cycleStart = now;
  }
  unsigned long elapsed = now - cycleStart;

  if (elapsed >= IRR_PERIOD_MS) {
    unsigned long ncycles = elapsed / IRR_PERIOD_MS;
    cycleStart += ncycles * IRR_PERIOD_MS;
    elapsed = now - cycleStart;
  }

  if (elapsed < IRR_ON_MS) {
    if (!irrigation) {
      irrigation = true;
      irrigation_servo.write(180); 
    }
  } else {
    if (irrigation) {
      irrigation = false;
      irrigation_servo.write(0); 
    }
  }
}



// ========== Tabla De Códigos De Warnings ==========
// Traduce un código de warning interno a una estructura con código y texto
// descriptivo para enviarlo posteriormente por MQTT.
WarningsInfo getAlarmType(int warningCode = 0) {
  WarningsInfo w; 
  w.code = warningCode;
  switch (warningCode) {
    case HIGH_TEMP_HUM:         w.description = "Temp/hum very high"; break;
    case LOW_TEMP_HUM:          w.description = "Temp/hum very low";  break;
    case RAIN_DETECTED:         w.description = "Rain detected";      break;
    case WIFI_DISCONNECTED:     w.description = "WiFi disconnected";  break;
    case MQTT_CONNECTION_LOST:  w.description = "MQTT lost";          break;
    default:                    w.description = "UNKNOWN ERROR";      break;
  }
  return w;
}



// ============== Publicar Warnings En Node-Red ==============
void sendWarningToNodeRed(const WarningsInfo& w, float temp = NAN, float hum = NAN) {
  DynamicJsonDocument doc(128);

  doc["code"] = w.code;
  doc["description"] = w.description;

  if (!isnan(temp)) doc["temp"] = temp;
  if (!isnan(hum))  doc["hum"]  = hum;
    
  String out;
  serializeJson(doc, out);
  
  client.publish("javierrdgzrz/System/Warnings", out.c_str());
}

// Atajo para construir un warning y publicarlo con los datos ambientales
// disponibles en ese momento.
void pushWarning(int code, float temp = NAN, float hum = NAN) {
  WarningsInfo w = getAlarmType(code);
  sendWarningToNodeRed(w, temp, hum);
}



// ========== Lógica De Alarma ==========
// Evalúa condiciones de alarma y evita enviar avisos repetidos mediante
// variables latched. También activa el buzzer de forma temporal.
void alarm(float temp, float hum) {
  static unsigned long alarmStart = 0;
  static bool alarmActive = false;

  static bool latchedHighTH = false;
  static bool latchedLowTH  = false;
  static bool latchedRain   = false;
  static bool latchedWiFi   = false;
  static bool latchedMQTT   = false;

  const float HIGH_TEMP_ON = 30.0, HIGH_TEMP_OFF = 28.0;
  const float HIGH_HUM_ON  = 75.0, HIGH_HUM_OFF  = 70.0;
  const float LOW_TEMP_ON  = 14.0, LOW_TEMP_OFF  = 16.0;
  const float LOW_HUM_ON   = 40.0, LOW_HUM_OFF   = 45.0;

  const bool highTH_on = (temp >= HIGH_TEMP_ON) || (hum >= HIGH_HUM_ON);
  const bool lowTH_on  = (temp <= LOW_TEMP_ON)  || (hum <= LOW_HUM_ON);

  const bool highTH_off = (temp <= HIGH_TEMP_OFF) && (hum <= HIGH_HUM_OFF);
  const bool lowTH_off  = (temp >= LOW_TEMP_OFF)  && (hum >= LOW_HUM_OFF);

  if (highTH_off) latchedHighTH = false;
  if (lowTH_off)  latchedLowTH  = false;
  if (!rain)      latchedRain   = false;
  if (WiFi.status() == WL_CONNECTED) latchedWiFi = false;
  if (client.connected())            latchedMQTT = false;

  if (highTH_on && !latchedHighTH) {
    if (!roofOpen) roofMotorSet(true);
    if (!alarmActive) { 
      alarmActive = true; 
      alarmStart = millis(); 
      tone(buzzer_pin, 1200); }
    pushWarning(HIGH_TEMP_HUM, temp, hum);
    latchedHighTH = true;
  }

  if (lowTH_on && !latchedLowTH) {
    if (roofOpen) roofMotorSet(false);
    if (!alarmActive) { 
      alarmActive = true; 
      alarmStart = millis(); 
      tone(buzzer_pin, 1000); }
    pushWarning(LOW_TEMP_HUM, temp, hum);
    latchedLowTH = true;
  }

  if (rain && !latchedRain) {
    if (roofOpen && !alarmActive) {
      roofMotorSet(false);
      alarmActive = true; alarmStart = millis(); tone(buzzer_pin, 800);
    }
    pushWarning(RAIN_DETECTED);
    latchedRain = true;
  }

  if (WiFi.status() != WL_CONNECTED && !latchedWiFi) {
    if (!alarmActive) { 
      alarmActive = true; 
      alarmStart = millis(); 
      tone(buzzer_pin, 600); 
    }
    pushWarning(WIFI_DISCONNECTED);
    latchedWiFi = true;
  }

  if (!client.connected() && !latchedMQTT) {
    if (!alarmActive) { 
      alarmActive = true; 
      alarmStart = millis(); 
      tone(buzzer_pin, 400); 
    }
    pushWarning(MQTT_CONNECTION_LOST);
    latchedMQTT = true;
  }

  if (alarmActive && millis() - alarmStart >= 3000) {
    noTone(buzzer_pin);
    alarmActive = false;
  }
}


// ================== Actualizar LCD ==================
// Dibuja en la pantalla LCD la vista correspondiente al modo solicitado.
// El payload debe ser JSON y puede venir de Node-RED/MQTT o del modo default.
void refreshLCD(String mode, String payload) {
  lcd.clear();

  DynamicJsonDocument doc(512);
  if (deserializeJson(doc, payload)) {
    lcd.setCursor(0,0); lcd.print(mode + " - JSON Error");
    return;
  }

  // Si request = ControlStates
  if (mode == "ControlStates") {       
    lcd.setCursor(0,0); lcd.print("CONTROL STATES");
    lcd.setCursor(0,1); lcd.print("IRRIGATION: ");
    lcd.print(doc["irrigation"].as<bool>() ? "ON " : "OFF");
    lcd.setCursor(0,2); lcd.print("ROOf: ");
    lcd.print(doc["roofOpen"].as<bool>() ? "OPEN" : "CLOSE");
    lcd.setCursor(0,3); lcd.print("SPOTLIGHTS: ");
    lcd.print(doc["spotLights"].as<int>()); lcd.print("%");
  }

  // Si request = IndividualCond
  else if (mode == "IndividualCond") {      
    lcd.setCursor(0,0); lcd.print("TYPE:");
    lcd.print(doc["plantType"].as<const char*>());
    lcd.setCursor(0,1); lcd.print("ID: ");
    lcd.print(doc["plantID"].as<const char*>());
    lcd.setCursor(0,2); lcd.print("T: ");
    lcd.print(doc["temp"].as<float>(),1); lcd.print((char)223); lcd.print("C");
    lcd.setCursor(0,3); lcd.print("H: ");
    lcd.print(doc["hum"].as<int>()); lcd.print("%");
  }

  // Si request = Average
  else if (mode == "Average") {          
    lcd.setCursor(0,0); lcd.print("AVG (1h)");
    lcd.setCursor(0,1); lcd.print("TYPE: ");
    lcd.print(doc["plantType"].as<const char*>());
    lcd.setCursor(0,2); lcd.print("T: ");
    lcd.print(doc["temp"].as<float>(),1); lcd.print((char)223); lcd.print("C");
    lcd.setCursor(0,3); lcd.print("H: ");
    lcd.print(doc["hum"].as<int>()); lcd.print("%");
  }

  // Si request = Warnings
  else if (mode == "Warnings") {           
    lcd.setCursor(0,0); lcd.print("WARNINGS:");
    if (doc.containsKey("lines")) {
      JsonArray arr = doc["lines"].as<JsonArray>();
      for (int i = 0; i < 3; ++i) {
        lcd.setCursor(0, i+1);
        String s = (i < (int)arr.size()) ? arr[i].as<const char*>() : "";
        if (s.length() > 20) s.remove(20);
        int pad = 20 - s.length();
        lcd.print(s);
        while (pad-- > 0) lcd.print(" ");
      }
    }

  // Si ninguna de las opciones anteriores, mostrar modo default
  } else {       
    lcd.setCursor(0,0); lcd.print("GreenHouse:");
    lcd.setCursor(0,1); lcd.print("T:");
    if (!isnan(ambTemp)) {
      lcd.print(ambTemp,1); lcd.print((char)223); lcd.print("C ");
    } else lcd.print("--.-C ");
    lcd.print("H:");
    if (!isnan(ambHum)) {
      lcd.print((int)round(ambHum)); lcd.print("%");
    } else lcd.print("--%");
    lcd.setCursor(0,2); lcd.print("Light:"); lcd.print(ambLight); lcd.print("%");
    lcd.setCursor(0,3); lcd.print("Irrig:"); lcd.print(irrigation ? "ON " : "OFF");
    lcd.print(" SPOTL:"); lcd.print(lastSpotlightPercent); lcd.print("%");
  }
}

// Listas usadas por los botones para seleccionar el tipo e identificador de
// planta sobre el que se quiere consultar información.
String plantTypes[6] = {"tomatoes","cucumbers","lettuce","zucchini","peppers","beets"};
int currentTypeIndex = 0;

String plantIDs[10] = {"00","01","02","03","04","05","06","07","08","09"};
int currentIDIndex = 0;

void refreshLCDSelection() {   // Interfaz para seleccionar tipo y id de la planta
  lcd.clear();
  lcd.setCursor(0,0); lcd.print("CURRENT SELECTION:");
  lcd.setCursor(0,1); lcd.print("TYPE: "); lcd.print(plantTypes[currentTypeIndex]);

  char prefix = toupper(plantTypes[currentTypeIndex][0]);
  String plantID = String(prefix) + plantIDs[currentIDIndex];
  
  lcd.setCursor(0,2); lcd.print("ID: "); lcd.print(plantID);
  lcd.setCursor(0,3); lcd.print("OK --> SEND");
}

void handleLCDTimeouts(unsigned long now) {   
  // Manejo de los tiempos de espera entre solicitudes para 
  // que no se pisen las diferentes interfaces 
  if (waitingResponse) {

    if (now - waitingSince > RESPONSE_TIMEOUT) {
      lcd.clear();
      lcd.setCursor(0,0); lcd.print("No response");
      lcd.setCursor(0,1); lcd.print("from Node-RED");

      waitingResponse = false;  
      lcdOverrideUntil = now + 2000;  
    }
  } else {
    if (lcdOverrideUntil != 0 && now > lcdOverrideUntil) {
      refreshLCD("Default", "{}");
      lcdOverrideUntil = 0;
    }
  }
}



// ============= Peticiones Al Servidor =============
// Envía a Node-RED una solicitud de condiciones de una planta concreta.
// La respuesta esperada se filtra posteriormente mediante expectedTopic.
void requestIndividual() {   
  // Solicitar información de planta concreta
  DynamicJsonDocument doc(128);
  doc["request"] = "IndividualCond";
  doc["plantType"] = plantTypes[currentTypeIndex];

  char prefix = toupper(plantTypes[currentTypeIndex][0]);
  String plantID = String(prefix) + plantIDs[currentIDIndex];
  doc["plantID"] = plantID;

  char buffer[128];
  size_t n = serializeJson(doc, buffer);
  client.publish("javierrdgzrz/System/Solicitations", buffer, n);

  Serial.print("Solicitud enviada: "); Serial.println(buffer);

  lcd.clear();
  lcd.setCursor(0,0); lcd.print("Request: IndvdalCond");
  lcd.setCursor(0,1); lcd.print("Waiting for");
  lcd.setCursor(0,2); lcd.print("response...");
  
  waitingSince = millis();
  waitingResponse = true;
  expectedTopic = "javierrdgzrz/System/Response/IndividualCond";
}

// Solicita a Node-RED la media de condiciones de un tipo de planta.
void requestAverage() {    
  // Solicitar media de temp/hum de un tipo de planta en concreto  
  DynamicJsonDocument doc(64);
  doc["request"] = "Average";
  doc["plantType"] = plantTypes[currentTypeIndex];

  char buffer[128];
  size_t n = serializeJson(doc, buffer);
  client.publish("javierrdgzrz/System/Solicitations", buffer, n);

  Serial.print("Solicitud enviada: "); Serial.println(buffer);

  lcd.clear();
  lcd.setCursor(0,0); lcd.print("Request: Average");
  lcd.setCursor(0,1); lcd.print("Waiting for");
  lcd.setCursor(0,2); lcd.print("response...");

  waitingSince = millis();
  waitingResponse = true;
  expectedTopic = "javierrdgzrz/System/Response/Average";
}

// Solicita a Node-RED el estado actual de los actuadores.
void requestControlStates() {
  // Solicitar información del estado del riego, techo y focos
  DynamicJsonDocument doc(32);
  doc["request"] = "ControlStates";

  char buffer[64];
  size_t n = serializeJson(doc, buffer);
  client.publish("javierrdgzrz/System/Solicitations", buffer, n);

  Serial.println("Solicitud enviada: ControlStates");

  lcd.clear();
  lcd.setCursor(0,0); lcd.print("Request: CntrlStates");
  lcd.setCursor(0,1); lcd.print("Waiting for");
  lcd.setCursor(0,2); lcd.print("response...");

  waitingSince = millis();
  waitingResponse = true;
  expectedTopic = "javierrdgzrz/System/Response/ControlStates";
}

// Solicita a Node-RED los últimos avisos registrados por el sistema.
void requestWarnings() { 
  // Solicitar los ultimos 4 warnings recibidos por el sistema
  DynamicJsonDocument doc(32);
  doc["request"] = "Warnings";

  char buffer[64];
  size_t n = serializeJson(doc, buffer);
  client.publish("javierrdgzrz/System/Solicitations", buffer, n);

  Serial.println("Solicitud enviada: Warnings");

  lcd.clear();
  lcd.setCursor(0,0); lcd.print("Request: Warnings");
  lcd.setCursor(0,1); lcd.print("Waiting for");
  lcd.setCursor(0,2); lcd.print("response...");

  waitingSince = millis();
  waitingResponse = true;
  expectedTopic = "javierrdgzrz/System/Response/Warnings";
}



// ================== Lectura Botones ==================
void nextPlantType() { // Cambiar tipo de planta 
  currentTypeIndex = (currentTypeIndex + 1) % 6;
  refreshLCDSelection();
}

void nextPlantID() { // Cambiar ID de planta
  currentIDIndex = (currentIDIndex + 1) % 10;
  refreshLCDSelection();
}

// Botones diseñados para que funcionen unicamente cuando cambien el estado 
// Lee los botones físicos mediante detección de flanco HIGH->LOW.
// Si ya se espera una respuesta de Node-RED, bloquea nuevas solicitudes para
// no mezclar respuestas en la pantalla LCD.
void readButtons() {
  unsigned long now = millis();
  static bool init = false;
  static int lastAvgState, lastCtrlState, lastWarnState, lastIndState, lastTypeState, lastIDState;

  // Sembrar estados en el primer ciclo para evitar falsos disparos al arrancar
  if (!init) {
    lastAvgState  = digitalRead(btnAveragePin);
    lastCtrlState = digitalRead(btnControlStatePin);
    lastWarnState = digitalRead(btnWarnPin);
    lastIndState  = digitalRead(btnIndividualPin);
    lastTypeState = digitalRead(btnType);
    lastIDState   = digitalRead(btnID);
    init = true;
    return;
  }

  // Lectura instantánea de los pines (sin debounce)
  int avg   = digitalRead(btnAveragePin);
  int ctrl  = digitalRead(btnControlStatePin);
  int warn  = digitalRead(btnWarnPin);
  int ind   = digitalRead(btnIndividualPin);
  int typeS = digitalRead(btnType);
  int idS   = digitalRead(btnID);

  // Lanzar solicitudes solo en flanco HIGH->LOW y si no estamos esperando respuesta
  if (!waitingResponse) {
    if (lastAvgState  == HIGH && avg  == LOW) { requestAverage(); }
    if (lastCtrlState == HIGH && ctrl == LOW) { requestControlStates(); }
    if (lastWarnState == HIGH && warn == LOW) { requestWarnings(); }
    if (lastIndState  == HIGH && ind  == LOW) { requestIndividual(); }

    // TYPE / ID: solo cambian la selección local y activan override de LCD
    if (lastTypeState == HIGH && typeS == LOW) {
      nextPlantType();
      lcdOverrideUntil = millis() + 5000;
    }
    if (lastIDState == HIGH && idS == LOW) {
      nextPlantID();
      lcdOverrideUntil = millis() + 5000;
    }
  }

  // Actualizar estados para el siguiente ciclo
  lastAvgState  = avg;
  lastCtrlState = ctrl;
  lastWarnState = warn;
  lastIndState  = ind;
  lastTypeState = typeS;
  lastIDState   = idS;
}



// ======== Comprobar Conexión Wifi ========
// Comprueba la conexión WiFi y reintenta la conexión cada cierto intervalo
// para evitar intentos continuos en cada vuelta del loop.
void checkWifi() {
  if (WiFi.status() == WL_CONNECTED) return;

  unsigned long now = millis();
  if (now - lastWifiAttempt >= WIFI_RETRY_INTERVAL) {
    lastWifiAttempt = now;
    Serial.println("WiFi disconnected, retrying...");
    WiFi.disconnect();
    WiFi.begin(ssid, password);
  }
}



// ===== MQTT reconnect =====
// Reconecta el cliente MQTT y se suscribe a los topics de respuesta del
// sistema. La conexión usa las credenciales configuradas en main.ino.
void reconnect() {
  Serial.println("MQTT connecting...");
 while (!client.connected()) {
    Serial.println(".");
    bool conectado = client.connect(String(esp_random()).c_str(), mqtt_user, mqtt_pass);

    if (conectado) {
      Serial.println("connected");
      client.subscribe("javierrdgzrz/System/Response/#");

    } else {
      Serial.print("failed rc="); 
      Serial.println(client.state()); 
      delay(2000);
    }
  }
}



// ======== MQTT callback ========
// Callback invocado por PubSubClient cuando llega un mensaje MQTT.
// Valida el topic esperado, parsea el JSON recibido y actualiza la LCD.
void callback(char* topic, byte* payload, unsigned int length) {
  String t = String(topic);
  String msg;

  for (unsigned int i=0; i<length; i++) {
    msg += (char)payload[i];
  }

  msg.trim();
  Serial.println("MQTT: " + t + " -> " + msg); 

  if (t.startsWith("javierrdgzrz/System/Response/")) {
    if (!waitingResponse || (expectedTopic.length() && t != expectedTopic)) {
      return;
    }
  }

  DynamicJsonDocument doc(512);
  DeserializationError err = deserializeJson(doc, msg);

  if (err) {
    Serial.print("JSON parse error: ");
    Serial.println(err.c_str());
    return;
  }

  waitingResponse = false;
  waitingSince = 0;
  expectedTopic = "";

  // Mostrar media temp/hum del tipo de planta seleccionado
  if (t.equals("javierrdgzrz/System/Response/Average")) {          
    refreshLCD("Average", msg);
    lcdOverrideUntil = millis() + 5000;
    return;
  }

  // Mostrar temp/hum de la planta seleccionada
  if (t.equals("javierrdgzrz/System/Response/IndividualCond")) {           
    refreshLCD("IndividualCond", msg);
    lcdOverrideUntil = millis() + 5000;
    return;
  }

  // Mostrar últimos 4 warnings que recibió el sistema 
  if (t.equals("javierrdgzrz/System/Response/Warnings")) {
    refreshLCD("Warnings", msg);
    lcdOverrideUntil = millis() + 5000;
    return;
  }

  // Mostrar estado de los actuadores (riego, techo, focos)
  if (t.equals("javierrdgzrz/System/Response/ControlStates")) {
    refreshLCD("ControlStates", msg);
    lcdOverrideUntil = millis() + 5000;
    return;
  }
}