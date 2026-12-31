/**
 * AquaControl ESP32 — firmware base
 *
 * ═══ CÓMO LLEGA LA CONFIGURACIÓN (campo = WiFi local, no USB) ═══
 *
 *   A) App / navegador → WiFi AquaControl-Setup → http://192.168.4.1
 *        GET  /aplicar?linea=RED,CLAVE,TANQUE   (desde la app)
 *        POST /guardar                         (formulario del portal)
 *   B) Monitor Serie USB (solo laboratorio / depuración)
 *
 * Formato corto (portal / app):
 *   RED,CLAVE_WIFI,TANQUE
 * Formato largo (opcional):
 *   RED,CLAVE_WIFI,USUARIO,CLAVE_APP,TANQUE
 *
 * ═══ QUÉ SE GUARDA EN EEPROM (memoria flash interna) ═══
 *
 *   Dirección 0   → RED WiFi (32 bytes)
 *   Dirección 32  → CLAVE WiFi (64 bytes)
 *   Dirección 96  → número tanque (1 byte)
 *   Dirección 97  → marca 0xA5 = configurado
 *   Dirección 98  → USUARIO (16 bytes)
 *   Dirección 114 → magic setup (0xB0)
 *   Dirección 115 → setup_temperatura (float)
 *   Dirección 119 → setup_humedad (float)
 *   Dirección 123 → setup_oxigeno (float)
 *   Dirección 127 → setup_DST (float)
 *   Dirección 131 → setup_PH (float)
 *   Dirección 135 → setup_ORP (float)
 *   Dirección 139 → volumen del tanque (float, litros)
 *   Dirección 143 → setup_homogenizacion (float, segundos)
 *   Dirección 147 → setup_luminosidad (float, %)
 *   Dirección 151 → setup_transparencia (float, %)
 *   Dirección 155 → alimentación (magic 0xC2, especie, semana, peces,
 *                    setup_gramos_vuelta, setup_vueltas_segundo y la tabla diaria)
 *   Dosis: (alimento diario × peces × % temperatura × luz) ÷ veces al día.
 *   El pulso escribe GPIO23 durante el tiempo calculado.
 *   La alarma es P1 del PCF8574 (bit 1, pin 5).
 *   Sin tabla en Firebase se usa la tabla de fábrica y el pulso no se corta.
 *   prueba_alimentacion = 1 dispara el pulso. Semana, peces, ración,
 *   temperatura y luz salen de lo que la tarjeta ya tiene.
 *   El horario no corta el pulso de prueba.
 *   El cálculo no se escribe en Firebase.
 *   Pines sin cambio. Sin temperatura válida el porcentaje queda en 100 %.
 *
 *   Sin WiFi: la tarjeta recupera estos setup_* de EEPROM y normaliza el control.
 *
 *   La CLAVE_APP no se guarda en EEPROM: se valida una vez contra Firebase
 *   (validarClaveAppHttp) al recibir config nueva desde portal/USB/BT.
 *
 * ═══ FLUJO DESPUÉS DE RECIBIR CONFIG ═══
 *
 *   procesarLineaConfiguracion → parsearConfiguracionTarjeta (RAM)
 *   → completarArranque → WiFi → validar clave app → guardarEnEEPROM
 *   → Firebase → escribir sensores
 *
 * Requiere: secrets.h (ver secrets.h.example)
 * Librerías: Firebase ESP Client, BluetoothSerial, EEPROM, WiFi
 *   DHT sensor library + Adafruit Unified Sensor (DHT21 GPIO05)
 *   OneWire + DallasTemperature (DS18B20 GPIO04)
 *   LDR luminosidad — ADC GPIO39 (voltaje mínimo = 100 %, máximo = 0 %)
 *   TDS Meter V1 — pin A en GPIO35 (0–2,3 V → ppm)
 *   pH — electrodo BNC en GPIO32 (1,7 V reales en el pin = pH 7; el ADC lee 0,05 V de más)
 *
 * Dispositivo = salida, en este orden. Apagado → OFF.
 *   1 Calefactor GPIO13 | 2 Nanoburbujas GPIO14
 *   3 Recirculacion GPIO18 | 4 Recambio GPIO19
 *   5 Alarma P1 (suena si una variable habilitada sale de su banda) | 6 Alimentacion GPIO23
 *   7 Ph Alcalino P2 | 8 Ph Acido P3
 */

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <BluetoothSerial.h>
#include <EEPROM.h>
#include "red_puente.h"

#include <time.h>

#include "secrets.h"
#include "aquacontrol_logica.h"
#include "pines_aquacontrol.h"
#include "salidas_ac.h"
#include "sensores_dht21.h"
#include "sensores_ds18b20.h"
#include "control_pid_temp.h"
#include "control_pid_humedad.h"
#include "control_pid_oxigeno.h"
#include "control_pid_dst.h"
#include "control_pid_rop.h"
#include "control_pid_ph.h"
#include "control_pid_luminosidad.h"
#include "control_alimentacion.h"
#include "eeprom_control.h"
#include "sensores_adc_util.h"
#include "sensores_oxigeno.h"
#include "sensores_tds.h"
#include "sensores_ph.h"
#include "sensores_rop.h"
#include "sensores_luminosidad.h"
#include "sensores_flujo.h"
#include "firebase_escritura.h"

#ifndef ARDUINO_ISR_ATTR
#define ARDUINO_ISR_ATTR IRAM_ATTR
#endif

#ifndef FIRMWARE_AQUACONTROL
#define FIRMWARE_AQUACONTROL "2026-11-07-alimentacion"
#endif

#ifndef BORRAR_EEPROM_AL_INICIAR
#define BORRAR_EEPROM_AL_INICIAR 0
#endif

/** 1 = ciclo prueba salidas (sin WiFi/Firebase). 0 = operación normal. */
#ifndef MODO_PRUEBA_SALIDAS
#define MODO_PRUEBA_SALIDAS 0
#endif

/**
 * Si los LEDs P10/P11/P12 no apagan, revisa PCF_LED_ACTIVO_HIGH en pines_aquacontrol.h.
 * Tarjeta con chip 16 pines: PCF_CHIP_8575=1 (por defecto).
 */

#define PRUEBA_SALIDAS_MS_ON  5000
#define PRUEBA_SALIDAS_MS_OFF 5000

// ==================== CONFIGURACIÓN ====================
#define BT_NOMBRE "ESP32_BT"
#define AP_SSID "AquaControl-Setup"
#define AP_PASS "aquacontrol"
#define PORTAL_URL "http://192.168.4.1"
#define EEPROM_SIZE 512

#define EEPROM_RED_ADDR       0
#define EEPROM_CLAVE_ADDR    32
#define EEPROM_NUM_TANQUE    96   // 1 byte
#define EEPROM_VALID_ADDR    97   // 0xA5 = configurado
#define EEPROM_USUARIO_ADDR  98
#define EEPROM_USUARIO_LEN   16

#define EEPROM_RED_LEN       32
#define EEPROM_CLAVE_LEN     64

#define BT_TIMEOUT_MS     120000
#define WIFI_TIMEOUT_MS    AC_WIFI_TIMEOUT_MS
#define HEARTBEAT_MS         AC_HEARTBEAT_MS
#define HISTORICO_INTERVAL_MS AC_HISTORICO_MS

const char* ntpServer = "pool.ntp.org";
const long gmtOffset_sec = -18000;
const int daylightOffset_sec = 0;

// Pines sensores (definidos en pines_aquacontrol.h)
//   LDR luminosidad ADC GPIO39 | ROP ADC GPIO34 | pH electrodo BNC ADC GPIO32
//   O2 ADC GPIO33 | Flujo GPIO36 | TDS Meter V1 pin A GPIO35
//   DS18B20 GPIO04 | DHT21 GPIO05

// ==================== OBJETOS ====================
SalidasAc salidasAc;
BluetoothSerial SerialBT;
WebServer portalWeb(80);
DNSServer dnsPortal;
FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;

String redWifi;
String claveWifi;
int numeroTanque = 0;
String tanqueId;
String usuarioFirebase = USUARIO_FIREBASE;
String claveAppPendiente = "";
bool requiereValidarClaveApp = false;
String rutaTanqueBase;

bool wifiOk = false;
bool firebaseOk = false;
bool sistemaListo = false;
bool btConfigIniciado = false;
bool portalActivo = false;
bool conexionPendiente = false;
unsigned long ultimoHeartbeat = 0;
unsigned long ultimoHistorico = 0;
unsigned long ultimoDht21 = 0;
unsigned long ultimoDs18b20 = 0;
unsigned long ultimoO2 = 0;
unsigned long ultimoTdsPh = 0;
unsigned long ultimoFlujo = 0;
unsigned long ultimoHistorico5Min = 0;
unsigned long ultimoAvisoConfig = 0;
unsigned long ultimoEquipos = 0;
unsigned long ultimoSalidasBanda = 0;
unsigned long ultimoCalefactor = 0;
unsigned long ultimoWifiRetry = 0;
bool configRecibidaEnSesion = false;
AcEstadoSistema estadoSistema = AC_ESTADO_INICIO;
#define EQUIPOS_INTERVAL_MS 5000
#define CALEFACTOR_INTERVAL_MS 500
unsigned long pausaFirebaseHasta = 0;
bool firebaseBeginHecho = false;
String ultimoDiagnostico = "Iniciando...";
bool datosSensoresActivos = false;
float turbidez = NAN;  // % de GPIO36. 0 % = 1,6 V. 100 % = 0 V.

// ==================== EEPROM ====================
String leerEEPROM(int addr, int maxLen) {
  String valor;
  for (int i = 0; i < maxLen; i++) {
    char c = EEPROM.read(addr + i);
    if (c == 0 || c == 255) break;
    valor += c;
  }
  return valor;
}

void guardarEEPROMString(int addr, const String &dato, int maxLen) {
  for (int i = 0; i < maxLen; i++) {
    char c = (i < (int)dato.length()) ? dato[i] : 0;
    EEPROM.write(addr + i, c);
  }
}

bool eepromValida() {
  return EEPROM.read(EEPROM_VALID_ADDR) == 0xA5;
}

void marcarEepromValida() {
  EEPROM.write(EEPROM_VALID_ADDR, 0xA5);
  EEPROM.commit();
}

void limpiarEEPROM() {
  for (int i = 0; i < EEPROM_SIZE; i++) {
    EEPROM.write(i, 0);
  }
  EEPROM.commit();
  redWifi = "";
  claveWifi = "";
  numeroTanque = 0;
  usuarioFirebase = USUARIO_FIREBASE;
  Serial.println("EEPROM borrada — portal WiFi o Monitor Serie.");
}

void detenerPortalConfiguracion();
void iniciarPortalConfiguracion();
void registrarRutasPortal();
void servicioPortalClientes();
bool completarArranque();
bool procesarLineaConfiguracion(const String &data);
void iniciarSalidasAc();
void actualizarLedsEstado();
void servicioSensores();
void rutinaPruebaLedsSalidas();
void procedimientoModoPrueba();
void aplicarEquiposDesdeFirebase();
void aplicarAlarmaLocal_();
void aplicarNanoYRecircLocal_();
void iniciarTareaNanoRecirc_();
void refrescarConfigAlarma_();
void aplicarCalefactorRapido_();
void asegurarPidAntesDeEspera_();
void cargarSetupTemperaturaFirebase();
void leerSetupTemperaturaDesdeFirebase();
void cargarSetupHumedadFirebase();
void cargarSetupOxigenoFirebase();
void leerSetupOxigenoDesdeFirebase();
void cargarSetupDstFirebase();
void leerSetupDstDesdeFirebase();
void cargarSetupPhFirebase();
void leerSetupPhDesdeFirebase();
void cargarVolumenFirebase();
void leerVolumenDesdeFirebase();
void cargarHomogenizacionFirebase();
void leerHomogenizacionDesdeFirebase();
void cargarSetupRopFirebase();
void leerSetupRopDesdeFirebase();
void cargarSetupLuminosidadFirebase();
void leerSetupLuminosidadDesdeFirebase();
void cargarSetupTransparenciaFirebase();
void leerSetupTransparenciaDesdeFirebase();
void sincronizarAlimentacionDesdeFirebase();
void cargarEquipoHumedificadorFirebase();
void cargarEquipoNanoburbujasFirebase();
void cargarEquipoCalentadorFirebase();
void cargarEquipoRecirculadorFirebase();
void leerSetupHumedadDesdeFirebase();
bool equipoDebeEncender(const String &estadoRaw);
bool leerEquipoFirebase(const char *nombre, bool &encender);
bool leerFloatFirebase(const String &path, float &out);

