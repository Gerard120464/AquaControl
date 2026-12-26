/**
 * Control PID de temperatura — ángulo de disparo TRIAC (único control modulado).
 *
 *   Entrada:  cruce por cero → GPIO25 (interrupción)
 *   Salida:   optoacoplador → TRIAC → GPIO13 (pulso de puerta)
 *   Sensor:   DS18B20 temperatura agua (valor cacheado)
 *
 * Humedad, oxígeno y demás equipos son ON/OFF digital.
 *
 * Setpoint: Firebase .../setup_temperatura
 * Habilitar: equipos/calentador (encendido/apagado)
 */

#ifndef CONTROL_PID_TEMP_H
#define CONTROL_PID_TEMP_H

#include <Arduino.h>
#include "pines_aquacontrol.h"
#include "sensores_ds18b20.h"

#ifndef PIN_CRUCE_CERO
#define PIN_CRUCE_CERO 25
#endif

#ifndef PIN_TRIAC_CALENTADOR
#define PIN_TRIAC_CALENTADOR PIN_SAL_CALENTADOR  // GPIO13
#endif

/** 50 o 60 Hz de red */
#ifndef AC_FREQ_HZ
#define AC_FREQ_HZ 60
#endif

/** Setpoint por defecto (°C) — se crea en Firebase como setup_temperatura */
#ifndef PID_TEMP_SETPOINT
#define PID_TEMP_SETPOINT 28.0f
#endif

/** Periodo de cálculo PID (ms) — el agua es lenta */
#ifndef PID_TEMP_MS
#define PID_TEMP_MS 500UL
#endif

/** Ganancias PID (ajustar en campo).
 *  Kp=8 dejaba 1.75 °C de error en ~14 % y el tanque no corregía.
 *  Con Kp=40, 1.75 °C pide ~70 % desde el primer cálculo. */
#ifndef PID_KP
#define PID_KP 40.0f
#endif
#ifndef PID_KI
#define PID_KI 1.20f
#endif
#ifndef PID_KD
#define PID_KD 2.0f
#endif

/** Pulso de puerta del TRIAC (µs) */
#ifndef TRIAC_PULSO_US
#define TRIAC_PULSO_US 80
#endif

/** Margen mínimo tras cruce (µs) — estabilidad del detector / MOC */
#ifndef TRIAC_MIN_DELAY_US
#define TRIAC_MIN_DELAY_US 200
#endif

/** Frecuencia del timer de disparo (Hz) — 1 MHz = 1 tick por µs */
#ifndef TRIAC_TIMER_HZ
#define TRIAC_TIMER_HZ 1000000UL
#endif

/** Margen máximo antes del siguiente cruce (µs) */
#ifndef TRIAC_MARGEN_FIN_US
#define TRIAC_MARGEN_FIN_US 200
#endif

