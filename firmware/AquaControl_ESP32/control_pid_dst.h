/**
 * Control DST ON/OFF (no ángulo TRIAC).
 *
 *   Sensor:  ADC TDS GPIO35 (sensores_tds.h)
 *   Salida:  recirculador GPIO19 — ON si DST > setup_DST, OFF si DST ≤ setup_DST
 *
 * Setpoint: Firebase .../setup_DST (EEPROM sin WiFi)
 * Habilitar: equipos/recirculador (encendido/apagado)
 */

#ifndef CONTROL_PID_DST_H
#define CONTROL_PID_DST_H

#include <Arduino.h>
#include "pines_aquacontrol.h"
#include "sensores_tds.h"
#if CONTROL_PID_ROP_ACTIVO
#include "control_pid_rop.h"
#endif

#ifndef PIN_RECIRCULADOR
#define PIN_RECIRCULADOR PIN_SAL_RECIRCULADOR  // GPIO19
#endif

#ifndef PID_DST_SETPOINT
#define PID_DST_SETPOINT 400.0f
#endif

#ifndef PID_DST_MS
#define PID_DST_MS 5000UL
#endif

namespace ControlPidDst {

inline bool& activo() {
  /** Arranca apagado; Firebase equipos/recirculador lo habilita. */
  static bool v = false;
  return v;
}

inline float& setpoint() {
  static float v = PID_DST_SETPOINT;
  return v;
}

inline unsigned long& ultimoMs_() { static unsigned long v = 0; return v; }
inline bool& salidaLogEstado_() { static bool v = false; return v; }

inline void escribirSalida_(bool on) {
  const bool nivel =
#if PIN_RECIRCULADOR_ACTIVO_LOW
      !on;
#else
      on;
#endif
  digitalWrite(PIN_RECIRCULADOR, nivel ? HIGH : LOW);
  if (salidaLogEstado_() != on) {
    salidaLogEstado_() = on;
    Serial.printf("[DST ON/OFF] Salida GPIO%u → %s\n", PIN_RECIRCULADOR,
                  on ? "ON" : "OFF");
  }
}

inline bool leerSalidaFisica_() {
  const bool nivel = digitalRead(PIN_RECIRCULADOR) == HIGH;
#if PIN_RECIRCULADOR_ACTIVO_LOW
  return !nivel;
#else
  return nivel;
#endif
}

/** ON si DST > setup_DST; también ON si ROP > setup_ORP. */
inline void evaluarSalida_(float dst) {
  bool on = dst > setpoint();
#if CONTROL_PID_ROP_ACTIVO
  if (ControlPidRop::demandaSalidas()) on = true;
#endif
  escribirSalida_(on);
}

inline void iniciar() {
  pinMode(PIN_RECIRCULADOR, OUTPUT);
  escribirSalida_(false);
  ultimoMs_() = millis();

  Serial.printf(
      "[DST ON/OFF] ADC=GPIO%u salida=GPIO%u | ON si DST > %.0f ppm\n",
      PIN_ADC_TDS, PIN_RECIRCULADOR, setpoint());
}

inline void setActivo(bool on) {
  activo() = on;
  if (!on) escribirSalida_(false);
}

inline void setSetpoint(float ppm) {
  if (ppm < 0.0f) ppm = 0.0f;
  if (ppm > 2000.0f) ppm = 2000.0f;
  setpoint() = ppm;
}

inline bool salidaEncendida() { return leerSalidaFisica_(); }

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
  if (ahora - ultimoMs_() < PID_DST_MS) return;
  ultimoMs_() = ahora;

#if CONTROL_PID_ROP_ACTIVO
  if (demandaRop) {
    escribirSalida_(true);
    Serial.printf("[DST ON/OFF] ROP > setup → recirculador ON\n");
    return;
  }
#endif

  SensorTds::procedimientoLeer();
  const float dst = SensorTds::dstPpm();
  if (!SensorTds::valorValido(dst)) {
    escribirSalida_(false);
    return;
  }

  evaluarSalida_(dst);

  Serial.printf("[DST ON/OFF] DST=%.0f setup=%.0f → %s (DST>setup)\n", dst,
                setpoint(), salidaEncendida() ? "ON" : "OFF");
}

}  // namespace ControlPidDst

#endif