const char PAGINA_CONFIG[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="es"><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>AquaControl</title>
<style>
body{font-family:system-ui,sans-serif;background:#0b1220;color:#e8eef8;padding:20px;margin:0}
h1{font-size:1.25rem;color:#69b3ff;margin-top:0}
p{color:#9eb0cc;line-height:1.4}
label{display:block;margin:14px 0 6px;color:#b9c7de;font-size:.9rem}
input{width:100%;padding:12px;border-radius:8px;border:1px solid #2a3f5f;background:#111a2b;color:#fff;box-sizing:border-box;font-size:16px}
button{width:100%;margin-top:18px;padding:14px;border:none;border-radius:8px;background:#2563eb;color:#fff;font-size:1rem;font-weight:600}
</style></head><body>
<h1>Configurar tarjeta AquaControl</h1>
<p>USUARIO en <b>secrets.h</b>. Envía RED, clave WiFi y tanque.</p>
<form method="POST" action="/guardar">
<label>RED WiFi 2.4 GHz</label>
<input name="red" required maxlength="31" placeholder="Ej. TITO">
<label>Clave WiFi</label>
<input name="clave_wifi" type="password" required maxlength="63">
<label>Tanque Nº</label>
<input name="tanque" type="number" min="1" max="99" value="1" required>
<button type="submit">Conectar y registrar</button>
</form>
<p>USB: <code>RED,CLAVE,TANQUE</code></p>
</body></html>
)rawliteral";

void enviarCabecerasPortal() {
  portalWeb.sendHeader("Access-Control-Allow-Origin", "*");
  portalWeb.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  portalWeb.sendHeader("Access-Control-Allow-Headers", "Content-Type");
  portalWeb.sendHeader("Cache-Control", "no-cache, no-store, must-revalidate");
  portalWeb.sendHeader("Pragma", "no-cache");
  portalWeb.sendHeader("Expires", "0");
  portalWeb.sendHeader("Connection", "close");
}

void handlePortalOptions() {
  enviarCabecerasPortal();
  portalWeb.send(204);
}

/** App → GET /aplicar?linea=RED,CLAVE,TANQUE  (WiFi local, sin USB) */
void handlePortalAplicar() {
  enviarCabecerasPortal();
  String linea = portalWeb.arg("linea");
  linea.trim();
  if (linea.length() == 0) {
    portalWeb.send(400, "text/plain", "Falta parametro linea");
    return;
  }

  if (!procesarLineaConfiguracion(linea)) {
    portalWeb.send(400, "text/plain", "Datos invalidos");
    return;
  }

  Serial.println(">>> Config recibida desde APP / WiFi local");
  portalWeb.send(200, "text/plain", "OK");
  conexionPendiente = true;
  configRecibidaEnSesion = true;
}

void handlePortalRoot() {
  enviarCabecerasPortal();
  portalWeb.send_P(200, "text/html", PAGINA_CONFIG);
}

void handlePortalCaptive() {
  // iOS Safari falla con 302 (error interno WebKit). Servir el formulario directo.
  handlePortalRoot();
}

void handlePortalAndroid204() {
  portalWeb.send(204, "text/plain", "");
}

void registrarRutasPortal() {
  portalWeb.on("/", HTTP_GET, handlePortalRoot);
  portalWeb.on("/aplicar", HTTP_GET, handlePortalAplicar);
  portalWeb.on("/aplicar", HTTP_OPTIONS, handlePortalOptions);
  portalWeb.on("/guardar", HTTP_POST, handlePortalGuardar);
  portalWeb.on("/guardar", HTTP_OPTIONS, handlePortalOptions);
  portalWeb.on("/hotspot-detect.html", HTTP_GET, handlePortalCaptive);
  portalWeb.on("/library/test/success.html", HTTP_GET, handlePortalCaptive);
  portalWeb.on("/success.txt", HTTP_GET, handlePortalCaptive);
  portalWeb.on("/generate_204", HTTP_GET, handlePortalAndroid204);
  portalWeb.on("/connecttest.txt", HTTP_GET, handlePortalCaptive);
  portalWeb.on("/ncsi.txt", HTTP_GET, handlePortalCaptive);
  portalWeb.on("/fwlink", HTTP_GET, handlePortalCaptive);
  portalWeb.onNotFound([]() {
    handlePortalRoot();
  });
}

void handlePortalGuardar() {
  if (portalWeb.method() != HTTP_POST) {
    portalWeb.send(405, "text/plain", "POST");
    return;
  }

  String red = portalWeb.arg("red");
  String claveWifiForm = portalWeb.arg("clave_wifi");
  String usuarioForm = portalWeb.arg("usuario");
  String claveAppForm = portalWeb.arg("clave_app");
  String numStr = portalWeb.arg("tanque");
  String linea;
  if (usuarioForm.length() > 0 && claveAppForm.length() > 0) {
    linea = red + "," + claveWifiForm + "," + usuarioForm + "," + claveAppForm + "," + numStr;
  } else {
    linea = red + "," + claveWifiForm + "," + numStr;
  }

  if (!procesarLineaConfiguracion(linea)) {
    portalWeb.send(400, "text/html",
      "<html><body style='background:#0b1220;color:#fff;padding:24px'>"
      "<h1>Datos invalidos</h1><p><a href='/'>Volver</a></p></body></html>");
    return;
  }

  Serial.println(">>> Config recibida desde PORTAL WiFi");

  enviarCabecerasPortal();
  portalWeb.send(200, "text/html",
    "<html><body style='background:#0b1220;color:#e8eef8;font-family:system-ui;padding:24px'>"
    "<h1>Recibido</h1><p>Conectando WiFi <b>" + redWifi + "</b> tanque " +
    String(numeroTanque) + "...</p>"
    "<p>EEPROM se guarda solo si WiFi conecta.</p></body></html>");

  conexionPendiente = true;
  configRecibidaEnSesion = true;
}

void iniciarPortalConfiguracion() {
  if (portalActivo) return;

  WiFi.disconnect(true);
  delay(200);
  WiFi.mode(WIFI_AP);
  WiFi.setSleep(false);
  WiFi.softAPConfig(
    IPAddress(192, 168, 4, 1),
    IPAddress(192, 168, 4, 1),
    IPAddress(255, 255, 255, 0));
  bool apOk = WiFi.softAP(AP_SSID, AP_PASS, 6, 0, 4);
  delay(500);

  registrarRutasPortal();
  portalWeb.begin();

  dnsPortal.start(53, "*", WiFi.softAPIP());

  portalActivo = true;
  actualizarLedsEstado();
  Serial.println("=== Portal iPhone (Safari) ===");
  Serial.print("AP activo: ");
  Serial.println(apOk ? "SI" : "NO");
  Serial.print("IP portal: ");
  Serial.println(WiFi.softAPIP());
  Serial.println("1. WiFi del iPhone -> " AP_SSID " / " AP_PASS);
  Serial.println("2. Safari -> " PORTAL_URL " (sin https)");
}

void detenerPortalConfiguracion() {
  if (!portalActivo) return;
  dnsPortal.stop();
  portalWeb.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  portalActivo = false;
}

void servicioPortalClientes() {
  if (!portalActivo) return;
  for (int i = 0; i < 6; i++) {
    dnsPortal.processNextRequest();
    portalWeb.handleClient();
  }
}

void cargarDesdeEEPROM() {
  redWifi = leerEEPROM(EEPROM_RED_ADDR, EEPROM_RED_LEN);
  claveWifi = leerEEPROM(EEPROM_CLAVE_ADDR, EEPROM_CLAVE_LEN);
  numeroTanque = EEPROM.read(EEPROM_NUM_TANQUE);
  if (numeroTanque < 1 || numeroTanque > 99) numeroTanque = 0;
  String usuarioEeprom = leerEEPROM(EEPROM_USUARIO_ADDR, EEPROM_USUARIO_LEN);
  usuarioEeprom.trim();
  usuarioEeprom.toUpperCase();
  if (usuarioEeprom.length() > 0) {
    usuarioFirebase = usuarioEeprom;
  }

  if (eepromValida() && redWifi.length() > 0) {
    Serial.println("--- EEPROM cargada ---");
    Serial.printf("  USUARIO=%s  RED=%s  TANQUE=%d\n",
                  usuarioFirebase.c_str(), redWifi.c_str(), numeroTanque);
    Serial.println("  (clave WiFi guardada, no se muestra por seguridad)");
  }
}

void guardarEnEEPROM() {
  guardarEEPROMString(EEPROM_RED_ADDR, redWifi, EEPROM_RED_LEN);
  guardarEEPROMString(EEPROM_CLAVE_ADDR, claveWifi, EEPROM_CLAVE_LEN);
  guardarEEPROMString(EEPROM_USUARIO_ADDR, usuarioFirebase, EEPROM_USUARIO_LEN);
  EEPROM.write(EEPROM_NUM_TANQUE, (uint8_t)numeroTanque);
  marcarEepromValida();
  Serial.println("--- EEPROM guardada ---");
  Serial.printf("  USUARIO=%s  RED=%s  TANQUE=%d  (addr 0/32/96/98)\n",
                usuarioFirebase.c_str(), redWifi.c_str(), numeroTanque);
}

String idTanqueDesdeNumero(int numero) {
  char buf[8];
  sprintf(buf, "T-%02d", numero);
  return String(buf);
}

void actualizarRutas() {
  tanqueId = idTanqueDesdeNumero(numeroTanque);
  rutaTanqueBase = "/" + usuarioFirebase + "/TANQUES/" + tanqueId;
}

String escaparJson(const String &texto) {
  String salida;
  for (unsigned int i = 0; i < texto.length(); i++) {
    char c = texto[i];
    if (c == '"') salida += "'";
    else if (c == '\\') salida += "/";
    else if (c >= 32) salida += c;
  }
  return salida;
}

String baseUrlFirebase() {
  String base = String(DATABASE_URL);
  if (!base.endsWith("/")) base += "/";
  return base;
}

static int httpAlPuente(const char *metodo, const String &ruta, const String &cuerpoJson,
                        String &cuerpo) {
  HTTPClient http;
  String url = baseUrlFirebase() + ruta;
  http.setTimeout(8000);
  http.setReuse(false);
  http.useHTTP10(true);
  int code = -1;
  if (url.startsWith("https://")) {
    WiFiClientSecure client;
    client.setInsecure();
    client.setTimeout(8000);
    http.begin(client, url);
    http.addHeader("Connection", "close");
    if (strcmp(metodo, "GET") == 0) code = http.GET();
    else {
      http.addHeader("Content-Type", "application/json");
      code = http.sendRequest(metodo, (uint8_t *)cuerpoJson.c_str(), cuerpoJson.length());
    }
    cuerpo = http.getString();
    http.end();
    client.stop();
  } else {
    WiFiClient client;
    client.setTimeout(8000);
    http.begin(client, url);
    http.addHeader("Connection", "close");
    if (strcmp(metodo, "GET") == 0) code = http.GET();
    else {
      http.addHeader("Content-Type", "application/json");
      code = http.sendRequest(metodo, (uint8_t *)cuerpoJson.c_str(), cuerpoJson.length());
    }
    cuerpo = http.getString();
    http.end();
    client.stop();
  }
  delay(30);
  return code;
}

int httpFirebaseGet(const String &ruta, String &cuerpo) {
  return httpAlPuente("GET", ruta, "", cuerpo);
}

int httpFirebasePut(const String &ruta, const String &cuerpoJson) {
  String ignorar;
  return httpAlPuente("PUT", ruta, cuerpoJson, ignorar);
}

/** Fusiona campos. A diferencia de PUT, no borra clave, tanques ni setpoints. */
int httpFirebasePatch(const String &ruta, const String &cuerpoJson) {
  String ignorar;
  return httpAlPuente("PATCH", ruta, cuerpoJson, ignorar);
}

/** Escribe diagnostico en Firebase sin Auth (reglas abiertas). La app lo lee en campo. */
bool publicarDiagnostico(const String &estado, const String &mensaje) {
  ultimoDiagnostico = mensaje;
  if (WiFi.status() != WL_CONNECTED) return false;

  String msg = escaparJson(mensaje);
  if (msg.length() > 180) msg = msg.substring(0, 180);
  String estadoEsc = escaparJson(estado);

  bool ok = false;

  {
    String body =
      "{\"estado\":\"" + estadoEsc +
      "\",\"mensaje\":\"" + msg +
      "\",\"tanque\":\"" + tanqueId +
      "\",\"actualizado\":" + String(millis()) + "}";

    int code = httpFirebasePut(usuarioFirebase + "/diagnostico.json", body);
    ok = code >= 200 && code < 300;
  }

  if (numeroTanque > 0) {
    String body =
      "{\"estado\":\"" + estadoEsc +
      "\",\"mensaje\":\"" + msg +
      "\",\"actualizado\":" + String(millis()) + "}";

    httpFirebasePut(usuarioFirebase + "/TANQUES/" + tanqueId + "/diagnostico.json", body);
  }

  Serial.println("[Diag app] " + estado + " -> " + mensaje);
  return ok;
}

// ==================== CONFIGURACION TARJETA ====================
bool parsearLineaCortaRedClaveTanque(const String &data) {
  int c1 = data.indexOf(',');
  if (c1 < 0) return false;
  int c2 = data.indexOf(',', c1 + 1);
  if (c2 < 0) return false;

  redWifi = data.substring(0, c1);
  claveWifi = data.substring(c1 + 1, c2);
  String numStr = data.substring(c2 + 1);
  redWifi.trim();
  claveWifi.trim();
  numStr.trim();

  numeroTanque = numStr.toInt();
  if (redWifi.length() == 0 || claveWifi.length() == 0) return false;
  if (numeroTanque < 1 || numeroTanque > 99) return false;

  usuarioFirebase = String(USUARIO_FIREBASE);
  usuarioFirebase.trim();
  usuarioFirebase.toUpperCase();
  requiereValidarClaveApp = false;
  claveAppPendiente = "";
  actualizarRutas();
  return true;
}

int contarComas(const String &s) {
  int n = 0;
  for (unsigned int i = 0; i < s.length(); i++) {
    if (s[i] == ',') n++;
  }
  return n;
}

bool parsearConfiguracionTarjeta(const String &data) {
  String linea = data;
  linea.trim();
  if (linea.length() == 0) return false;

  int comas = contarComas(linea);
  if (comas == 2) {
  return parsearLineaCortaRedClaveTanque(linea);
  }
  if (comas != 4) return false;

  int idx[5];
  int found = 0;
  for (int i = 0; i < (int)linea.length() && found < 4; i++) {
    if (linea[i] == ',') idx[found++] = i;
  }
  if (found != 4) return false;

  idx[4] = linea.length();
  redWifi = linea.substring(0, idx[0]);
  claveWifi = linea.substring(idx[0] + 1, idx[1]);
  String usuario = linea.substring(idx[1] + 1, idx[2]);
  String claveApp = linea.substring(idx[2] + 1, idx[3]);
  String numStr = linea.substring(idx[3] + 1, idx[4]);

  redWifi.trim();
  claveWifi.trim();
  usuario.trim();
  usuario.toUpperCase();
  claveApp.trim();
  numStr.trim();

  numeroTanque = numStr.toInt();
  if (redWifi.length() == 0 || claveWifi.length() == 0) return false;
  if (usuario.length() == 0 || claveApp.length() == 0) return false;
  if (numeroTanque < 1 || numeroTanque > 99) return false;

  usuarioFirebase = usuario;
  claveAppPendiente = claveApp;
  requiereValidarClaveApp = true;
  actualizarRutas();
  return true;
}

bool validarClaveAppHttp(const String &usuario, const String &claveApp) {
  if (WiFi.status() != WL_CONNECTED) return false;

  /* Solo el campo clave. El .json completo trae histórico y puede tumbar la ESP32. */
  const char *rutas[] = {"/clave.json", "/Clave.json"};
  String claveFb = "";

  for (int i = 0; i < 2; i++) {
    String body;
    String ruta = usuario + rutas[i];
    int code = httpFirebaseGet(ruta, body);

    Serial.printf("GET /%s -> HTTP %d\n", ruta.c_str(), code);

    if (code == 401 || code == 403) {
      Serial.println("El servidor bloquea lectura del usuario");
      return false;
    }

    if (code != 200) continue;
    if (body == "null" || body.length() == 0) continue;

    claveFb = body;
    claveFb.trim();
    if (claveFb.startsWith("\"")) {
      claveFb.remove(0, 1);
      if (claveFb.endsWith("\"")) claveFb.remove(claveFb.length() - 1, 1);
    }

    claveFb.trim();
    if (claveFb.length() == 0) continue;

    Serial.print("Clave en el servidor: [");
    Serial.print(claveFb);
    Serial.println("]");

    if (claveFb == claveApp) {
      Serial.print("USUARIO CONECTADO: ");
      Serial.println(usuario);
      return true;
    }

    Serial.println("Clave app NO coincide");
    return false;
  }

  Serial.println("USUARIO no encontrado en el servidor");
  return false;
}

bool procesarLineaConfiguracion(const String &data) {
  String linea = data;
  linea.trim();
  if (linea.length() == 0) return false;

  Serial.println(">>> Recibiendo linea de config (portal / USB / BT)...");

  if (!parsearConfiguracionTarjeta(linea)) {
    Serial.println("ERROR formato. Opciones:");
    Serial.println("  RED,CLAVE_WIFI,TANQUE");
    Serial.println("  RED,CLAVE_WIFI,USUARIO,CLAVE_APP,TANQUE");
    Serial.println("  Ejemplo: TITO,wifiPass,1");
    return false;
  }

  Serial.printf(">>> OK en RAM -> USUARIO=%s RED=%s TANQUE=%d (%s)\n",
                usuarioFirebase.c_str(), redWifi.c_str(), numeroTanque, tanqueId.c_str());
  Serial.println(">>> Siguiente: conectar WiFi → EEPROM solo si WiFi OK → nodos del servidor");
  configRecibidaEnSesion = true;
  return true;
}

String leerLineaConfig(Stream &stream) {
  String linea = stream.readStringUntil('\n');
  linea.replace("\r", "");
  linea.trim();
  return linea;
}

void asegurarBluetoothConfig() {
  if (btConfigIniciado) return;
  if (SerialBT.begin(BT_NOMBRE)) {
    btConfigIniciado = true;
    Serial.println("Bluetooth ESP32_BT activo.");
  } else {
    Serial.println("Bluetooth no disponible — usa Monitor Serie USB.");
  }
}

bool revisarEntradaConfiguracion() {
  if (Serial.available()) {
    String data = leerLineaConfig(Serial);
    if (procesarLineaConfiguracion(data)) {
      Serial.println(">>> Origen: Monitor Serie USB");
      conexionPendiente = true;
      return true;
    }
  }

  if (SerialBT.available()) {
    String data = leerLineaConfig(SerialBT);
    if (procesarLineaConfiguracion(data)) {
      Serial.println(">>> Origen: Bluetooth ESP32_BT");
      SerialBT.println("OK");
      conexionPendiente = true;
      return true;
    }
  }

  return false;
}

void servicioModoConfiguracion() {
  iniciarPortalConfiguracion();
  // Sin Bluetooth en modo portal: libera RAM y evita fallos WebKit en iPhone.
  servicioPortalClientes();

  if (conexionPendiente) {
    conexionPendiente = false;
    if (!completarArranque()) {
      Serial.println("Conexion fallida — portal activo de nuevo.");
      if (!portalActivo) iniciarPortalConfiguracion();
      ultimoAvisoConfig = 0;
    }
    return;
  }

  if (millis() - ultimoAvisoConfig > 15000) {
    ultimoAvisoConfig = millis();
    Serial.printf(">>> Portal activo. Clientes WiFi: %d\n", WiFi.softAPgetStationNum());
    Serial.println(">>> iPhone: WiFi " AP_SSID " -> Safari " PORTAL_URL);
    Serial.println(">>> Si no abre: desactiva datos moviles y WiFi privado");
  }

  revisarEntradaConfiguracion();
  actualizarLedsEstado();
}

bool tieneConfiguracionTanque() {
  return redWifi.length() > 0 && claveWifi.length() > 0 && numeroTanque >= 1;
}

void inicializarRelojLocal() {
  struct tm timeinfo = {};
  timeinfo.tm_year = 126;
  timeinfo.tm_mon = 0;
  timeinfo.tm_mday = 1;
  timeinfo.tm_hour = 12;
  timeinfo.tm_min = 0;
  timeinfo.tm_sec = 0;
  mktime(&timeinfo);
  Serial.println("Reloj: hora local ESP32 (NTP al conectar WiFi)");
}

void sistemaNoConfigurado() {
  estadoSistema = AC_ESTADO_ERROR;
  Serial.println();
  Serial.println(">>> SISTEMA NO CONFIGURADO");
  Serial.println(">>> Envía RED,CLAVE_WIFI,TANQUE por portal o Monitor Serie");
  Serial.println(">>> Reiniciando...");
  delay(4000);
  ESP.restart();
}

bool nodoUsuarioExiste() {
  String body;
  /* shallow no descarga tanques ni histórico. Si la lectura falla, se asume
     que el usuario existe: un PUT de este nodo borraría clave y setpoints. */
  int code = httpFirebaseGet(usuarioFirebase + ".json?shallow=true", body);
  if (code != 200) {
    Serial.printf("Lectura de /%s falló (HTTP %d). No se reescribe el usuario.\n",
                  usuarioFirebase.c_str(), code);
    return true;
  }
  body.trim();
  return body.length() > 0 && body != "null";
}

void crearPlantillaTanqueFirebase() {
  Serial.println("Creando nodo tanque en el servidor: " + rutaTanqueBase);
  escribirFirebaseInterno(rutaTanqueBase + "/numero", String(numeroTanque));
  escribirFirebaseInterno(rutaTanqueBase + "/nombre", tanqueId);
  escribirFirebaseInterno(rutaTanqueBase + "/enUso", "1");
  escribirFirebaseInterno(rutaTanqueBase + "/estado", "normal");
  escribirFirebaseInterno(rutaTanqueBase + "/conectado", "0");
  /* setup_*, equipos y sensores: los crea/edita la app o los publica
     la ESP32 solo tras lectura válida del ADC/GPIO — no valores de plantilla. */
}

void actualizarRegistroTarjeta() {
  String regBase = rutaTanqueBase + "/registro";
  escribirFirebaseInterno(regBase + "/red", redWifi);
  escribirFirebaseInterno(regBase + "/claveWifi", claveWifi);
  escribirFirebaseInterno(regBase + "/tanque", tanqueId);
  escribirFirebaseInterno(regBase + "/numero", String(numeroTanque));
  escribirFirebaseInterno(regBase + "/mac", macTarjeta());
  escribirFirebaseInterno(regBase + "/actualizado", timestampHeartbeat());
  Serial.println("Registro tarjeta actualizado (RED/clave/tanque)");
}

bool crearOActualizarNodosFirebase() {
  if (!nodoUsuarioExiste()) {
    Serial.println("Creando nodo USUARIO en el servidor: " + usuarioFirebase);
    /* PATCH crea el usuario si falta y no borra clave, TANQUES ni setpoints. */
    int code = httpFirebasePatch(
        usuarioFirebase + ".json",
        "{\"configurado\":\"1\",\"conectado\":\"0\"}");
    Serial.printf("PATCH /%s -> HTTP %d\n", usuarioFirebase.c_str(), code);
  } else {
    Serial.println("Nodo USUARIO ya existe — no se reemplaza");
  }

  if (!nodoTanqueExiste()) {
    crearPlantillaTanqueFirebase();
  } else {
    Serial.println("Tanque " + tanqueId + " ya existe — actualizando registro");
  }

  // En arranque: solo LEER setup/equipos (nunca escribir — eso es la app)
  cargarSetupTemperaturaFirebase();
  cargarSetupHumedadFirebase();
  cargarSetupOxigenoFirebase();
  cargarSetupDstFirebase();
  cargarSetupPhFirebase();
  cargarSetupRopFirebase();
  cargarVolumenFirebase();
  cargarHomogenizacionFirebase();
  cargarSetupLuminosidadFirebase();
  cargarSetupTransparenciaFirebase();
#if CONTROL_ALIMENTACION_ACTIVO
  sincronizarAlimentacionDesdeFirebase();
#endif
  cargarEquipoCalentadorFirebase();
  cargarEquipoHumedificadorFirebase();
  cargarEquipoNanoburbujasFirebase();
  cargarEquipoRecirculadorFirebase();

  actualizarRegistroTarjeta();
  escribirFirebaseInterno(rutaTanqueBase + "/conectado", "1");
  escribirFirebaseInterno(rutaTanqueBase + "/ultimoHeartbeat", timestampHeartbeat());
  escribirFirebaseInterno("/" + usuarioFirebase + "/conectado", "1");
  escribirFirebaseInterno("/" + usuarioFirebase + "/ultimoHeartbeat", timestampHeartbeat());
  escribirFirebaseInterno("/" + usuarioFirebase + "/configurado", "1");
  return true;
}

bool finalizarConexionWifi(bool configNueva) {
  if (!tieneConfiguracionTanque()) return false;

  actualizarRutas();

  if (!wifiOk) {
    Serial.println("Sin WiFi — no se guarda EEPROM ni el servidor");
    return false;
  }

  publicarDiagnostico(
      "wifi_ok",
      "WiFi OK " + WiFi.localIP().toString() + " — sincronizando servidor...");

  if (requiereValidarClaveApp) {
    if (!validarClaveAppHttp(usuarioFirebase, claveAppPendiente)) {
      publicarDiagnostico("error_usuario", "Clave app incorrecta");
      requiereValidarClaveApp = false;
      claveAppPendiente = "";
      return false;
    }
    requiereValidarClaveApp = false;
    claveAppPendiente = "";
  }

  if (!iniciarFirebase()) {
    publicarDiagnostico("error_auth", "El servidor no respondió — revisa secrets.h");
    return false;
  }

  if (!crearOActualizarNodosFirebase()) {
    publicarDiagnostico("error_tanque", "No se pudieron crear/actualizar nodos");
    return false;
  }

  guardarEnEEPROM();
  if (configNueva) {
    Serial.println("EEPROM guardada tras conexión WiFi exitosa");
  }

  publicarDiagnostico("online", "Tarjeta en línea — nodos del servidor listos");
  publicarHistorico();
  publicarHeartbeat();
  ultimoHeartbeat = millis();
  ultimoHistorico = millis();
  ultimoEquipos = 0;

  if (btConfigIniciado) {
    SerialBT.end();
    btConfigIniciado = false;
  }

  detenerPortalConfiguracion();
  if (!salidasAc.pcfOk()) {
    iniciarSalidasAc();
  }
  firebaseOk = true;
  datosSensoresActivos = true;
  ultimoDht21 = millis() - AC_DHT21_MS;
  ultimoDs18b20 = millis() - AC_DS18B20_MS;
  ultimoO2 = millis() - AC_O2_MS;
  ultimoTdsPh = millis() - AC_TDS_PH_MS;
  servicioSensores();
  actualizarLedsEstado();
  return true;
}

bool esperarConfiguracionPortal(unsigned long tiempoMs) {
  estadoSistema = AC_ESTADO_ESPERA_CONFIG;
  Serial.printf("Portal %s — espera %lu s (RED,CLAVE,TANQUE)\n",
                AC_PORTAL_IP, tiempoMs / 1000UL);

  unsigned long inicio = millis();
  configRecibidaEnSesion = false;
  conexionPendiente = false;
  iniciarPortalConfiguracion();

  while (millis() - inicio < tiempoMs) {
    servicioPortalClientes();
    actualizarLedsEstado();

    if (Serial.available()) {
      String data = leerLineaConfig(Serial);
      if (procesarLineaConfiguracion(data)) {
        Serial.println(">>> Origen: Monitor Serie USB");
        break;
      }
    }

    if (configRecibidaEnSesion || conexionPendiente) break;
    delay(20);
  }

  detenerPortalConfiguracion();
  return configRecibidaEnSesion || conexionPendiente || tieneConfiguracionTanque();
}

bool completarArranque() {
  if (!tieneConfiguracionTanque()) return false;
  wifiOk = (WiFi.status() == WL_CONNECTED);
  if (!wifiOk) wifiOk = conectarWiFi();
  if (!wifiOk) return false;
  bool ok = finalizarConexionWifi(configRecibidaEnSesion);
  if (ok) sistemaListo = true;
  return ok;
}

// ==================== WiFi / Firebase ====================
bool conectarWiFi() {
  if (redWifi.length() == 0 || claveWifi.length() == 0) {
    Serial.println("RED o CLAVE vacíos");
    return false;
  }

  detenerPortalConfiguracion();

  if (WiFi.status() == WL_CONNECTED && WiFi.SSID() == redWifi) {
    WiFi.setSleep(false);
    Serial.print("WiFi ya conectado. IP: ");
    Serial.println(WiFi.localIP());
    return true;
  }

  Serial.println("Conectando WiFi: " + redWifi);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.disconnect(true);
  delay(300);
  WiFi.begin(redWifi.c_str(), claveWifi.c_str());

  unsigned long inicio = millis();
  while (millis() - inicio < WIFI_TIMEOUT_MS) {
    if (WiFi.status() == WL_CONNECTED) {
      WiFi.setSleep(false);
      Serial.print("WiFi OK. IP: ");
      Serial.println(WiFi.localIP());
      configurarNTP();
      return true;
    }
    delay(200);
  }

  Serial.println("WiFi falló — no se guarda EEPROM");
  return false;
}

void configurarNTP() {
  configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);
  struct tm timeinfo;
  if (getLocalTime(&timeinfo, 10000)) {
    Serial.println("Hora NTP sincronizada");
  } else {
    Serial.println("NTP no disponible — histórico usará hora aproximada");
  }
}

String claveIntervalo10Min() {
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo)) {
    unsigned long bloque = (millis() / HISTORICO_INTERVAL_MS) % 1000000UL;
    char buf[16];
    sprintf(buf, "000000%06lu", bloque);
    return String(buf);
  }

  int minuto = (timeinfo.tm_min / 10) * 10;
  char buf[13];
  strftime(buf, sizeof(buf), "%Y%m%d%H", &timeinfo);
  char clave[13];
  sprintf(clave, "%s%02d", buf, minuto);
  return String(clave);
}

String claveIntervalo5Min() {
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo)) {
    unsigned long bloque = (millis() / AC_HISTORICO_5MIN_MS) % 1000000UL;
    char buf[16];
    sprintf(buf, "000000%06lu", bloque);
    return String(buf);
  }

  int minuto = (timeinfo.tm_min / 5) * 5;
  char buf[13];
  strftime(buf, sizeof(buf), "%Y%m%d%H", &timeinfo);
  char clave[13];
  sprintf(clave, "%s%02d", buf, minuto);
  return String(clave);
}

void guardarHistoricoSensor5Min(const String &sensor, float valor) {
  String clave = claveIntervalo5Min();
  String path = rutaTanqueBase + "/historico/" + sensor + "/" + clave;
  escribirHistoricoFirebaseFloat(path, valor);
}

void guardarHistoricoSensor(const String &sensor, float valor) {
  String clave = claveIntervalo10Min();
  String path = rutaTanqueBase + "/historico/" + sensor + "/" + clave;
  escribirHistoricoFirebaseFloat(path, valor);
}

bool iniciarFirebase() {
  if (millis() < pausaFirebaseHasta) return false;
  if (WiFi.status() != WL_CONNECTED) return false;

  String body;
  int code = httpFirebaseGet("salud", body);
  if (code == 200 && body.indexOf("\"ok\":true") >= 0) {
    Firebase.marcarListo(true);
    firebaseOk = true;
    firebaseBeginHecho = true;
    Serial.println("Servidor conectado");
    Serial.println(String("Servidor: ") + DATABASE_URL);
    Serial.println("Usuario app: " + usuarioFirebase);
    Serial.println("Ruta tanque: " + rutaTanqueBase);
    publicarDiagnostico("servidor_ok", "Servidor conectado. Vinculando tanque " + tanqueId + "...");
    return true;
  }

  Firebase.marcarListo(false);
  firebaseOk = false;
  Serial.printf("Servidor no respondio (HTTP %d). Revisa %s\n", code, DATABASE_URL);
  pausaFirebaseHasta = millis() + 15000UL;
  return false;
}

bool escribirFirebaseInterno(const String &path, const String &valor) {
  if (!Firebase.ready()) return false;
  return Firebase.RTDB.setString(&fbdo, path.c_str(), valor.c_str());
}

bool escribirFirebaseFloatInterno(const String &path, float valor) {
  if (!Firebase.ready()) return false;
  return Firebase.RTDB.setFloat(&fbdo, path.c_str(), valor);
}

/** Lee un float desde Firebase (float/double/int/string). */
bool leerFloatFirebase(const String &path, float &out) {
  out = NAN;
  if (!Firebase.ready()) return false;
  if (!Firebase.RTDB.get(&fbdo, path.c_str())) return false;
  if (fbdo.dataType() == "null" || fbdo.dataType().length() == 0) return false;

  if (fbdo.dataType() == "float" || fbdo.dataType() == "double") {
    out = fbdo.floatData();
  } else if (fbdo.dataType() == "int") {
    out = (float)fbdo.intData();
  } else if (fbdo.dataType() == "string") {
    out = fbdo.stringData().toFloat();
  } else {
    return false;
  }
  return isfinite(out);
}

bool leerTextoFirebase(const String &path, String &out) {
  out = "";
  if (!Firebase.ready()) return false;
  if (!Firebase.RTDB.getString(&fbdo, path.c_str())) return false;
  if (fbdo.dataType() == "null" || fbdo.dataType().length() == 0) return false;
  out = fbdo.stringData();
  out.trim();
  return out.length() > 0;
}

/**
 * true  → el nodo existe (out válido o no según rango del caller)
 * false → el nodo NO existe (null) → se puede crear
 * Si el GET falla (red), no crea ni sobrescribe: usa EEPROM.
 */
bool nodoSetupAusente_(const String &path) {
  if (!Firebase.ready()) return false;
  if (!Firebase.RTDB.get(&fbdo, path.c_str())) return false;  // error → no tocar
  return fbdo.dataType() == "null" || fbdo.dataType().length() == 0;
}

/** Lee setup_temperatura desde Firebase (solo lectura — no crea ni migra). */
void cargarSetupTemperaturaFirebase() {
  if (!Firebase.ready() || rutaTanqueBase.length() == 0) return;
  float sp = NAN;
  if (leerFloatFirebase(rutaTanqueBase + "/setup_temperatura", sp) &&
      sp >= 5.0f && sp <= 45.0f) {
    EepromControl::aplicarSetpointTemperatura(sp);
    Serial.printf("setup_temperatura = %.1f°C\n", sp);
    return;
  }
  Serial.println("setup_temperatura: no en el servidor — EEPROM local");
}

/** Lee setpoint PID desde Firebase (app / usuario). */
void leerSetupTemperaturaDesdeFirebase() {
  if (!Firebase.ready() || rutaTanqueBase.length() == 0) return;
  float sp = NAN;
  if (!leerFloatFirebase(rutaTanqueBase + "/setup_temperatura", sp)) return;
  if (sp < 5.0f || sp > 45.0f) return;

#if CONTROL_PID_TEMP_ACTIVO
  if (fabsf(sp - ControlPidTemp::setpoint()) > 0.05f) {
    EepromControl::aplicarSetpointTemperatura(sp);
    Serial.printf("[PID] setup_temperatura → %.1f°C\n", sp);
  }
#endif
}

/** Lee setup_humedad desde Firebase (solo lectura). */
void cargarSetupHumedadFirebase() {
  if (!Firebase.ready() || rutaTanqueBase.length() == 0) return;
  float sp = NAN;
  if (leerFloatFirebase(rutaTanqueBase + "/setup_humedad", sp) &&
      sp >= 10.0f && sp <= 99.0f) {
    EepromControl::aplicarSetpointHumedad(sp);
    Serial.printf("setup_humedad = %.0f%%\n", sp);
    return;
  }
  Serial.println("setup_humedad: no en el servidor — EEPROM local");
}

/** Lee setpoint PID humedad desde Firebase (app / usuario). */
void leerSetupHumedadDesdeFirebase() {
  if (!Firebase.ready() || rutaTanqueBase.length() == 0) return;
  float sp = NAN;
  if (!leerFloatFirebase(rutaTanqueBase + "/setup_humedad", sp)) return;
  if (sp < 10.0f || sp > 99.0f) return;

#if CONTROL_PID_HUMEDAD_ACTIVO
  if (fabsf(sp - ControlPidHum::setpoint()) > 0.5f) {
    EepromControl::aplicarSetpointHumedad(sp);
    Serial.printf("[Hum ON/OFF] setup_humedad → %.0f%%\n", sp);
  }
#endif
}

/** Lee setup_oxigeno desde Firebase (solo lectura). */
void cargarSetupOxigenoFirebase() {
  if (!Firebase.ready() || rutaTanqueBase.length() == 0) return;
  float sp = NAN;
  if (leerFloatFirebase(rutaTanqueBase + "/setup_oxigeno", sp) &&
      sp >= 3.0f && sp <= 15.0f) {
    EepromControl::aplicarSetpointOxigeno(sp);
    Serial.printf("setup_oxigeno = %.1f mg/L\n", sp);
    return;
  }
  Serial.println("setup_oxigeno: no en el servidor — EEPROM local");
}

/** Lee setpoint PID oxígeno desde Firebase (app / usuario). */
void leerSetupOxigenoDesdeFirebase() {
  if (!Firebase.ready() || rutaTanqueBase.length() == 0) return;
  float sp = NAN;
  if (!leerFloatFirebase(rutaTanqueBase + "/setup_oxigeno", sp)) return;
  if (sp < 3.0f || sp > 15.0f) return;

#if CONTROL_PID_OXIGENO_ACTIVO
  if (fabsf(sp - ControlPidO2::setpoint()) > 0.05f) {
    EepromControl::aplicarSetpointOxigeno(sp);
    Serial.printf("[O2 ON/OFF] setup_oxigeno → %.1f mg/L\n", sp);
  }
#endif
}

/** Lee setup_DST desde Firebase (solo lectura; acepta setup_tds legado). */
void cargarSetupDstFirebase() {
  if (!Firebase.ready() || rutaTanqueBase.length() == 0) return;
  float sp = NAN;
  if (leerFloatFirebase(rutaTanqueBase + "/setup_DST", sp) &&
      sp >= 0.0f && sp <= 2000.0f) {
    EepromControl::aplicarSetpointDst(sp);
    Serial.printf("setup_DST = %.0f ppm\n", sp);
    return;
  }
  if (leerFloatFirebase(rutaTanqueBase + "/setup_tds", sp) &&
      sp >= 0.0f && sp <= 2000.0f) {
    EepromControl::aplicarSetpointDst(sp);
    Serial.printf("setup_DST (desde setup_tds legado) = %.0f ppm\n", sp);
    return;
  }
  Serial.println("setup_DST: no en el servidor — EEPROM local");
}

void leerSetupDstDesdeFirebase() {
  if (!Firebase.ready() || rutaTanqueBase.length() == 0) return;
  float sp = NAN;
  if (!leerFloatFirebase(rutaTanqueBase + "/setup_DST", sp)) {
    if (!leerFloatFirebase(rutaTanqueBase + "/setup_tds", sp)) return;
  }
  if (sp < 0.0f || sp > 2000.0f) return;
  if (fabsf(sp - EepromControl::dstObjetivo()) > 0.5f) {
    EepromControl::aplicarSetpointDst(sp);
    Serial.printf("[DST] setup_DST → %.0f ppm (EEPROM)\n", sp);
  }
}

/** Lee setup_PH desde Firebase (solo lectura; acepta setup_ph legado). */
void cargarSetupPhFirebase() {
  if (!Firebase.ready() || rutaTanqueBase.length() == 0) return;
  float sp = NAN;
  if (leerFloatFirebase(rutaTanqueBase + "/setup_PH", sp) &&
      sp >= 5.0f && sp <= 9.0f) {
    EepromControl::aplicarSetpointPh(sp);
    Serial.printf("setup_PH = %.1f\n", sp);
    return;
  }
  if (leerFloatFirebase(rutaTanqueBase + "/setup_ph", sp) &&
      sp >= 5.0f && sp <= 9.0f) {
    EepromControl::aplicarSetpointPh(sp);
    Serial.printf("setup_PH (desde setup_ph legado) = %.1f\n", sp);
    return;
  }
  Serial.println("setup_PH: no en el servidor — EEPROM local");
}

void leerSetupPhDesdeFirebase() {
  if (!Firebase.ready() || rutaTanqueBase.length() == 0) return;
  float sp = NAN;
  if (!leerFloatFirebase(rutaTanqueBase + "/setup_PH", sp)) {
    if (!leerFloatFirebase(rutaTanqueBase + "/setup_ph", sp)) return;
  }
  if (sp < 5.0f || sp > 9.0f) return;
  if (fabsf(sp - EepromControl::phObjetivo()) > 0.05f) {
    EepromControl::aplicarSetpointPh(sp);
    Serial.printf("[pH] setup_PH → %.1f (EEPROM)\n", sp);
  }
}

/** Lee setup_ORP desde Firebase (solo lectura; acepta setup_ROP legado). */
void cargarSetupRopFirebase() {
  if (!Firebase.ready() || rutaTanqueBase.length() == 0) return;
  float sp = NAN;
  if (leerFloatFirebase(rutaTanqueBase + "/setup_ORP", sp) &&
      sp >= 0.0f && sp <= 2000.0f) {
    EepromControl::aplicarSetpointRop(sp);
    Serial.printf("setup_ORP = %.0f mV\n", sp);
    return;
  }
  if (leerFloatFirebase(rutaTanqueBase + "/setup_ROP", sp) &&
      sp >= 0.0f && sp <= 2000.0f) {
    EepromControl::aplicarSetpointRop(sp);
    Serial.printf("setup_ORP (desde setup_ROP legado) = %.0f mV\n", sp);
    return;
  }
  Serial.println("setup_ORP: no en el servidor — EEPROM local");
}

void cargarVolumenFirebase() {
  if (!Firebase.ready() || rutaTanqueBase.length() == 0) return;
  float litros = NAN;
  if (leerFloatFirebase(rutaTanqueBase + "/volumen", litros) &&
      litros >= 1.0f && litros <= 100000.0f) {
    EepromControl::aplicarVolumen(litros);
    Serial.printf("volumen = %.0f L\n", litros);
    return;
  }
  Serial.println("volumen: no en el servidor — EEPROM local");
}

void leerVolumenDesdeFirebase() {
  if (!Firebase.ready() || rutaTanqueBase.length() == 0) return;
  float litros = NAN;
  if (!leerFloatFirebase(rutaTanqueBase + "/volumen", litros)) return;
  if (litros < 1.0f || litros > 100000.0f) return;
  if (fabsf(litros - EepromControl::volumenObjetivo()) > 0.5f) {
    EepromControl::aplicarVolumen(litros);
    Serial.printf("[pH] volumen → %.0f L (EEPROM)\n", litros);
  }
}

void cargarHomogenizacionFirebase() {
  if (!Firebase.ready() || rutaTanqueBase.length() == 0) return;
  float segundos = NAN;
  if (leerFloatFirebase(rutaTanqueBase + "/setup_homogenizacion", segundos) &&
      segundos >= 30.0f && segundos <= 7200.0f) {
    EepromControl::aplicarHomogenizacion(segundos);
    Serial.printf("setup_homogenizacion = %.0f s\n", segundos);
    return;
  }
  Serial.println("setup_homogenizacion: no en el servidor — EEPROM local");
}

void leerHomogenizacionDesdeFirebase() {
  if (!Firebase.ready() || rutaTanqueBase.length() == 0) return;
  float segundos = NAN;
  if (!leerFloatFirebase(rutaTanqueBase + "/setup_homogenizacion", segundos)) return;
  if (segundos < 30.0f || segundos > 7200.0f) return;
  if (fabsf(segundos - EepromControl::homogenizacionObjetivo()) > 0.5f) {
    EepromControl::aplicarHomogenizacion(segundos);
    Serial.printf("[pH] setup_homogenizacion → %.0f s (EEPROM)\n", segundos);
  }
}

void cargarSetupLuminosidadFirebase() {
  if (!Firebase.ready() || rutaTanqueBase.length() == 0) return;
  float sp = NAN;
  if (leerFloatFirebase(rutaTanqueBase + "/setup_luminosidad", sp) &&
      sp >= 0.0f && sp <= 100.0f) {
    EepromControl::aplicarSetpointLuminosidad(sp);
    Serial.printf("setup_luminosidad = %.0f %%\n", sp);
    return;
  }
  Serial.println("setup_luminosidad: no en el servidor — EEPROM local");
}

void leerSetupLuminosidadDesdeFirebase() {
  if (!Firebase.ready() || rutaTanqueBase.length() == 0) return;
  float sp = NAN;
  if (!leerFloatFirebase(rutaTanqueBase + "/setup_luminosidad", sp)) return;
  if (sp < 0.0f || sp > 100.0f) return;
  if (fabsf(sp - EepromControl::luminosidadObjetivo()) > 0.5f) {
    EepromControl::aplicarSetpointLuminosidad(sp);
    Serial.printf("[LUX] setup_luminosidad → %.0f %% (EEPROM)\n", sp);
  }
}

/** setup_transparencia se guarda para operar sin red. No hay pin de sonda aún. */
void cargarSetupTransparenciaFirebase() {
  if (!Firebase.ready() || rutaTanqueBase.length() == 0) return;
  float sp = NAN;
  if (leerFloatFirebase(rutaTanqueBase + "/setup_transparencia", sp) &&
      sp >= 0.0f && sp <= 100.0f) {
    EepromControl::aplicarSetpointTransparencia(sp);
    Serial.printf("setup_transparencia = %.0f %%\n", sp);
    return;
  }
  Serial.println("setup_transparencia: no en el servidor — EEPROM local");
}

void leerSetupTransparenciaDesdeFirebase() {
  if (!Firebase.ready() || rutaTanqueBase.length() == 0) return;
  float sp = NAN;
  if (!leerFloatFirebase(rutaTanqueBase + "/setup_transparencia", sp)) return;
  if (sp < 0.0f || sp > 100.0f) return;
  if (fabsf(sp - EepromControl::transparenciaObjetivo()) > 0.5f) {
    EepromControl::aplicarSetpointTransparencia(sp);
    Serial.printf("[TR] setup_transparencia → %.0f %% (EEPROM)\n", sp);
  }
}

#if CONTROL_ALIMENTACION_ACTIVO
float ultimoNumeroDeObjeto(const String &payload) {
  float ultimo = NAN;
  String mejorClave;
  int i = 0;
  while (i < (int)payload.length()) {
    int abre = payload.indexOf('"', i);
    if (abre < 0) break;
    int cierra = payload.indexOf('"', abre + 1);
    if (cierra < 0) break;
    String clave = payload.substring(abre + 1, cierra);
    int dosPuntos = payload.indexOf(':', cierra);
    if (dosPuntos < 0) break;
    int j = dosPuntos + 1;
    while (j < (int)payload.length() &&
           (payload[j] == ' ' || payload[j] == '\n' || payload[j] == '\r')) {
      j++;
    }
    String texto;
    int siguiente = j;
    if (j < (int)payload.length() && payload[j] == '"') {
      int fin = payload.indexOf('"', j + 1);
      if (fin < 0) break;
      texto = payload.substring(j + 1, fin);
      siguiente = fin + 1;
    } else {
      int k = j;
      while (k < (int)payload.length()) {
        char c = payload[k];
        if ((c >= '0' && c <= '9') || c == '-' || c == '.' || c == '+') {
          k++;
          continue;
        }
        break;
      }
      texto = payload.substring(j, k);
      siguiente = k;
    }
    bool esCero = texto == "0" || texto == "0.0" || texto == "0.00";
    float n = texto.toFloat();
    if (texto.length() > 0 && (esCero || n != 0.0f) && isfinite(n) &&
        (mejorClave.length() == 0 || clave >= mejorClave)) {
      mejorClave = clave;
      ultimo = n;
    }
    i = siguiente;
  }
  return ultimo;
}

bool leerNumeroCultivo(const String &path, float &out) {
  out = NAN;
  if (!Firebase.ready()) return false;
  if (!Firebase.RTDB.get(&fbdo, path.c_str())) return false;
  String tipo = fbdo.dataType();
  if (tipo == "null" || tipo.length() == 0) return false;
  if (tipo == "float" || tipo == "double") {
    out = fbdo.floatData();
  } else if (tipo == "int") {
    out = (float)fbdo.intData();
    if (out == 0.0f) {
      float comoFloat = fbdo.floatData();
      if (isfinite(comoFloat) && comoFloat != 0.0f) out = comoFloat;
    }
  } else {
    String texto = tipo == "string" ? fbdo.stringData() : fbdo.payload();
    texto.trim();
    if (texto.startsWith("{")) {
      out = ultimoNumeroDeObjeto(texto);
    } else if (texto.startsWith("\"") && texto.endsWith("\"") && texto.length() >= 2) {
      out = texto.substring(1, texto.length() - 1).toFloat();
    } else {
      out = texto.toFloat();
    }
  }
  if (!isfinite(out)) {
    String payload = fbdo.payload();
    payload.trim();
    if (payload.startsWith("{")) out = ultimoNumeroDeObjeto(payload);
    else if (payload.length() > 0) out = payload.toFloat();
  }
  return isfinite(out);
}

/** 1, true o "1". La fecha|semana|peces ya no dispara la prueba. */
bool pruebaAlimentacionEsUno() {
  if (!Firebase.ready() || rutaTanqueBase.length() == 0) return false;
  String path = rutaTanqueBase + "/prueba_alimentacion";
  if (!Firebase.RTDB.get(&fbdo, path.c_str())) return false;
  String tipo = fbdo.dataType();
  if (tipo == "null" || tipo.length() == 0) return false;
  if (tipo == "boolean") return fbdo.boolData();
  if (tipo == "int") return fbdo.intData() == 1;
  if (tipo == "float" || tipo == "double") {
    float valor = fbdo.floatData();
    return valor > 0.5f && valor < 1.5f;
  }
  String texto = tipo == "string" ? fbdo.stringData() : fbdo.payload();
  texto.trim();
  texto.replace("\"", "");
  return texto == "1";
}

void leerCultivoAlimentacionDesdeFirebase() {
  String especieTxt;
  if (leerTextoFirebase(rutaTanqueBase + "/especie", especieTxt)) {
    ControlAlimentacion::setEspecieTexto(especieTxt);
  }

  float semanas = NAN;
  if (!leerNumeroCultivo(rutaTanqueBase + "/produccion/semanas", semanas)) {
    leerNumeroCultivo(rutaTanqueBase + "/semanas", semanas);
  }
  if (isfinite(semanas)) {
    int semana = (int)(semanas + (semanas >= 0.0f ? 0.5f : -0.5f));
    ControlAlimentacion::setSemana(semana);
  }

  float peces = NAN;
  if (!leerNumeroCultivo(rutaTanqueBase + "/produccion/peces", peces)) {
    leerNumeroCultivo(rutaTanqueBase + "/peces", peces);
  }
  if (isfinite(peces)) {
    int nPeces = (int)(peces + (peces >= 0.0f ? 0.5f : -0.5f));
    ControlAlimentacion::setPeces(nPeces);
  }
}

void cargarFactorAlimentacionFirebase(const char *id) {
  String path = "/" + usuarioFirebase + "/PARAMETROS/factorAlimento/" + id;
  FirebaseJson json;
  if (!Firebase.RTDB.getJSON(&fbdo, path.c_str(), &json)) {
    Serial.printf("[ALIM] factor %s: no en el servidor — porcentajes de fábrica\n", id);
    ControlAlimentacion::aplicarFactorFabrica();
    return;
  }

  float desde[16];
  float hasta[16];
  float pct[16];
  int n = 0;
  for (int i = 0; i < 16; i++) {
    FirebaseJsonData dDesde;
    FirebaseJsonData dHasta;
    FirebaseJsonData dPct;
    String base = String("filas/") + String(i);
    if (!(json.get(dDesde, base + "/desde") && dDesde.success)) continue;
    if (!(json.get(dHasta, base + "/hasta") && dHasta.success)) continue;
    if (!(json.get(dPct, base + "/porcentaje") && dPct.success)) continue;
    float a = dDesde.floatValue;
    float b = dHasta.floatValue;
    float p = dPct.floatValue;
    if (!isfinite(a) || !isfinite(b) || !isfinite(p)) continue;
    if (b < a || p < 0.0f) continue;
    desde[n] = a;
    hasta[n] = b;
    pct[n] = p;
    n++;
  }

  FirebaseJsonData menor;
  FirebaseJsonData mayor;
  FirebaseJsonData fp;
  bool tieneFuera = json.get(menor, "fuera/menorQue") && menor.success &&
                    json.get(mayor, "fuera/mayorQue") && mayor.success &&
                    json.get(fp, "fuera/porcentaje") && fp.success;
  if (n == 0) {
    ControlAlimentacion::aplicarFactorFabrica();
    Serial.printf("[ALIM] factor %s vacío — porcentajes de fábrica\n", id);
    return;
  }
  ControlAlimentacion::fijarFactor(
      desde, hasta, pct, n, tieneFuera, tieneFuera ? menor.floatValue : 15.0f,
      tieneFuera ? mayor.floatValue : 32.0f, tieneFuera ? fp.floatValue : 0.0f);
  Serial.printf("[ALIM] factor %s: %d rangos\n", id, n);
}

void cargarTablasAlimentacionFirebase(bool forzar) {
  const char *id = ControlAlimentacion::especieId();
  if (id[0] == '\0') return;
  if (!forzar && !ControlAlimentacion::tocaConsultarTabla(60000UL)) return;

  String path = "/" + usuarioFirebase + "/PARAMETROS/tablaConversion/" + id;
  FirebaseJson json;
  bool ok = Firebase.RTDB.getJSON(&fbdo, path.c_str(), &json);
  ControlAlimentacion::marcarTablaConsultada();
  cargarFactorAlimentacionFirebase(id);
  if (!ok) {
    Serial.printf("[ALIM] tabla %s: no en el servidor — EEPROM local\n", id);
    if (!ControlAlimentacion::semanalLista()) {
      ControlAlimentacion::aplicarTablaFabrica();
    }
    return;
  }

  float gramos[30];
  float semanales[30];
  uint8_t freq[30];
  int llenas = 0;
  for (int s = 1; s <= 30; s++) {
    FirebaseJsonData dato;
    FirebaseJsonData datoSem;
    String clave = String(s);
    float g = 0.0f;
    float sem = 0.0f;
    String rutaDiario = clave + "/alimentoDiarioG";
    String rutaSemanal = clave + "/alimentoSemanalG";
    String rutaFrecuencia = clave + "/frecuenciaAlimentacion";
    bool tieneDiario = json.get(dato, rutaDiario) && dato.success;
    bool tieneSemanal = json.get(datoSem, rutaSemanal) && datoSem.success;
    if (tieneDiario) {
      g = dato.floatValue;
    } else if (tieneSemanal) {
      g = datoSem.floatValue / 7.0f;
    }
    if (tieneSemanal) {
      sem = datoSem.floatValue;
    } else if (g > 0.0f) {
      sem = g * 7.0f;
    }
    int f = 0;
    if (json.get(dato, rutaFrecuencia) && dato.success) {
      f = dato.intValue;
      if (f == 0 && dato.floatValue > 0.0f) f = (int)(dato.floatValue + 0.5f);
    }
    if (!isfinite(g) || g < 0.0f) g = 0.0f;
    if (g > 10000.0f) g = 10000.0f;
    if (!isfinite(sem) || sem < 0.0f) sem = 0.0f;
    if (sem > 100000.0f) sem = 100000.0f;
    if (f < 0) f = 0;
    if (f > 30) f = 30;
    if (g > 0.0f || sem > 0.0f || f > 0) llenas++;
    gramos[s - 1] = g;
    semanales[s - 1] = sem;
    freq[s - 1] = (uint8_t)f;
  }

  if (llenas == 0) {
    Serial.printf("[ALIM] tabla %s vacía — EEPROM local\n", id);
    if (!ControlAlimentacion::semanalLista()) {
      ControlAlimentacion::aplicarTablaFabrica();
    }
    return;
  }
  ControlAlimentacion::reemplazarTabla(gramos, freq, semanales);
  Serial.printf("[ALIM] tabla %s guardada en EEPROM (%d semanas)\n", id, llenas);
}

void sincronizarAlimentacionDesdeFirebase() {
  if (!Firebase.ready() || rutaTanqueBase.length() == 0 ||
      usuarioFirebase.length() == 0) {
    return;
  }

  float gv = NAN;
  if (leerFloatFirebase(rutaTanqueBase + "/setup_gramos_vuelta", gv)) {
    ControlAlimentacion::setGramosVuelta(gv);
  }
  float vs = NAN;
  if (leerFloatFirebase(rutaTanqueBase + "/setup_vueltas_segundo", vs)) {
    ControlAlimentacion::setVueltasSegundo(vs);
  }

  leerCultivoAlimentacionDesdeFirebase();

  if (pruebaAlimentacionEsUno()) {
    if (!ControlAlimentacion::semanalLista()) {
      ControlAlimentacion::aplicarTablaFabrica();
    }
    cargarTablasAlimentacionFirebase(true);
    String resultado;
    const bool atendida = ControlAlimentacion::ejecutarPrueba(resultado);
    if (ControlAlimentacion::acPulsoSigue()) {
      escribirFirebaseInterno(rutaTanqueBase + "/prueba_alimentacion", "0");
      Serial.printf("[ALIM] prueba GPIO23 ON %s\n", resultado.c_str());
    } else if (atendida) {
      escribirFirebaseInterno(rutaTanqueBase + "/prueba_alimentacion", "0");
      Serial.printf("[ALIM] prueba sin pulso: %s\n", resultado.c_str());
    } else {
      Serial.println("[ALIM] prueba=1, falta la tabla; se reintenta");
    }
  } else {
    cargarTablasAlimentacionFirebase(false);
  }

  static bool resultadoBorrado = false;
  if (!resultadoBorrado) {
    String pathRes = rutaTanqueBase + "/prueba_alimentacion_resultado";
    if (Firebase.RTDB.deleteNode(&fbdo, pathRes.c_str())) {
      resultadoBorrado = true;
    }
  }
}
#endif

void leerSetupRopDesdeFirebase() {
  if (!Firebase.ready() || rutaTanqueBase.length() == 0) return;
  float sp = NAN;
  if (!leerFloatFirebase(rutaTanqueBase + "/setup_ORP", sp)) {
    if (!leerFloatFirebase(rutaTanqueBase + "/setup_ROP", sp)) return;
  }
  if (sp < 0.0f || sp > 2000.0f) return;
  if (fabsf(sp - EepromControl::ropObjetivo()) > 0.5f) {
    EepromControl::aplicarSetpointRop(sp);
    Serial.printf("[ORP] setup_ORP → %.0f mV (EEPROM)\n", sp);
  }
}

/** Lee equipos/humedificador (solo lectura). */
void cargarEquipoHumedificadorFirebase() {
  if (!Firebase.ready() || rutaTanqueBase.length() == 0) return;
  bool encender = false;
  if (leerEquipoFirebase("humedificador", encender)) {
    Serial.printf("equipos/humedificador = %s\n",
                  encender ? "encendido" : "apagado");
#if CONTROL_PID_HUMEDAD_ACTIVO
    ControlPidHum::setActivo(encender);
#endif
    return;
  }
#if CONTROL_PID_HUMEDAD_ACTIVO
  ControlPidHum::setActivo(false);
#endif
  Serial.println("equipos/humedificador: no en el servidor — apagado local");
}

/** Lee equipos/nanoburbujas (solo lectura). */
void cargarEquipoNanoburbujasFirebase() {
  if (!Firebase.ready() || rutaTanqueBase.length() == 0) return;
  bool encender = false;
  if (leerEquipoFirebase("nanoburbujas", encender)) {
    Serial.printf("equipos/nanoburbujas = %s\n",
                  encender ? "encendido" : "apagado");
#if CONTROL_PID_OXIGENO_ACTIVO
    ControlPidO2::setActivo(encender);
#endif
    return;
  }
#if CONTROL_PID_OXIGENO_ACTIVO
  ControlPidO2::setActivo(false);
#endif
  Serial.println("equipos/nanoburbujas: no en el servidor — apagado local");
}

/** Lee equipos/calentador (solo lectura). */
void cargarEquipoCalentadorFirebase() {
  if (!Firebase.ready() || rutaTanqueBase.length() == 0) return;
  bool encender = false;
  if (leerEquipoFirebase("calentador", encender)) {
    Serial.printf("equipos/calentador = %s\n",
                  encender ? "encendido" : "apagado");
#if CONTROL_PID_TEMP_ACTIVO
    ControlPidTemp::setActivo(encender);
#endif
    return;
  }
#if CONTROL_PID_TEMP_ACTIVO
  ControlPidTemp::setActivo(false);
#endif
  Serial.println("equipos/calentador: no en el servidor — apagado local");
}

/** Lee equipos/recirculador (solo lectura). */
void cargarEquipoRecirculadorFirebase() {
  if (!Firebase.ready() || rutaTanqueBase.length() == 0) return;
  bool encender = false;
  if (leerEquipoFirebase("recirculador", encender)) {
    Serial.printf("equipos/recirculador = %s\n",
                  encender ? "encendido" : "apagado");
#if CONTROL_PID_DST_ACTIVO
    ControlPidDst::setActivo(encender);
#endif
    return;
  }
#if CONTROL_PID_DST_ACTIVO
  ControlPidDst::setActivo(false);
#endif
  Serial.println("equipos/recirculador: no en el servidor — apagado local");
}

bool nodoTanqueExiste() {
  if (!Firebase.ready()) return true;
  Serial.println("Buscando nodo: " + rutaTanqueBase);
  /* Solo /nombre: leer el tanque entero baja el histórico y un fallo
     no debe tratarse como tanque inexistente. */
  if (Firebase.RTDB.get(&fbdo, (rutaTanqueBase + "/nombre").c_str())) {
    bool existe = fbdo.dataType() != "null" && fbdo.dataType().length() > 0;
    Serial.println(existe ? "Nodo encontrado" : "Nodo vacio/null");
    return existe;
  }
  Serial.print("Error leyendo nodo (no se reescribe el tanque): ");
  Serial.println(fbdo.errorReason());
  return true;
}

String macTarjeta() {
  uint8_t mac[6];
  WiFi.macAddress(mac);
  char buf[18];
  sprintf(buf, "%02X:%02X:%02X:%02X:%02X:%02X",
          mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  return String(buf);
}

String timestampHeartbeat() {
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo)) {
    return String(millis());
  }
  char buf[25];
  strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%S", &timeinfo);
  return String(buf);
}

