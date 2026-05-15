# Proyecto IoT - Invernadero Inteligente

Proyecto de simulación de un **invernadero inteligente basado en ESP32**, desarrollado en el entorno de **Wokwi**. El sistema recoge datos ambientales, controla actuadores, publica información mediante MQTT y muestra estados y respuestas en una pantalla LCD.

El objetivo del proyecto es representar un sistema IoT capaz de monitorizar y automatizar tareas habituales de un invernadero: medición de temperatura, humedad, luminosidad y lluvia; control de riego, techo y focos; publicación de datos mediante MQTT; y visualización de información en una pantalla LCD.

## Funcionalidades principales

- Lectura de temperatura y humedad mediante sensor DHT22.
- Lectura de luminosidad mediante LDR.
- Simulación de lluvia mediante interruptor.
- Control automático del riego con servomotor.
- Control automático del techo con servomotor.
- Regulación automática de focos mediante PWM según la luz ambiental.
- Sistema de alarmas mediante buzzer.
- Publicación de datos mediante MQTT en formato JSON.
- Recepción de respuestas MQTT para actualizar la pantalla LCD.
- Interfaz física simulada con botones para consultar:
  - estado de actuadores;
  - condiciones individuales de plantas;
  - medias por tipo de planta;
  - últimos avisos del sistema.

## Tecnologías y componentes usados

### Software

- Arduino / C++
- Wokwi
- MQTT
- JSON
- NTP para obtención de hora

### Hardware simulado

- ESP32 DevKit
- Sensor DHT22
- LDR / fotoresistencia
- LCD 20x4 I2C
- 2 servomotores
- 2 LEDs como focos
- Buzzer
- Pulsadores
- Interruptor de lluvia

## Estructura del proyecto

```text
Proyecto-Iot-Invernadero-Inteligente/
├── main.ino              # Inicialización del sistema y bucle principal
├── functions.ino         # Lógica auxiliar: MQTT, sensores, actuadores, LCD y botones
├── functions.h           # Prototipos, estructuras y declaraciones compartidas
├── diagram.json          # Esquema del circuito en Wokwi
├── libraries.txt         # Librerías necesarias para Wokwi
├── requirements.txt      # Dependencias documentadas para GitHub
├── .gitignore            # Exclusiones recomendadas para Git/GitHub
├── LICENSE               # Licencia del proyecto
└── README.md             # Documentación principal
```

## Dependencias

Las librerías externas necesarias están indicadas en `libraries.txt`:

```text
LiquidCrystal I2C
ESP32Servo
DHT sensor library for ESPx
PubSubClient
ArduinoJson
```

Además, el código utiliza librerías incluidas habitualmente con el core de ESP32 para Arduino:

```text
Arduino.h
WiFi.h
WiFiClientSecure.h
time.h
math.h
```

> Nota: este proyecto no es una aplicación Python. El archivo `requirements.txt` se incluye únicamente como referencia documental de dependencias para GitHub.

## Configuración básica

En `main.ino` se definen las credenciales WiFi y MQTT:

```cpp
const char* ssid = "Wokwi-GUEST";
const char* password = "";
const char* mqtt_user = "";
const char* mqtt_pass = "";
const char* mqtt_server = "";
const int   mqtt_port = 8883;
```

Para ejecutar el proyecto con un broker MQTT real, es necesario completar:

- `mqtt_server`
- `mqtt_user`
- `mqtt_pass`
- `mqtt_port`, si no se usa el puerto seguro `8883`

El proyecto incluye un certificado raíz (`root_CA`) para conexiones MQTT seguras mediante TLS.

## Topics MQTT usados

### Publicaciones del ESP32

```text
javierrdgzrz/GreenHouse/AmbientalCond
javierrdgzrz/GreenHouse/Plants/<tipo>/<id>
javierrdgzrz/System/ControlStates
javierrdgzrz/System/Warnings
javierrdgzrz/System/Solicitations
```

### Respuestas esperadas del servidor / Node-RED

```text
javierrdgzrz/System/Response/Average
javierrdgzrz/System/Response/IndividualCond
javierrdgzrz/System/Response/Warnings
javierrdgzrz/System/Response/ControlStates
```

## Pines principales

| Elemento | GPIO |
|---|---:|
| DHT22 | 13 |
| LDR | 33 |
| Buzzer | 12 |
| Servo de riego | 18 |
| Servo del techo | 17 |
| Interruptor de lluvia | 27 |
| LED/foco 1 | 26 |
| LED/foco 2 | 25 |
| Botón warnings | 15 |
| Botón media | 2 |
| Botón planta individual | 4 |
| Botón estado de control | 16 |
| Botón tipo de planta | 14 |
| Botón ID de planta | 32 |
| LCD I2C SDA | 21 |
| LCD I2C SCL | 22 |

## Ejecución en Wokwi

1. Crear un nuevo proyecto de ESP32 en Wokwi o abrir el proyecto existente.
2. Copiar los archivos del repositorio al proyecto:
   - `main.ino`
   - `functions.ino`
   - `functions.h`
   - `diagram.json`
   - `libraries.txt`
3. Configurar, si procede, los datos del broker MQTT en `main.ino`.
4. Iniciar la simulación.
5. Abrir el monitor serie para observar las lecturas y estados del sistema.

## Flujo general del sistema

1. El ESP32 inicializa sensores, actuadores, LCD, WiFi, MQTT y hora NTP.
2. En el bucle principal se comprueba la conectividad WiFi/MQTT.
3. Se leen sensores ambientales y el estado de lluvia.
4. Se actualiza el estado de focos, riego y techo.
5. Se publican datos ambientales y datos simulados de plantas.
6. Se evalúan alarmas por temperatura, humedad, lluvia o pérdida de conexión.
7. Los botones permiten solicitar información adicional al servidor/Node-RED.
8. Las respuestas recibidas por MQTT se muestran temporalmente en la LCD.

## Posibles mejoras futuras

- Mover credenciales MQTT a un archivo de configuración no subido a GitHub.
- Añadir antirrebote físico/lógico para los botones.
- Separar constantes de configuración en un archivo dedicado.
- Añadir un diagrama de arquitectura del flujo ESP32 → MQTT → Node-RED.
- Documentar el flujo de Node-RED si forma parte de la entrega completa del proyecto.

## Licencia

Este proyecto se distribuye bajo licencia MIT. Consulta el archivo `LICENSE` para más información.
