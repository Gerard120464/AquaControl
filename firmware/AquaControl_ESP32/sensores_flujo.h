/**
 * Flujo — YF-402 digital GPIO36 (alimentación 3,3 V).
 *
 * Salida de pulsos → caudal en L/min.
 * Sin agua / sin pulsos → flujo = 0 L/min en Firebase.
 *
 * Firebase: /flujo
 */

#ifndef SENSORES_FLUJO_H
#define SENSORES_FLUJO_H

#include <Arduino.h>
#include "pines_aquacontrol.h"
#include "firebase_escritura.h"

extern String rutaTanqueBase;

#ifndef FLUJO_MIN_LECTURA_MS
#define FLUJO_MIN_LECTURA_MS 2000UL
#endif

/** Pulsos por litro del YF-402 (ajustar en campo si hace falta). */
#ifndef FLUJO_PULSOS_POR_LITRO
#define FLUJO_PULSOS_POR_LITRO 450.0f
#endif

namespace SensorFlujo {

inline volatile uint32_t& contadorPulsosIsr() {
  static volatile uint32_t n = 0;
  return n;
}

inline float& ultimaLectura() {
  static float v = 0.0f;
  return v;
}

inline unsigned long& ultimaLecturaMs() {
  static unsigned long t = 0;
  return t;
}

inline void IRAM_ATTR isrPulsoFlujo() {
  contadorPulsosIsr()++;
}

inline bool valorValido(float lpm) {
  return !isnan(lpm) && isfinite(lpm) && lpm >= 0.0f;
}

inline void iniciar() {
  pinMode(PIN_FLUJO, INPUT);
  attachInterrupt(digitalPinToInterrupt(PIN_FLUJO), isrPulsoFlujo, RISING);
  ultimaLectura() = 0.0f;
  Serial.printf(
      "[FLUJO] YF-402 GPIO%d — pulsos/L=%.0f, intervalo=%lu ms\n",
      PIN_FLUJO, FLUJO_PULSOS_POR_LITRO, (unsigned long)FLUJO_MIN_LECTURA_MS);
}

inline bool procedimientoLeer() {
  unsigned long ahora = millis();
  if (ahora - ultimaLecturaMs() < FLUJO_MIN_LECTURA_MS) {
    return false;
  }

  const float intervaloSeg =
      (float)(ahora - ultimaLecturaMs()) / 1000.0f;
  ultimaLecturaMs() = ahora;

  uint32_t pulsos = 0;
  noInterrupts();
  pulsos = contadorPulsosIsr();
  contadorPulsosIsr() = 0;
  interrupts();

  float litros = (float)pulsos / FLUJO_PULSOS_POR_LITRO;
  float lpm = (intervaloSeg > 0.0f) ? (litros / intervaloSeg) * 60.0f : 0.0f;
  if (lpm < 0.0f) lpm = 0.0f;

  ultimaLectura() = lpm;
  Serial.printf("[FLUJO] pulsos=%lu → %.2f L/min\n", (unsigned long)pulsos, lpm);
  return true;
}

inline float litrosPorMinuto() { return ultimaLectura(); }

inline bool procedimientoPublicar() {
  procedimientoLeer();
  if (rutaTanqueBase.length() == 0) return false;

  float lpm = ultimaLectura();
  if (!valorValido(lpm)) return false;

  bool ok = escribirSensorFirebaseFloat(rutaTanqueBase + "/flujo", lpm);
  if (ok) {
    Serial.printf("[FLUJO] Firebase flujo=%.2f L/min\n", lpm);
  }
  return ok;
}

}  // namespace SensorFlujo

#endif
