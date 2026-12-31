/**
 * pH — ADC GPIO32 (calibración pendiente).
 * No publica si el ADC está flotante o la lectura no es válida.
 *
 * Firebase: /ph
 */

#ifndef SENSORES_PH_H
#define SENSORES_PH_H

#include <Arduino.h>
#include "pines_aquacontrol.h"
#include "sensores_adc_util.h"
#include "firebase_escritura.h"

extern String rutaTanqueBase;

#ifndef PH_MIN_LECTURA_MS
#define PH_MIN_LECTURA_MS 2000UL
#endif

namespace SensorPh {

inline float& ultimaLectura() {
  static float v = NAN;
  return v;
}

inline unsigned long& ultimaLecturaMs() {
  static unsigned long t = 0;
  return t;
}

inline bool valorValido(float ph) {
  return !isnan(ph) && isfinite(ph) && ph >= 0.0f && ph <= 14.0f;
}

/**
 * Lectura ADC provisional — sustituir por calibración del sensor de pH.
 * 0–3,3 V → 0–14 pH (ajustar según sonda).
 */
inline float leerSensor_() {
  int raw = 0;
  if (!adcLeerEstable(PIN_ADC_PH, raw)) return NAN;
  const float voltage = adcVoltageEsp32(raw);
  return (voltage / 3.3f) * 14.0f;
}

inline void iniciar() {
  pinMode(PIN_ADC_PH, INPUT);
#if defined(ADC_11db)
  analogSetPinAttenuation(PIN_ADC_PH, ADC_11db);
#endif
  Serial.printf("[pH] ADC GPIO%d listo (sin sonda = no publica)\n", PIN_ADC_PH);
}

inline bool procedimientoLeer() {
  const unsigned long ahora = millis();
  if (ahora - ultimaLecturaMs() < PH_MIN_LECTURA_MS) {
    return false;
  }

  ultimaLecturaMs() = ahora;
  const float ph = leerSensor_();
  if (valorValido(ph)) {
    ultimaLectura() = ph;
    Serial.printf("[pH] Lectura → %.2f\n", ph);
    return true;
  }

  ultimaLectura() = NAN;
  Serial.println("[pH] Sin lectura — ADC flotante o sonda no conectada (GPIO32)");
  return false;
}

inline float phAgua() { return ultimaLectura(); }

inline bool procedimientoPublicar() {
  if (!procedimientoLeer()) return false;
  if (rutaTanqueBase.length() == 0) return false;

  const float ph = ultimaLectura();
  if (!valorValido(ph)) return false;

  const bool ok = escribirSensorFirebaseFloat(rutaTanqueBase + "/ph", ph);
  if (ok) {
    Serial.printf("[pH] Firebase ph=%.2f\n", ph);
  }
  return ok;
}

}  // namespace SensorPh

#endif