void marcarDesconectadoFirebase() {
  if (WiFi.status() != WL_CONNECTED) return;
  if (!Firebase.ready() && !iniciarFirebase()) return;
  if (!Firebase.ready()) return;

  escribirFirebaseInterno(rutaTanqueBase + "/conectado", "0");
  Serial.println("Servidor → conectado=0 (sin señal)");
}

bool publicarHeartbeat() {
  if (WiFi.status() != WL_CONNECTED) {
    wifiOk = false;
    return false;
  }

  if (!Firebase.ready()) {
    if (!iniciarFirebase()) return false;
  }

  String ts = timestampHeartbeat();
  escribirFirebaseInterno(rutaTanqueBase + "/conectado", "1");
  const bool avisoTanque =
      escribirFirebaseInterno(rutaTanqueBase + "/ultimoHeartbeat", ts);
  escribirFirebaseInterno("/" + usuarioFirebase + "/conectado", "1");
  escribirFirebaseInterno("/" + usuarioFirebase + "/ultimoHeartbeat", ts);
  if (avisoTanque) Serial.println("Heartbeat → " + ts);
  return avisoTanque;
}

void heartbeat() {
  publicarHeartbeat();
}

bool vincularTarjetaANodo() {
  if (!nodoTanqueExiste()) {
    Serial.println("ERROR: el nodo no existe en el servidor.");
    Serial.println("La app debe crear " + rutaTanqueBase + " primero.");
    Serial.println("Ve a Configuración → número de tanques.");
    return false;
  }

  Serial.println("Nodo encontrado: " + rutaTanqueBase);

  String regBase = rutaTanqueBase + "/registro";
  escribirFirebaseInterno(regBase + "/red", redWifi);
  escribirFirebaseInterno(regBase + "/claveWifi", claveWifi);
  escribirFirebaseInterno(regBase + "/tanque", tanqueId);
  escribirFirebaseInterno(regBase + "/numero", String(numeroTanque));
  escribirFirebaseInterno(regBase + "/mac", macTarjeta());
  escribirFirebaseInterno(regBase + "/actualizado", String(millis()));

  escribirFirebaseInterno(rutaTanqueBase + "/conectado", "1");
  escribirFirebaseInterno(rutaTanqueBase + "/numero", String(numeroTanque));
  escribirFirebaseInterno(rutaTanqueBase + "/ultimoHeartbeat", timestampHeartbeat());
  escribirFirebaseInterno("/" + usuarioFirebase + "/conectado", "1");
  escribirFirebaseInterno("/" + usuarioFirebase + "/ultimoHeartbeat", timestampHeartbeat());

  Serial.println("Tarjeta vinculada al tanque " + tanqueId);
  return true;
}

