/**
 * Driver mínimo PCF8574 (8 bits I²C).
 *   P1 / P2 / P3 → alimentador / iluminación / disponible (MOC, activo LOW).
 *   P5 / P6 / P7 → LEDs estado (P5 WiFi, P6 datos, P7 espera config)
 *
 * Activo LOW: encender=true → bit 0; encender=false → bit 1.
 * PCF8574 → 0x20 | PCF8574A → 0x38
 */

#ifndef PCF8574_SALIDAS_H
#define PCF8574_SALIDAS_H

#include <Arduino.h>
#include <Wire.h>
#include "pines_aquacontrol.h"

class Pcf8574Salidas {
 public:
  void begin(uint8_t direccion = PCF8574_DIRECCION) {
    addr_ = direccion;
    estado_ = 0xFF;
    iniciarBus_();
    delay(50);

    Serial.printf("PCF I2C bus SDA=GPIO%u SCL=GPIO%u (driver v3)\n",
                  PIN_I2C_SDA, PIN_I2C_SCL);
    escanearBus_();

    ok_ = probeAndInit_(addr_);
    if (!ok_) {
      Serial.println("Probando 0x38 (PCF8574A)...");
      if (probeAndInit_(0x38)) {
        addr_ = 0x38;
        ok_ = true;
      }
    }
    if (!ok_) {
      for (uint8_t a = 0x20; a <= 0x27 && !ok_; a++) {
        if (probeAndInit_(a)) {
          addr_ = a;
          ok_ = true;
        }
      }
      for (uint8_t a = 0x38; a <= 0x3F && !ok_; a++) {
        if (probeAndInit_(a)) {
          addr_ = a;
          ok_ = true;
        }
      }
    }

    if (ok_) {
      Serial.printf("PCF8574 OK en 0x%02X\n", addr_);
      // El byte inicial lo escribe SalidasAc::begin() según polaridad AC/LED
      estado_ = 0xFF;
    } else {
      Serial.println(
          "PCF8574 NO responde. Revisa SDA/SCL, VCC=3.3V, GND, pull-ups 4.7k.");
    }
  }

  bool disponible() const { return ok_; }
  uint8_t direccion() const { return addr_; }
  uint8_t estadoActual() const { return estado_; }

  /** Pin AC P1-P3 (polaridad PCF_AC_ACTIVO_LOW, distinta a LEDs). */
  bool escribirPinAc(uint8_t pin, bool encender) {
    if (pin > 7) return false;
    uint8_t nuevo = estado_;
#if PCF_AC_ACTIVO_LOW
    if (encender) {
      nuevo &= ~(1u << pin);
    } else {
      nuevo |= (1u << pin);
    }
#else
    if (encender) {
      nuevo |= (1u << pin);
    } else {
      nuevo &= ~(1u << pin);
    }
#endif
    return escribirByte(nuevo);
  }

  /** encender=true → salida ON según PCF_ACTIVO_LOW (solo compat.) */
  bool escribirPin(uint8_t pin, bool encender) {
    if (pin > 7) return false;
    uint8_t nuevo = estado_;
#if PCF_ACTIVO_LOW
    if (encender) {
      nuevo &= ~(1u << pin);
    } else {
      nuevo |= (1u << pin);
    }
#else
    if (encender) {
      nuevo |= (1u << pin);
    } else {
      nuevo &= ~(1u << pin);
    }
#endif
    return escribirByte(nuevo);
  }

  bool escribirBits(uint8_t mascara, bool encender) {
    uint8_t nuevo = estado_;
#if PCF_ACTIVO_LOW
    if (encender) {
      nuevo &= ~mascara;
    } else {
      nuevo |= mascara;
    }
#else
    if (encender) {
      nuevo |= mascara;
    } else {
      nuevo &= ~mascara;
    }
#endif
    return escribirByte(nuevo);
  }

  /** Escribe byte; solo actualiza estado_ si I2C OK. */
  bool escribirByte(uint8_t valor) {
    if (escribirChipConReintentos_(valor)) {
      estado_ = valor;
      ok_ = true;
      return true;
    }
    ok_ = false;
    Serial.printf("PCF8574 error byte=0x%02X addr=0x%02X (hardware sigue en 0x%02X)\n",
                  valor, addr_, estado_);
    return false;
  }

  /** Apaga las 6 salidas con reintentos. */
  bool forzarApagado() {
#if PCF_ACTIVO_LOW
    const uint8_t off = 0xFF;
#else
    const uint8_t off = 0x00;
#endif
    for (uint8_t r = 0; r < 5; r++) {
      if (escribirByte(off)) return true;
      delay(20);
      iniciarBus_();
      delay(10);
    }
    bool ok = true;
    for (uint8_t pin = 0; pin < 8; pin++) {
#if PCF_ACTIVO_LOW
      uint8_t nuevo = estado_ | (1u << pin);
#else
      uint8_t nuevo = estado_ & ~(1u << pin);
#endif
      if (!escribirChipConReintentos_(nuevo)) {
        ok = false;
      } else {
        estado_ = nuevo;
      }
      delay(5);
    }
    return ok;
  }

 private:
  void iniciarBus_() {
    Wire.end();
    delay(5);
    pinMode(PIN_I2C_SDA, INPUT_PULLUP);
    pinMode(PIN_I2C_SCL, INPUT_PULLUP);
    delay(2);
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
    Wire.setClock(50000);
    Wire.setTimeOut(100);
  }

  static const char* errTxt_(uint8_t err) {
    switch (err) {
      case 0: return "OK";
      case 1: return "buffer";
      case 2: return "NACK addr";
      case 3: return "NACK data";
      case 4: return "bus/otro";
      case 5: return "timeout";
      default: return "?";
    }
  }

  bool probeAndInit_(uint8_t addr) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() != 0) return false;
    addr_ = addr;
    return escribirChipConReintentos_(0xFF);
  }

  bool escribirChipConReintentos_(uint8_t valor) {
    for (uint8_t intento = 1; intento <= 5; intento++) {
      Wire.beginTransmission(addr_);
      Wire.write(valor);
      uint8_t err = Wire.endTransmission();
      if (err == 0) return true;
      if (intento == 1 || intento == 5) {
        Serial.printf("PCF I2C err=%u (%s) intento %u/5 addr=0x%02X\n",
                      err, errTxt_(err), intento, addr_);
      }
      delay(15);
      if (intento == 2 || intento == 4) iniciarBus_();
    }
    return false;
  }

  void escanearBus_() {
    Serial.println("I2C scan:");
    uint8_t n = 0;
    for (uint8_t a = 1; a < 127; a++) {
      Wire.beginTransmission(a);
      if (Wire.endTransmission() == 0) {
        Serial.printf("  -> 0x%02X\n", a);
        n++;
      }
    }
    if (n == 0) Serial.println("  (ningun dispositivo)");
  }

  uint8_t addr_ = PCF8574_DIRECCION;
  uint8_t estado_ = 0xFF;
  bool ok_ = false;
};

#endif
