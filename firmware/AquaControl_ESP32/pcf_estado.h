/**
 * Bytes de apagado del PCF8574/8575 según polaridad (P1-P3 + LEDs).
 * Usar SIEMPRE al iniciar y como base antes de encender salidas puntuales.
 */

#ifndef PCF_ESTADO_H
#define PCF_ESTADO_H

#include "pines_aquacontrol.h"

/** Puerto bajo P0-P7 con P1-P3 OFF y LEDs OFF (8574: P5-P7). */
inline uint8_t pcfPort0Apagado() {
  uint8_t p0 = 0xFF;
#if !PCF_AC_ACTIVO_LOW
  p0 &= (uint8_t)~PCF8574_MASCARA_AC;
#endif
#if !PCF_CHIP_8575
#if PCF_LED_ACTIVO_HIGH
  p0 &= (uint8_t)~((1u << 5) | (1u << 6) | (1u << 7));
#else
  /* LEDs activo LOW: apagado = bit 1 (ya en 0xFF) */
#endif
#endif
  return p0;
}

/** Puerto alto P10-P17 (solo 8575): LEDs OFF activo HIGH → 0xF8 */
inline uint8_t pcfPort1Apagado() {
#if PCF_CHIP_8575
  return PCF8575_PORT1_LEDS_OFF;
#else
  return 0xFF;
#endif
}

/** Calcula ambos puertos: AC + LEDs según flags. */
inline void pcfCalcularBytes(bool acOn, bool wifiOn, bool datosOn, bool esperaOn,
                             uint8_t& p0, uint8_t& p1) {
  p0 = pcfPort0Apagado();
  p1 = pcfPort1Apagado();

#if PCF_AC_ACTIVO_LOW
  if (acOn) p0 &= (uint8_t)~PCF8574_MASCARA_AC;
#else
  if (acOn) p0 |= PCF8574_MASCARA_AC;
#endif

#if PCF_CHIP_8575
#if PCF_LED_ACTIVO_HIGH
  if (wifiOn) p1 |= (1u << PCF8575_PORT1_BIT_WF);
  if (datosOn) p1 |= (1u << PCF8575_PORT1_BIT_DATOS);
  if (esperaOn) p1 |= (1u << PCF8575_PORT1_BIT_ESPERA);
#else
  if (!wifiOn) p1 |= (1u << PCF8575_PORT1_BIT_WF);
  if (!datosOn) p1 |= (1u << PCF8575_PORT1_BIT_DATOS);
  if (!esperaOn) p1 |= (1u << PCF8575_PORT1_BIT_ESPERA);
#endif
#else
#if PCF_LED_ACTIVO_HIGH
  if (wifiOn) p0 |= (1u << 5);
  if (datosOn) p0 |= (1u << 6);
  if (esperaOn) p0 |= (1u << 7);
#else
  if (!wifiOn) p0 |= (1u << 5);
  if (!datosOn) p0 |= (1u << 6);
  if (!esperaOn) p0 |= (1u << 7);
#endif
#endif
}

#endif
