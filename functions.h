#ifndef FUNCTIONS_H
#define FUNCTIONS_H

#include <Arduino.h>   
#include <time.h>      

//===================== Structs =====================
// Estructuras ligeras usadas para agrupar datos devueltos por funciones
// auxiliares sin tener que manejar varias variables independientes.

// Resultado de la lectura del LDR: lux estimados y porcentaje equivalente.
struct Luminosity {
  float lux;
  float percentage;
};

// Temperatura y humedad simuladas para una planta concreta.
struct CondVariation {
  float temp;
  float hum;
};

// Agrupación lógica de plantas por tipo e identificadores.
struct PlantGroup {
  const char* name;
  const char** ids;
};

// ============================ Funciones ============================
// Prototipos de funciones implementadas principalmente en functions.ino.
// Permiten que main.ino pueda invocarlas manteniendo el código separado
// por responsabilidades.

extern void checkWifi();
extern void reconnect();
extern void callback(char* topic, byte* payload, unsigned int length);

extern void setupTime();
extern int  getHour();

extern void readRainSwitch();
extern void irrigationMotor(); // auto 10s/5s

extern void roofMotorSet(bool open);
extern void roofMotorLoop();

extern void alarm(float temp, float hum);

extern void publishAmbient(float temp, float hum, float lux, bool rain);
extern void publishControlStates();
extern void publishPlant(const char* type, const char* id, float temp, float hum);

extern void refreshLCD(String mode, String payload);
extern void readButtons();

extern void spotlightsState();

extern void pushWarning(int code, float temp, float hum);
extern void genData(float genTemp, float genHum, float lightPct);

extern void roofMotorAuto(float temp, float hum, bool rain);
extern void handleLCDTimeouts(unsigned long now);
extern Luminosity getLuminosity();

#endif