// ==================== SALIDAS AC (PCF8574 + GPIO) ====================
// Las 8 salidas están ocupadas. No hay reserva. Apagado → OFF.
// 1 Calefactor GPIO13, 2 Nanoburbujas GPIO14, 3 Recirculacion GPIO18,
// 4 Recambio GPIO19, 5 Alarma P1, 6 Alimentacion GPIO23,
// 7 Ph Alcalino P2, 8 Ph Acido P3.
bool equipoDebeEncender(const String &estadoRaw) {
  String estado = estadoRaw;
  estado.trim();
  estado.toLowerCase();
  return estado == "encendido" || estado == "activa" || estado == "on" ||
         estado == "1" || estado == "true";
}

/** Lee equipos/{nombre}. Devuelve false si el nodo no existe o falla la lectura. */
bool leerEquipoFirebase(const char *nombre, bool &encender) {
  encender = false;
  if (!Firebase.ready() || rutaTanqueBase.length() == 0) return false;

  String path = rutaTanqueBase + "/equipos/" + nombre;
  if (!Firebase.RTDB.get(&fbdo, path.c_str())) return false;
  if (fbdo.dataType() == "null" || fbdo.dataType().length() == 0) return false;

  if (fbdo.dataType() == "boolean") {
    encender = fbdo.boolData();
    return true;
  }
  if (fbdo.dataType() == "int" || fbdo.dataType() == "float" ||
      fbdo.dataType() == "double") {
    encender = fbdo.intData() != 0;
    return true;
  }

  String texto = fbdo.stringData();
  texto.trim();
  if (texto.length() == 0) return false;
  encender = equipoDebeEncender(texto);
  return true;
}

