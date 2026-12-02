#include "arduino_secrets.h"
#include "thingProperties.h"
#include <DHT.h>

// Definición de pines (ESP32)
#define DHTPIN 4          // Sensor DHT11 en GPIO4
#define DHTTYPE DHT11
#define LDR_PIN 34        // Sensor de luz LDR (ADC1) en GPIO34
#define VENTILADOR_PIN 26// Salida para relé / transistor del motor DC en GPIO18
#define LED_ALARMA_PIN 2  // LED integrado en GPIO2 para alarma local

DHT dht(DHTPIN, DHTTYPE);

// Variables de control no bloqueante (millis)
unsigned long tiempoAnteriorLectura = 0;
const unsigned long intervaloLectura = 2000; // Lectura cada 2 segundos

unsigned long tiempoAnteriorParpadeo = 0;
const unsigned long intervaloParpadeo = 400; // Parpadeo alarma cada 400 ms
bool estadoLedAlarma = false;
bool alarmaActiva = false;

// Variables de estado de control
bool modoManual = false;
const float HISTERESIS = 1.0; // Histéresis de 1.0 °C

void setup() {
  Serial.begin(9600);
  delay(1500);

  pinMode(VENTILADOR_PIN, OUTPUT);
  pinMode(LED_ALARMA_PIN, OUTPUT);
  digitalWrite(VENTILADOR_PIN, LOW);
  digitalWrite(LED_ALARMA_PIN, LOW);

  dht.begin();

  // Inicializar propiedades generadas por Arduino Cloud
  initProperties();

  // Conectar a Arduino IoT Cloud
  ArduinoCloud.begin(ArduinoIoTPreferredConnection);
  setDebugMessageLevel(2);
  ArduinoCloud.printDebugInfo();

  // Valor inicial por defecto si aún no se ha movido el slider
  if (umbral <= 0) {
    umbral = 28;
  }
}

void loop() {
  ArduinoCloud.update();

  unsigned long tiempoActual = millis();

  // 1. Lectura periódica de sensores sin bloquear el loop
  if (tiempoActual - tiempoAnteriorLectura >= intervaloLectura) {
    tiempoAnteriorLectura = tiempoActual;
    leerSensores();
    ejecutarLogicaControl();
  }

  // 2. Alarma visual local no bloqueante
  if (alarmaActiva) {
    if (tiempoActual - tiempoAnteriorParpadeo >= intervaloParpadeo) {
      tiempoAnteriorParpadeo = tiempoActual;
      estadoLedAlarma = !estadoLedAlarma;
      digitalWrite(LED_ALARMA_PIN, estadoLedAlarma);
    }
  } else {
    digitalWrite(LED_ALARMA_PIN, LOW);
  }
}

void leerSensores() {
  float tempLeida = dht.readTemperature();
  if (!isnan(tempLeida)) {
    temperatura = tempLeida;
  } else {
    Serial.println("Error leyendo el sensor DHT11");
  }

  // Convertir lectura analógica (0-4095 en ESP32) a porcentaje (0-100%)
  int lecturaCrudaLDR = analogRead(LDR_PIN);
  luz = map(lecturaCrudaLDR, 0, 4095, 0, 100);
}

void ejecutarLogicaControl() {
  // Verificar alarma local si la temperatura supera el umbral + 3 °C o hay oscuridad crítica
  if (temperatura >= (umbral + 3.0)) {
    alarmaActiva = true;
  } else {
    alarmaActiva = false;
  }

  // Prioridad 1: Programación horaria (Schedule) activa
  if (horario.isActive()) {
    modoManual = false;
    ventilador = true;
    digitalWrite(VENTILADOR_PIN, HIGH);
    return;
  } 

  // Prioridad 2: Control automático por temperatura con histéresis de 1 °C
  if (!modoManual) {
    if (temperatura >= umbral) {
      ventilador = true;
      digitalWrite(VENTILADOR_PIN, HIGH);
    } else if (temperatura <= (umbral - HISTERESIS)) {
      ventilador = false;
      digitalWrite(VENTILADOR_PIN, LOW);
    }
  }
}

// Callback cuando cambia el Switch 'ventilador' desde el Dashboard
void onVentiladorChange() {
  modoManual = true; // Toma control manual al pulsar el interruptor en la nube
  digitalWrite(VENTILADOR_PIN, ventilador ? HIGH : LOW);
  Serial.print("Control manual ventilador: ");
  Serial.println(ventilador ? "ENCENDIDO" : "APAGADO");
}

// Callback cuando cambia el Slider 'umbral' desde el Dashboard
void onUmbralChange() {
  modoManual = false; // Devuelve el control al modo automático con el nuevo umbral
  Serial.print("Nuevo umbral de temperatura: ");
  Serial.println(umbral);
  ejecutarLogicaControl();
}

// Callback cuando cambia el widget Scheduler 'horario' desde el Dashboard
void onHorarioChange() {
  Serial.println("Programación horaria actualizada");
  ejecutarLogicaControl();
}