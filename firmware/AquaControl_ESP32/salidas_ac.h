/**
 * 8 salidas AC unificadas: PCF8574 (6 salidas: P1,P2,P3,P5,P6,P7) + GPIO.
 */

#ifndef SALIDAS_AC_H
#define SALIDAS_AC_H

#include <Arduino.h>
#include "pines_aquacontrol.h"
#include "pcf8574_salidas.h"

class SalidasAc {
 public:
  void begin() {
    for (uint8_t i = 0; i < AC_CANAL_COUNT; i++) {
      estado_[i] = false;
    }
    pcf_.begin();
    const uint8_t gpios[] = {
        PIN_SAL_CALENTADOR, PIN_SAL_NANOBURBUJAS, PIN_SAL_CORRECTOR_PH,
        PIN_SAL_RECIRCULADOR, PIN_SAL_RESERVA};
    for (uint8_t pin : gpios) {
      pinMode(pin, OUTPUT);
      digitalWrite(pin, LOW);
    }
    Serial.printf(
        "Salidas: PCF AC activo_%s | LEDs P5-P7 activo_%s + GPIO\n",
        PCF_AC_ACTIVO_LOW ? "LOW" : "HIGH",
        PCF_LED_ACTIVO_HIGH ? "HIGH" : "LOW");
    // Arranque: todo apagado (respeta polaridad mixta)
    pcf_.escribirByte(bytePcfTodo_(false));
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
        digitalWrite(PIN_SAL_CALENTADOR, encender ? HIGH : LOW);
        break;
      case AC_NANOBURBUJAS:
        digitalWrite(PIN_SAL_NANOBURBUJAS, encender ? HIGH : LOW);
        break;
      case AC_CORRECTOR_PH:
        digitalWrite(PIN_SAL_CORRECTOR_PH, encender ? HIGH : LOW);
        break;
      case AC_RECIRCULADOR:
        digitalWrite(PIN_SAL_RECIRCULADOR, encender ? HIGH : LOW);
        break;
      case AC_RESERVA:
        digitalWrite(PIN_SAL_RESERVA, encender ? HIGH : LOW);
        break;
      default:
        break;
    }