/** true solo si el nodo es exactamente true/1. false, null o ausente = deshabilitada. */
bool leerAlarmaSensor(const char *nombre) {
  if (!Firebase.ready() || rutaTanqueBase.length() == 0) return false;
  String path = rutaTanqueBase + "/alarmaSensores/" + nombre;
  if (!Firebase.RTDB.get(&fbdo, path.c_str())) return false;

  String texto = fbdo.payload();
  texto.trim();
  texto.replace("\"", "");
  texto.toLowerCase();
  return texto == "true" || texto == "1" || texto == "habilitada" ||
         texto == "on";
}

/** 0 = por debajo, 1 = por encima, 2 = ambos lados. */
bool lecturaFueraDeBanda_(float lectura, float setpoint, float histeresisPct,
                          uint8_t sentido) {
  const float fraccion = histeresisPct / 100.0f;
  const float bajo = setpoint * (1.0f - fraccion);
  const float alto = setpoint * (1.0f + fraccion);
  if (sentido == 0) return lectura < bajo;
  if (sentido == 1) return lectura > alto;
  return lectura < bajo || lectura > alto;
}

/**
 * Histéresis y sentido guardados en alarmaBanda/{sensor}.
 * Si el usuario no los cambió, valen los de la tabla.
 */
struct BandaAlarmaSlot_ {
  const char *sensor;
  float hist;
  uint8_t sent;
  unsigned long ms;
  bool lista;
};
BandaAlarmaSlot_ bandaAlarmaCache_[8] = {};

