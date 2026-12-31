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
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include "pines_aquacontrol.h"
#include "sensores_ds18b20.h"

/** Núcleo del calentador. El WiFi del ESP32 usa el núcleo 0.
 *  El loop de Arduino corre en el núcleo 1 con prioridad 1. */
#ifndef PID_TEMP_CORE
#define PID_TEMP_CORE 1
#endif
#ifndef PID_TEMP_PRIO
#define PID_TEMP_PRIO 2
#endif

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

inline float& setpointRef_() {
  static float v = PID_TEMP_SETPOINT;
  return v;
}

inline SemaphoreHandle_t& mutexPid_() {
  static SemaphoreHandle_t m = nullptr;
  return m;
}

inline portMUX_TYPE& muxTriac_() {
  static portMUX_TYPE m = portMUX_INITIALIZER_UNLOCKED;
  return m;
}

inline TaskHandle_t& tarea_() {
  static TaskHandle_t t = nullptr;
  return t;
}

inline void asegurarMutexPid_() {
  if (mutexPid_() == nullptr) {
    mutexPid_() = xSemaphoreCreateRecursiveMutex();
  }
}

inline void tomarPid_() {
  asegurarMutexPid_();
  if (mutexPid_() != nullptr) {
    xSemaphoreTakeRecursive(mutexPid_(), portMAX_DELAY);
  }
}

inline void soltarPid_() {
  if (mutexPid_() != nullptr) {
    xSemaphoreGiveRecursive(mutexPid_());
  }
}

inline float setpoint() {
  tomarPid_();
  const float v = setpointRef_();
  soltarPid_();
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
/** Potencia que mantenía el agua quieta justo bajo el ajuste. */
inline float& potenciaSosten_() {
  static float v = 0.0f;
  return v;
}
inline bool& cortePorAjuste_() {
  static bool v = false;
  return v;
}
inline float& tempControlAnterior_() {
  static float v = NAN;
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
  portENTER_CRITICAL_ISR(&muxTriac_());
  const bool habilitado = dispararHabilitado();
  const uint32_t d = delayDisparoUs();
  hw_timer_t* timer = timerDisparo_();
  portEXIT_CRITICAL_ISR(&muxTriac_());

  if (!habilitado) return;

  const uint32_t maxD = halfPeriodUs_() - TRIAC_MARGEN_FIN_US;
  if (d >= maxD) return;  // potencia ~0 % → no dispara

  if (timer == nullptr) return;

  timerRestart(timer);
  // ESP32 Arduino 3.x: timerAlarm reemplaza timerAlarmWrite + timerAlarmEnable
  timerAlarm(timer, (uint64_t)d, false, 0);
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

  const uint32_t d = potenciaADelayUs_(potenciaPct);
  const bool habilitar = activo() && (potenciaPct > 0.5f);
  portENTER_CRITICAL(&muxTriac_());
  potenciaPct_() = potenciaPct;
  delayDisparoUs() = d;
  anguloGrados_() = delayAAngulo_(d);
  dispararHabilitado() = habilitar;
  portEXIT_CRITICAL(&muxTriac_());
}

inline void calcularPid_(float temperatura, float dtSeg) {
  if (dtSeg < 0.05f) dtSeg = 0.05f;

  const float error = setpointRef_() - temperatura;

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
  asegurarMutexPid_();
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
      PIN_CRUCE_CERO, PIN_TRIAC_CALENTADOR, (unsigned)AC_FREQ_HZ, setpointRef_());
  Serial.printf("[PID Temp] Kp=%.2f Ki=%.3f Kd=%.2f periodo=%lu ms\n",
                kp(), ki(), kd(), (unsigned long)PID_TEMP_MS);
}

inline void forzarApagadoSinLock_() {
  aplicarPotencia_(0.0f);
  portENTER_CRITICAL(&muxTriac_());
  dispararHabilitado() = false;
  portEXIT_CRITICAL(&muxTriac_());
  digitalWrite(PIN_TRIAC_CALENTADOR, LOW);
  // Sin esto la integral queda cargada y, al bajar 0.25 °C, vuelve a 100 %.
  integral_() = 0.0f;
  derivLista_() = false;
}

