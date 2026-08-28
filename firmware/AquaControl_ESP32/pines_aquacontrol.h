/**
 * Mapa de pines — AquaControl ESP32 (definición operativa).
 *
 * Entradas sensores:
 *   O2 GPIO33 | TDS/DST GPIO35 | Luminosidad GPIO34 | pH GPIO32
 *   Humedad suelo GPIO39 | Flujo YF-402 GPIO36
 *   Temp. agua DS18B20 GPIO04 | DHT21 (temp. ext. + humedad) GPIO05
 *
 * LEDs (hoja: P10/P11/P12) = pines DIP del PCF8574 10/11/12 → bits P5/P6/P7.
 *
 * SALIDAS AC:
 *   Alimentador P1 | Iluminación P2 | Disponible P3  (PCF8574)
 *   Calentador GPIO13 | Nanoburbujas GPIO14 | Corrector pH GPIO18
 *   Recirculación GPIO19 | Reserva GPIO23
 */

#ifndef PINES_AQUACONTROL_H
#define PINES_AQUACONTROL_H

#include <stdint.h>

// I²C — PCF8574 (U3)
#define PIN_I2C_SDA 21
#define PIN_I2C_SCL 22

#define PCF8574_DIRECCION 0x20
#define PCF8574_PIN_P1 1  // alimentador
#define PCF8574_PIN_P2 2  // iluminación
#define PCF8574_PIN_P3 3  // disponible

// LEDs de estado — P5 WiFi | P6 datos activos | P7 esperando configuración
#define PCF8574_LED_WF     5  // ON = conectado a WiFi del campo
#define PCF8574_LED_DATOS  6  // ON = enviando datos (Firebase / sensores)
#define PCF8574_LED_ESPERA 7  // ON = esperando RED/clave/tanque (portal)

/** Compatibilidad con código anterior */
#define PCF8574_LED_CONFIG PCF8574_LED_ESPERA
#define PCF8574_LED_BT     PCF8574_LED_DATOS

#define PCF8574_MASCARA_LEDS \
  ((1u << PCF8574_LED_WF) | (1u << PCF8574_LED_DATOS) | (1u << PCF8574_LED_ESPERA))

/** Salidas AC en PCF (P1-P3) — siempre OFF salvo orden Firebase */
#define PCF8574_MASCARA_AC \
  ((1u << PCF8574_PIN_P1) | (1u << PCF8574_PIN_P2) | (1u << PCF8574_PIN_P3))

#define PCF8574_MASCARA_6_SALIDAS (PCF8574_MASCARA_AC | PCF8574_MASCARA_LEDS)

/**
 * Polaridad en ESTA placa (probada):
 *   P1/P2/P3 (MOC) → activo HIGH: OFF=0, ON=1  → PCF_AC_ACTIVO_LOW=0
 *   P5/P6/P7 (LEDs) → activo HIGH: OFF=0, ON=1 → PCF_LED_ACTIVO_HIGH=1
 * Si P1-P3 quedan ON con 0, prueba PCF_AC_ACTIVO_LOW=1.
 */
#ifndef PCF_AC_ACTIVO_LOW
#define PCF_AC_ACTIVO_LOW 0
#endif
#ifndef PCF_LED_ACTIVO_HIGH
#define PCF_LED_ACTIVO_HIGH 1
#endif

/** 1 = P1-P3 siempre OFF (solo LEDs; equipos Firebase deshabilitados en PCF) */
#ifndef SALIDAS_PCF_FORZADAS_OFF
#define SALIDAS_PCF_FORZADAS_OFF 1
#endif

// Compatibilidad con código que usa PCF_ACTIVO_LOW para pines AC
#ifndef PCF_ACTIVO_LOW
#define PCF_ACTIVO_LOW PCF_AC_ACTIVO_LOW
#endif

// Salidas AC directas (MOC3043 en PCB)
#define PIN_SAL_CALENTADOR   13
#define PIN_SAL_NANOBURBUJAS 14
#define PIN_SAL_CORRECTOR_PH 18
#define PIN_SAL_RECIRCULADOR 19
#define PIN_SAL_RESERVA      23

// Entradas sensores
#define PIN_ADC_O2            33  // oxígeno (análogo)
#define PIN_ADC_TDS           35  // TDS / "DST" (análogo)
#define PIN_ADC_LUMINOSIDAD   34  // luminosidad (análogo)
#define PIN_ADC_PH            32  // pH (análogo, ADC1)
#define PIN_ADC_HUMEDAD_SUELO 39  // humedad de suelo (análogo)
#define PIN_FLUJO             36  // YF-402 (digital, solo entrada) — Vi 3.3 V
#define PIN_TEMP_AGUA         4   // DS18B20 OneWire
#define PIN_DHT21             5   // temperatura externa + humedad aire

enum CanalAc : uint8_t {
  AC_ALIMENTADOR   = 0,  // PCF P1
  AC_ILUMINACION   = 1,  // PCF P2
  AC_DISPONIBLE    = 2,  // PCF P3
  AC_CALENTADOR    = 3,  // GPIO13
  AC_NANOBURBUJAS  = 4,  // GPIO14
  AC_CORRECTOR_PH  = 5,  // GPIO18
  AC_RECIRCULADOR  = 6,  // GPIO19
  AC_RESERVA       = 7,  // GPIO23
  AC_CANAL_COUNT   = 8
};

#endif
