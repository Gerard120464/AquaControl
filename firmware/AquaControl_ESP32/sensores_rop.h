/**
 * ORP (potencial redox) — ADC PIN_ADC_ROP (GPIO39 por defecto).
 *
 * Sin sonda (~0 V) → ORP = 0 mV en Firebase.
 * Con sonda: mapeo provisional 0–3,3 V → 0–1000 mV.
 *
 * Firebase: /orp
 */

#ifndef SENSORES_ROP_H
#define SENSORES_ROP_H

#include <Arduino.h>
#include "pines_aquacontrol.h"
#include "sensores_adc_util.h"
#include "firebase_escritura.h"

extern String rutaTanqueBase;

#ifndef ROP_MIN_LECTURA_MS
#define ROP_MIN_LECTURA_MS 2000UL
#endif

#ifndef ROP_ADC_RAW_CERO
#define ROP_ADC_RAW_CERO 150
#endif

#ifndef ROP_ADC_RAW_MIN
#define ROP_ADC_RAW_MIN 300
#endif

#ifndef ROP_ADC_MAX_DISPERSION
#define ROP_ADC_MAX_DISPERSION 80
#endif

namespace SensorRop {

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

inline bool valorValido(float mv) {
  return !isnan(mv) && isfinite(mv) && mv >= 0.0f && mv <= 2000.0f;
}

inline float leerSensor_() {
  int raw = 0;
  int dispersion = 0;
  adcLeerPromedio(PIN_ADC_ROP, raw, dispersion);
  ultimoRawAdc() = raw;

  if (raw <= ROP_ADC_RAW_CERO) {
    sondaActiva() = false;
    return 0.0f;
  }

  if (raw < ROP_ADC_RAW_MIN || dispersion > ROP_ADC_MAX_DISPERSION) {
    sondaActiva() = false;
    return 0.0f;
  }

  sondaActiva() = true;
  const float voltage = adcVoltageEsp32(raw);
  return (voltage / 3.3f) * 1000.0f;
}

inline void iniciar() {
  pinMode(PIN_ADC_ROP, INPUT);
#if defined(ADC_11db)
  analogSetPinAttenuation(PIN_ADC_ROP, ADC_11db);
#endif
  ultimaLectura() = 0.0f;
  sondaActiva() = false;
  Serial.printf("[ORP] ADC GPIO%d — sin sonda (~0 V) → orp=0 mV\n", PIN_ADC_ROP);
}

inline bool procedimientoLeer() {
  unsigned long ahora = millis();
  if (ahora - ultimaLecturaMs() < ROP_MIN_LECTURA_MS) {
    return false;
  }

  ultimaLecturaMs() = ahora;
  float rop = leerSensor_();
  ultimaLectura() = rop;

  if (sondaActiva()) {
    Serial.printf("[ORP] Sonda activa raw=%d → %.0f mV\n", ultimoRawAdc(), rop);
  } else {
    Serial.printf("[ORP] Sin sonda raw=%d → orp=0 mV\n", ultimoRawAdc());
  }
  return true;
}

inline bool sondaConectada() { return sondaActiva(); }

inline float ropMv() { return ultimaLectura(); }

/** Lectura local para GPIO14/GPIO18. No espera el ciclo de publicación. */
inline void leerParaSalida() {
  ultimaLecturaMs() = millis();
  ultimaLectura() = leerSensor_();
}

inline bool procedimientoPublicar() {
  procedimientoLeer();
  if (rutaTanqueBase.length() == 0) return false;

  float rop = ultimaLectura();
  if (!valorValido(rop)) return false;

  bool ok = escribirSensorFirebaseFloat(rutaTanqueBase + "/orp", rop);
  if (ok) {
    Serial.printf("[ORP] Firebase orp=%.0f mV (raw=%d)\n", rop, ultimoRawAdc());
  }
  return ok;
}

}  // namespace SensorRop

#endif