/** Corte al llegar al ajuste: GPIO13 queda en 0 %.
 *  La integral de calentamiento se borra para no volver al 100 %.
 *  La potencia de sostenimiento se guarda aparte y se usa al bajar del ajuste. */
inline void cortarPorAjusteSinLock_() {
  cortePorAjuste_() = true;
  aplicarPotencia_(0.0f);
  portENTER_CRITICAL(&muxTriac_());
  dispararHabilitado() = false;
  portEXIT_CRITICAL(&muxTriac_());
  digitalWrite(PIN_TRIAC_CALENTADOR, LOW);
  integral_() = 0.0f;
  derivLista_() = false;
}

inline void reanudarTrasCorte_(float temperatura, float sp) {
  if (!cortePorAjuste_()) return;
  cortePorAjuste_() = false;
  const float err = sp - temperatura;
  if (err <= 0.0f || ki() <= 0.001f) return;
  float hold = potenciaSosten_();
  if (hold < 1.0f && err <= 0.75f) {
    hold = kp() * err;
    if (hold < 25.0f) hold = 25.0f;
    if (hold > 45.0f) hold = 45.0f;
  }
  if (hold < 1.0f) return;
  float i = (hold - kp() * err) / ki();
  if (i < 0.0f) i = 0.0f;
  integral_() = i;
  derivLista_() = false;
  Serial.printf("[PID Temp] reanuda sosten=%.0f%% T=%.2f°C\n", hold, temperatura);
}

inline void aprenderSosten_(float temperatura, float sp) {
  const float tPrev = tempControlAnterior_();
  const float err = sp - temperatura;
  if (isnan(tPrev) || err <= 0.0f || err > 0.50f) return;
  if (fabsf(temperatura - tPrev) >= 0.01f) return;
  const float p = potenciaPct_();
  if (p < 1.0f) return;
  if (potenciaSosten_() < 1.0f) {
    potenciaSosten_() = p;
  } else {
    potenciaSosten_() = 0.85f * potenciaSosten_() + 0.15f * p;
  }
}

inline void limitarCercaDelAjuste_(float temperatura, float sp) {
  const float err = sp - temperatura;
  if (err <= 0.0f || err > 0.75f) return;
  float techo = 45.0f;
  if (potenciaSosten_() > 1.0f) techo = potenciaSosten_() + 20.0f;
  if (techo > 70.0f) techo = 70.0f;
  if (potenciaPct_() <= techo) return;
  const float exceso = potenciaPct_() - techo;
  if (ki() > 0.001f) {
    integral_() -= exceso / ki();
    if (integral_() < 0.0f) integral_() = 0.0f;
  }
  aplicarPotencia_(techo);
}

inline void forzarApagado() {
  tomarPid_();
  forzarApagadoSinLock_();
  soltarPid_();
}

inline void setActivo(bool on) {
  tomarPid_();
  if (activo() == on) {
    soltarPid_();
    return;
  }
  activo() = on;
  if (!on) {
    potenciaSosten_() = 0.0f;
    cortePorAjuste_() = false;
    tempControlAnterior_() = NAN;
    forzarApagadoSinLock_();
    soltarPid_();
    return;
  }
  const bool habilitar = potenciaPct_() > 0.5f;
  portENTER_CRITICAL(&muxTriac_());
  dispararHabilitado() = habilitar;
  portEXIT_CRITICAL(&muxTriac_());
  soltarPid_();
}

inline void setSetpoint(float t) {
  if (t < 5.0f) t = 5.0f;
  if (t > 45.0f) t = 45.0f;
  tomarPid_();
  if (fabsf(t - setpointRef_()) > 0.05f) {
    potenciaSosten_() = 0.0f;
    cortePorAjuste_() = false;
    tempControlAnterior_() = NAN;
  }
  setpointRef_() = t;
  soltarPid_();
}

inline void resetIntegral() {
  tomarPid_();
  integral_() = 0.0f;
  errorAnterior_() = 0.0f;
  derivLista_() = false;
  soltarPid_();
}

