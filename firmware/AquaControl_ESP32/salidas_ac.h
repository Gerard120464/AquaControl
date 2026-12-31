/**
 * Salidas AC: PCF8574/8575 (P1-P3 + LEDs) + GPIO.
 * Arranque: todo OFF → luego solo el estado definido (LEDs / Firebase).
 */

#ifndef SALIDAS_AC_H
#define SALIDAS_AC_H

#include <Arduino.h>
#include "pines_aquacontrol.h"
#include "pcf_estado.h"
#include "pcf8574_salidas.h"

class SalidasAc {
 public:
  /** Primera acción en setup(): apaga PCF antes de delays de sensores. */
  void inicioTemprano() {
    for (uint8_t i = 0; i < AC_CANAL_COUNT; i++) {
      estado_[i] = false;
    }
    pcf_.inicioTemprano();
  }

  void begin() {
    for (uint8_t i = 0; i < AC_CANAL_COUNT; i++) {
      estado_[i] = false;
    }
    pcf_.begin();

#if CONTROL_PID_TEMP_ACTIVO
    const uint8_t gpios[] = {
#if !CONTROL_PID_OXIGENO_ACTIVO
        PIN_SAL_NANOBURBUJAS,
#endif
        PIN_SAL_CORRECTOR_PH
#if !CONTROL_PID_DST_ACTIVO
        , PIN_SAL_RECIRCULADOR
#endif
#if !CONTROL_PID_HUMEDAD_ACTIVO
        , PIN_SAL_RESERVA
#endif
    };
#else
    const uint8_t gpios[] = {
        PIN_SAL_CALENTADOR,
#if !CONTROL_PID_OXIGENO_ACTIVO
        PIN_SAL_NANOBURBUJAS,
#endif
        PIN_SAL_CORRECTOR_PH
#if !CONTROL_PID_DST_ACTIVO
        , PIN_SAL_RECIRCULADOR
#endif
#if !CONTROL_PID_HUMEDAD_ACTIVO
        , PIN_SAL_RESERVA
#endif
    };
#endif
    for (uint8_t pin : gpios) {
      pinMode(pin, OUTPUT);
      digitalWrite(pin, LOW);
    }

    Serial.printf(
        "Salidas: PCF857%s | AC activo_%s | LEDs activo_%s\n",
        PCF_CHIP_8575 ? "5" : "4",
        PCF_AC_ACTIVO_LOW ? "LOW" : "HIGH",
        PCF_LED_ACTIVO_HIGH ? "HIGH" : "LOW");

    aplicarBytesPcf_(false, false, false, false);
  }

  void escribirCanal(CanalAc canal, bool encender) {
    if (canal >= AC_CANAL_COUNT) return;
    if (estado_[canal] == encender) return;
    estado_[canal] = encender;

    switch (canal) {
      case AC_ALIMENTADOR:
        pcf_.escribirPinAc(PCF8574_PIN_P1, encender);
        break;
      case AC_ILUMINACION:
        pcf_.escribirPinAc(PCF8574_PIN_P2, encender);
        break;
      case AC_DISPONIBLE:
        pcf_.escribirPinAc(PCF8574_PIN_P3, encender);
        break;
      case AC_CALENTADOR:
#if CONTROL_PID_TEMP_ACTIVO
        // PID controla GPIO13; no escribir ON/OFF aquí
#else
        digitalWrite(PIN_SAL_CALENTADOR, encender ? HIGH : LOW);
#endif
        break;
      case AC_NANOBURBUJAS:
#if !CONTROL_PID_OXIGENO_ACTIVO
        digitalWrite(PIN_SAL_NANOBURBUJAS, encender ? HIGH : LOW);
#endif
        break;
      case AC_CORRECTOR_PH:
        digitalWrite(PIN_SAL_CORRECTOR_PH, encender ? HIGH : LOW);
        break;
      case AC_RECIRCULADOR:
#if !CONTROL_PID_DST_ACTIVO
        digitalWrite(PIN_SAL_RECIRCULADOR, encender ? HIGH : LOW);
#endif
        break;
      case AC_RESERVA:
#if !CONTROL_PID_HUMEDAD_ACTIVO
        digitalWrite(PIN_SAL_RESERVA, encender ? HIGH : LOW);
#endif
        break;
      default:
        break;
    }

    Serial.printf("Salida AC canal %u → %s\n", canal, encender ? "ON" : "OFF");
  }

  void encenderTodas() {
    aplicarBytesPcf_(true, true, true, true);
    estado_[AC_ALIMENTADOR] = true;
    estado_[AC_ILUMINACION] = true;
    estado_[AC_DISPONIBLE] = true;
    Serial.printf("PCF → ON (0x%02X%02X)\n", pcf_.estadoPort1(), pcf_.estadoPort0());

#if !CONTROL_PID_TEMP_ACTIVO
    escribirCanal(AC_CALENTADOR, true);
#endif
#if !CONTROL_PID_OXIGENO_ACTIVO
    escribirCanal(AC_NANOBURBUJAS, true);
#endif
    escribirCanal(AC_CORRECTOR_PH, true);
#if !CONTROL_PID_DST_ACTIVO
    escribirCanal(AC_RECIRCULADOR, true);
#endif
#if !CONTROL_PID_HUMEDAD_ACTIVO
    escribirCanal(AC_RESERVA, true);
#endif
  }

