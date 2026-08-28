/**
 * DHT21 / AM2301 — GPIO05
 * Temperatura externa + humedad ambiente.
 *
 * Librería: DHT sensor library (Adafruit) + Adafruit Unified Sensor
 */
#ifndef SENSORES_DHT21_H
#define SENSORES_DHT21_H

#include <Arduino.h>
#include <DHT.h>
#include "pines_aquacontrol.h"

extern String rutaTanqueBase;
extern bool escribirFirebaseFloat(const String &path, float valor);

#ifndef DHT21_MIN_LECTURA_MS
#define DHT21_MIN_LECTURA_MS 2500UL
#endif

namespace SensorDht21 {

inline DHT& dht() {
  // AM2301 = DHT21; en muchos módulos funciona como DHT22
  static DHT instancia(PIN_DHT21, DHT22);
  return instancia;
}

inline float& ultimaTempExt() {
  static float v = NAN;
  return v;
}

inline float& ultimaHumedad() {
  static float v = NAN;
  return v;
}

inline unsigned long& ultimaLecturaMs() {
  static unsigned long t = 0;
  return t;
}

inline bool valorValidoTemp(float t) {
  return !isnan(t) && t > -40.0f && t < 80.0f;
}

inline bool valorValidoHum(float h) {
  return !isnan(h) && h >= 0.0f && h <= 100.0f;
}

inline void iniciar() {
  pinMode(PIN_DHT21, INPUT_PULLUP);
  dht().begin();
  delay(2000);  // estabilización DHT tras energizar
  Serial.printf("[DHT21] GPIO%d listo (tipo DHT22/AM2301)\n", PIN_DHT21);
}

/** Solo lectura + log Serial (siempre, aunque no haya WiFi). */
inline bool procedimientoLeer() {
  unsigned long ahora = millis();
  if (ahora - ultimaLecturaMs() < DHT21_MIN_LECTURA_MS) {
    return valorValidoTemp(ultimaTempExt()) || valorValidoHum(ultimaHumedad());
  }

  ultimaLecturaMs() = ahora;
  float tempExt = dht().readTemperature();
  float humedad = dht().readHumidity();

  if (valorValidoTemp(tempExt)) ultimaTempExt() = tempExt;
  if (valorValidoHum(humedad)) ultimaHumedad() = humedad;

  if (valorValidoTemp(tempExt) || valorValidoHum(humedad)) {
    Serial.printf("[DHT21] Lectura → Text=%.1f°C Hum=%.0f%%\n",
                  valorValidoTemp(tempExt) ? tempExt : ultimaTempExt(),
                  valorValidoHum(humedad) ? humedad : ultimaHumedad());
    return true;
  }

  Serial.printf("[DHT21] ERROR lectura (raw T=%.1f H=%.1f) — GPIO%d, pull-up 10k\n",
                tempExt, humedad, PIN_DHT21);
  return false;
}

/** Publica en Firebase del tanque (requiere WiFi + Firebase listos). */
inline void procedimientoPublicar() {
  if (!procedimientoLeer()) return;
  if (rutaTanqueBase.length() == 0) {
    Serial.println("[DHT21] Sin ruta tanque — aún no configurada");
    return;
  }

  float tempExt = ultimaTempExt();
  float humedad = ultimaHumedad();
  bool okTemp = false;
  bool okHum = false;

  if (valorValidoTemp(tempExt)) {
    okTemp = escribirFirebaseFloat(rutaTanqueBase + "/temperaturaExterna", tempExt);
  }
  if (valorValidoHum(humedad)) {
    okHum = escribirFirebaseFloat(rutaTanqueBase + "/humedad", humedad);
  }

  if (okTemp || okHum) {
    Serial.printf("[DHT21] Firebase OK → Text=%.1f°C Hum=%.0f%%\n",
                  valorValidoTemp(tempExt) ? tempExt : 0.0f,
                  valorValidoHum(humedad) ? humedad : 0.0f);
  } else {
    Serial.println("[DHT21] Firebase NO escribió (¿WiFi/Firebase listos?)");
  }
}

inline float temperaturaExterna() {
  return ultimaTempExt();
}

inline float humedadAmbiente() {
  return ultimaHumedad();
}

}  // namespace SensorDht21

#endif