inline float potencia() {
  portENTER_CRITICAL(&muxTriac_());
  const float v = potenciaPct_();
  portEXIT_CRITICAL(&muxTriac_());
  return v;
}
inline float angulo() {
  portENTER_CRITICAL(&muxTriac_());
  const float v = anguloGrados_();
  portEXIT_CRITICAL(&muxTriac_());
  return v;
}
inline bool estaActivo() { return activo(); }

/**
 * Un ciclo de control. La tarea del núcleo del calentador lo llama
 * cada PID_TEMP_MS, después de la lectura local del DS18B20.
 */
inline void cicloControl_() {
  tomarPid_();
  if (!activo()) {
    potenciaSosten_() = 0.0f;
    cortePorAjuste_() = false;
    tempControlAnterior_() = NAN;
    forzarApagadoSinLock_();
    soltarPid_();
    return;
  }

  const unsigned long ahora = millis();
  float dtSeg = (ahora - ultimoPidMs_()) / 1000.0f;
  ultimoPidMs_() = ahora;
  const float dtMax = (PID_TEMP_MS * 2UL) / 1000.0f;
  if (dtSeg < 0.05f) dtSeg = 0.05f;
  if (dtSeg > dtMax) dtSeg = dtMax;

  float t = SensorDs18b20::temperaturaAgua();
  const float sp = setpointRef_();
  if (!SensorDs18b20::valorValido(t)) {
    potenciaSosten_() = 0.0f;
    cortePorAjuste_() = false;
    tempControlAnterior_() = NAN;
    forzarApagadoSinLock_();
    soltarPid_();
    Serial.println("[PID Temp] Sin T válida — potencia 0 %");
    return;
  }

  if (t >= sp) {
    cortarPorAjusteSinLock_();
    tempControlAnterior_() = t;
    soltarPid_();
    Serial.printf("[PID Temp] T=%.2f°C >= sp=%.1f — potencia 0 %%\n", t, sp);
    return;
  }

  reanudarTrasCorte_(t, sp);
  calcularPid_(t, dtSeg);
  limitarCercaDelAjuste_(t, sp);
  aprenderSosten_(t, sp);
  tempControlAnterior_() = t;
  const float p = potencia();
  const float ang = angulo();
  const uint32_t d = delayDisparoUs();
  soltarPid_();

  Serial.printf(
      "[PID Temp] T=%.2f°C sp=%.1f err=%.2f → P=%.0f%% ángulo=%.0f° delay=%lu us\n",
      t, sp, sp - t, p, ang, (unsigned long)d);
}

inline void procedimientoDesdeLoop() {
  cicloControl_();
}

inline void tareaCalefactor_(void*) {
  Serial.printf("[PID Temp] tarea en núcleo %d\n", xPortGetCoreID());
  TickType_t ultimo = xTaskGetTickCount();
  for (;;) {
    SensorDs18b20::leerParaControl();
    cicloControl_();
    vTaskDelayUntil(&ultimo, pdMS_TO_TICKS(PID_TEMP_MS));
  }
}

/** Arranca el PID, la sonda local y el TRIAC en el núcleo PID_TEMP_CORE. */
inline void iniciarTarea() {
  if (tarea_() != nullptr) return;
  asegurarMutexPid_();
  const BaseType_t ok = xTaskCreatePinnedToCore(
      tareaCalefactor_, "pid_temp", 8192, nullptr, PID_TEMP_PRIO, &tarea_(),
      PID_TEMP_CORE);
  if (ok != pdPASS) {
    tarea_() = nullptr;
    Serial.println("[PID Temp] ERROR: no se pudo crear la tarea del calentador");
    return;
  }
  SensorDs18b20::reservarBusParaTarea();
  Serial.printf(
      "[PID Temp] control en núcleo %d prio %d | loop Arduino en núcleo %d prio 1\n",
      PID_TEMP_CORE, PID_TEMP_PRIO, xPortGetCoreID());
}

}  // namespace ControlPidTemp

#endif
