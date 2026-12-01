/**
 * Control ROP ON/OFF.
 *
 *   Sensor:  ADC ROP PIN_ADC_ROP (GPIO39 por defecto; GPIO34 es luminosidad)
 *   Salidas: nanoburbujas GPIO14 + recirculador GPIO19 — ON si ROP > setup_ORP
 *
 * Setpoint: Firebase .../setup_ORP (EEPROM sin WiFi)
 * Se combina (OR) con control O₂ y DST en sus respectivas salidas.
 */

#ifndef CONTROL_PID_ROP_H
#define CONTROL_PID_ROP_H

#include <Arduino.h>
#include "pines_aquacontrol.h"
#include "sensores_rop.h"

#ifndef PID_ROP_SETPOINT
#define PID_ROP_SETPOINT 400.0f
#endif

#ifndef PID_ROP_MS
#define PID_ROP_MS 5000UL
#endif

namespace ControlPidRop {

inline float& setpoint() {
  static float v = PID_ROP_SETPOINT;
  return v;
}

inline unsigned long& ultimoMs_() { static unsigned long v = 0; return v; }
inline bool& demandaSalidas_() { static bool v = false; return v; }

inline void setSetpoint(float mv) {
  if (mv < 0.0f) mv = 0.0f;
  if (mv > 2000.0f) mv = 2000.0f;
  setpoint() = mv;
}

/** true si ROP > setup_ORP (nanoburbujas y recirculador deben encenderse). */
inline bool demandaSalidas() { return demandaSalidas_(); }

inline void evaluarDemanda_(float rop) {
  demandaSalidas_() = rop > setpoint();
}

inline void iniciar() {
  ultimoMs_() = millis();
  demandaSalidas_() = false;
  Serial.printf("[ROP ON/OFF] ADC=GPIO%u | ON nano+recirc si ROP > %.0f mV\n",
                PIN_ADC_ROP, setpoint());
}

inline void procedimientoDesdeLoop() {
  const unsigned long ahora = millis();
  if (ahora - ultimoMs_() < PID_ROP_MS) return;
  ultimoMs_() = ahora;

  SensorRop::procedimientoLeer();
  float rop = SensorRop::ropMv();
  if (!SensorRop::valorValido(rop)) {
    demandaSalidas_() = false;
    return;
  }

  evaluarDemanda_(rop);

  Serial.printf("[ROP ON/OFF] ROP=%.0f setup=%.0f → demanda %s\n", rop,
                setpoint(), demandaSalidas_() ? "ON (nano+recirc)" : "OFF");
}

}  // namespace ControlPidRop

#endif
