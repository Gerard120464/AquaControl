/**
 * Control oxígeno ON/OFF con histéresis (no ángulo TRIAC).
 *
 *   Sensor:  ADC O₂ GPIO33 (sensores_oxigeno.h)
 *   Salida:  nanoburbujas GPIO14 — ON si O₂ < objetivo, OFF si O₂ >= objetivo
 *
 * Setpoint: Firebase .../setup_oxigeno
 * Habilitar: equipos/nanoburbujas (encendido/apagado)
 *
 * Solo la temperatura usa ángulo de disparo TRIAC (control_pid_temp.h).
 */

#ifndef CONTROL_PID_OXIGENO_H
#define CONTROL_PID_OXIGENO_H

#include <Arduino.h>
#include "pines_aquacontrol.h"
#include "sensores_oxigeno.h"
#if CONTROL_PID_ROP_ACTIVO
#include "control_pid_rop.h"
#endif

#ifndef PIN_AERADOR
#define PIN_AERADOR PIN_SAL_NANOBURBUJAS  // GPIO14
#endif

#ifndef PID_O2_SETPOINT
#define PID_O2_SETPOINT 7.0f
#endif

#ifndef PID_O2_MS
#define PID_O2_MS 5000UL
#endif

#ifndef PID_O2_HISTERESIS
#define PID_O2_HISTERESIS 0.05f
#endif

namespace ControlPidO2 {

inline bool& activo() {
  /** Arranca apagado; Firebase equipos/nanoburbujas lo habilita. */
  static bool v = false;
  return v;
}

inline float& setpoint() {
  static float v = PID_O2_SETPOINT;
  return v;
}

inline unsigned long& ultimoMs_() { static unsigned long v = 0; return v; }
inline bool& salidaLogEstado_() { static bool v = false; return v; }

inline void escribirSalida_(bool on) {
  const bool nivel =
#if PIN_AERADOR_ACTIVO_LOW
      !on;
#else
      on;
#endif
  digitalWrite(PIN_AERADOR, nivel ? HIGH : LOW);
  if (salidaLogEstado_() != on) {
    salidaLogEstado_() = on;
    Serial.printf("[O2 ON/OFF] Salida GPIO%u → %s\n", PIN_AERADOR,
                  on ? "ON" : "OFF");
  }
}

inline bool leerSalidaFisica_() {
  const bool nivel = digitalRead(PIN_AERADOR) == HIGH;
#if PIN_AERADOR_ACTIVO_LOW
  return !nivel;
#else
  return nivel;
#endif
}

inline bool salidaEncendida() { return leerSalidaFisica_(); }

inline void evaluarSalida_(float o2) {
  bool on = false;
  if (o2 < setpoint() - PID_O2_HISTERESIS) {
    on = true;
  } else if (o2 < setpoint()) {
    on = salidaEncendida();
  }
#if CONTROL_PID_ROP_ACTIVO
  if (ControlPidRop::demandaSalidas()) on = true;
#endif
  escribirSalida_(on);
}

inline void iniciar() {
  pinMode(PIN_AERADOR, OUTPUT);
  escribirSalida_(false);
  ultimoMs_() = millis();

  Serial.printf(
      "[O2 ON/OFF] ADC=GPIO%u salida=GPIO%u | objetivo=%.1f mg/L\n",
      PIN_ADC_O2, PIN_AERADOR, setpoint());
}

inline void setActivo(bool on) {
  activo() = on;
  if (!on) escribirSalida_(false);
}

inline void setSetpoint(float o2) {
  if (o2 < 3.0f) o2 = 3.0f;
  if (o2 > 15.0f) o2 = 15.0f;
  setpoint() = o2;
}

inline void procedimientoDesdeLoop() {
#if CONTROL_PID_ROP_ACTIVO
  const bool demandaRop = ControlPidRop::demandaSalidas();
#endif
  if (!activo()) {
#if CONTROL_PID_ROP_ACTIVO
    escribirSalida_(demandaRop);
#else
    escribirSalida_(false);
#endif
    return;
  }

  const unsigned long ahora = millis();
  if (ahora - ultimoMs_() < PID_O2_MS) return;
  ultimoMs_() = ahora;

#if CONTROL_PID_ROP_ACTIVO
  if (demandaRop) {
    escribirSalida_(true);
    Serial.printf("[O2 ON/OFF] ROP > setup → nanoburbujas ON\n");
    return;
  }
#endif

  SensorOxigeno::procedimientoLeer();
  if (!SensorOxigeno::sondaConectada()) {
    escribirSalida_(false);
    return;
  }
  float o2 = SensorOxigeno::oxigenoDisuelto();
  if (!SensorOxigeno::valorValido(o2)) {
    escribirSalida_(false);
    return;
  }

  evaluarSalida_(o2);

  Serial.printf("[O2 ON/OFF] O2=%.2f objetivo=%.1f → %s\n", o2, setpoint(),
                salidaEncendida() ? "ON" : "OFF");
}

}  // namespace ControlPidO2

#endif
