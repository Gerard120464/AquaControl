/**
 * Driver PCF8574 (8 bits) / PCF8575 (16 bits, 2 bytes I2C).
 */

#ifndef PCF8574_SALIDAS_H
#define PCF8574_SALIDAS_H

#include <Arduino.h>
#include <Wire.h>
#include "pines_aquacontrol.h"
#include "pcf_estado.h"

class Pcf8574Salidas {
 public:
  /** Lo primero en setup(): apaga salidas antes de otros delays (DHT, Serial, etc.). */
  void inicioTemprano() {
    iniciarBus_();
    addr_ = PCF8574_DIRECCION;
    estado0_ = pcfPort0Apagado();
    estado1_ = pcfPort1Apagado();
    for (uint8_t a = 0x20; a <= 0x27; a++) {
      Wire.beginTransmission(a);
      if (Wire.endTransmission() == 0) {
        addr_ = a;
        break;
      }
    }
    ok_ = escribirChipConReintentos_(estado0_, estado1_);
  }

  void begin(uint8_t direccion = PCF8574_DIRECCION) {
    addr_ = direccion;
    estado0_ = pcfPort0Apagado();
    estado1_ = pcfPort1Apagado();

    if (!ok_) {
      iniciarBus_();
    }
    escribirChipConReintentos_(estado0_, estado1_);

    Serial.printf("PCF I2C SDA=GPIO%u SCL=GPIO%u (%s)\n",
                  PIN_I2C_SDA, PIN_I2C_SCL,
                  PCF_CHIP_8575 ? "8575" : "8574");
    escanearBus_();

    ok_ = probeAndInit_(addr_);
    if (!ok_) {
      for (uint8_t a = 0x20; a <= 0x27 && !ok_; a++) {
        if (a != addr_ && probeAndInit_(a)) {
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
      Serial.printf("PCF857%s OK 0x%02X apagado=0x%02X%02X (AC activo_%s)\n",
                    PCF_CHIP_8575 ? "5" : "4",
                    addr_, estado1_, estado0_,
                    PCF_AC_ACTIVO_LOW ? "LOW" : "HIGH");
    } else {
      Serial.println("PCF857x NO responde — revisa I2C.");
    }
  }

  bool disponible() const { return ok_; }
  uint8_t direccion() const { return addr_; }
  uint8_t estadoPort0() const { return estado0_; }
  uint8_t estadoPort1() const { return estado1_; }
  uint8_t estadoActual() const { return estado0_; }

  bool escribirPinAc(uint8_t pin, bool encender) {
    if (pin > 7) return false;
    uint8_t p0 = estado0_;
#if PCF_AC_ACTIVO_LOW
    if (encender) {
      p0 &= ~(1u << pin);
    } else {
      p0 |= (1u << pin);
    }
#else
    if (encender) {
      p0 |= (1u << pin);
    } else {
      p0 &= ~(1u << pin);
    }
#endif
    return escribirPuertos(p0, estado1_);
  }

  bool escribirPin(uint8_t pin, bool encender) {
    return escribirPinAc(pin, encender);
  }

  bool escribirByte(uint8_t valor) {
    return escribirPuertos(valor, estado1_);
  }

  bool escribirPuertos(uint8_t port0, uint8_t port1) {
    if (escribirChipConReintentos_(port0, port1)) {
      estado0_ = port0;
      estado1_ = port1;
      ok_ = true;
      return true;
    }
    ok_ = false;
    Serial.printf("PCF857x error p0=0x%02X p1=0x%02X addr=0x%02X\n",
                  port0, port1, addr_);
    return false;
  }

  bool forzarApagado() {
    const uint8_t p0 = pcfPort0Apagado();
    const uint8_t p1 = pcfPort1Apagado();
    for (uint8_t r = 0; r < 5; r++) {
      if (escribirPuertos(p0, p1)) return true;
      delay(15);
      iniciarBus_();
    }
    return false;
  }

 private:
  void iniciarBus_() {
    Wire.end();
    delay(2);
    pinMode(PIN_I2C_SDA, INPUT_PULLUP);
    pinMode(PIN_I2C_SCL, INPUT_PULLUP);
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
    const uint8_t p0 = pcfPort0Apagado();
    const uint8_t p1 = pcfPort1Apagado();
    return escribirChipConReintentos_(p0, p1);
  }

  bool escribirChipConReintentos_(uint8_t port0, uint8_t port1) {
    for (uint8_t intento = 1; intento <= 5; intento++) {
      Wire.beginTransmission(addr_);
      Wire.write(port0);
#if PCF_CHIP_8575
      Wire.write(port1);
#endif
      uint8_t err = Wire.endTransmission();
      if (err == 0) return true;
      if (intento == 1 || intento == 5) {
        Serial.printf("PCF I2C err=%u (%s) %u/5 addr=0x%02X\n",
                      err, errTxt_(err), intento, addr_);
      }
      delay(10);
      if (intento == 3) iniciarBus_();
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
  uint8_t estado0_ = 0xFF;
  uint8_t estado1_ = 0xF8;
  bool ok_ = false;
};

#endif
