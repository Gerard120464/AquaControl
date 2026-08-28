AquaControl ESP32 — lógica de arranque (38 pines)

ARRANQUE
--------
1. Lee EEPROM: RED, clave WiFi, tanque, USUARIO
2. Si EEPROM válida → intenta conectar WiFi
3. Si no hay EEPROM → portal AP 2 minutos (AquaControl-Setup / 192.168.4.1)
4. Tras 2 min sin datos nuevos → opera con EEPROM si existe
5. Sin EEPROM → "SISTEMA NO CONFIGURADO" y reinicio

WIFI + FIREBASE
---------------
- EEPROM y registro RED/clave en Firebase: SOLO si WiFi conecta OK
- La tarjeta CREA nodos en Firebase (no la app):
    /USUARIO/configurado, conectado
    /USUARIO/TANQUES/T-0N/ ... (si no existe)
- Si el tanque ya existe: actualiza /registro (RED, claveWifi, tanque, MAC)
- USUARIO en secrets.h (USUARIO_FIREBASE)

CONFIGURACIÓN (campo = WiFi local, no USB)
-----------------------------------------
1. Tarjeta en portal: WiFi AquaControl-Setup / aquacontrol → 192.168.4.1
2. App (#/configurar-esp32) → Enviar por WiFi
     GET http://192.168.4.1/aplicar?linea=RED,CLAVE_WIFI,TANQUE
3. O formulario en http://192.168.4.1 (POST /guardar)

Formato:
  RED,CLAVE_WIFI,TANQUE
  Ejemplo: TITO,miWifi123,1

Opcional (5 campos):
  RED,CLAVE_WIFI,USUARIO,CLAVE_APP,TANQUE

Monitor Serie USB solo para laboratorio.

RELOJ
-----
- Sin WiFi: hora local ESP32
- Con WiFi: NTP (pool.ntp.org)

Partition: Huge APP (3MB No OTA) si flash > 100%

SENSORES (GPIO)
---------------
DHT21 GPIO05 — temp. externa + humedad
  sensores_dht21.h → valor actual cada 15 s; histórico cada 5 min
  Firebase: /temperaturaExterna, /humedad
  Histórico: historico/temperaturaExterna, historico/humedad

DS18B20 GPIO04 — temp. agua
  sensores_ds18b20.h → valor actual cada 10 s; histórico cada 5 min
  Firebase: /temperatura
  Histórico: historico/temperatura (288 puntos = 24 h)

Gráficas app: últimas 24 h, un punto cada 5 min (AC_HISTORICO_5MIN_MS).

Librerías Arduino IDE (Gestor):
  - DHT sensor library (Adafruit) + Adafruit Unified Sensor
  - OneWire (Paul Stoffregen)
  - DallasTemperature (Miles Burton)

Cableado: DS18B20 requiere resistencia pull-up 4.7k entre DATA y 3.3V.

LEDS PCF8574 (P5-P7)
--------------------
P5 ON = WiFi del campo conectado
P7 ON = esperando configuración (portal AquaControl-Setup)
P6 ON = enviando datos a Firebase (sensores activos)
Salidas AC P1-P3: OFF con PCF_AC_ACTIVO_LOW=0 en esta placa (MOC activo HIGH).
Si siguen ON, probar PCF_AC_ACTIVO_LOW=1 en pines_aquacontrol.h.