struct AlarmaHabSlot_ {
  const char *sensor;
  bool habilitada;
  bool lista;
};
AlarmaHabSlot_ alarmaHabCache_[8] = {};

void bandaAlarma_(const char *sensor, float histDef, uint8_t sentDef,
                  float &hist, uint8_t &sent, bool consultarServidor = true) {
  BandaAlarmaSlot_ *libre = nullptr;
  for (uint8_t i = 0; i < 8; i++) {
    if (bandaAlarmaCache_[i].sensor == nullptr && libre == nullptr) {
      libre = &bandaAlarmaCache_[i];
    }
    if (bandaAlarmaCache_[i].sensor != nullptr &&
        strcmp(bandaAlarmaCache_[i].sensor, sensor) == 0) {
      if (bandaAlarmaCache_[i].lista &&
          (!consultarServidor || millis() - bandaAlarmaCache_[i].ms < 20000UL)) {
        hist = bandaAlarmaCache_[i].hist;
        sent = bandaAlarmaCache_[i].sent;
        return;
      }
      libre = &bandaAlarmaCache_[i];
      break;
    }
  }
  hist = histDef;
  sent = sentDef;
  if (!consultarServidor) return;
  float leida = NAN;
  if (leerFloatFirebase(rutaTanqueBase + "/alarmaBanda/" + sensor + "/histeresis",
                        leida) &&
      leida >= 0.0f && leida <= 100.0f) {
    hist = leida;
  }
  String texto;
  if (leerTextoFirebase(rutaTanqueBase + "/alarmaBanda/" + sensor + "/sentido",
                        texto)) {
    texto.toLowerCase();
    if (texto == "menor") sent = 0;
    else if (texto == "mayor") sent = 1;
    else if (texto == "ambos") sent = 2;
  }
  if (libre != nullptr) {
    libre->sensor = sensor;
    libre->hist = hist;
    libre->sent = sent;
    libre->ms = millis();
    libre->lista = true;
  }
}

bool alarmaSensorHabilitadaLocal_(const char *sensor) {
  for (uint8_t i = 0; i < 8; i++) {
    if (alarmaHabCache_[i].sensor != nullptr &&
        strcmp(alarmaHabCache_[i].sensor, sensor) == 0) {
      return alarmaHabCache_[i].lista && alarmaHabCache_[i].habilitada;
    }
  }
  return false;
}

void guardarAlarmaHabLocal_(const char *sensor, bool habilitada) {
  AlarmaHabSlot_ *libre = nullptr;
  for (uint8_t i = 0; i < 8; i++) {
    if (alarmaHabCache_[i].sensor == nullptr && libre == nullptr) {
      libre = &alarmaHabCache_[i];
    }
    if (alarmaHabCache_[i].sensor != nullptr &&
        strcmp(alarmaHabCache_[i].sensor, sensor) == 0) {
      alarmaHabCache_[i].habilitada = habilitada;
      alarmaHabCache_[i].lista = true;
      return;
    }
  }
  if (libre != nullptr) {
    libre->sensor = sensor;
    libre->habilitada = habilitada;
    libre->lista = true;
  }
}

void refrescarConfigAlarma_() {
  static const char *sensores[] = {
    "oxigeno", "tds", "ph", "orp", "luminosidad", "temperatura", "turbidez", "humedad"
  };
  static const float histDef[] = {5.0f, 10.0f, 5.0f, 10.0f, 10.0f, 10.0f, 10.0f, 10.0f};
  static const uint8_t sentDef[] = {0, 1, 2, 2, 0, 2, 1, 0};
  for (uint8_t i = 0; i < 8; i++) {
    guardarAlarmaHabLocal_(sensores[i], leerAlarmaSensor(sensores[i]));
    for (uint8_t j = 0; j < 8; j++) {
      if (bandaAlarmaCache_[j].sensor != nullptr &&
          strcmp(bandaAlarmaCache_[j].sensor, sensores[i]) == 0) {
        bandaAlarmaCache_[j].lista = false;
      }
    }
    float hist = histDef[i];
    uint8_t sent = sentDef[i];
    bandaAlarma_(sensores[i], histDef[i], sentDef[i], hist, sent, true);
  }
}

/** Lectura ya publicada en la raíz del tanque. No usa la sonda local. */
bool publicado_(const char *clave, float &valor) {
  valor = NAN;
  if (rutaTanqueBase.length() == 0) return false;
  if (!leerFloatFirebase(rutaTanqueBase + "/" + clave, valor)) return false;
  return isfinite(valor);
}

bool publicadoUno_(const char *principal, const char *legado, float &valor) {
  if (publicado_(principal, valor)) return true;
  if (legado != nullptr && publicado_(legado, valor)) return true;
  return false;
}

void setupPublicado_(const char *principal, const char *legado, float minV,
                     float maxV, float &sp) {
  float leido = NAN;
  if (publicadoUno_(principal, legado, leido) && leido >= minV && leido <= maxV) {
    sp = leido;
  }
}

/**
 * P1 (bit 1, pin 5) suena si una variable habilitada queda fuera de su banda.
 * No mira el interruptor equipos/alarma.
 * La decisión usa la sonda local y la última banda guardada.
 * No espera consultas al servidor.
 * La dosificación de pH no sale de aquí.
 */
bool alarmaSensorDisparada(const char *&motivo) {
  motivo = "ninguna";
  float hist = 0.0f;
  uint8_t sent = 0;

  if (alarmaSensorHabilitadaLocal_("oxigeno")) {
    const float v = SensorOxigeno::oxigenoDisuelto();
    const float sp = ControlPidO2::setpoint();
    bandaAlarma_("oxigeno", 5.0f, 0, hist, sent, false);
    if (v > 0.0f && SensorOxigeno::valorValido(v) &&
        lecturaFueraDeBanda_(v, sp, hist, sent)) {
      motivo = "oxigeno";
      return true;
    }
  }
  if (alarmaSensorHabilitadaLocal_("tds")) {
    const float v = SensorTds::dstPpm();
    const float sp = ControlPidDst::setpoint();
    bandaAlarma_("tds", 10.0f, 1, hist, sent, false);
    if (v > 0.0f && SensorTds::valorValido(v) &&
        lecturaFueraDeBanda_(v, sp, hist, sent)) {
      motivo = "DST";
      return true;
    }
  }
  if (alarmaSensorHabilitadaLocal_("ph")) {
    const float v = SensorPh::phAgua();
    const float sp = ControlPidPh::setpoint();
    bandaAlarma_("ph", 5.0f, 2, hist, sent, false);
    if (v > 0.0f && SensorPh::valorValido(v) &&
        lecturaFueraDeBanda_(v, sp, hist, sent)) {
      motivo = "pH";
      return true;
    }
  }
  if (alarmaSensorHabilitadaLocal_("orp")) {
    const float v = SensorRop::ropMv();
    const float sp = ControlPidRop::setpoint();
    bandaAlarma_("orp", 10.0f, 2, hist, sent, false);
    if (v > 0.0f && SensorRop::valorValido(v) &&
        lecturaFueraDeBanda_(v, sp, hist, sent)) {
      motivo = "ORP";
      return true;
    }
  }
  if (alarmaSensorHabilitadaLocal_("luminosidad")) {
    const float v = SensorLuminosidad::porcentaje();
    const float sp = EepromControl::luminosidadObjetivo();
    bandaAlarma_("luminosidad", 10.0f, 0, hist, sent, false);
    if (SensorLuminosidad::valorValido(v) &&
        lecturaFueraDeBanda_(v, sp, hist, sent)) {
      motivo = "luminosidad";
      return true;
    }
  }
  if (alarmaSensorHabilitadaLocal_("temperatura")) {
    const float v = SensorDs18b20::temperaturaAgua();
    const float sp = ControlPidTemp::setpoint();
    bandaAlarma_("temperatura", 10.0f, 2, hist, sent, false);
    if (SensorDs18b20::valorValido(v) &&
        lecturaFueraDeBanda_(v, sp, hist, sent)) {
      motivo = "temperatura";
      return true;
    }
  }
  if (alarmaSensorHabilitadaLocal_("turbidez")) {
    const float v = SensorFlujo::ultimaLectura();
    const float sp = EepromControl::transparenciaObjetivo();
    bandaAlarma_("turbidez", 10.0f, 1, hist, sent, false);
    if (isfinite(v) && v >= 0.0f && v <= 100.0f &&
        lecturaFueraDeBanda_(v, sp, hist, sent)) {
      motivo = "turbidez";
      return true;
    }
  }
  if (alarmaSensorHabilitadaLocal_("humedad")) {
    const float v = SensorDht21::humedadAmbiente();
    const float sp = ControlPidHum::setpoint();
    bandaAlarma_("humedad", 10.0f, 0, hist, sent, false);
    if (SensorDht21::valorValidoHum(v) &&
        lecturaFueraDeBanda_(v, sp, hist, sent)) {
      motivo = "humedad";
      return true;
    }
  }
  return false;
}

void aplicarAlarmaLocal_() {
  const char *motivo = "ninguna";
  const bool sonar = alarmaSensorDisparada(motivo);
  salidasAc.aplicarEquipo("alarma", sonar);
  static bool ultimoSonar = false;
  static String ultimoMotivo;
  if (sonar != ultimoSonar || ultimoMotivo != motivo) {
    ultimoSonar = sonar;
    ultimoMotivo = motivo;
    Serial.printf("[ALARMA] P1 %s (%s)\n", sonar ? "ON" : "OFF", motivo);
  }
}

void aplicarEquiposDesdeFirebase() {
  if (!Firebase.ready() || rutaTanqueBase.length() == 0) return;

  bool encender = false;

#if CONTROL_PID_TEMP_ACTIVO
  // Solo se enciende el TRIAC si Firebase dice explícitamente "encendido"
  if (leerEquipoFirebase("calentador", encender)) {
    ControlPidTemp::setActivo(encender);
  } else {
    ControlPidTemp::setActivo(false);
  }
#else
  if (leerEquipoFirebase("calentador", encender)) {
    salidasAc.aplicarEquipo("calentador", encender);
  } else {
    salidasAc.aplicarEquipo("calentador", false);
  }
#endif
  aplicarCalefactorRapido_();

  refrescarConfigAlarma_();
  aplicarAlarmaLocal_();
  aplicarCalefactorRapido_();

#if CONTROL_PID_OXIGENO_ACTIVO
  bool nanoOn = false;
  if (leerEquipoFirebase("nanoburbujas", nanoOn)) {
    ControlPidO2::setActivo(nanoOn);
  } else {
    ControlPidO2::setActivo(false);
  }
#else
  if (leerEquipoFirebase("nanoburbujas", encender)) {
    salidasAc.aplicarEquipo("nanoburbujas", encender);
  } else {
    salidasAc.aplicarEquipo("nanoburbujas", false);
  }
#endif

#if CONTROL_PID_PH_ACTIVO
  bool acidoOn = false;
  bool alcaliOn = false;
  if (!leerEquipoFirebase("phAcido", acidoOn) &&
      !leerEquipoFirebase("dosificadorAcido", acidoOn)) {
    acidoOn = false;
  }
  if (!leerEquipoFirebase("phAlcalino", alcaliOn) &&
      !leerEquipoFirebase("dosificadorAlcalino", alcaliOn)) {
    alcaliOn = false;
  }
  ControlPidPh::setAcidoActivo(acidoOn);
  ControlPidPh::setAlcaliActivo(alcaliOn);
#endif

#if CONTROL_PID_LUX_ACTIVO
  bool luxOn = false;
  if (leerEquipoFirebase("luz", luxOn) || leerEquipoFirebase("iluminacion", luxOn)) {
    ControlPidLux::setActivo(luxOn);
  } else {
    ControlPidLux::setActivo(false);
  }
#endif

#if CONTROL_PID_ROP_ACTIVO
  bool recircOn = false;
  if (leerEquipoFirebase("recirculacion", recircOn)) {
    ControlPidRop::setActivo(recircOn);
  } else {
    ControlPidRop::setActivo(false);
  }
#endif

#if CONTROL_ALIMENTACION_ACTIVO
  bool alimentadorOn = false;
  if (leerEquipoFirebase("alimentacion", alimentadorOn) ||
      leerEquipoFirebase("alimentador", alimentadorOn)) {
    ControlAlimentacion::setActivo(alimentadorOn);
  } else {
    ControlAlimentacion::setActivo(false);
  }
#endif

#if CONTROL_PID_DST_ACTIVO
  bool recambioOn = false;
  if (leerEquipoFirebase("recambio", recambioOn) ||
      leerEquipoFirebase("recirculador", recambioOn)) {
    ControlPidDst::setActivo(recambioOn);
  } else {
    ControlPidDst::setActivo(false);
  }
#else
  if (leerEquipoFirebase("recirculador", encender)) {
    salidasAc.aplicarEquipo("recirculador", encender);
  } else {
    salidasAc.aplicarEquipo("recirculador", false);
  }
#endif
}

