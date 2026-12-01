/**
 * Control humedad ON/OFF con histéresis (no ángulo TRIAC).
 *
 *   Sensor:  DHT21 GPIO05
 *   Salida:  humidificador GPIO23 — ON si H < objetivo, OFF si H >= objetivo
 *
 * Setpoint: Firebase .../setup_humedad
 * Habilitar: equipos/humedificador (encendido/apagado)
 * Independiente de nanoburbujas/O₂ — solo responde a humedad.
 *
 * Solo la temperatura usa ángulo de disparo TRIAC (control_pid_temp.h).
 */

#ifndef CONTROL_PID_HUMEDAD_H
#define CONTROL_PID_HUMEDAD_H

#include <Arduino.h>
#include "pines_aquacontrol.h"
#include "sensores_dht21.h"

#ifndef PIN_HUMIDIFICADOR
#define PIN_HUMIDIFICADOR PIN_SAL_RESERVA  // GPIO23
#endif

#ifndef PID_HUM_SETPOINT
#define PID_HUM_SETPOINT 70.0f
#endif

#ifndef PID_HUM_MS
#define PID_HUM_MS 5000UL
#endif

#ifndef PID_HUM_HISTERESIS
#define PID_HUM_HISTERESIS 0.5f
#endif

namespace ControlPidHum {

inline bool& activo() {
  /** Arranca apagado; Firebase equipos/humedificador lo habilita. */
  static bool v = false;
  return v;
}

inline float& setpoint() {
  static float v = PID_HUM_SETPOINT;
  return v;
}

inline unsigned long& ultimoMs_() { static unsigned long v = 0; return v; }
inline bool& salidaLogEstado_() { static bool v = false; return v; }

inline void escribirSalida_(bool on) {
  const bool nivel =
#if PIN_HUMIDIFICADOR_ACTIVO_LOW
      !on;
#else
      on;
#endif
  digitalWrite(PIN_HUMIDIFICADOR, nivel ? HIGH : LOW);
  if (salidaLogEstado_() != on) {
    salidaLogEstado_() = on;
    Serial.printf("[Hum ON/OFF] Salida GPIO%u → %s\n", PIN_HUMIDIFICADOR,
                  on ? "ON" : "OFF");
  }
}

inline bool leerSalidaFisica_() {
  const bool nivel = digitalRead(PIN_HUMIDIFICADOR) == HIGH;
#if PIN_HUMIDIFICADOR_ACTIVO_LOW
  return !nivel;
#else
  return nivel;
#endif
}

inline void evaluarSalida_(float humedad) {
  if (humedad < setpoint() - PID_HUM_HISTERESIS) {
    escribirSalida_(true);
    return;
  }
  if (humedad >= setpoint()) {
    escribirSalida_(false);
  }
}

inline void iniciar() {
  pinMode(PIN_HUMIDIFICADOR, OUTPUT);
  escribirSalida_(false);
  ultimoMs_() = millis();

  Serial.printf(
      "[Hum ON/OFF] DHT=GPIO%u salida=GPIO%u | objetivo=%.0f%%\n",
      PIN_DHT21, PIN_HUMIDIFICADOR, setpoint());
}

inline void setActivo(bool on) {
  activo() = on;
  if (!on) escribirSalida_(false);
}

inline void setSetpoint(float h) {
  if (h < 10.0f) h = 10.0f;
  if (h > 99.0f) h = 99.0f;
  setpoint() = h;
}

inline bool estaActivo() { return activo(); }
inline bool salidaEncendida() { return leerSalidaFisica_(); }

inline void procedimientoDesdeLoop() {
  if (!activo()) {
    escribirSalida_(false);
    return;
  }

  const unsigned long ahora = millis();
  if (ahora - ultimoMs_() < PID_HUM_MS) return;
  ultimoMs_() = ahora;

  SensorDht21::procedimientoLeer();
  float h = SensorDht21::humedadAmbiente();
  if (!SensorDht21::valorValidoHum(h)) {
    escribirSalida_(false);
    Serial.println("[Hum ON/OFF] Sin humedad válida — salida OFF");
    return;
  }

  evaluarSalida_(h);

  Serial.printf("[Hum ON/OFF] H=%.0f%% objetivo=%.0f → %s\n", h, setpoint(),
                salidaEncendida() ? "ON" : "OFF");
}

}  // namespace ControlPidHum

#endif
