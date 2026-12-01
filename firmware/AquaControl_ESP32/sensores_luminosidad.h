/**
 * Luminosidad — ADC GPIO34.
 *
 * Escala: % de luz máxima.
 *   0 %   = ~0 V (oscuro / sin sensor)
 *   100 % = 3,3 V (luz máxima, ADC saturado)
 *
 * Sin sensor (pin flotante / ruido) → luminosidad = 0 % en Firebase.
 *
 * Firebase: /luminosidad
 */

#ifndef SENSORES_LUMINOSIDAD_H
#define SENSORES_LUMINOSIDAD_H

#include <Arduino.h>
#include "pines_aquacontrol.h"
#include "sensores_adc_util.h"
#include "firebase_escritura.h"

extern String rutaTanqueBase;

#ifndef LUX_MIN_LECTURA_MS
#define LUX_MIN_LECTURA_MS 2000UL
#endif

#ifndef LUX_ADC_RAW_CERO
/** ADC ≤ esto ≈ 0 V (sin LDR / oscuro total). */
#define LUX_ADC_RAW_CERO 150
#endif

#ifndef LUX_ADC_RAW_MIN
/** ADC ≥ esto con señal estable: LDR conectado. */
#define LUX_ADC_RAW_MIN 300
#endif

#ifndef LUX_ADC_MAX_DISPERSION
/** Dispersión alta → pin flotante, no publicar lectura falsa. */
#define LUX_ADC_MAX_DISPERSION 80
#endif

#ifndef LUX_ADC_RAW_MAX
/** ADC que corresponde a 100 % luz máxima (3,3 V). */
#define LUX_ADC_RAW_MAX 4095
#endif

namespace SensorLuminosidad {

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

inline bool valorValido(float pct) {
  return !isnan(pct) && isfinite(pct) && pct >= 0.0f && pct <= 100.0f;
}

/** ADC 0…4095 → 0…100 % luz máxima; sin LDR estable → 0 %. */
inline float leerSensor_() {
  int raw = 0;
  int dispersion = 0;
  adcLeerPromedio(PIN_ADC_LUMINOSIDAD, raw, dispersion);
  ultimoRawAdc() = raw;

  if (raw <= LUX_ADC_RAW_CERO) {
    sondaActiva() = false;
    return 0.0f;
  }

  if (raw < LUX_ADC_RAW_MIN || dispersion > LUX_ADC_MAX_DISPERSION) {
    sondaActiva() = false;
    return 0.0f;
  }

  sondaActiva() = true;

  if (raw < 0) raw = 0;
  if (raw > LUX_ADC_RAW_MAX) raw = LUX_ADC_RAW_MAX;

  float pct = (raw * 100.0f) / (float)LUX_ADC_RAW_MAX;
  if (pct < 0.0f) pct = 0.0f;
  if (pct > 100.0f) pct = 100.0f;
  return pct;
}

inline void iniciar() {
  pinMode(PIN_ADC_LUMINOSIDAD, INPUT);
#if defined(ADC_11db)
  analogSetPinAttenuation(PIN_ADC_LUMINOSIDAD, ADC_11db);
#endif
  ultimaLectura() = 0.0f;
  sondaActiva() = false;
  Serial.printf(
      "[LUX] ADC GPIO%d — sin LDR (~0 V / flotante) → luminosidad=0 %%\n",
      PIN_ADC_LUMINOSIDAD);
}

inline bool procedimientoLeer() {
  unsigned long ahora = millis();
  if (ahora - ultimaLecturaMs() < LUX_MIN_LECTURA_MS) {
    return false;
  }

  ultimaLecturaMs() = ahora;
  float pct = leerSensor_();
  ultimaLectura() = pct;

  if (sondaActiva()) {
    Serial.printf("[LUX] LDR activo raw=%d → %.0f %% luz máxima\n", ultimoRawAdc(),
                  pct);
  } else {
    Serial.printf("[LUX] Sin LDR raw=%d → luminosidad=0 %%\n", ultimoRawAdc());
  }
  return true;
}

inline bool sondaConectada() { return sondaActiva(); }

inline float porcentaje() { return ultimaLectura(); }

inline bool procedimientoPublicar() {
  procedimientoLeer();
  if (rutaTanqueBase.length() == 0) return false;

  float pct = ultimaLectura();
  if (!valorValido(pct)) return false;

  bool ok =
      escribirSensorFirebaseFloat(rutaTanqueBase + "/luminosidad", pct);
  if (ok) {
    Serial.printf("[LUX] Firebase luminosidad=%.0f %% (raw=%d%s)\n", pct,
                  ultimoRawAdc(), sondaActiva() ? "" : ", sin LDR");
  }
  return ok;
}

}  // namespace SensorLuminosidad

#endif
