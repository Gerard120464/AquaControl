/**
 * Setpoints de control en EEPROM — operación sin WiFi / tras corte de red.
 *
 *   114  magic 0xAE (v3: temp+hum+o2+DST+PH+ROP)
 *   115  setup_temperatura (float)
 *   119  setup_humedad     (float)
 *   123  setup_oxigeno     (float)
 *   127  setup_DST         (float)
 *   131  setup_PH          (float)
 *   135  setup_ORP         (float)
 *
 * Arranque: cargarDesdeEEPROM → aplicarSetpointsAlPid()
 * Con WiFi: leer setup_* de Firebase → aplicar* → guardar en EEPROM
 */

#ifndef EEPROM_CONTROL_H
#define EEPROM_CONTROL_H

#include <Arduino.h>
#include <EEPROM.h>
#include "control_pid_temp.h"
#include "control_pid_humedad.h"
#include "control_pid_oxigeno.h"
#include "control_pid_dst.h"
#include "control_pid_rop.h"

#define EEPROM_SETUP_MAGIC_ADDR 114
#define EEPROM_SETUP_MAGIC      0xAE
#define EEPROM_SETUP_MAGIC_V2   0xAD  /* layout anterior (sin ROP) */
#define EEPROM_SETUP_MAGIC_V1   0xAC  /* layout anterior (solo T/Hum/O2) */
#define EEPROM_SETUP_TEMP_ADDR  115
#define EEPROM_SETUP_HUM_ADDR   119
#define EEPROM_SETUP_O2_ADDR    123
#define EEPROM_SETUP_DST_ADDR   127
#define EEPROM_SETUP_PH_ADDR    131
#define EEPROM_SETUP_ROP_ADDR   135

#ifndef SETUP_DST_DEFAULT
#define SETUP_DST_DEFAULT 400.0f
#endif
#ifndef SETUP_PH_DEFAULT
#define SETUP_PH_DEFAULT 7.0f
#endif
#ifndef SETUP_ROP_DEFAULT
#define SETUP_ROP_DEFAULT 400.0f
#endif

