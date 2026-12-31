/**
 * Utilidades ADC — evita publicar si el pin está flotante o la señal es inestable.
 */
#ifndef SENSORES_ADC_UTIL_H
#define SENSORES_ADC_UTIL_H

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

/** El ADC1 es uno solo. La tarea de GPIO14/GPIO18 y el loop no leen a la vez. */
inline SemaphoreHandle_t& adcMux_() {
  static SemaphoreHandle_t m = nullptr;
  return m;
}

inline void adcMuxAsegurar_() {
  if (adcMux_() == nullptr) {
    adcMux_() = xSemaphoreCreateMutex();
  }
}

inline void adcMuxTomar_() {
  adcMuxAsegurar_();
  if (adcMux_() != nullptr) {
    xSemaphoreTake(adcMux_(), portMAX_DELAY);
  }
}

inline void adcMuxSoltar_() {
  if (adcMux_() != nullptr) {
    xSemaphoreGive(adcMux_());
  }
}

#ifndef ADC_RAW_MIN_CONECTADO
/** Por debajo: pin flotante / sin sonda (~0 V). */
#define ADC_RAW_MIN_CONECTADO 100
#endif

#ifndef ADC_RAW_MAX_CONECTADO
/** Por encima: saturación. */
#define ADC_RAW_MAX_CONECTADO 4000
#endif

#ifndef ADC_MAX_DISPERSION
/** Máx. (max-min) entre muestras válidas; por encima = ruido/flotante. */
#define ADC_MAX_DISPERSION 80
#endif

#ifndef ADC_MUESTRAS_ESTABLES
#define ADC_MUESTRAS_ESTABLES 5
#endif

#ifndef ADC_MUESTRAS_MIN_VALIDAS
#define ADC_MUESTRAS_MIN_VALIDAS 4
#endif

inline bool adcRawConectado(int raw) {
  return raw >= ADC_RAW_MIN_CONECTADO && raw <= ADC_RAW_MAX_CONECTADO;
}

inline bool adcRawEnRango(int raw, int rawMin, int rawMax) {
  return raw >= rawMin && raw <= rawMax;
}

inline float adcVoltageEsp32(int raw) {
  return (raw * 3.3f) / 4095.0f;
}

/** Promedio de muestras ADC (0–4095) y dispersión max−min. */
inline bool adcLeerPromedio(uint8_t pin, int &rawPromedio, int &dispersion) {
  long suma = 0;
  int rawMinM = 4095;
  int rawMaxM = 0;

  for (int i = 0; i < ADC_MUESTRAS_ESTABLES; i++) {
    adcMuxTomar_();
    const int raw = analogRead(pin);
    adcMuxSoltar_();
    suma += raw;
    if (raw < rawMinM) rawMinM = raw;
    if (raw > rawMaxM) rawMaxM = raw;
    delay(4);
  }

  rawPromedio = (int)(suma / ADC_MUESTRAS_ESTABLES);
  dispersion = rawMaxM - rawMinM;
  return true;
}

/**
 * Promedia lecturas ADC; devuelve false si la sonda no parece conectada
 * o la señal varía demasiado entre muestras (pin flotante).
 */
inline bool adcLeerEstable(uint8_t pin, int &rawPromedio,
                           int rawMin = ADC_RAW_MIN_CONECTADO,
                           int rawMax = ADC_RAW_MAX_CONECTADO,
                           int maxDispersion = ADC_MAX_DISPERSION) {
  long suma = 0;
  int validas = 0;
  int rawMinM = 4095;
  int rawMaxM = 0;

  for (int i = 0; i < ADC_MUESTRAS_ESTABLES; i++) {
    adcMuxTomar_();
    const int raw = analogRead(pin);
    adcMuxSoltar_();
    if (adcRawEnRango(raw, rawMin, rawMax)) {
      suma += raw;
      validas++;
      if (raw < rawMinM) rawMinM = raw;
      if (raw > rawMaxM) rawMaxM = raw;
    }
    delay(4);
  }

  if (validas < ADC_MUESTRAS_MIN_VALIDAS) {
    rawPromedio = 0;
    return false;
  }

  if ((rawMaxM - rawMinM) > maxDispersion) {
    rawPromedio = 0;
    return false;
  }

  rawPromedio = (int)(suma / validas);
  return adcRawEnRango(rawPromedio, rawMin, rawMax);
}

#endif
