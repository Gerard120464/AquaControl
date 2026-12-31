/**
 * Mapa de pines — AquaControl ESP32 (definición operativa).
 *
 * Expansor I2C: PCF8574 (8 pines) por defecto; PCF8575 si PCF_CHIP_8575=1.
 *
 * SALIDAS PCF8574:
 *   P1-P3 alimentador / iluminación / disponible (activo HIGH, igual que P5-P7)
 *   P5-P7 LEDs WiFi / datos / espera (activo HIGH)
 *
 * SALIDAS GPIO:
 *   Calentador GPIO13 (TRIAC + PID ángulo) | Nanoburbujas GPIO14 (PID O₂) | Corrector pH GPIO18
 *   Recirculación GPIO19 | Humidificador GPIO23 (PID ON/OFF por tiempo)
 *
 * Cruce por cero AC: GPIO25 (interrupción → control ángulo TRIAC GPIO13)
 */

#ifndef PINES_AQUACONTROL_H
#define PINES_AQUACONTROL_H

#include <stdint.h>

/** 1 = PCF8575 (2 bytes). 0 = PCF8574 (1 byte). */
#ifndef PCF_CHIP_8575
#define PCF_CHIP_8575 0
#endif

// I²C — PCF8575 (U3)
#define PIN_I2C_SDA 21
#define PIN_I2C_SCL 22

#define PCF8574_DIRECCION 0x20

/** Puerto bajo P0-P7 */
#define PCF8574_PIN_P1 1  // alimentador
#define PCF8574_PIN_P2 2  // iluminación
#define PCF8574_PIN_P3 3  // disponible

/** Puerto alto P10-P17 (solo PCF8575). En 8574 los LEDs usan P5-P6-P7. */
#if PCF_CHIP_8575
#define PCF8574_LED_WF     10
#define PCF8574_LED_DATOS  11
#define PCF8574_LED_ESPERA 12
#else
#define PCF8574_LED_WF     5
#define PCF8574_LED_DATOS  6
#define PCF8574_LED_ESPERA 7
#endif

#define PCF8574_LED_CONFIG PCF8574_LED_ESPERA
#define PCF8574_LED_BT     PCF8574_LED_DATOS

/** Bits en el byte alto del 8575 (P10=bit0, P11=bit1, P12=bit2) */
#define PCF8575_PORT1_BIT_WF     0
#define PCF8575_PORT1_BIT_DATOS  1
#define PCF8575_PORT1_BIT_ESPERA 2
#define PCF8575_PORT1_MASCARA_LEDS 0x07U
/** P10-P12 apagados (activo HIGH): bits 0-2 = 0, resto = 1 */
#define PCF8575_PORT1_LEDS_OFF   0xF8U

#define PCF8574_MASCARA_AC \
  ((1u << PCF8574_PIN_P1) | (1u << PCF8574_PIN_P2) | (1u << PCF8574_PIN_P3))

#if PCF_CHIP_8575
#define PCF8574_MASCARA_LEDS PCF8575_PORT1_MASCARA_LEDS
#else
#define PCF8574_MASCARA_LEDS \
  ((1u << 5) | (1u << 6) | (1u << 7))
#endif

#define PCF8574_MASCARA_6_SALIDAS (PCF8574_MASCARA_AC | PCF8574_MASCARA_LEDS)

/**
 * Polaridad confirmada en tarjeta:
 *   P1/P2/P3 y P5/P6/P7 → activo HIGH: OFF=0, ON=1
 *   (Si P1-P3 quedaran ON con bits=1, era activo LOW — usar PCF_AC_ACTIVO_LOW=1)
 */
#ifndef PCF_AC_ACTIVO_LOW
#define PCF_AC_ACTIVO_LOW 0
#endif
#ifndef PCF_LED_ACTIVO_HIGH
#define PCF_LED_ACTIVO_HIGH 1
#endif

/** 1 = P1-P3 siempre OFF en operación normal */
#ifndef SALIDAS_PCF_FORZADAS_OFF
#define SALIDAS_PCF_FORZADAS_OFF 1
#endif