namespace ControlPidTemp {

inline constexpr uint32_t halfPeriodUs_() {
  return 1000000UL / (2UL * (uint32_t)AC_FREQ_HZ);  // 60 Hz → 8333 µs
}

inline volatile uint32_t& delayDisparoUs() {
  static volatile uint32_t v = halfPeriodUs_();
  return v;
}

inline volatile bool& dispararHabilitado() {
  static volatile bool v = false;
  return v;
}

inline volatile bool& activo() {
  /** Arranca apagado; solo Firebase equipos/calentador=encendido lo habilita. */
  static volatile bool v = false;
  return v;
}

inline float& setpoint() {
  static float v = PID_TEMP_SETPOINT;
  return v;
}

inline float& kp() {
  static float v = PID_KP;
  return v;
}
inline float& ki() {
  static float v = PID_KI;
  return v;
}
inline float& kd() {
  static float v = PID_KD;
  return v;
}

inline float& integral_() {
  static float v = 0.0f;
  return v;
}
inline float& errorAnterior_() {
  static float v = 0.0f;
  return v;
}
inline bool& derivLista_() {
  static bool v = false;
  return v;
}
inline float& potenciaPct_() {
  static float v = 0.0f;
  return v;
}
inline float& anguloGrados_() {
  static float v = 180.0f;
  return v;
}
inline unsigned long& ultimoPidMs_() {
  static unsigned long v = 0;
  return v;
}

inline hw_timer_t*& timerDisparo_() {
  static hw_timer_t* t = nullptr;
  return t;
}

/** ISR: pulso corto a la puerta del TRIAC */
void IRAM_ATTR isrDisparoTriac_() {
  digitalWrite(PIN_TRIAC_CALENTADOR, HIGH);
  delayMicroseconds(TRIAC_PULSO_US);
  digitalWrite(PIN_TRIAC_CALENTADOR, LOW);
}

/** ISR: cruce por cero → programa el disparo según el ángulo */
void IRAM_ATTR isrCrucePorCero_() {
  if (!dispararHabilitado()) return;

  const uint32_t d = delayDisparoUs();
  const uint32_t maxD = halfPeriodUs_() - TRIAC_MARGEN_FIN_US;
  if (d >= maxD) return;  // potencia ~0 % → no dispara

  if (timerDisparo_() == nullptr) return;

  timerRestart(timerDisparo_());
  // ESP32 Arduino 3.x: timerAlarm reemplaza timerAlarmWrite + timerAlarmEnable
  timerAlarm(timerDisparo_(), (uint64_t)d, false, 0);
}

/**
 * Potencia 0..100 % → retardo tras cruce (µs).
 * 100 % ≈ TRIAC_MIN_DELAY_US | 0 % ≈ halfPeriod (sin disparo)
 */
inline uint32_t potenciaADelayUs_(float potenciaPct) {
  if (potenciaPct <= 0.0f) return halfPeriodUs_();
  if (potenciaPct >= 100.0f) return TRIAC_MIN_DELAY_US;

  const float frac = potenciaPct / 100.0f;
  const float span =
      (float)(halfPeriodUs_() - TRIAC_MARGEN_FIN_US - TRIAC_MIN_DELAY_US);
  uint32_t d = (uint32_t)(TRIAC_MIN_DELAY_US + span * (1.0f - frac));
  return d;
}

inline float delayAAngulo_(uint32_t delayUs) {
  return (180.0f * (float)delayUs) / (float)halfPeriodUs_();
}

/** Actualiza variables volátiles usadas por las ISR */
inline void aplicarPotencia_(float potenciaPct) {
  if (potenciaPct < 0.0f) potenciaPct = 0.0f;
  if (potenciaPct > 100.0f) potenciaPct = 100.0f;

  potenciaPct_() = potenciaPct;
  const uint32_t d = potenciaADelayUs_(potenciaPct);
  delayDisparoUs() = d;
  anguloGrados_() = delayAAngulo_(d);
  dispararHabilitado() = activo() && (potenciaPct > 0.5f);
}

inline void calcularPid_(float temperatura, float dtSeg) {
  if (dtSeg < 0.05f) dtSeg = 0.05f;

  const float error = setpoint() - temperatura;

  // Anti-windup: no integrar si ya está saturado en la misma dirección
  const float potenciaPrev = potenciaPct_();
  bool satAlto = potenciaPrev >= 99.5f && error > 0.0f;
  bool satBajo = potenciaPrev <= 0.5f && error < 0.0f;
  if (!satAlto && !satBajo) {
    integral_() += error * dtSeg;
  }
  // Limitar integral
  const float iMax = 100.0f / (ki() > 0.001f ? ki() : 0.001f);
  if (integral_() > iMax) integral_() = iMax;
  if (integral_() < -iMax) integral_() = -iMax;

  // La primera muestra no tiene error previo: un 0 inventa un pico de D
  // (1.75 °C / 0.5 s × Kd 2 ≈ 7 %) y deja la salida cerca del 21 %.
  float deriv = 0.0f;
  if (derivLista_()) {
    deriv = (error - errorAnterior_()) / dtSeg;
  } else {
    derivLista_() = true;
  }
  errorAnterior_() = error;

  float u = kp() * error + ki() * integral_() + kd() * deriv;
  if (u > 100.0f && ki() > 0.001f) {
    integral_() -= (u - 100.0f) / ki();
    if (integral_() < 0.0f) integral_() = 0.0f;
  }
  aplicarPotencia_(u);
}

inline void iniciar() {
  pinMode(PIN_TRIAC_CALENTADOR, OUTPUT);
  digitalWrite(PIN_TRIAC_CALENTADOR, LOW);

  pinMode(PIN_CRUCE_CERO, INPUT_PULLUP);

  // Timer 1 MHz (1 tick = 1 µs) — API ESP32 Arduino 3.x
  timerDisparo_() = timerBegin(TRIAC_TIMER_HZ);
  if (timerDisparo_() == nullptr) {
    Serial.println("[PID Temp] ERROR: timer GPTimer no disponible");
    return;
  }
  timerAttachInterrupt(timerDisparo_(), &isrDisparoTriac_);

  attachInterrupt(digitalPinToInterrupt(PIN_CRUCE_CERO), isrCrucePorCero_,
                  FALLING);

  aplicarPotencia_(0.0f);
  ultimoPidMs_() = millis();

  Serial.printf(
      "[PID Temp] ZC=GPIO%u TRIAC=GPIO%u | %u Hz | setpoint=%.1f°C\n",
      PIN_CRUCE_CERO, PIN_TRIAC_CALENTADOR, (unsigned)AC_FREQ_HZ, setpoint());
  Serial.printf("[PID Temp] Kp=%.2f Ki=%.3f Kd=%.2f periodo=%lu ms\n",
                kp(), ki(), kd(), (unsigned long)PID_TEMP_MS);
}

inline void forzarApagado() {
  aplicarPotencia_(0.0f);
  dispararHabilitado() = false;
  digitalWrite(PIN_TRIAC_CALENTADOR, LOW);
  // Sin esto la integral queda cargada y, al bajar 0.25 °C, vuelve a 100 %.
  integral_() = 0.0f;
  derivLista_() = false;
}

inline void setActivo(bool on) {
  if (activo() == on) return;
  activo() = on;
  if (!on) {
    forzarApagado();
    return;
  }
  dispararHabilitado() = potenciaPct_() > 0.5f;
}

inline void setSetpoint(float t) {
  if (t < 5.0f) t = 5.0f;
  if (t > 45.0f) t = 45.0f;
  setpoint() = t;
}

inline void resetIntegral() {
  integral_() = 0.0f;
  errorAnterior_() = 0.0f;
  derivLista_() = false;
}

inline float potencia() { return potenciaPct_(); }
inline float angulo() { return anguloGrados_(); }
inline bool estaActivo() { return activo(); }

/**
 * Procedimiento para el loop():
 *   1) Lee temperatura agua (DS18B20 cache / lectura)
 *   2) Calcula PID cada PID_TEMP_MS
 *   3) Actualiza ángulo de disparo (usado por ISR de cruce por cero)
 */
inline void procedimientoDesdeLoop() {
  if (!activo()) {
    forzarApagado();
    return;
  }

  const unsigned long ahora = millis();
  if (ahora - ultimoPidMs_() < PID_TEMP_MS) return;

  float dtSeg = (ahora - ultimoPidMs_()) / 1000.0f;
  ultimoPidMs_() = ahora;
  const float dtMax = (PID_TEMP_MS * 2UL) / 1000.0f;
  if (dtSeg > dtMax) dtSeg = dtMax;

  // Usa la sonda local ya leída en este ciclo. No espera el servidor.
  float t = SensorDs18b20::temperaturaAgua();
  if (!SensorDs18b20::valorValido(t)) {
    forzarApagado();
    Serial.println("[PID Temp] Sin T válida — potencia 0 %");
    return;
  }

  if (t >= setpoint()) {
    forzarApagado();
    Serial.printf("[PID Temp] T=%.2f°C >= sp=%.1f — potencia 0 %%\n", t, setpoint());
    return;
  }

  calcularPid_(t, dtSeg);

  Serial.printf(
      "[PID Temp] T=%.2f°C sp=%.1f err=%.2f → P=%.0f%% ángulo=%.0f° delay=%lu us\n",
      t, setpoint(), setpoint() - t, potenciaPct_(), anguloGrados_(),
      (unsigned long)delayDisparoUs());
}

}  // namespace ControlPidTemp

#endif
