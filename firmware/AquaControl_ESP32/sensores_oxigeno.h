/**
 * Oxígeno disuelto — ADC GPIO33 (calibración pendiente).
 *
 * Sin sonda (~0 V en GPIO33) → oxigeno = 0 mg/L en Firebase.
 * Con sonda (ADC por encima del umbral) → mapeo 0–3,3 V → 0–20 mg/L.
 *
 * Firebase: /oxigeno
 */

#ifndef SENSORES_OXIGENO_H
#define SENSORES_OXIGENO_H

#include <Arduino.h>
#include "pines_aquacontrol.h"
#include "sensores_adc_util.h"
#include "firebase_escritura.h"

extern String rutaTanqueBase;

#ifndef O2_MIN_LECTURA_MS
#define O2_MIN_LECTURA_MS 2000UL
#endif

#ifndef O2_ADC_RAW_CERO
/** ADC ≤ esto ≈ 0 V (sin sonda conectada). */
#define O2_ADC_RAW_CERO 150
#endif

#ifndef O2_ADC_RAW_MIN
/** ADC ≥ esto: sonda conectada y entregando señal. */
#define O2_ADC_RAW_MIN 300
#endif

#ifndef O2_ADC_MAX_DISPERSION
/** Dispersión alta sin señal clara → tratar como 0 (pin flotante). */
#define O2_ADC_MAX_DISPERSION 80
#endif

namespace SensorOxigeno {

inline float& ultimaLectura() {
  static float v = 0.0f;
  return v;
}

inline int& ultimoRawAdc() {
  static int v = 0;
  return v;
}

inline bool& sondaActiva() {
  static bool v = false;
  return v;
}

inline unsigned long& ultimaLecturaMs() {
  static unsigned long t = 0;
  return t;
}

inline bool valorValido(float o2) {
  return !isnan(o2) && isfinite(o2) && o2 >= 0.0f && o2 <= 25.0f;
}

/**
 * 0 V → 0 mg/L. Señal estable por encima del umbral → escala provisional.
 */
inline float leerSensor_() {
  int raw = 0;
  int dispersion = 0;
  adcLeerPromedio(PIN_ADC_O2, raw, dispersion);
  ultimoRawAdc() = raw;

  if (raw <= O2_ADC_RAW_CERO) {
    sondaActiva() = false;
    return 0.0f;
  }

  if (raw < O2_ADC_RAW_MIN || dispersion > O2_ADC_MAX_DISPERSION) {
    sondaActiva() = false;
    return 0.0f;
  }

  sondaActiva() = true;
  const float voltage = adcVoltageEsp32(raw);
  return (voltage / 3.3f) * 20.0f;
}

inline void iniciar() {
  pinMode(PIN_ADC_O2, INPUT);
#if defined(ADC_11db)
  analogSetPinAttenuation(PIN_ADC_O2, ADC_11db);
#endif
  ultimaLectura() = 0.0f;
  sondaActiva() = false;
  Serial.printf("[O2] ADC GPIO%d — sin sonda (~0 V) → oxigeno=0\n", PIN_ADC_O2);
}

inline bool procedimientoLeer() {
  unsigned long ahora = millis();
  if (ahora - ultimaLecturaMs() < O2_MIN_LECTURA_MS) {
    return false;
  }

  ultimaLecturaMs() = ahora;
  float o2 = leerSensor_();
  ultimaLectura() = o2;

  if (sondaActiva()) {
    Serial.printf("[O2] Sonda activa raw=%d → %.2f mg/L\n", ultimoRawAdc(), o2);
  } else {
    Serial.printf("[O2] Sin sonda raw=%d → oxigeno=0 mg/L\n", ultimoRawAdc());
  }
  return true;
}

/** true solo si hay sonda con señal real (no usar PID con lectura forzada a 0). */
inline bool sondaConectada() {
  return sondaActiva();
}

inline float oxigenoDisuelto() {
  return ultimaLectura();
}

/** Lectura local para GPIO14/GPIO18. No espera el ciclo de publicación. */
inline void leerParaSalida() {
  ultimaLecturaMs() = millis();
  ultimaLectura() = leerSensor_();
}

inline bool procedimientoPublicar() {
  procedimientoLeer();
  if (rutaTanqueBase.length() == 0) return false;

  float o2 = ultimaLectura();
  if (!valorValido(o2)) return false;

  bool ok = escribirSensorFirebaseFloat(rutaTanqueBase + "/oxigeno", o2);
  if (ok) {
    Serial.printf("[O2] Firebase oxigeno=%.2f mg/L (raw=%d)\n", o2,
                  ultimoRawAdc());
  }
  return ok;
}

}  // namespace SensorOxigeno

#endif