#ifndef PCF_ACTIVO_LOW
#define PCF_ACTIVO_LOW PCF_AC_ACTIVO_LOW
#endif

#define PIN_SAL_CALENTADOR   13
#define PIN_SAL_NANOBURBUJAS 14  // aireación / nanoburbujas (PID oxígeno)
#define PIN_AERADOR            14
#define PIN_SAL_CORRECTOR_PH 18
#define PIN_SAL_RECIRCULADOR 19
#define PIN_SAL_RESERVA      23  // humidificador (PID humedad)
#define PIN_HUMIDIFICADOR    23
#define PIN_CRUCE_CERO       25  // detector cruce por cero → ISR

/** 1 = GPIO13 controlado por PID temperatura (ángulo TRIAC) */
#ifndef CONTROL_PID_TEMP_ACTIVO
#define CONTROL_PID_TEMP_ACTIVO 1
#endif

/** 1 = GPIO23 controlado por PID humedad (ON/OFF por tiempo) */
#ifndef CONTROL_PID_HUMEDAD_ACTIVO
#define CONTROL_PID_HUMEDAD_ACTIVO 1
#endif

/**
 * 1 = P3 (disponible) refleja en el PCF el estado ON/OFF del humidificador GPIO23.
 * Dejar en 0 si P3 tiene carga (relé/LED de otra salida): encender el humidificador
 * no debe activar P3 ni nanoburbujas u otros equipos del PCF.
 */
#ifndef INDICADOR_HUM_PCF_P3
#define INDICADOR_HUM_PCF_P3 0
#endif

/** 1 = GPIO14 controlado por PID oxígeno (ON/OFF por tiempo) */
#ifndef CONTROL_PID_OXIGENO_ACTIVO
#define CONTROL_PID_OXIGENO_ACTIVO 1
#endif

/** 1 = GPIO19 controlado por DST (ON si DST > setup_DST) */
#ifndef CONTROL_PID_DST_ACTIVO
#define CONTROL_PID_DST_ACTIVO 1
#endif

/** 1 = ROP > setup_ORP enciende nanoburbujas (GPIO14) y recirculador (GPIO19) */
#ifndef CONTROL_PID_ROP_ACTIVO
#define CONTROL_PID_ROP_ACTIVO 1
#endif

#ifndef PIN_AERADOR_ACTIVO_LOW
#define PIN_AERADOR_ACTIVO_LOW 0
#endif

/** 1 = humidificador activo con GPIO23 en LOW (relé/opto activo LOW) */
#ifndef PIN_HUMIDIFICADOR_ACTIVO_LOW
#define PIN_HUMIDIFICADOR_ACTIVO_LOW 0
#endif

#ifndef PIN_RECIRCULADOR_ACTIVO_LOW
#define PIN_RECIRCULADOR_ACTIVO_LOW 0
#endif

/**
 * ENTRADAS ANALÓGICAS (ADC, 0–3,3 V):
 *   O₂ GPIO33 | DST GPIO35 | Luminosidad GPIO34 | pH GPIO32 | ROP GPIO39
 *
 * ENTRADAS DIGITALES:
 *   Flujo YF-402 GPIO36 (pulsos, 3,3 V)
 *   Temp. agua DS18B20 GPIO04
 *   Temp. externa + humedad DHT21 GPIO05
 */

#define PIN_ADC_O2            33
#define PIN_ADC_TDS           35
#define PIN_ADC_LUMINOSIDAD   34
#define PIN_ADC_PH            32
#ifndef PIN_ADC_ROP
#define PIN_ADC_ROP           39
#endif
/** YF-402 — entrada digital de pulsos (no ADC). */
#define PIN_FLUJO             36
#define PIN_TEMP_AGUA         4
#define PIN_DHT21             5

enum CanalAc : uint8_t {
  AC_ALIMENTADOR   = 0,
  AC_ILUMINACION   = 1,
  AC_DISPONIBLE    = 2,
  AC_CALENTADOR    = 3,
  AC_NANOBURBUJAS  = 4,
  AC_CORRECTOR_PH  = 5,
  AC_RECIRCULADOR  = 6,
  AC_RESERVA       = 7,
  AC_CANAL_COUNT   = 8
};

#endif