namespace EepromControl {

inline float& setpointDst() {
  static float v = SETUP_DST_DEFAULT;
  return v;
}

inline float& setpointPh() {
  static float v = SETUP_PH_DEFAULT;
  return v;
}

inline float& setpointRop() {
  static float v = SETUP_ROP_DEFAULT;
  return v;
}

inline bool setupValidoEnEeprom_() {
  const uint8_t m = EEPROM.read(EEPROM_SETUP_MAGIC_ADDR);
  return m == EEPROM_SETUP_MAGIC || m == EEPROM_SETUP_MAGIC_V2 ||
         m == EEPROM_SETUP_MAGIC_V1;
}

inline bool esMagicV3_() {
  return EEPROM.read(EEPROM_SETUP_MAGIC_ADDR) == EEPROM_SETUP_MAGIC;
}

inline bool esMagicV2_() {
  const uint8_t m = EEPROM.read(EEPROM_SETUP_MAGIC_ADDR);
  return m == EEPROM_SETUP_MAGIC_V2 || m == EEPROM_SETUP_MAGIC;
}

inline bool valorTempValido_(float v) {
  return isfinite(v) && v >= 5.0f && v <= 45.0f;
}

inline bool valorHumValido_(float v) {
  return isfinite(v) && v >= 10.0f && v <= 99.0f;
}

inline bool valorO2Valido_(float v) {
  return isfinite(v) && v >= 3.0f && v <= 15.0f;
}

inline bool valorDstValido_(float v) {
  return isfinite(v) && v >= 0.0f && v <= 2000.0f;
}

inline bool valorPhValido_(float v) {
  return isfinite(v) && v >= 5.0f && v <= 9.0f;
}

inline bool valorRopValido_(float v) {
  return isfinite(v) && v >= 0.0f && v <= 2000.0f;
}

inline void guardarSetpoints(float tempC, float humPct, float o2MgL,
                             float dstPpm, float ph, float ropMv) {
  if (!valorTempValido_(tempC)) tempC = PID_TEMP_SETPOINT;
  if (!valorHumValido_(humPct)) humPct = PID_HUM_SETPOINT;
  if (!valorO2Valido_(o2MgL)) o2MgL = PID_O2_SETPOINT;
  if (!valorDstValido_(dstPpm)) dstPpm = SETUP_DST_DEFAULT;
  if (!valorPhValido_(ph)) ph = SETUP_PH_DEFAULT;
  if (!valorRopValido_(ropMv)) ropMv = SETUP_ROP_DEFAULT;

  EEPROM.write(EEPROM_SETUP_MAGIC_ADDR, EEPROM_SETUP_MAGIC);
  EEPROM.put(EEPROM_SETUP_TEMP_ADDR, tempC);
  EEPROM.put(EEPROM_SETUP_HUM_ADDR, humPct);
  EEPROM.put(EEPROM_SETUP_O2_ADDR, o2MgL);
  EEPROM.put(EEPROM_SETUP_DST_ADDR, dstPpm);
  EEPROM.put(EEPROM_SETUP_PH_ADDR, ph);
  EEPROM.put(EEPROM_SETUP_ROP_ADDR, ropMv);
  EEPROM.commit();

  Serial.printf(
      "[EEPROM] Setup: T=%.1f°C Hum=%.0f%% O2=%.1f DST=%.0f ppm pH=%.1f ROP=%.0f mV\n",
      tempC, humPct, o2MgL, dstPpm, ph, ropMv);
}

inline void guardarSetpointsActuales() {
  float t = PID_TEMP_SETPOINT;
  float h = PID_HUM_SETPOINT;
  float o2 = PID_O2_SETPOINT;
  float dst = setpointDst();
  float ph = setpointPh();
  float rop = setpointRop();
#if CONTROL_PID_TEMP_ACTIVO
  t = ControlPidTemp::setpoint();
#endif
#if CONTROL_PID_HUMEDAD_ACTIVO
  h = ControlPidHum::setpoint();
#endif
#if CONTROL_PID_OXIGENO_ACTIVO
  o2 = ControlPidO2::setpoint();
#endif
  guardarSetpoints(t, h, o2, dst, ph, rop);
}

inline bool cargarSetpoints(float& tempC, float& humPct, float& o2MgL,
                            float& dstPpm, float& ph, float& ropMv) {
  if (!setupValidoEnEeprom_()) return false;

  EEPROM.get(EEPROM_SETUP_TEMP_ADDR, tempC);
  EEPROM.get(EEPROM_SETUP_HUM_ADDR, humPct);
  EEPROM.get(EEPROM_SETUP_O2_ADDR, o2MgL);

  if (!valorTempValido_(tempC) || !valorHumValido_(humPct)) return false;
  if (!valorO2Valido_(o2MgL)) o2MgL = PID_O2_SETPOINT;

  if (esMagicV2_()) {
    EEPROM.get(EEPROM_SETUP_DST_ADDR, dstPpm);
    EEPROM.get(EEPROM_SETUP_PH_ADDR, ph);
    if (!valorDstValido_(dstPpm)) dstPpm = SETUP_DST_DEFAULT;
    if (!valorPhValido_(ph)) ph = SETUP_PH_DEFAULT;
    if (esMagicV3_()) {
      EEPROM.get(EEPROM_SETUP_ROP_ADDR, ropMv);
      if (!valorRopValido_(ropMv)) ropMv = SETUP_ROP_DEFAULT;
    } else {
      ropMv = SETUP_ROP_DEFAULT;
    }
  } else {
    dstPpm = SETUP_DST_DEFAULT;
    ph = SETUP_PH_DEFAULT;
    ropMv = SETUP_ROP_DEFAULT;
  }
  return true;
}

/** Aplica setpoints desde EEPROM al control (arranque / sin WiFi). */
inline void aplicarSetpointsAlPid() {
  float t = PID_TEMP_SETPOINT;
  float h = PID_HUM_SETPOINT;
  float o2 = PID_O2_SETPOINT;
  float dst = SETUP_DST_DEFAULT;
  float ph = SETUP_PH_DEFAULT;
  float rop = SETUP_ROP_DEFAULT;

  if (cargarSetpoints(t, h, o2, dst, ph, rop)) {
#if CONTROL_PID_TEMP_ACTIVO
    ControlPidTemp::setSetpoint(t);
#endif
#if CONTROL_PID_HUMEDAD_ACTIVO
    ControlPidHum::setSetpoint(h);
#endif
#if CONTROL_PID_OXIGENO_ACTIVO
    ControlPidO2::setSetpoint(o2);
#endif
#if CONTROL_PID_DST_ACTIVO
    ControlPidDst::setSetpoint(dst);
#endif
#if CONTROL_PID_ROP_ACTIVO
    ControlPidRop::setSetpoint(rop);
#endif
    setpointDst() = dst;
    setpointPh() = ph;
    setpointRop() = rop;

    /* Migrar magic v1/v2 → v3 con ROP por defecto */
    if (!esMagicV3_()) {
      guardarSetpoints(t, h, o2, dst, ph, rop);
    }

    Serial.printf(
        "[EEPROM] Setup cargado → T=%.1f°C Hum=%.0f%% O2=%.1f DST=%.0f pH=%.1f ROP=%.0f mV\n",
        t, h, o2, dst, ph, rop);
  } else {
    setpointDst() = SETUP_DST_DEFAULT;
    setpointPh() = SETUP_PH_DEFAULT;
    setpointRop() = SETUP_ROP_DEFAULT;
    Serial.println("[EEPROM] Sin setup — valores por defecto");
  }
}

inline void aplicarSetpointTemperatura(float sp) {
#if CONTROL_PID_TEMP_ACTIVO
  if (valorTempValido_(sp)) {
    ControlPidTemp::setSetpoint(sp);
    guardarSetpointsActuales();
  }
#endif
}

inline void aplicarSetpointHumedad(float sp) {
#if CONTROL_PID_HUMEDAD_ACTIVO
  if (valorHumValido_(sp)) {
    ControlPidHum::setSetpoint(sp);
    guardarSetpointsActuales();
  }
#endif
}

inline void aplicarSetpointOxigeno(float sp) {
#if CONTROL_PID_OXIGENO_ACTIVO
  if (valorO2Valido_(sp)) {
    ControlPidO2::setSetpoint(sp);
    guardarSetpointsActuales();
  }
#endif
}

inline void aplicarSetpointDst(float sp) {
  if (valorDstValido_(sp)) {
    setpointDst() = sp;
#if CONTROL_PID_DST_ACTIVO
    ControlPidDst::setSetpoint(sp);
#endif
    guardarSetpointsActuales();
  }
}

inline void aplicarSetpointPh(float sp) {
  if (valorPhValido_(sp)) {
    setpointPh() = sp;
    guardarSetpointsActuales();
  }
}

inline void aplicarSetpointRop(float sp) {
  if (valorRopValido_(sp)) {
    setpointRop() = sp;
#if CONTROL_PID_ROP_ACTIVO
    ControlPidRop::setSetpoint(sp);
#endif
    guardarSetpointsActuales();
  }
}

inline float dstObjetivo() { return setpointDst(); }
inline float phObjetivo() { return setpointPh(); }
inline float ropObjetivo() { return setpointRop(); }

}  // namespace EepromControl

#endif
