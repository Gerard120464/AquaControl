/**
 * Escritura Firebase — la ESP32 solo publica:
 *   • Lecturas en vivo: oxigeno, tds, ph, temperatura, temperaturaExterna, humedad
 *   • Histórico: historico/{sensor}/{clave}
 *   • Estado tarjeta: conectado, ultimoHeartbeat, registro, diagnostico
 *
 * NO escribe: setup_*, equipos/*, nitritos, valores por defecto ni migraciones.
 */
#ifndef FIREBASE_ESCRITURA_H
#define FIREBASE_ESCRITURA_H

#include <Arduino.h>

extern bool escribirFirebaseInterno(const String &path, const String &valor);
extern bool escribirFirebaseFloatInterno(const String &path, float valor);

inline bool esRutaSensorVivo(const String &path) {
  return path.endsWith("/oxigeno") || path.endsWith("/tds") ||
         path.endsWith("/ph") || path.endsWith("/temperatura") ||
         path.endsWith("/temperaturaExterna") || path.endsWith("/humedad") ||
         path.endsWith("/orp") || path.endsWith("/luminosidad");
}

inline bool esRutaHistoricoSensor(const String &path) {
  return path.indexOf("/historico/") >= 0;
}

/** Solo lecturas en vivo desde módulos de sensor (GPIO/ADC). */
inline bool escribirSensorFirebaseFloat(const String &path, float valor) {
  if (!esRutaSensorVivo(path)) {
    Serial.printf("[Firebase] BLOQUEADO sensor: %s\n", path.c_str());
    return false;
  }
  return escribirFirebaseFloatInterno(path, valor);
}

/** Puntos de histórico — mismo valor que acaba de leerse del puerto. */
inline bool escribirHistoricoFirebaseFloat(const String &path, float valor) {
  if (!esRutaHistoricoSensor(path)) {
    Serial.printf("[Firebase] BLOQUEADO historico: %s\n", path.c_str());
    return false;
  }
  return escribirFirebaseFloatInterno(path, valor);
}

#endif
