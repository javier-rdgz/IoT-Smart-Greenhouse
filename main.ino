#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <LiquidCrystal_I2C.h>
#include <DHTesp.h>
#include <ESP32Servo.h>
#include <ArduinoJson.h>
#include <time.h>
#include "functions.h"

// Este sketch implementa la lógica principal del invernadero inteligente.
// Desde aquí se inicializan sensores, actuadores, conectividad WiFi/MQTT,
// pantalla LCD y el bucle principal de control.

// Cliente TLS usado por PubSubClient para conectar con un broker MQTT seguro.
WiFiClientSecure espClient;
//WiFiClient espClient;
PubSubClient client(espClient);
LiquidCrystal_I2C lcd(0x27, 20, 4);
DHTesp dht;
Servo irrigation_servo;
Servo roof_servo;

// =========== Credenciales WiFi / MQTT ===========
const char* ssid = "Wokwi-GUEST";
const char* password = "";
const char* mqtt_user = "";
const char* mqtt_pass = "";
const char* mqtt_server = "";
const int   mqtt_port = 8883;

// ======================= CA raíz =======================
// Certificado raíz utilizado para validar la conexión TLS con el broker MQTT.
// Se almacena en PROGMEM para no ocupar RAM innecesaria durante la ejecución.
static const char root_CA[] PROGMEM = R"EOF(
-----BEGIN CERTIFICATE----- 
MIIFazCCA1OgAwIBAgIRAIIQz7DSQONZRGPgu2OCiwAwDQYJKoZIhvcNAQELBQAw 
TzELMAkGA1UEBhMCVVMxKTAnBgNVBAoTIEludGVybmV0IFNlY3VyaXR5IFJlc2Vh 
cmNoIEdyb3VwMRUwEwYDVQQDEwxJU1JHIFJvb3QgWDEwHhcNMTUwNjA0MTEwNDM4 
WhcNMzUwNjA0MTEwNDM4WjBPMQswCQYDVQQGEwJVUzEpMCcGA1UEChMgSW50ZXJu 
ZXQgU2VjdXJpdHkgUmVzZWFyY2ggR3JvdXAxFTATBgNVBAMTDElTUkcgUm9vdCBY 
MTCCAiIwDQYJKoZIhvcNAQEBBQADggIPADCCAgoCggIBAK3oJHP0FDfzm54rVygc 
h77ct984kIxuPOZXoHj3dcKi/vVqbvYATyjb3miGbESTtrFj/RQSa78f0uoxmyF+ 
0TM8ukj13Xnfs7j/EvEhmkvBioZxaUpmZmyPfjxwv60pIgbz5MDmgK7iS4+3mX6U 
A5/TR5d8mUgjU+g4rk8Kb4Mu0UlXjIB0ttov0DiNewNwIRt18jA8+o+u3dpjq+sW 
T8KOEUt+zwvo/7V3LvSye0rgTBIlDHCNAymg4VMk7BPZ7hm/ELNKjD+Jo2FR3qyH 
B5T0Y3HsLuJvW5iB4YlcNHlsdu87kGJ55tukmi8mxdAQ4Q7e2RCOFvu396j3x+UC 
B5iPNgiV5+I3lg02dZ77DnKxHZu8A/lJBdiB3QW0KtZB6awBdpUKD9jf1b0SHzUv 
KBds0pjBqAlkd25HN7rOrFleaJ1/ctaJxQZBKT5ZPt0m9STJEadao0xAH0ahmbWn 
OlFuhjuefXKnEgV4We0+UXgVCwOPjdAvBbI+e0ocS3MFEvzG6uBQE3xDk3SzynTn 
jh8BCNAw1FtxNrQHusEwMFxIt4I7mKZ9YIqioymCzLq9gwQbooMDQaHWBfEbwrbw 
qHyGO0aoSCqI3Haadr8faqU9GY/rOPNk3sgrDQoo//fb4hVC1CLQJ13hef4Y53CI 
rU7m2Ys6xt0nUW7/vGT1M0NPAgMBAAGjQjBAMA4GA1UdDwEB/wQEAwIBBjAPBgNV 
HRMBAf8EBTADAQH/MB0GA1UdDgQWBBR5tFnme7bl5AFzgAiIyBpY9umbbjANBgkq 
hkiG9w0BAQsFAAOCAgEAVR9YqbyyqFDQDLHYGmkgJykIrGF1XIpu+ILlaS/V9lZL 
ubhzEFnTIZd+50xx+7LSYK05qAvqFyFWhfFQDlnrzuBZ6brJFe+GnY+EgPbk6ZGQ 
3BebYhtF8GaV0nxvwuo77x/Py9auJ/GpsMiu/X1+mvoiBOv/2X/qkSsisRcOj/KK 
NFtY2PwByVS5uCbMiogziUwthDyC3+6WVwW6LLv3xLfHTjuCvjHIInNzktHCgKQ5 
ORAzI4JMPJ+GslWYHb4phowim57iaztXOoJwTdwJx4nLCgdNbOhdjsnvzqvHu7Ur 
TkXWStAmzOVyyghqpZXjFaH3pO3JLF+l+/+sKAIuvtd7u+Nxe5AW0wdeRlN8NwdC 
jNPElpzVmbUq4JUagEiuTDkHzsxHpFKVK7q4+63SM1N95R1NbdWhscdCb+ZAJzVc 
oyi3B43njTOQ5yOf+1CceWxG1bQVs5ZufpsMljq4Ui0/1lvh+wjChP4kqKOJ2qxq 
4RgqsahDYVvTH9w7jXbyLeiNdd8XM2w9U/t7y0Ff/9yi0GE44Za4rF2LN9d11TPA 
mRGunUHBcnWEvgJBQl9nJEiU0Zsnvgc/ubhPgXRR4Xq37Z0j4r7g1SgEEzwxA57d 
emyPxgcYxn/eR44/KJ4EBs+lVDR3veyJm+kXQ99b21/+jh5Xos1AnX5iItreGCc= 
-----END CERTIFICATE-----)EOF";



