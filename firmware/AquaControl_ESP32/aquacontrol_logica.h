/**
 * AquaControl — lógica de arranque y Firebase (ESP32 38 pines)
 *
 * Arranque:
 *   1. EEPROM con RED + CLAVE WiFi + TANQUE → intenta WiFi
 *   2. Sin EEPROM → portal AP 2 min (cadena RED,CLAVE,TANQUE)
 *   3. Tras 2 min sin datos nuevos → opera con EEPROM si existe
 *   4. Sin EEPROM → "SISTEMA NO CONFIGURADO" y reinicio
 *
 * EEPROM y registro Firebase (RED/clave): solo si la conexión WiFi tiene éxito.
 * Nodos USUARIO y TANQUES: crea/actualiza desde la tarjeta (no desde la app).
 */

#ifndef AQUACONTROL_LOGICA_H
#define AQUACONTROL_LOGICA_H

#include <Arduino.h>

#define AC_PORTAL_WAIT_MS     120000UL
#define AC_WIFI_TIMEOUT_MS    15000UL
#define AC_WIFI_RETRY_MS      30000UL
#define AC_HEARTBEAT_MS       30000UL
#define AC_HISTORICO_MS       600000UL
#define AC_EQUIPOS_MS         5000UL
/** Intervalo entre lecturas DHT21 (temp. ext. + humedad) — mín. 2,5 s entre lecturas reales */
#define AC_DHT21_MS            5000UL
/** Intervalo entre lecturas DS18B20 (temp. agua) — valor actual en Firebase */
#define AC_DS18B20_MS          5000UL
/** Intervalo entre lecturas O₂ (nanoburbujas ON/OFF) */
#define AC_O2_MS               5000UL
/** Intervalo entre lecturas DST / pH / ROP → Firebase raíz del tanque */
#define AC_TDS_PH_MS           5000UL
/** Intervalo entre lecturas ROP (mismo ciclo que TDS/pH en servicioSensores) */
#define AC_ROP_MS              5000UL
/** Histórico para gráficas 24 h (temp. agua, temp. ext., humedad) */
#define AC_HISTORICO_5MIN_MS    300000UL

#define AC_AP_SSID            "AquaControl-Setup"
#define AC_AP_PASS            "aquacontrol"
#define AC_PORTAL_IP          "192.168.4.1"

#define AC_EEPROM_SIZE        512
#define AC_EEPROM_RED_ADDR    0
#define AC_EEPROM_CLAVE_ADDR  32
#define AC_EEPROM_NUM_TANQUE  96
#define AC_EEPROM_VALID_ADDR  97
#define AC_EEPROM_USUARIO_ADDR 98
#define AC_EEPROM_USUARIO_LEN 16
#define AC_EEPROM_RED_LEN     32
#define AC_EEPROM_CLAVE_LEN   64

enum AcEstadoSistema {
  AC_ESTADO_INICIO = 0,
  AC_ESTADO_ESPERA_CONFIG,
  AC_ESTADO_OPERANDO,
  AC_ESTADO_ERROR
};

#endif