void iniciarSalidasAc() {
  salidasAc.begin();
  salidasAc.apagarTodas();
#if CONTROL_PID_TEMP_ACTIVO
#if !MODO_PRUEBA_SALIDAS
  ControlPidTemp::iniciar();
#endif
#endif
#if CONTROL_PID_HUMEDAD_ACTIVO
#if !MODO_PRUEBA_SALIDAS
  ControlPidHum::iniciar();
#endif
#endif
#if CONTROL_PID_OXIGENO_ACTIVO
#if !MODO_PRUEBA_SALIDAS
  ControlPidO2::iniciar();
#endif
#endif
#if CONTROL_PID_DST_ACTIVO
#if !MODO_PRUEBA_SALIDAS
  SensorTds::iniciar();  // TDS Meter V1, pin A GPIO35
  ControlPidDst::iniciar();
#endif
#endif
#if CONTROL_PID_ROP_ACTIVO
#if !MODO_PRUEBA_SALIDAS
  SensorRop::iniciar();
  ControlPidRop::iniciar();
#endif
#endif
#if CONTROL_PID_PH_ACTIVO
#if !MODO_PRUEBA_SALIDAS
  ControlPidPh::iniciar();
#endif
#endif
#if CONTROL_PID_LUX_ACTIVO
#if !MODO_PRUEBA_SALIDAS
  ControlPidLux::iniciar();
#endif
#endif
  actualizarLedsEstado();
  if (!salidasAc.pcfOk()) {
    Serial.println(
        "AVISO: PCF8574 no responde. Comprueba: SDA=21 SCL=22, VCC=3.3V, "
        "A0/A1/A2 a GND (0x20) o chip A (0x38), pull-ups ~4.7k a 3.3V.");
  } else {
    Serial.println("LEDs: P5/P10=WiFi | P6/P11=datos | P7/P12=espera | P1-P3 OFF");
  }
}

/**
 * P1 Alimentacion, P2 Ph Alcalino, P3 Ph Acido.
 * Indicadores PCF8575:
 *   P10 ON → WiFi del campo conectado
 *   P12 ON → esperando RED/clave/tanque (portal o sin Firebase)
 *   P11 ON → enviando datos (Firebase + sensores OK)
 */
static unsigned long acPulsoFinMs = 0;

void ControlAlimentacion::acMarcarFinPulso(unsigned long finMs) {
  acPulsoFinMs = finMs;
}

bool ControlAlimentacion::acPulsoSigue() {
  if (acPulsoFinMs == 0) return false;
  if ((long)(millis() - acPulsoFinMs) >= 0) {
    acPulsoFinMs = 0;
    return false;
  }
  return true;
}

void ControlAlimentacion::acEscribirAlimentacionP1(bool encender) {
  salidasAc.escribirAlimentacion(encender);
}

void afirmarAlimentacionSiHayPulso() {
#if CONTROL_ALIMENTACION_ACTIVO
  if (ControlAlimentacion::acPulsoSigue() || ControlAlimentacion::enPulso() ||
      ControlAlimentacion::salidaEncendida()) {
    ControlAlimentacion::acEscribirAlimentacionP1(true);
  }
#endif
}

void actualizarLedsEstado() {
  if (!salidasAc.pcfOk()) {
    afirmarAlimentacionSiHayPulso();
    return;
  }

  bool wifiOn = (WiFi.status() == WL_CONNECTED) && wifiOk && !portalActivo;
  bool esperaOn = portalActivo ||
                  estadoSistema == AC_ESTADO_ESPERA_CONFIG ||
                  !tieneConfiguracionTanque() ||
                  (wifiOk && !firebaseOk);
  bool datosOn =
      wifiOn && firebaseOk && sistemaListo && datosSensoresActivos;

  if (datosOn) esperaOn = false;

#if CONTROL_PID_HUMEDAD_ACTIVO
  const bool indicadorHum = ControlPidHum::salidaEncendida();
#else
  const bool indicadorHum = false;
#endif
#if CONTROL_PID_PH_ACTIVO
  const bool acidoPh = ControlPidPh::salidaAcido();
  const bool alcalinoPh = ControlPidPh::salidaAlcali();
#else
  const bool acidoPh = false;
  const bool alcalinoPh = false;
#endif
  salidasAc.actualizarLedsIndicadores(wifiOn, datosOn, esperaOn, indicadorHum,
                                      acidoPh, alcalinoPh);
  afirmarAlimentacionSiHayPulso();
}

/**
 * Ciclo de prueba: 8 salidas AC ON 5 s / OFF 5 s.
 * LEDs: solo si MODO_PRUEBA_LED_PIN=5|6|7 o MODO_PRUEBA_INCLUIR_LEDS=1.
 */
void rutinaPruebaLedsSalidas() {
  Serial.println("----------");
  Serial.println("[PRUEBA] ON 5 s — PCF P1/P2/P3/P10/P11/P12 + GPIO");
  salidasAc.encenderTodas();
  delay(PRUEBA_SALIDAS_MS_ON);

  Serial.println("[PRUEBA] OFF 5 s — deben apagarse todos los LEDs PCF");
  salidasAc.apagarTodas();
  delay(PRUEBA_SALIDAS_MS_OFF);
}

/** Procedimiento de modo prueba: ejecuta un ciclo (el loop lo repite). */
void procedimientoModoPrueba() {
  rutinaPruebaLedsSalidas();
}

// ==================== SENSORES (LDR GPIO39 publica /luminosidad cada 5 s, TDS Meter V1 pin A GPIO35, DHT21 GPIO05, DS18B20 GPIO04) ====================
float leerTemperatura() {
  if (SensorDs18b20::procedimientoLeer()) {
    return SensorDs18b20::temperaturaAgua();
  }
  return NAN;
}

float leerOxigeno() {
  SensorOxigeno::procedimientoLeer();
  return SensorOxigeno::oxigenoDisuelto();
}

float leerRop() {
  SensorRop::procedimientoLeer();
  return SensorRop::ropMv();
}

float leerPh() {
  if (SensorPh::procedimientoLeer()) {
    return SensorPh::phAgua();
  }
  return NAN;
}

float leerTds() {  // TDS Meter V1, pin A en GPIO35
  if (SensorTds::procedimientoLeer()) {
    return SensorTds::dstPpm();
  }
  return NAN;
}

float leerLuminosidad() {  // LDR en GPIO39
  SensorLuminosidad::procedimientoLeer();
  return SensorLuminosidad::porcentaje();
}

float leerFlujo() {  // Turbidity Sensor V1.0 en GPIO36, alimentado a 3,2 V
  uint32_t sumaMv = 0;
  for (int i = 0; i < 16; i++) {
    adcMuxTomar_();
    sumaMv += analogReadMilliVolts(PIN_FLUJO);
    adcMuxSoltar_();
  }
  const float voltios = (sumaMv / 16.0f) / 1000.0f;
  float pct = 100.0f * (1.6f - voltios) / 1.6f;
  if (pct < 0.0f) pct = 0.0f;
  if (pct > 100.0f) pct = 100.0f;
  Serial.printf("Turbidez: %.3f V → %.1f %%\n", voltios, pct);
  return pct;
}

float leerHumedadSuelo() {
  return NAN;
}

float leerTemperaturaExterna() {
  if (SensorDht21::procedimientoLeer() && SensorDht21::valorValidoTemp(SensorDht21::temperaturaExterna())) {
    return SensorDht21::temperaturaExterna();
  }
  return NAN;
}

float leerHumedad() {
  if (SensorDht21::procedimientoLeer() && SensorDht21::valorValidoHum(SensorDht21::humedadAmbiente())) {
    return SensorDht21::humedadAmbiente();
  }
  return NAN;
}

void publicarHistorico() {
  if (!Firebase.ready()) return;

  float temp = leerTemperatura();
  float o2 = leerOxigeno();
  float rop = leerRop();
  float ph = leerPh();
  float tds = leerTds();
  float lux = leerLuminosidad();

  float tempExt = NAN;
  float humedad = NAN;
  if (SensorDht21::procedimientoLeer()) {
    if (SensorDht21::valorValidoTemp(SensorDht21::temperaturaExterna())) {
      tempExt = SensorDht21::temperaturaExterna();
    }
    if (SensorDht21::valorValidoHum(SensorDht21::humedadAmbiente())) {
      humedad = SensorDht21::humedadAmbiente();
    }
  }

  /* Solo histórico — valores en vivo los publica servicioSensores() tras ADC/GPIO. */
  if (SensorDs18b20::valorValido(temp)) {
    guardarHistoricoSensor("temperatura", temp);
  }
  if (SensorOxigeno::sondaConectada() && SensorOxigeno::valorValido(o2) &&
      o2 > 0.0f) {
    guardarHistoricoSensor("oxigeno", o2);
  }
  if (SensorRop::sondaConectada() && SensorRop::valorValido(rop) && rop > 0.0f) {
    guardarHistoricoSensor("orp", rop);
  }
  if (SensorPh::valorValido(ph) && ph > 0.0f) {
    guardarHistoricoSensor("ph", ph);
  }
  if (SensorTds::valorValido(tds) && tds > 0.0f) {
    guardarHistoricoSensor("tds", tds);
  }
  if (SensorLuminosidad::sondaConectada() &&
      SensorLuminosidad::valorValido(lux)) {
    guardarHistoricoSensor("luminosidad", lux);
  }
  if (SensorDht21::valorValidoTemp(tempExt)) {
    guardarHistoricoSensor("temperaturaExterna", tempExt);
  }
  if (SensorDht21::valorValidoHum(humedad)) {
    guardarHistoricoSensor("humedad", humedad);
  }

  Serial.printf(
    "Histórico 10 min → T=%.1f O2=%.1f ROP=%.0f pH=%.1f TDS=%.0f "
    "Text=%.1f Hum=%.0f clave %s\n",
    SensorDs18b20::valorValido(temp) ? temp : 0.0f,
    SensorOxigeno::valorValido(o2) ? o2 : 0.0f,
    SensorRop::valorValido(rop) ? rop : 0.0f,
    SensorPh::valorValido(ph) ? ph : 0.0f,
    SensorTds::valorValido(tds) ? tds : 0.0f,
    SensorDht21::valorValidoTemp(tempExt) ? tempExt : 0.0f,
    SensorDht21::valorValidoHum(humedad) ? humedad : 0.0f,
    claveIntervalo10Min().c_str());
}

void monitorearWiFi() {
  if (WiFi.status() != WL_CONNECTED) {
    if (wifiOk) {
      wifiOk = false;
      firebaseOk = false;
      datosSensoresActivos = false;
      marcarDesconectadoFirebase();
      actualizarLedsEstado();
    }
    Serial.println("WiFi perdido — reconectando...");
    if (conectarWiFi()) {
      wifiOk = true;
      if (iniciarFirebase()) {
        publicarHeartbeat();
        ultimoHeartbeat = millis();
      }
    }
  }
}

// ==================== SETUP / LOOP ====================
void setup() {
  salidasAc.inicioTemprano();

  Serial.begin(115200);
  delay(100);
  Serial.println("\n=== AquaControl ESP32 ===");
  Serial.printf("Firmware %s\n", FIRMWARE_AQUACONTROL);

  SensorDht21::iniciar();
  SensorDs18b20::iniciar();
  SensorOxigeno::iniciar();
  SensorTds::iniciar();  // TDS Meter V1, pin A GPIO35
  SensorPh::iniciar();
  SensorRop::iniciar();
  SensorLuminosidad::iniciar();  // LDR → GPIO39
  SensorFlujo::iniciar();
  analogReadResolution(12);
#if defined(ADC_11db)
  analogSetPinAttenuation(PIN_FLUJO, ADC_11db);
#endif

#if MODO_PRUEBA_SALIDAS
  Serial.println(">>> MODO_PRUEBA_SALIDAS=1 — ciclo ON/OFF 5 s (pon 0 para modo normal)");
  Serial.println(">>> AVISO: salidas AC se energizan; desconecta cargas si no las quieres.");
  iniciarSalidasAc();
  return;
#endif

  EEPROM.begin(EEPROM_SIZE);

#if BORRAR_EEPROM_AL_INICIAR
  limpiarEEPROM();
  Serial.println("EEPROM borrada (BORRAR_EEPROM_AL_INICIAR=1).");
#else
  cargarDesdeEEPROM();
#endif

  EepromControl::aplicarSetpointsAlPid();
#if CONTROL_ALIMENTACION_ACTIVO
  ControlAlimentacion::iniciar();
#endif

  if (!eepromValida() || usuarioFirebase.length() == 0) {
    usuarioFirebase = String(USUARIO_FIREBASE);
    usuarioFirebase.trim();
    usuarioFirebase.toUpperCase();
  }

  inicializarRelojLocal();
  iniciarSalidasAc();

  bool eepromOk = eepromValida() && tieneConfiguracionTanque();

  if (eepromOk) {
    Serial.println("=== EEPROM: RED/clave/tanque — intentando WiFi ===");
    Serial.printf("RED=%s USUARIO=%s TANQUE=%d\n",
                  redWifi.c_str(), usuarioFirebase.c_str(), numeroTanque);
    actualizarRutas();
    wifiOk = conectarWiFi();
    SensorFlujo::procedimientoLeer();
    turbidez = SensorFlujo::ultimaLectura();
    Serial.printf("turbidez %.1f %%\n", turbidez);
    if (wifiOk) SensorFlujo::procedimientoPublicar();
    if (wifiOk && finalizarConexionWifi(false)) {
      sistemaListo = true;
    } else {
      Serial.println("WiFi no disponible — modo monitor (reintento automático)");
      sistemaListo = true;
      estadoSistema = AC_ESTADO_OPERANDO;
    }
  } else {
    Serial.println("=== Sin EEPROM — portal 2 minutos ===");
    bool recibido = esperarConfiguracionPortal(AC_PORTAL_WAIT_MS);

    if (recibido && tieneConfiguracionTanque()) {
      wifiOk = conectarWiFi();
      if (wifiOk && finalizarConexionWifi(true)) {
        sistemaListo = true;
      } else {
        Serial.println("Config en RAM — monitor WiFi hasta conectar");
        sistemaListo = true;
        estadoSistema = AC_ESTADO_OPERANDO;
      }
    } else if (eepromValida() && tieneConfiguracionTanque()) {
      cargarDesdeEEPROM();
      actualizarRutas();
      sistemaListo = true;
      estadoSistema = AC_ESTADO_OPERANDO;
    } else {
      sistemaNoConfigurado();
    }
  }

  if (!sistemaListo) {
    sistemaNoConfigurado();
  }

  estadoSistema = AC_ESTADO_OPERANDO;
  Serial.println(wifiOk ? "Arranque: WiFi conectado" : "Arranque: esperando WiFi");

  // Primera lectura y publicación inmediata si Firebase ya está listo
  delay(500);
  ultimoDht21 = millis() - AC_DHT21_MS;
  ultimoDs18b20 = millis() - AC_DS18B20_MS;
  ultimoO2 = millis() - AC_O2_MS;
  ultimoTdsPh = millis() - AC_TDS_PH_MS;
  servicioSensores();
  if (Firebase.ready() && rutaTanqueBase.length() > 0) {
    refrescarConfigAlarma_();
  }
  aplicarAlarmaLocal_();
  actualizarLedsEstado();
  turbidez = SensorFlujo::ultimaLectura();
  Serial.printf("turbidez %.1f %%\n", turbidez);

#if CONTROL_PID_TEMP_ACTIVO && !MODO_PRUEBA_SALIDAS
  ControlPidTemp::iniciarTarea();
#endif
#if (CONTROL_PID_OXIGENO_ACTIVO || CONTROL_PID_ROP_ACTIVO) && !MODO_PRUEBA_SALIDAS
  iniciarTareaNanoRecirc_();
#endif
}