// ======== Hardware (pines) ========
const int dht_pin = 13;
const int ldr_pin = 33;  
const int buzzer_pin = 12;
const int irrigation_servo_pin = 18;
const int roof_servo_pin = 17;
const int rain_switch_pin = 27; 
const int led1_pin = 26;   
const int led2_pin = 25;  

// ==== Botones =====
const int btnWarnPin = 15;
const int btnAveragePin = 2;
const int btnIndividualPin = 4;
const int btnControlStatePin = 16;
const int btnType = 14;
const int btnID = 32;



// ======= Estados / Variables globales ======= 
bool irrigation = false;          // estado actual del riego
bool roofOpen   = false;          // estado techo
bool rain       = false;          // lluvia detectada (switch)
int  lastSpotlightPercent = 0;    // brillo focos 0-100 (Porecntaje mostrado en LCD) 

// Valores Ambientales 
float ambTemp = NAN;       // Temperatura ambiental
float ambHum  = NAN;       // Humedad ambiental
float ambLight = 0;        // % iluminación ambiental
float ambLux = NAN;        // Iluminación ambiental en lúmenes

// PWM LEDC 
const int PWM_CH1 = 6;
const int PWM_CH2 = 7;
const int PWM_FREQ = 5000;
const int PWM_RES  = 8;

// Configuración LCD 
unsigned long lcdOverrideUntil = 0;  //cronometro para contabilizar la duración de cada interfaz
extern bool waitingResponse;



// ======= NTP hora local ======= 
const char* ntpServer = "pool.ntp.org";
const long  gmtOffset_sec = 0;
const int   daylightOffset_sec = 0;

const unsigned long HOUR_UPDATE_INTERVAL = 30UL * 60UL * 1000UL;
unsigned long lastHour = 0;
int hour = NAN;



