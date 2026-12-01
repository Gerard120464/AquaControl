/**
 * DST / TDS — ADC GPIO35 (calibración pendiente).
 *
 * Firebase: /tds
 */

#ifndef SENSORES_TDS_H
#define SENSORES_TDS_H

#include <Arduino.h>
#include "pines_aquacontrol.h"
#include "sensores_adc_util.h"
#include "firebase_escritura.h"

extern String rutaTanqueBase;

#ifndef TDS_MIN_LECTURA_MS
#define TDS_MIN_LECTURA_MS 2000UL
#endif

namespace SensorTds {

inline float& ultimaLectura() {
  static float v = NAN;
  return v;
}

inline unsigned long& ultimaLecturaMs() {
  static unsigned long t = 0;
  return t;
}

inline bool valorValido(float ppm) {
  return !isnan(ppm) && isfinite(ppm) && ppm >= 0.0f && ppm <= 2000.0f;
}

/**
 * Lectura ADC — sustituir por calibración del sensor TDS/DST.
 * Mapeo lineal provisional 0–2000 ppm.
 */
inline float leerSensor_() {
  int raw = 0;
  if (!adcLeerEstable(PIN_ADC_TDS, raw)) return NAN;
  return (raw * 2000.0f) / 4095.0f;
}

inline void iniciar() {
  pinMode(PIN_ADC_TDS, INPUT);
  Serial.printf("[DST] ADC GPIO%d listo\n", PIN_ADC_TDS);
}

inline bool procedimientoLeer() {
  const unsigned long ahora = millis();
  if (ahora - ultimaLecturaMs() < TDS_MIN_LECTURA_MS) {
    return false;
  }

  ultimaLecturaMs() = ahora;
  const float ppm = leerSensor_();
  if (valorValido(ppm)) {
    ultimaLectura() = ppm;
    Serial.printf("[DST] Lectura → %.0f ppm\n", ppm);
    return true;
  }

  ultimaLectura() = NAN;
  Serial.println("[DST] Sin lectura — ADC flotante o sonda no conectada (GPIO35)");
  return false;
}

inline float dstPpm() { return ultimaLectura(); }

inline bool procedimientoPublicar() {
  if (!procedimientoLeer()) return false;
  if (rutaTanqueBase.length() == 0) return false;

  const float ppm = ultimaLectura();
  if (!valorValido(ppm)) return false;

  const bool ok = escribirSensorFirebaseFloat(rutaTanqueBase + "/tds", ppm);
  if (ok) {
    Serial.printf("[DST] Firebase tds=%.0f ppm\n", ppm);
  }
  return ok;
}

}  // namespace SensorTds

#endif