void servicioSensores() {
  unsigned long ahora = millis();

  if (ahora - ultimoDht21 >= AC_DHT21_MS) {
    ultimoDht21 = ahora;
    asegurarPidAntesDeEspera_();
    if (Firebase.ready() && rutaTanqueBase.length() > 0) {
      SensorDht21::procedimientoPublicar();
      datosSensoresActivos = true;
      actualizarLedsEstado();
    } else {
      SensorDht21::procedimientoLeer();
    }
    aplicarCalefactorRapido_();
  }

  if (ahora - ultimoDs18b20 >= AC_DS18B20_MS) {
    ultimoDs18b20 = ahora;
    asegurarPidAntesDeEspera_();
    if (Firebase.ready() && rutaTanqueBase.length() > 0) {
      SensorDs18b20::procedimientoPublicar();
      datosSensoresActivos = true;
      actualizarLedsEstado();
    } else {
      SensorDs18b20::procedimientoLeer();
    }
    aplicarCalefactorRapido_();
  }

  if (ahora - ultimoO2 >= AC_O2_MS) {
    ultimoO2 = ahora;
    asegurarPidAntesDeEspera_();
    if (Firebase.ready() && rutaTanqueBase.length() > 0) {
      SensorOxigeno::procedimientoPublicar();
      datosSensoresActivos = true;
      actualizarLedsEstado();
    } else {
      SensorOxigeno::procedimientoLeer();
    }
    aplicarCalefactorRapido_();
  }

  if (ahora - ultimoTdsPh >= AC_TDS_PH_MS) {
    ultimoTdsPh = ahora;
    asegurarPidAntesDeEspera_();
    if (Firebase.ready() && rutaTanqueBase.length() > 0) {
      SensorTds::procedimientoPublicar();
      SensorPh::procedimientoPublicar();
      SensorRop::procedimientoPublicar();
      SensorLuminosidad::procedimientoPublicar();
      datosSensoresActivos = true;
      actualizarLedsEstado();
    } else {
      SensorTds::procedimientoLeer();
      SensorPh::procedimientoLeer();
      SensorRop::procedimientoLeer();
      SensorLuminosidad::procedimientoLeer();
    }
    if (WiFi.status() == WL_CONNECTED && rutaTanqueBase.length() > 0) {
      SensorFlujo::procedimientoPublicar();
    } else {
      SensorFlujo::procedimientoLeer();
    }
    aplicarCalefactorRapido_();
  }

  // Gráficas 24 h: un punto cada 5 min (288 puntos/día)
  if (ahora - ultimoHistorico5Min >= AC_HISTORICO_5MIN_MS) {
    ultimoHistorico5Min = ahora;
    if (!Firebase.ready() || rutaTanqueBase.length() == 0) return;

    SensorDht21::procedimientoLeer();
    SensorDs18b20::procedimientoLeer();
    SensorOxigeno::procedimientoLeer();
    SensorTds::procedimientoLeer();
    SensorPh::procedimientoLeer();
    SensorRop::procedimientoLeer();
    SensorLuminosidad::procedimientoLeer();

    float tempAgua = SensorDs18b20::temperaturaAgua();
    float tempExt = SensorDht21::temperaturaExterna();
    float humedad = SensorDht21::humedadAmbiente();
    float o2 = SensorOxigeno::oxigenoDisuelto();
    float rop = SensorRop::ropMv();
    float tds = SensorTds::dstPpm();
    float ph = SensorPh::phAgua();
    float lux = SensorLuminosidad::porcentaje();
    String clave = claveIntervalo5Min();

    if (SensorDs18b20::valorValido(tempAgua)) {
      guardarHistoricoSensor5Min("temperatura", tempAgua);
    }
    if (SensorDht21::valorValidoTemp(tempExt)) {
      guardarHistoricoSensor5Min("temperaturaExterna", tempExt);
    }
    if (SensorDht21::valorValidoHum(humedad)) {
      guardarHistoricoSensor5Min("humedad", humedad);
    }
    if (SensorOxigeno::sondaConectada() && SensorOxigeno::valorValido(o2) &&
        o2 > 0.0f) {
      guardarHistoricoSensor5Min("oxigeno", o2);
    }
    if (SensorRop::sondaConectada() && SensorRop::valorValido(rop) &&
        rop > 0.0f) {
      guardarHistoricoSensor5Min("orp", rop);
    }
    if (SensorTds::valorValido(tds) && tds > 0.0f) {
      guardarHistoricoSensor5Min("tds", tds);
    }
    if (SensorPh::valorValido(ph) && ph > 0.0f) {
      guardarHistoricoSensor5Min("ph", ph);
    }
    if (SensorLuminosidad::sondaConectada() &&
        SensorLuminosidad::valorValido(lux)) {
      guardarHistoricoSensor5Min("luminosidad", lux);
    }

    Serial.printf(
      "[Histórico 5 min %s] T=%.2f Text=%.1f Hum=%.0f O2=%.1f ROP=%.0f DST=%.0f pH=%.1f\n",
      clave.c_str(),
      SensorDs18b20::valorValido(tempAgua) ? tempAgua : 0.0f,
      SensorDht21::valorValidoTemp(tempExt) ? tempExt : 0.0f,
      SensorDht21::valorValidoHum(humedad) ? humedad : 0.0f,
      SensorOxigeno::valorValido(o2) ? o2 : 0.0f,
      SensorRop::valorValido(rop) ? rop : 0.0f,
      SensorTds::valorValido(tds) ? tds : 0.0f,
      SensorPh::valorValido(ph) ? ph : 0.0f);
    datosSensoresActivos = true;
    actualizarLedsEstado();
  }
}

/**
 * GPIO19 recambio: fuera de la banda de DST, en el ciclo de 5 s.
 * GPIO14 y GPIO18 no se escriben aquí: son ON/OFF y los mueve la tarea local.
 */
void aplicarSalidasPorBanda() {
  float hist = 0.0f;
  uint8_t sent = 0;
  bool pideNanoOxigeno = false;
  bool pideNanoOrp = false;
  bool pideRecircOxigeno = false;
  bool pideRecircOrp = false;
  bool pideRecambio = false;

  {
    float o2 = NAN;
    publicado_("oxigeno", o2);
    float sp = ControlPidO2::setpoint();
    setupPublicado_("setup_oxigeno", nullptr, 3.0f, 15.0f, sp);
    bandaAlarma_("oxigeno", 5.0f, 0, hist, sent);
    if (o2 > 0.0f && SensorOxigeno::valorValido(o2) &&
        lecturaFueraDeBanda_(o2, sp, hist, sent)) {
      pideNanoOxigeno = true;
      pideRecircOxigeno = true;
    }
  }
  {
    float rop = NAN;
    publicadoUno_("orp", "rop", rop);
    float sp = ControlPidRop::setpoint();
    setupPublicado_("setup_ORP", "setup_ROP", 0.0f, 2000.0f, sp);
    bandaAlarma_("orp", 10.0f, 2, hist, sent);
    if (rop > 0.0f && SensorRop::valorValido(rop) &&
        lecturaFueraDeBanda_(rop, sp, hist, sent)) {
      pideRecircOrp = true;
      pideNanoOrp = true;
    }
  }
  {
    float dst = NAN;
    publicadoUno_("tds", "dst", dst);
    float sp = ControlPidDst::setpoint();
    setupPublicado_("setup_DST", "setup_tds", 0.0f, 2000.0f, sp);
    bandaAlarma_("tds", 10.0f, 1, hist, sent);
    if (dst > 0.0f && SensorTds::valorValido(dst) &&
        lecturaFueraDeBanda_(dst, sp, hist, sent)) {
      pideRecambio = true;
    }
  }

  digitalWrite(PIN_SAL_RECIRCULADOR,
              (pideRecambio && ControlPidDst::activo()) ? HIGH : LOW);
}

static TaskHandle_t tareaNanoRecircHandle_ = nullptr;
static bool salidasOnOffEnTarea_ = false;

/**
 * GPIO14 nanoburbujas y GPIO18 recirculación: ON/OFF con la sonda local.
 * La turbidez fuera de banda pide solo GPIO18. GPIO19 recambio no entra por turbidez.
 * No espera el ciclo de 5 s ni el valor ya publicado en el servidor.
 */
void aplicarNanoYRecircLocal_() {
  SensorOxigeno::leerParaSalida();
  SensorRop::leerParaSalida();
  SensorFlujo::leerParaSalida();

  float hist = 0.0f;
  uint8_t sent = 0;
  bool pideNano = false;
  bool pideRecirc = false;

  const float o2 = SensorOxigeno::oxigenoDisuelto();
  const float spO2 = ControlPidO2::setpoint();
  bandaAlarma_("oxigeno", 5.0f, 0, hist, sent, false);
  if (o2 > 0.0f && SensorOxigeno::valorValido(o2) &&
      lecturaFueraDeBanda_(o2, spO2, hist, sent)) {
    pideNano = true;
    pideRecirc = true;
  }

  const float rop = SensorRop::ropMv();
  const float spOrp = ControlPidRop::setpoint();
  bandaAlarma_("orp", 10.0f, 2, hist, sent, false);
  if (rop > 0.0f && SensorRop::valorValido(rop) &&
      lecturaFueraDeBanda_(rop, spOrp, hist, sent)) {
    pideNano = true;
    pideRecirc = true;
  }

  const float turb = SensorFlujo::ultimaLectura();
  const float spTurb = EepromControl::transparenciaObjetivo();
  bandaAlarma_("turbidez", 10.0f, 1, hist, sent, false);
  if (SensorFlujo::valorValido(turb) &&
      lecturaFueraDeBanda_(turb, spTurb, hist, sent)) {
    pideRecirc = true;
  }

  const bool nanoOn = pideNano && ControlPidO2::activo();
  const bool recircOn = pideRecirc && ControlPidRop::activo_();
  digitalWrite(PIN_SAL_NANOBURBUJAS, nanoOn ? HIGH : LOW);
  digitalWrite(PIN_SAL_RECIRCULACION, recircOn ? HIGH : LOW);

  static bool ultimoNano = false;
  static bool ultimoRecirc = false;
  static bool primera = true;
  if (primera || nanoOn != ultimoNano || recircOn != ultimoRecirc) {
    primera = false;
    ultimoNano = nanoOn;
    ultimoRecirc = recircOn;
    Serial.printf(
        "[SALIDAS] nano GPIO14 %s | recirc GPIO18 %s | O2=%.2f ORP=%.0f turb=%.1f\n",
        nanoOn ? "ON" : "OFF", recircOn ? "ON" : "OFF", o2, rop, turb);
  }
}

void tareaNanoRecirc_(void*) {
  for (;;) {
    if (sistemaListo) aplicarNanoYRecircLocal_();
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

/** Núcleo 1, prioridad 1: el WiFi sigue en el núcleo 0 y el PID de temperatura no cambia. */
void iniciarTareaNanoRecirc_() {
  if (tareaNanoRecircHandle_ != nullptr) return;
  adcMuxAsegurar_();
  const BaseType_t ok = xTaskCreatePinnedToCore(
      tareaNanoRecirc_, "salidas_onoff", 6144, nullptr, 1, &tareaNanoRecircHandle_, 1);
  if (ok != pdPASS) {
    tareaNanoRecircHandle_ = nullptr;
    salidasOnOffEnTarea_ = false;
    Serial.println("[SALIDAS] sin tarea propia; GPIO14 y GPIO18 siguen en el loop");
    return;
  }
  salidasOnOffEnTarea_ = true;
  Serial.println("[SALIDAS] GPIO14 y GPIO18 ON/OFF en núcleo 1, sin esperar el ciclo lento");
}

void aplicarNanoYRecircSiHaceFalta_() {
  if (!salidasOnOffEnTarea_) aplicarNanoYRecircLocal_();
}

/** El PID, el DS18B20 local y el TRIAC corren en su propia tarea.
 *  El loop ya no espera esa lectura antes de las consultas HTTPS. */
void aplicarCalefactorRapido_() {}

void asegurarPidAntesDeEspera_() {}

void loop() {
#if MODO_PRUEBA_SALIDAS
  procedimientoModoPrueba();
  return;
#endif

  if (!sistemaListo) {
    delay(100);
    return;
  }

  aplicarCalefactorRapido_();
  aplicarNanoYRecircSiHaceFalta_();
  aplicarAlarmaLocal_();
  monitorearWiFi();
  static bool alarmaConfigLista = false;
  if (!alarmaConfigLista && Firebase.ready() && rutaTanqueBase.length() > 0) {
    refrescarConfigAlarma_();
    alarmaConfigLista = true;
    aplicarAlarmaLocal_();
  }
  if (wifiOk && millis() - ultimoHeartbeat >= HEARTBEAT_MS) {
    asegurarPidAntesDeEspera_();
    if (publicarHeartbeat()) ultimoHeartbeat = millis();
  }
  aplicarCalefactorRapido_();
  asegurarPidAntesDeEspera_();
  servicioSensores();
  aplicarAlarmaLocal_();
  turbidez = SensorFlujo::ultimaLectura();
#if CONTROL_PID_HUMEDAD_ACTIVO
  ControlPidHum::procedimientoDesdeLoop();
#endif
#if CONTROL_PID_ROP_ACTIVO
  ControlPidRop::procedimientoDesdeLoop();
#endif
#if CONTROL_PID_OXIGENO_ACTIVO
  ControlPidO2::procedimientoDesdeLoop();
#endif
#if CONTROL_PID_DST_ACTIVO
  ControlPidDst::procedimientoDesdeLoop();
#endif
#if CONTROL_PID_PH_ACTIVO
  ControlPidPh::procedimientoDesdeLoop();
#endif
#if CONTROL_PID_LUX_ACTIVO
  ControlPidLux::procedimientoDesdeLoop();
#endif
#if CONTROL_ALIMENTACION_ACTIVO
  ControlAlimentacion::procedimientoDesdeLoop();
#endif
  actualizarLedsEstado();

  if (!wifiOk) {
    if (millis() - ultimoWifiRetry > AC_WIFI_RETRY_MS) {
      ultimoWifiRetry = millis();
      Serial.println("Reintentando WiFi...");
      if (conectarWiFi()) {
        wifiOk = true;
        if (!firebaseOk) {
          finalizarConexionWifi(!eepromValida());
        }
      }
    }
    delay(200);
    if (!wifiOk) {
      aplicarNanoYRecircSiHaceFalta_();
      if (millis() - ultimoSalidasBanda >= EQUIPOS_INTERVAL_MS) {
        ultimoSalidasBanda = millis();
        aplicarSalidasPorBanda();
      }
      afirmarAlimentacionSiHayPulso();
      return;
    }
  }

  unsigned long ahora = millis();

  if (ahora - ultimoSalidasBanda >= EQUIPOS_INTERVAL_MS) {
    ultimoSalidasBanda = ahora;
    asegurarPidAntesDeEspera_();
    aplicarSalidasPorBanda();
    aplicarCalefactorRapido_();
  }

  if (ahora - ultimoHistorico >= HISTORICO_INTERVAL_MS) {
    ultimoHistorico = ahora;
    asegurarPidAntesDeEspera_();
    publicarHistorico();
    aplicarCalefactorRapido_();
  }

  if (ahora - ultimoEquipos >= EQUIPOS_INTERVAL_MS) {
    ultimoEquipos = ahora;
    asegurarPidAntesDeEspera_();
    aplicarEquiposDesdeFirebase();
    aplicarNanoYRecircSiHaceFalta_();
    aplicarCalefactorRapido_();
#if CONTROL_PID_TEMP_ACTIVO
    leerSetupTemperaturaDesdeFirebase();
#endif
    aplicarCalefactorRapido_();
#if CONTROL_PID_HUMEDAD_ACTIVO
    leerSetupHumedadDesdeFirebase();
#endif
#if CONTROL_PID_OXIGENO_ACTIVO
    leerSetupOxigenoDesdeFirebase();
#endif
    leerSetupDstDesdeFirebase();
    leerSetupPhDesdeFirebase();
    leerSetupRopDesdeFirebase();
    leerSetupLuminosidadDesdeFirebase();
    leerSetupTransparenciaDesdeFirebase();
#if CONTROL_ALIMENTACION_ACTIVO
    sincronizarAlimentacionDesdeFirebase();
#endif
    leerVolumenDesdeFirebase();
    leerHomogenizacionDesdeFirebase();
    aplicarCalefactorRapido_();
    actualizarLedsEstado();
    aplicarCalefactorRapido_();
  }

  afirmarAlimentacionSiHayPulso();
  delay(50);
}