// =========== Setup ===========
// Función de inicialización: se ejecuta una sola vez al arrancar el ESP32.
// Configura periféricos, pines, PWM, WiFi, MQTT, NTP y la interfaz LCD.
void setup() {
  Serial.begin(115200);

  dht.setup(dht_pin, DHTesp::DHT22);

  // Conectar hardware
  irrigation_servo.attach(irrigation_servo_pin, 500, 2400);
  roof_servo.attach(roof_servo_pin, 500, 2400);

  pinMode(buzzer_pin, OUTPUT);
  pinMode(ldr_pin, INPUT);
  pinMode(rain_switch_pin, INPUT_PULLUP); 
  pinMode(btnWarnPin, INPUT_PULLUP);
  pinMode(btnControlStatePin, INPUT_PULLUP);
  pinMode(btnIndividualPin, INPUT_PULLUP);
  pinMode(btnAveragePin, INPUT_PULLUP);
  pinMode(btnType, INPUT_PULLUP);
  pinMode(btnID, INPUT_PULLUP);

  analogReadResolution(12); 
  analogSetPinAttenuation(ldr_pin, ADC_11db);

  if (!ledcAttachChannel(led1_pin, PWM_FREQ, PWM_RES, PWM_CH1)) {
    Serial.println("Error while configuring PWM for LED1");
  }

  if (!ledcAttachChannel(led2_pin, PWM_FREQ, PWM_RES, PWM_CH2)) {
    Serial.println("Error while configuring PWM for LED2");
  }
  ledcWriteChannel(PWM_CH1, 0);
  ledcWriteChannel(PWM_CH2, 0);

  // Establecer conexión wifi
  WiFi.begin(ssid, password);
  Serial.println("Connecting WiFi");

  // Configurar y obtener la hora
  configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);
  hour = getHour();

  // Establecer conexión mqtt y callback 
  espClient.setCACert(root_CA);
  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(callback);

  // Inicializar LCD
  lcd.init();
  lcd.backlight();

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("GreenHouse");
  lcd.setCursor(0, 1);
  lcd.print("Booting...");
  delay(2500);  

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("System ready");
  lcdOverrideUntil = millis() + 2000;
}



// ============ Loop ============
unsigned long lastSense = 0;
unsigned long lastPublish = 0;
unsigned long lastStates = 0;

// Bucle principal: se ejecuta continuamente.
// Coordina tareas periódicas sin usar delay(), apoyándose en millis() para
// sensado, publicación MQTT, control de actuadores y refresco de pantalla.
void loop() {

  unsigned long now = millis();

  // Revisar conexión wifi
  checkWifi();

  if (!client.connected()) {
    reconnect();
  }

  client.loop();

  handleLCDTimeouts(now);

  // Lectura botones
  readButtons();

  // Lectura del simulador de lluvia 
  readRainSwitch();

  // Detectar posibles alarmas 
  alarm(ambTemp, ambHum);

  // Actualizar focos en tiempo real
  spotlightsState();

  // Sensado y publicado de valores ambientales generales cada 5s
  if (now - lastSense >= 5000) {
    lastSense = now;

    // Lee el sensor DHT22. Si alguna lectura falla, se conserva el último
    // valor válido para evitar publicar NAN innecesariamente.
    float t = dht.getTemperature();
    float h = dht.getHumidity();
    Luminosity l = getLuminosity();  // Convierte la lectura analógica del LDR a porcentaje/lux.

    if (!isnan(t)) {
      ambTemp = t;
    }
    if (!isnan(h)) {
      ambHum = h;
    }
    
    ambLight = l.percentage;
    ambLux = l.lux;

    if (lcdOverrideUntil == 0 && !waitingResponse) {
      refreshLCD("Default", "{}");
    }

    // Toma de decisiones autonoma del techo
    roofMotorAuto(ambTemp, ambHum, rain);

    Serial.println("temperature: "+String(ambTemp)+" - humidity: "+String(ambHum));
    Serial.println("% lighting: "+String(ambLight)+" - lux: "+String(ambLux));
    Serial.println("Lluvia: " + String(rain));
    Serial.println("Roof: "+String(roofOpen ? "open" : "close")+" - Irrigation: "+String(irrigation ? "open" : "close"));
    Serial.println("% of spotlight illumination: "+String(lastSpotlightPercent));
    Serial.println("------------------------------------------");

    // Publicar datos ambientales generales
    publishAmbient(ambTemp, ambHum, ambLux, rain);
  }

  // Movimiento no bloqueante del servo: el techo avanza gradualmente hacia
  // el ángulo objetivo definido por roofMotorSet()/roofMotorAuto().
  roofMotorLoop();

  // Riego automático: alterna el servo de riego según el ciclo definido
  // en functions.ino, sin detener el resto del programa.
  irrigationMotor();

  // Publicar estado de los actuadores cada 5s
  if (now - lastStates >= 5000) {
    lastStates = now;
    publishControlStates();
  }

  // Publicar datos individuales de cada planta cada 5s
  if (now - lastPublish >= 5000){
    genData(ambTemp, ambHum, ambLight);
    lastPublish = now;  
  }
  
  // Obtener la hora cada 30 mins
  if (now - lastHour >= HOUR_UPDATE_INTERVAL){
    lastHour = now;
    hour = getHour();
  }

 // Volver la LCD al modo default
  if (lcdOverrideUntil != 0 && now > lcdOverrideUntil) {
    lcdOverrideUntil = 0; 
  }
}