  void apagarTodas() {
    aplicarBytesPcf_(false, false, false, false);
    estado_[AC_ALIMENTADOR] = false;
    estado_[AC_ILUMINACION] = false;
    estado_[AC_DISPONIBLE] = false;
    Serial.printf("PCF → OFF (0x%02X%02X)\n", pcf_.estadoPort1(), pcf_.estadoPort0());

    estado_[AC_CALENTADOR] = true;
    estado_[AC_NANOBURBUJAS] = true;
    estado_[AC_CORRECTOR_PH] = true;
    estado_[AC_RECIRCULADOR] = true;
    estado_[AC_RESERVA] = true;
#if !CONTROL_PID_TEMP_ACTIVO
    escribirCanal(AC_CALENTADOR, false);
#endif
#if !CONTROL_PID_OXIGENO_ACTIVO
    escribirCanal(AC_NANOBURBUJAS, false);
#endif
    escribirCanal(AC_CORRECTOR_PH, false);
#if !CONTROL_PID_DST_ACTIVO
    escribirCanal(AC_RECIRCULADOR, false);
#endif
#if !CONTROL_PID_HUMEDAD_ACTIVO
    escribirCanal(AC_RESERVA, false);
#endif
  }

  void escribirLedsEstado(bool encender) {
    actualizarLedsIndicadores(encender, encender, encender);
  }

  /** P1-P3 OFF + LEDs según estado del sistema. indicadorHum: espejo P3↔GPIO23. */
  void actualizarLedsIndicadores(bool wifiOn, bool datosOn, bool esperaOn,
                                 bool indicadorHum = false) {
    uint8_t p0 = 0;
    uint8_t p1 = 0;
    pcfCalcularBytes(false, wifiOn, datosOn, esperaOn, p0, p1);
#if INDICADOR_HUM_PCF_P3 && CONTROL_PID_HUMEDAD_ACTIVO
    if (indicadorHum) {
#if PCF_AC_ACTIVO_LOW
      p0 &= (uint8_t)~(1u << PCF8574_PIN_P3);
#else
      p0 |= (1u << PCF8574_PIN_P3);
#endif
    }
#endif
    escribirPcfConReintentos_(p0, p1);
  }

  void apagarSalidasPcf() {
    actualizarLedsIndicadores(false, false, false);
  }

  void apagarSalidasAc() {
    apagarSalidasPcf();
#if !CONTROL_PID_TEMP_ACTIVO
    escribirCanal(AC_CALENTADOR, false);
#endif
#if !CONTROL_PID_OXIGENO_ACTIVO
    escribirCanal(AC_NANOBURBUJAS, false);
#endif
    escribirCanal(AC_CORRECTOR_PH, false);
#if !CONTROL_PID_DST_ACTIVO
    escribirCanal(AC_RECIRCULADOR, false);
#endif
#if !CONTROL_PID_HUMEDAD_ACTIVO
    escribirCanal(AC_RESERVA, false);
#endif
  }

  void aplicarEquipo(const char* nombre, bool encender) {
    if (strcmp(nombre, "alimentador") == 0) {
#if !SALIDAS_PCF_FORZADAS_OFF
      escribirCanal(AC_ALIMENTADOR, encender);
#endif
    } else if (strcmp(nombre, "iluminacion") == 0) {
#if !SALIDAS_PCF_FORZADAS_OFF
      escribirCanal(AC_ILUMINACION, encender);
#endif
    } else if (strcmp(nombre, "disponible") == 0) {
#if !SALIDAS_PCF_FORZADAS_OFF
      escribirCanal(AC_DISPONIBLE, encender);
#endif
    } else if (strcmp(nombre, "calentador") == 0) {
#if !CONTROL_PID_TEMP_ACTIVO
      escribirCanal(AC_CALENTADOR, encender);
#endif
    } else if (strcmp(nombre, "nanoburbujas") == 0) {
#if !CONTROL_PID_OXIGENO_ACTIVO
      escribirCanal(AC_NANOBURBUJAS, encender);
#endif
    } else if (strcmp(nombre, "correctorPh") == 0 ||
               strcmp(nombre, "corrector_ph") == 0 ||
               strcmp(nombre, "correctorPH") == 0) {
      escribirCanal(AC_CORRECTOR_PH, encender);
    } else if (strcmp(nombre, "recirculador") == 0) {
#if !CONTROL_PID_DST_ACTIVO
      escribirCanal(AC_RECIRCULADOR, encender);
#endif
    } else if (strcmp(nombre, "humedificador") == 0) {
#if !CONTROL_PID_HUMEDAD_ACTIVO
      escribirCanal(AC_RESERVA, encender);
#endif
    } else if (strcmp(nombre, "reserva") == 0) {
#if !CONTROL_PID_HUMEDAD_ACTIVO
      escribirCanal(AC_RESERVA, encender);
#endif
    }
  }

  bool pcfOk() const { return pcf_.disponible(); }

 private:
  void aplicarBytesPcf_(bool acOn, bool wifiOn, bool datosOn, bool esperaOn) {
    uint8_t p0 = 0;
    uint8_t p1 = 0;
    pcfCalcularBytes(acOn, wifiOn, datosOn, esperaOn, p0, p1);
    if (escribirPcfConReintentos_(p0, p1) && !acOn) {
      estado_[AC_ALIMENTADOR] = false;
      estado_[AC_ILUMINACION] = false;
      estado_[AC_DISPONIBLE] = false;
    }
  }

  bool escribirPcfConReintentos_(uint8_t p0, uint8_t p1) {
    if (pcf_.escribirPuertos(p0, p1)) return true;
    for (uint8_t i = 0; i < 4; i++) {
      delay(15);
      if (pcf_.escribirPuertos(p0, p1)) return true;
    }
    return false;
  }

  Pcf8574Salidas pcf_;
  bool estado_[AC_CANAL_COUNT] = {};
};

#endif