    Serial.printf("Salida AC canal %u → %s\n", canal, encender ? "ON" : "OFF");
  }

  void encenderTodas() {
    const uint8_t byteOn = bytePcfTodo_(true);
    if (pcf_.escribirByte(byteOn)) {
      estado_[AC_ALIMENTADOR] = true;
      estado_[AC_ILUMINACION] = true;
      estado_[AC_DISPONIBLE] = true;
      Serial.printf("PCF 6 salidas → ON  OK (0x%02X)\n", byteOn);
    } else {
      Serial.println("PCF 6 salidas → ON  FALLO I2C");
    }

    escribirCanal(AC_CALENTADOR, true);
    escribirCanal(AC_NANOBURBUJAS, true);
    escribirCanal(AC_CORRECTOR_PH, true);
    escribirCanal(AC_RECIRCULADOR, true);
    escribirCanal(AC_RESERVA, true);
  }

  void apagarTodas() {
    const uint8_t byteOff = bytePcfTodo_(false);
    bool ok = pcf_.escribirByte(byteOff);
    if (!ok) {
      // Reintentos con el byte correcto (no 0xFF a ciegas: apagaría mal los LEDs)
      for (uint8_t i = 0; i < 4 && !ok; i++) {
        delay(20);
        ok = pcf_.escribirByte(byteOff);
      }
    }
    if (ok) {
      estado_[AC_ALIMENTADOR] = false;
      estado_[AC_ILUMINACION] = false;
      estado_[AC_DISPONIBLE] = false;
      Serial.printf("PCF 6 salidas → OFF OK (0x%02X)\n", byteOff);
    } else {
      Serial.println("PCF 6 salidas → OFF FALLO — LEDs pueden quedar ON");
    }

    estado_[AC_CALENTADOR] = true;
    estado_[AC_NANOBURBUJAS] = true;
    estado_[AC_CORRECTOR_PH] = true;
    estado_[AC_RECIRCULADOR] = true;
    estado_[AC_RESERVA] = true;
    escribirCanal(AC_CALENTADOR, false);
    escribirCanal(AC_NANOBURBUJAS, false);
    escribirCanal(AC_CORRECTOR_PH, false);
    escribirCanal(AC_RECIRCULADOR, false);
    escribirCanal(AC_RESERVA, false);
  }

  void escribirLedsEstado(bool encender) {
    pcf_.escribirByte(mezclarLeds_(encender, PCF8574_MASCARA_LEDS));
  }

  void escribirLedPin(uint8_t pin, bool encender) {
    if (pin < 5 || pin > 7) return;
    pcf_.escribirByte(mezclarLeds_(encender, (1u << pin)));
  }

  /** P5=WiFi, P6=datos, P7=espera config. No toca salidas AC P1-P3. */
  void actualizarLedsIndicadores(bool wifiOn, bool datosOn, bool esperaOn) {
    escribirLedPin(PCF8574_LED_WF, wifiOn);
    escribirLedPin(PCF8574_LED_DATOS, datosOn);
    escribirLedPin(PCF8574_LED_ESPERA, esperaOn);
  }

  /** Apaga P1-P3 en un solo byte I2C (conserva LEDs P5-P7). */
  void apagarSalidasPcf() {
    uint8_t b = pcf_.estadoActual();
    b &= (uint8_t)~PCF8574_MASCARA_AC;
#if PCF_AC_ACTIVO_LOW
    b |= PCF8574_MASCARA_AC;
#endif
    if (pcf_.escribirByte(b)) {
      estado_[AC_ALIMENTADOR] = false;
      estado_[AC_ILUMINACION] = false;
      estado_[AC_DISPONIBLE] = false;
      static bool logOnce = false;
      if (!logOnce) {
        logOnce = true;
        Serial.printf(
            "PCF P1-P3 OFF → byte 0x%02X (AC activo_%s)\n",
            b, PCF_AC_ACTIVO_LOW ? "LOW" : "HIGH");
      }
    }
  }

  /** Apaga P1-P3 y GPIO; conserva LEDs P5-P7. */
  void apagarSalidasAc() {
    apagarSalidasPcf();
    escribirCanal(AC_CALENTADOR, false);
    escribirCanal(AC_NANOBURBUJAS, false);
    escribirCanal(AC_CORRECTOR_PH, false);
    escribirCanal(AC_RECIRCULADOR, false);
    escribirCanal(AC_RESERVA, false);
  }

  void aplicarEquipo(const char* nombre, bool encender) {
#if SALIDAS_PCF_FORZADAS_OFF
    if (strcmp(nombre, "alimentador") == 0 ||
        strcmp(nombre, "iluminacion") == 0 ||
        strcmp(nombre, "disponible") == 0) {
      apagarSalidasPcf();
      return;
    }
#endif
    if (strcmp(nombre, "alimentador") == 0) {
      escribirCanal(AC_ALIMENTADOR, encender);
    } else if (strcmp(nombre, "iluminacion") == 0) {
      escribirCanal(AC_ILUMINACION, encender);
    } else if (strcmp(nombre, "disponible") == 0) {
      escribirCanal(AC_DISPONIBLE, encender);
    } else if (strcmp(nombre, "calentador") == 0) {
      escribirCanal(AC_CALENTADOR, encender);
    } else if (strcmp(nombre, "nanoburbujas") == 0) {
      escribirCanal(AC_NANOBURBUJAS, encender);
    } else if (strcmp(nombre, "correctorPh") == 0 ||
               strcmp(nombre, "corrector_ph") == 0 ||
               strcmp(nombre, "correctorPH") == 0) {
      escribirCanal(AC_CORRECTOR_PH, encender);
    } else if (strcmp(nombre, "recirculador") == 0) {
      escribirCanal(AC_RECIRCULADOR, encender);
    } else if (strcmp(nombre, "reserva") == 0) {
      escribirCanal(AC_RESERVA, encender);
    }
  }

  bool pcfOk() const { return pcf_.disponible(); }

 private:
  /**
   * Byte para las 6 salidas:
   *   AC P1-P3: activo LOW → ON=bit0 OFF=bit1
   *   LEDs P5-P7: si PCF_LED_ACTIVO_HIGH → ON=bit1 OFF=bit0
   */
  static uint8_t bytePcfTodo_(bool encender) {
    uint8_t b = 0xFF;  // P0/P4 y resto en HIGH por defecto
#if PCF_AC_ACTIVO_LOW
    if (encender) {
      b &= (uint8_t)~PCF8574_MASCARA_AC;
    }
    // else: AC bits ya en 1 → apagados
#else
    if (encender) {
      b |= PCF8574_MASCARA_AC;
    } else {
      b &= (uint8_t)~PCF8574_MASCARA_AC;
    }
#endif

#if PCF_LED_ACTIVO_HIGH
    if (encender) {
      b |= PCF8574_MASCARA_LEDS;
    } else {
      b &= (uint8_t)~PCF8574_MASCARA_LEDS;
    }
#else
    if (encender) {
      b &= (uint8_t)~PCF8574_MASCARA_LEDS;
    }
    // else: LED bits en 1 → apagados (activo LOW)
#endif
    return b;
  }

  uint8_t mezclarLeds_(bool encender, uint8_t mascara) const {
    uint8_t actual = pcf_.estadoActual();
#if PCF_LED_ACTIVO_HIGH
    if (encender) return (uint8_t)(actual | mascara);
    return (uint8_t)(actual & ~mascara);
#else
    if (encender) return (uint8_t)(actual & ~mascara);
    return (uint8_t)(actual | mascara);
#endif
  }

  Pcf8574Salidas pcf_;
  bool estado_[AC_CANAL_COUNT] = {};
};

#endif
