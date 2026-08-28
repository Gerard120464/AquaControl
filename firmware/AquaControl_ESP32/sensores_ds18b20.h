/**
 * DS18B20 — GPIO04 (OneWire)
 * Temperatura del agua del tanque.
 *
 * Librerías: OneWire + DallasTemperature
 */
#ifndef SENSORES_DS18B20_H
#define SENSORES_DS18B20_H

#include <Arduino.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include "pines_aquacontrol.h"

extern String rutaTanqueBase;
extern bool escribirFirebaseFloat(const String &path, float valor);

namespace SensorDs18b20 {

inline OneWire& busOneWire() {
  static OneWire ow(PIN_TEMP_AGUA);
  return ow;
}

inline DallasTemperature& ds18() {
  static DallasTemperature instancia(&busOneWire());
  return instancia;
}

inline int& sensoresDetectados() {
  static int n = -1;
  return n;
}

inline float& ultimaTempAgua() {
  static float v = NAN;
  return v;
}

inline bool valorValido(float t) {
  return !isnan(t) && t > -5.0f && t < 60.0f && t != -127.0f && t != 85.0f;
}

inline void escanearBus() {
  ds18().begin();
  int n = 0;
  DeviceAddress addr;
  busOneWire().reset_search();
  while (busOneWire().search(addr)) {
    n++;
  }
  sensoresDetectados() = n;
  Serial.printf("[DS18B20] GPIO%d — sensores en bus: %d\n", PIN_TEMP_AGUA, n);
  if (n == 0) {
    Serial.println("[DS18B20] AVISO: ningún sensor — DATA en GPIO4 + pull-up 4.7k a 3.3V");
  }
}

inline void iniciar() {
  pinMode(PIN_TEMP_AGUA, INPUT_PULLUP);
  ds18().begin();
  ds18().setWaitForConversion(true);
  ds18().setResolution(10);  // ~375 ms, suficiente precisión
  escanearBus();
}

/** Solo lectura + log Serial. */
inline bool procedimientoLeer() {
  if (sensoresDetectados() == 0) {
    // Reintentar detectar (sensor conectado después del arranque)
    static unsigned long ultimoEscaneo = 0;
    if (millis() - ultimoEscaneo > 30000UL) {
      ultimoEscaneo = millis();
      escanearBus();
    }
    if (sensoresDetectados() == 0) return false;
  }

  ds18().requestTemperatures();
  float tempAgua = ds18().getTempCByIndex(0);

  if (valorValido(tempAgua)) {
    ultimaTempAgua() = tempAgua;
    Serial.printf("[DS18B20] Lectura → T agua=%.2f°C\n", tempAgua);
    return true;
  }

  Serial.printf("[DS18B20] ERROR lectura (raw=%.2f) — revisar GPIO4 y pull-up\n", tempAgua);
  return false;
}

/** Publica temperatura agua en Firebase del tanque. */
inline void procedimientoPublicar() {
  if (!procedimientoLeer()) return;
  if (rutaTanqueBase.length() == 0) {
    Serial.println("[DS18B20] Sin ruta tanque — aún no configurada");
    return;
  }

  float tempAgua = ultimaTempAgua();
  if (escribirFirebaseFloat(rutaTanqueBase + "/temperatura", tempAgua)) {
    Serial.printf("[DS18B20] Firebase OK → T agua=%.2f°C\n", tempAgua);
  } else {
    Serial.println("[DS18B20] Firebase NO escribió (¿WiFi/Firebase listos?)");
  }
}

inline float temperaturaAgua() {
  return ultimaTempAgua();
}

}  // namespace SensorDs18b20

#endif
