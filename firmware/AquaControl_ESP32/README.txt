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
Analógicos (ADC):
  O₂          GPIO33   sensores_oxigeno.h
  DST/TDS     GPIO35   sensores_tds.h
  Luminosidad GPIO34   sensores_luminosidad.h
  pH          GPIO32   sensores_ph.h
  ROP         GPIO39   sensores_rop.h

Digitales:
  Flujo YF-402 GPIO36  sensores_flujo.h (pulsos → L/min, 3,3 V)
  Temp. agua  GPIO04   sensores_ds18b20.h (DS18B20 + pull-up 4,7k)
  Temp. ext.  GPIO05   sensores_dht21.h (DHT21)
  Humedad     GPIO05   sensores_dht21.h (mismo DHT21)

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
Salidas P1-P3 OFF en operación: mismo byte que prueba ON/OFF (apagarTodas).
Polaridad AC: PCF_AC_ACTIVO_LOW=0 (activo HIGH, confirmada en tarjeta).

CONTROL PID TEMPERATURA (calentador)
------------------------------------
Archivo: control_pid_temp.h
Cruce por cero: GPIO25 (interrupción FALLING)
TRIAC / opto:   GPIO13 (pulso de puerta, ángulo de disparo)
Sensor:         DS18B20 temperatura agua
Procedimiento:  ControlPidTemp::procedimientoDesdeLoop() en loop()
Setpoint:       Firebase .../setup_temperatura (lo crea/edita la app)
Activar/apagar: nodos Firebase equipos/calentador (encendido/apagado)
Desactivar PID: CONTROL_PID_TEMP_ACTIVO 0 en pines_aquacontrol.h
Frecuencia red: AC_FREQ_HZ 60 (o 50) en control_pid_temp.h

CONTROL DST (recirculador)
--------------------------
Archivo: control_pid_dst.h
Sensor:         ADC TDS/DST GPIO35 (sensores_tds.h)
Salida:         GPIO19 recirculador — ON si DST > setup_DST
Procedimiento:  ControlPidDst::procedimientoDesdeLoop() en loop()
Setpoint:       Firebase .../setup_DST (EEPROM sin WiFi)
Activar/apagar: nodos Firebase equipos/recirculador (encendido/apagado)
Desactivar:     CONTROL_PID_DST_ACTIVO 0 en pines_aquacontrol.h

SETPOINTS EN EEPROM (sin WiFi)
------------------------------
Al arrancar se cargan de flash y se aplican al control:
  setup_temperatura, setup_humedad, setup_oxigeno, setup_DST, setup_PH, setup_ORP
Con WiFi: se leen de Firebase cada ~5 s y se reescriben en EEPROM.
Sin WiFi: opera con el último valor guardado (normaliza el control).

PUBLICACIÓN EN FIREBASE (solo lectura real de puertos)
------------------------------------------------------
La ESP32 solo ESCRIBE en Firebase:
  • Sensores en vivo: oxigeno, tds, ph, orp, luminosidad, flujo, temperatura, temperaturaExterna, humedad
    (solo tras lectura válida del ADC/GPIO en ese ciclo)
  • Histórico: historico/{sensor}/{clave}
  • Estado tarjeta: conectado, ultimoHeartbeat, registro, diagnostico

La ESP32 NO escribe: setup_*, equipos/*, nitritos, valores por defecto ni migraciones.
  - Luminosidad (GPIO34): 0–100 % luz máxima. Sin LDR → luminosidad=0.
  - Flujo YF-402 (GPIO36): pulsos → L/min. Sin agua → flujo=0.
  - ROP (GPIO39): si ORP > setup_ORP → nanoburbujas
    GPIO14 y recirculador GPIO19 ON (además de reglas O₂ y DST).
  - Temperatura DS18B20 (GPIO4), humedad DHT21 (GPIO5): solo lectura fresca válida.
  - nitritos/nitratos/amoniaco: los escribe la app (usuario), no la tarjeta.
Al crear tanque nuevo solo metadatos (numero, nombre, enUso, estado, conectado=0).
setup_* y equipos los crea la app; la tarjeta solo los LEE.
