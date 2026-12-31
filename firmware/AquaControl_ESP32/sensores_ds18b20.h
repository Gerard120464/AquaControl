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
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "pines_aquacontrol.h"
#include "firebase_escritura.h"

extern String rutaTanqueBase;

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

inline float temperaturaAgua();

inline SemaphoreHandle_t& mutexBus_() {
  static SemaphoreHandle_t m = nullptr;
  return m;
}

inline bool& busEnTarea_() {
  static bool v = false;
  return v;
}

inline void asegurarMutex_() {
  if (mutexBus_() == nullptr) {
    mutexBus_() = xSemaphoreCreateMutex();
  }
}

inline void tomarBus_() {
  asegurarMutex_();
  if (mutexBus_() != nullptr) {
    xSemaphoreTake(mutexBus_(), portMAX_DELAY);
  }
}

inline void soltarBus_() {
  if (mutexBus_() != nullptr) {
    xSemaphoreGive(mutexBus_());
  }
}

inline void reservarBusParaTarea() {
  asegurarMutex_();
  busEnTarea_() = true;
}

inline bool valorValido(float t) {
  return !isnan(t) && t > -5.0f && t < 60.0f && t != -127.0f && t != 85.0f;
}

inline bool& conversionRapidaPedida() {
  static bool v = false;
  return v;
}

inline unsigned long& conversionRapidaInicioMs() {
  static unsigned long v = 0;
  return v;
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
  asegurarMutex_();
  pinMode(PIN_TEMP_AGUA, INPUT_PULLUP);
  ds18().begin();
  ds18().setWaitForConversion(true);
  ds18().setResolution(10);  // ~375 ms, suficiente precisión
  escanearBus();
}

/** Lectura local del núcleo del calentador. No consulta el servidor. */
inline bool leerParaControl() {
  tomarBus_();
  if (sensoresDetectados() == 0) {
    static unsigned long ultimoEscaneo = 0;
    if (millis() - ultimoEscaneo > 30000UL) {
      ultimoEscaneo = millis();
      escanearBus();
    }
    if (sensoresDetectados() == 0) {
      soltarBus_();
      return false;
    }
  }

  conversionRapidaPedida() = false;
  ds18().setWaitForConversion(true);
  ds18().requestTemperatures();
  float tempAgua = ds18().getTempCByIndex(0);
  bool ok = false;
  if (valorValido(tempAgua)) {
    ultimaTempAgua() = tempAgua;
    ok = true;
  }
  soltarBus_();

  if (ok) {
    Serial.printf("[DS18B20] Lectura → T agua=%.2f°C\n", tempAgua);
    return true;
  }
  Serial.printf("[DS18B20] ERROR lectura (raw=%.2f) — revisar GPIO4 y pull-up\n",
                tempAgua);
  return false;
}

inline void pedirConversionRapida() {
  if (busEnTarea_()) return;
  if (sensoresDetectados() == 0) {
    static unsigned long ultimoEscaneo = 0;
    if (millis() - ultimoEscaneo > 30000UL) {
      ultimoEscaneo = millis();
      escanearBus();
    }
    if (sensoresDetectados() == 0) return;
  }
  ds18().setWaitForConversion(false);
  ds18().requestTemperatures();
  conversionRapidaPedida() = true;
  conversionRapidaInicioMs() = millis();
}

inline bool conversionRapidaLista() {
  if (!conversionRapidaPedida()) return false;
  return millis() - conversionRapidaInicioMs() >=
         ds18().millisToWaitForConversion(ds18().getResolution());
}

inline bool leerConversionRapida() {
  if (!conversionRapidaLista()) return false;
  float tempAgua = ds18().getTempCByIndex(0);
  conversionRapidaPedida() = false;
  ds18().setWaitForConversion(true);
  if (valorValido(tempAgua)) {
    ultimaTempAgua() = tempAgua;
    Serial.printf("[DS18B20] Lectura → T agua=%.2f°C\n", tempAgua);
    return true;
  }
  Serial.printf("[DS18B20] ERROR lectura (raw=%.2f) — revisar GPIO4 y pull-up\n", tempAgua);
  return false;
}

/** Solo lectura + log Serial. Si la tarea del calentador ya es dueña del bus,
 *  devuelve la última lectura local y no toca el DS18B20. */
inline bool procedimientoLeer() {
  if (busEnTarea_()) {
    tomarBus_();
    const float t = ultimaTempAgua();
    soltarBus_();
    return valorValido(t);
  }
  tomarBus_();
  if (sensoresDetectados() == 0) {
    // Reintentar detectar (sensor conectado después del arranque)
    static unsigned long ultimoEscaneo = 0;
    if (millis() - ultimoEscaneo > 30000UL) {
      ultimoEscaneo = millis();
      escanearBus();
    }
    if (sensoresDetectados() == 0) {
      soltarBus_();
      return false;
    }
  }

  conversionRapidaPedida() = false;
  ds18().setWaitForConversion(true);
  ds18().requestTemperatures();
  float tempAgua = ds18().getTempCByIndex(0);
  bool ok = valorValido(tempAgua);
  if (ok) ultimaTempAgua() = tempAgua;
  soltarBus_();

  if (ok) {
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

  float tempAgua = temperaturaAgua();
  if (escribirSensorFirebaseFloat(rutaTanqueBase + "/temperatura", tempAgua)) {
    Serial.printf("[DS18B20] servidor OK → T agua=%.2f°C\n", tempAgua);
  } else {
    Serial.println("[DS18B20] el servidor NO escribió (¿WiFi/servidor listos?)");
  }
}

inline float temperaturaAgua() {
  tomarBus_();
  const float t = ultimaTempAgua();
  soltarBus_();
  return t;
}

}  // namespace SensorDs18b20

#endif
