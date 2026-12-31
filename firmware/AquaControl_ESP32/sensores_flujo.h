/**
 * Turbidez — Turbidity Sensor V1.0 en GPIO36 (alimentación 3,2 V).
 * GPIO36 ya no tiene la 4,7 kΩ a 3,3 V.
 *
 * Promedia 16 lecturas con analogReadMilliVolts.
 * El ADC del ESP32 no usa los 3,2 V del sensor como referencia.
 *
 * Escala:
 *   0 %   = 1,6 V
 *   100 % = 0 V
 *   % = 100 × (1,6 − V) / 1,6
 * El resultado se limita entre 0 y 100.
 *
 * Servidor de la app: /turbidez
 */

#ifndef SENSORES_FLUJO_H
#define SENSORES_FLUJO_H

#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include "pines_aquacontrol.h"
#include "sensores_adc_util.h"

extern String rutaTanqueBase;

#ifndef TURBIDEZ_SERVIDOR
#define TURBIDEZ_SERVIDOR "https://5.222.33.80"
#endif

#ifndef FLUJO_MIN_LECTURA_MS
#define FLUJO_MIN_LECTURA_MS 2000UL
#endif

#ifndef TURBIDEZ_MUESTRAS
#define TURBIDEZ_MUESTRAS 16
#endif

#ifndef TURBIDEZ_V_LUZ_TOTAL
#define TURBIDEZ_V_LUZ_TOTAL 1.6f
#endif

#ifndef TURBIDEZ_V_CIEN
#define TURBIDEZ_V_CIEN 0.0f
#endif

namespace SensorFlujo {

inline float& ultimaLectura() {
  static float v = NAN;
  return v;
}

inline unsigned long& ultimaLecturaMs() {
  static unsigned long t = 0;
  return t;
}

inline bool valorValido(float pct) {
  return !isnan(pct) && isfinite(pct) && pct >= 0.0f && pct <= 100.0f;
}

/** 16 lecturas analogReadMilliVolts; promedio en voltios del pin. */
inline float leerVoltajePin_() {
  uint32_t sumaMv = 0;
  for (int i = 0; i < TURBIDEZ_MUESTRAS; i++) {
    adcMuxTomar_();
    sumaMv += analogReadMilliVolts(PIN_FLUJO);
    adcMuxSoltar_();
  }
  return (sumaMv / (float)TURBIDEZ_MUESTRAS) / 1000.0f;
}

/** 0 % = 1,6 V. 100 % = 0 V. */
inline float porcentajeDesdeVoltaje_(float voltios) {
  float pct = 100.0f * (TURBIDEZ_V_LUZ_TOTAL - voltios) /
              (TURBIDEZ_V_LUZ_TOTAL - TURBIDEZ_V_CIEN);
  if (pct < 0.0f) pct = 0.0f;
  if (pct > 100.0f) pct = 100.0f;
  return pct;
}

inline void iniciar() {
  pinMode(PIN_FLUJO, INPUT);
#if defined(ADC_11db)
  analogSetPinAttenuation(PIN_FLUJO, ADC_11db);
#endif
  analogReadResolution(12);
  ultimaLectura() = NAN;
  Serial.printf(
      "[TURBIDEZ] Sensor V1.0 GPIO%d — 1,6 V=0 %%, 0 V=100 %%\n",
      PIN_FLUJO);
}

inline bool procedimientoLeer() {
  unsigned long ahora = millis();
  if (ahora - ultimaLecturaMs() < FLUJO_MIN_LECTURA_MS) {
    return false;
  }
  ultimaLecturaMs() = ahora;

  const float voltios = leerVoltajePin_();
  const float pct = porcentajeDesdeVoltaje_(voltios);
  ultimaLectura() = pct;
  Serial.printf("Turbidez: %.3f V → %.1f %%\n", voltios, pct);
  return true;
}

inline float litrosPorMinuto() { return ultimaLectura(); }

/** Lectura local para GPIO18. No espera el ciclo de publicación. */
inline void leerParaSalida() {
  ultimaLecturaMs() = millis();
  const float voltios = leerVoltajePin_();
  ultimaLectura() = porcentajeDesdeVoltaje_(voltios);
}

inline bool publicarTurbidezServidor_(float pct) {
  if (WiFi.status() != WL_CONNECTED) return false;

  String ruta = rutaTanqueBase;
  while (ruta.startsWith("/")) ruta.remove(0, 1);
  String url = String(TURBIDEZ_SERVIDOR) + "/" + ruta + "/turbidez.json";

  WiFiClientSecure cliente;
  cliente.setInsecure();
  HTTPClient http;
  http.setTimeout(8000);
  if (!http.begin(cliente, url)) {
    cliente.stop();
    return false;
  }
  http.addHeader("Content-Type", "application/json");
  char cuerpo[24];
  snprintf(cuerpo, sizeof(cuerpo), "%.1f", pct);
  int code = http.PUT(cuerpo);
  http.end();
  cliente.stop();
  if (code < 200 || code >= 300) {
    Serial.printf("turbidez PUT %s -> HTTP %d\n", url.c_str(), code);
    return false;
  }
  return true;
}

inline bool procedimientoPublicar() {
  if (!procedimientoLeer() && !valorValido(ultimaLectura())) return false;
  if (rutaTanqueBase.length() == 0) return false;

  float pct = ultimaLectura();
  if (!valorValido(pct)) return false;

  bool ok = publicarTurbidezServidor_(pct);
  if (ok) {
    Serial.printf("turbidez %.1f %% → %s%s/turbidez\n", pct,
                  TURBIDEZ_SERVIDOR, rutaTanqueBase.c_str());
  }
  return ok;
}

}  // namespace SensorFlujo

#endif
