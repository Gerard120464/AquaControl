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
 *   Dirección 114 → magic setup (0xAE)
 *   Dirección 115 → setup_temperatura (float)
 *   Dirección 119 → setup_humedad (float)
 *   Dirección 123 → setup_oxigeno (float)
 *   Dirección 127 → setup_DST (float)
 *   Dirección 131 → setup_PH (float)
 *   Dirección 135 → setup_ORP (float)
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
 */

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <BluetoothSerial.h>
#include <EEPROM.h>
#include <Firebase_ESP_Client.h>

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
#include "eeprom_control.h"
#include "sensores_oxigeno.h"
#include "sensores_tds.h"
#include "sensores_ph.h"
#include "sensores_rop.h"
#include "sensores_luminosidad.h"
#include "sensores_flujo.h"
#include "firebase_escritura.h"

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

// Pines sensores: ver pines_aquacontrol.h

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
unsigned long ultimoWifiRetry = 0;
bool configRecibidaEnSesion = false;
AcEstadoSistema estadoSistema = AC_ESTADO_INICIO;
#define EQUIPOS_INTERVAL_MS 5000
unsigned long pausaFirebaseHasta = 0;
bool firebaseBeginHecho = false;
String ultimoDiagnostico = "Iniciando...";
bool datosSensoresActivos = false;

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
void cargarSetupTemperaturaFirebase();
void leerSetupTemperaturaDesdeFirebase();
void cargarSetupHumedadFirebase();
void cargarSetupOxigenoFirebase();
void leerSetupOxigenoDesdeFirebase();
void cargarSetupDstFirebase();
void leerSetupDstDesdeFirebase();
void cargarSetupPhFirebase();
void leerSetupPhDesdeFirebase();
void cargarSetupRopFirebase();
void leerSetupRopDesdeFirebase();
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

int httpFirebaseGet(const String &ruta, String &cuerpo) {
  HTTPClient http;
  WiFiClientSecure client;
  client.setInsecure();

  String url = baseUrlFirebase() + ruta;
  http.setTimeout(12000);
  http.begin(client, url);
  int code = http.GET();
  cuerpo = http.getString();
  http.end();
  delay(30);
  return code;
}

int httpFirebasePut(const String &ruta, const String &cuerpoJson) {
  HTTPClient http;
  WiFiClientSecure client;
  client.setInsecure();

  String url = baseUrlFirebase() + ruta;
  http.setTimeout(12000);
  http.begin(client, url);
  http.addHeader("Content-Type", "application/json");
  int code = http.PUT(cuerpoJson);
  http.end();
  delay(30);
  return code;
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

String extraerValorClaveJson(const String &json) {
  int p = json.indexOf("\"clave\"");
  if (p < 0) p = json.indexOf("\"Clave\"");
  if (p < 0) return "";

  int sep = json.indexOf(':', p);
  if (sep < 0) return "";

  int i = sep + 1;
  while (i < (int)json.length() && (json[i] == ' ' || json[i] == '\t')) i++;

  if (i >= (int)json.length()) return "";

  if (json[i] == '"') {
    int fin = json.indexOf('"', i + 1);
    if (fin < 0) return "";
    return json.substring(i + 1, fin);
  }

  int fin = i;
  while (fin < (int)json.length() && json[fin] != ',' && json[fin] != '}') fin++;
  return json.substring(i, fin);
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

  const char *rutas[] = {".json", "/Clave.json", "/clave.json"};
  String claveFb = "";

  for (int i = 0; i < 3; i++) {
    String body;
    String ruta = usuario + rutas[i];
    int code = httpFirebaseGet(ruta, body);

    Serial.printf("GET /%s -> HTTP %d\n", ruta.c_str(), code);

    if (code == 401 || code == 403) {
      Serial.println("Firebase bloquea lectura del usuario");
      return false;
    }

    if (code != 200) continue;
    if (body == "null" || body.length() == 0) continue;

    if (i == 0) {
      claveFb = extraerValorClaveJson(body);
    } else {
      claveFb = body;
      claveFb.trim();
      if (claveFb.startsWith("\"")) {
        claveFb.remove(0, 1);
        if (claveFb.endsWith("\"")) claveFb.remove(claveFb.length() - 1, 1);
      }
    }

    claveFb.trim();
    if (claveFb.length() == 0) continue;

    Serial.print("Clave en Firebase: [");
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

  Serial.println("USUARIO no encontrado en Firebase");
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
  Serial.println(">>> Siguiente: conectar WiFi → EEPROM solo si WiFi OK → nodos Firebase");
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
  int code = httpFirebaseGet(usuarioFirebase + ".json", body);
  return code == 200 && body.length() > 0 && body != "null";
}

void crearPlantillaTanqueFirebase() {
  Serial.println("Creando nodo tanque en Firebase: " + rutaTanqueBase);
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
    Serial.println("Creando nodo USUARIO en Firebase: " + usuarioFirebase);
    httpFirebasePut(
        usuarioFirebase + ".json",
        "{\"configurado\":\"1\",\"conectado\":\"0\"}");
  } else {
    Serial.println("Nodo USUARIO ya existe — no se duplica");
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
    Serial.println("Sin WiFi — no se guarda EEPROM ni Firebase");
    return false;
  }

  publicarDiagnostico(
      "wifi_ok",
      "WiFi OK " + WiFi.localIP().toString() + " — sincronizando Firebase...");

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
    publicarDiagnostico("error_auth", "Firebase Auth falló — revisa secrets.h");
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

  publicarDiagnostico("online", "Tarjeta en línea — nodos Firebase listos");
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
    Serial.print("WiFi ya conectado. IP: ");
    Serial.println(WiFi.localIP());
    return true;
  }

  Serial.println("Conectando WiFi: " + redWifi);
  WiFi.mode(WIFI_STA);
  WiFi.disconnect(true);
  delay(300);
  WiFi.begin(redWifi.c_str(), claveWifi.c_str());

  unsigned long inicio = millis();
  while (millis() - inicio < WIFI_TIMEOUT_MS) {
    if (WiFi.status() == WL_CONNECTED) {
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

void tokenStatusCallback(TokenInfo info) {
  if (info.status == token_status_ready) {
    Serial.println("Firebase: token listo");
    pausaFirebaseHasta = 0;
  } else if (info.status == token_status_on_request) {
    Serial.println("Firebase: solicitando token...");
  } else if (info.status == token_status_error) {
    Serial.print("Firebase AUTH error: ");
    Serial.println(info.error.message.c_str());

    String msg = info.error.message.c_str();
    String textoApp = "Firebase Auth fallo: " + msg;
    if (msg.indexOf("TOO_MANY_ATTEMPTS") >= 0) {
      pausaFirebaseHasta = millis() + 900000UL;
      textoApp = "Demasiados intentos Firebase. Espera 15 min y revisa email/password en secrets.h.";
    } else {
      pausaFirebaseHasta = millis() + 120000UL;
      textoApp = "Auth incorrecto. Crea usuario en Firebase Authentication (email/password).";
    }
    publicarDiagnostico("error_auth", textoApp);
  }
}

bool iniciarFirebase() {
  if (millis() < pausaFirebaseHasta) {
    static unsigned long ultimoAvisoPausa = 0;
    if (millis() - ultimoAvisoPausa > 30000) {
      ultimoAvisoPausa = millis();
      Serial.println("Firebase en pausa (espera antes de reintentar login)...");
    }
    return false;
  }

  if (!firebaseBeginHecho) {
    config.api_key = API_KEY;
    config.database_url = DATABASE_URL;
    config.token_status_callback = tokenStatusCallback;
    auth.user.email = USER_EMAIL;
    auth.user.password = USER_PASSWORD;

    Serial.println("Conectando Firebase...");
    Serial.println(String("DB: ") + DATABASE_URL);
    Serial.println("Usuario app: " + usuarioFirebase);
    Serial.println("Ruta tanque: " + rutaTanqueBase);
    Serial.println("Auth email: " + String(USER_EMAIL));

    Firebase.begin(&config, &auth);
    Firebase.reconnectWiFi(true);
    fbdo.setBSSLBufferSize(4096, 1024);
    firebaseBeginHecho = true;
  }

  for (int i = 0; i < 20; i++) {
    if (Firebase.ready()) {
      firebaseOk = true;
      Serial.println("Firebase conectado OK");
      publicarDiagnostico("firebase_ok", "Firebase conectado. Vinculando tanque " + tanqueId + "...");
      return true;
    }
    delay(500);
  }

  Serial.println("Firebase NO conecto (timeout 10s)");
  if (fbdo.errorReason().length() > 0) {
    Serial.print("Detalle: ");
    Serial.println(fbdo.errorReason());
  }
  pausaFirebaseHasta = millis() + 120000UL;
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
  Serial.println("setup_temperatura: no en Firebase — EEPROM local");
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
  Serial.println("setup_humedad: no en Firebase — EEPROM local");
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
  Serial.println("setup_oxigeno: no en Firebase — EEPROM local");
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
  Serial.println("setup_DST: no en Firebase — EEPROM local");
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
  Serial.println("setup_PH: no en Firebase — EEPROM local");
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
  Serial.println("setup_ORP: no en Firebase — EEPROM local");
}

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
  Serial.println("equipos/humedificador: no en Firebase — apagado local");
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
  Serial.println("equipos/nanoburbujas: no en Firebase — apagado local");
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
  Serial.println("equipos/calentador: no en Firebase — apagado local");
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
  Serial.println("equipos/recirculador: no en Firebase — apagado local");
}

bool nodoTanqueExiste() {
  if (!Firebase.ready()) return false;
  Serial.println("Buscando nodo: " + rutaTanqueBase);
  if (Firebase.RTDB.get(&fbdo, rutaTanqueBase.c_str())) {
    bool existe = fbdo.dataType() != "null" && fbdo.dataType().length() > 0;
    Serial.println(existe ? "Nodo encontrado" : "Nodo vacio/null");
    return existe;
  }
  Serial.print("Error leyendo nodo: ");
  Serial.println(fbdo.errorReason());
  return false;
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
  Serial.println("Firebase → conectado=0 (sin señal)");
}

void publicarHeartbeat() {
  if (WiFi.status() != WL_CONNECTED) {
    wifiOk = false;
    return;
  }

  if (!Firebase.ready()) {
    if (!iniciarFirebase()) return;
  }

  String ts = timestampHeartbeat();
  escribirFirebaseInterno(rutaTanqueBase + "/conectado", "1");
  escribirFirebaseInterno(rutaTanqueBase + "/ultimoHeartbeat", ts);
  escribirFirebaseInterno("/" + usuarioFirebase + "/conectado", "1");
  escribirFirebaseInterno("/" + usuarioFirebase + "/ultimoHeartbeat", ts);
  Serial.println("Heartbeat → " + ts);
}

void heartbeat() {
  publicarHeartbeat();
}

bool vincularTarjetaANodo() {
  if (!nodoTanqueExiste()) {
    Serial.println("ERROR: el nodo no existe en Firebase.");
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

void aplicarEquiposDesdeFirebase() {
  if (!Firebase.ready() || rutaTanqueBase.length() == 0) return;

  bool encender = false;

  // GPIO ON/OFF directo — si el nodo falta, fuerza apagado
  const char *gpioEquipos[] = {
      "correctorPh", "alimentador", "iluminacion", "disponible",
  };
  for (size_t i = 0; i < sizeof(gpioEquipos) / sizeof(gpioEquipos[0]); i++) {
    const char *nombre = gpioEquipos[i];
    if (leerEquipoFirebase(nombre, encender)) {
      salidasAc.aplicarEquipo(nombre, encender);
    } else {
      salidasAc.aplicarEquipo(nombre, false);
    }
  }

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

#if CONTROL_PID_HUMEDAD_ACTIVO
  // Humidificador GPIO23 — independiente de nanoburbujas GPIO14
  bool humEnc = false;
  bool humOk = false;
  bool humOn = false;
  if (leerEquipoFirebase("humedificador", humOn)) {
    humOk = true;
    if (humOn) humEnc = true;
  }
  bool resOn = false;
  if (leerEquipoFirebase("reserva", resOn)) {
    humOk = true;
    if (resOn) humEnc = true;
  }
  ControlPidHum::setActivo(humOk && humEnc);
#else
  if (leerEquipoFirebase("humedificador", encender)) {
    salidasAc.aplicarEquipo("humedificador", encender);
  } else {
    salidasAc.aplicarEquipo("humedificador", false);
  }
  if (leerEquipoFirebase("reserva", encender)) {
    salidasAc.aplicarEquipo("reserva", encender);
  } else {
    salidasAc.aplicarEquipo("reserva", false);
  }
#endif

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

#if CONTROL_PID_DST_ACTIVO
  bool recircOn = false;
  if (leerEquipoFirebase("recirculador", recircOn)) {
    ControlPidDst::setActivo(recircOn);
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
  SensorTds::iniciar();
  ControlPidDst::iniciar();
#endif
#endif
#if CONTROL_PID_ROP_ACTIVO
#if !MODO_PRUEBA_SALIDAS
  SensorRop::iniciar();
  ControlPidRop::iniciar();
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
 * Indicadores PCF8575 (P1-P3 siempre OFF en operación):
 *   P10 ON → WiFi del campo conectado
 *   P12 ON → esperando RED/clave/tanque (portal o sin Firebase)
 *   P11 ON → enviando datos (Firebase + sensores OK)
 */
void actualizarLedsEstado() {
  if (!salidasAc.pcfOk()) return;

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

  salidasAc.actualizarLedsIndicadores(wifiOn, datosOn, esperaOn, indicadorHum);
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

// ==================== SENSORES (DHT21 GPIO05, DS18B20 GPIO04; resto pendiente) ====================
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

float leerTds() {
  if (SensorTds::procedimientoLeer()) {
    return SensorTds::dstPpm();
  }
  return NAN;
}

float leerLuminosidad() {
  SensorLuminosidad::procedimientoLeer();
  return SensorLuminosidad::porcentaje();
}

float leerFlujo() {
  SensorFlujo::procedimientoLeer();
  return SensorFlujo::litrosPorMinuto();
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
  if (SensorOxigeno::valorValido(o2)) {
    guardarHistoricoSensor("oxigeno", o2);
  }
  if (SensorRop::valorValido(rop)) {
    guardarHistoricoSensor("orp", rop);
  }
  if (SensorPh::valorValido(ph)) {
    guardarHistoricoSensor("ph", ph);
  }
  if (SensorTds::valorValido(tds)) {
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

  SensorDht21::iniciar();
  SensorDs18b20::iniciar();
  SensorOxigeno::iniciar();
  SensorTds::iniciar();
  SensorPh::iniciar();
  SensorRop::iniciar();
  SensorLuminosidad::iniciar();
  SensorFlujo::iniciar();

#if MODO_PRUEBA_SALIDAS
  Serial.println(">>> MODO_PRUEBA_SALIDAS=1 — ciclo ON/OFF 5 s (pon 0 para modo normal)");
  Serial.println(">>> AVISO: salidas AC se energizan; desconecta cargas si no las quieres.");
  iniciarSalidasAc();
  return;
#endif

  if (strlen(USER_PASSWORD) == 0 || strcmp(USER_PASSWORD, "PON_AQUI_LA_CONTRASEÑA_DEL_RESET") == 0) {
    Serial.println(">>> ERROR: USER_PASSWORD vacio en secrets.h");
    Serial.println(">>> Pon la contraseña de Firebase Authentication (email/password).");
  }

  EEPROM.begin(EEPROM_SIZE);

#if BORRAR_EEPROM_AL_INICIAR
  limpiarEEPROM();
  Serial.println("EEPROM borrada (BORRAR_EEPROM_AL_INICIAR=1).");
#else
  cargarDesdeEEPROM();
#endif

  EepromControl::aplicarSetpointsAlPid();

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
  actualizarLedsEstado();
}

void servicioSensores() {
  unsigned long ahora = millis();

  if (ahora - ultimoDht21 >= AC_DHT21_MS) {
    ultimoDht21 = ahora;
    if (Firebase.ready() && rutaTanqueBase.length() > 0) {
      SensorDht21::procedimientoPublicar();
      datosSensoresActivos = true;
      actualizarLedsEstado();
    } else {
      SensorDht21::procedimientoLeer();
    }
  }

  if (ahora - ultimoDs18b20 >= AC_DS18B20_MS) {
    ultimoDs18b20 = ahora;
    if (Firebase.ready() && rutaTanqueBase.length() > 0) {
      SensorDs18b20::procedimientoPublicar();
      datosSensoresActivos = true;
      actualizarLedsEstado();
    } else {
      SensorDs18b20::procedimientoLeer();
    }
  }

  if (ahora - ultimoO2 >= AC_O2_MS) {
    ultimoO2 = ahora;
    if (Firebase.ready() && rutaTanqueBase.length() > 0) {
      SensorOxigeno::procedimientoPublicar();
      datosSensoresActivos = true;
      actualizarLedsEstado();
    } else {
      SensorOxigeno::procedimientoLeer();
    }
  }

  if (ahora - ultimoTdsPh >= AC_TDS_PH_MS) {
    ultimoTdsPh = ahora;
    if (Firebase.ready() && rutaTanqueBase.length() > 0) {
      SensorTds::procedimientoPublicar();
      SensorPh::procedimientoPublicar();
      SensorRop::procedimientoPublicar();
      SensorLuminosidad::procedimientoPublicar();
      SensorFlujo::procedimientoPublicar();
      datosSensoresActivos = true;
      actualizarLedsEstado();
    } else {
      SensorTds::procedimientoLeer();
      SensorPh::procedimientoLeer();
      SensorRop::procedimientoLeer();
      SensorLuminosidad::procedimientoLeer();
      SensorFlujo::procedimientoLeer();
    }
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
    if (SensorOxigeno::valorValido(o2)) {
      guardarHistoricoSensor5Min("oxigeno", o2);
    }
    if (SensorRop::valorValido(rop)) {
      guardarHistoricoSensor5Min("orp", rop);
    }
    if (SensorTds::valorValido(tds)) {
      guardarHistoricoSensor5Min("tds", tds);
    }
    if (SensorPh::valorValido(ph)) {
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

void loop() {
#if MODO_PRUEBA_SALIDAS
  procedimientoModoPrueba();
  return;
#endif

  if (!sistemaListo) {
    delay(100);
    return;
  }

  monitorearWiFi();
  servicioSensores();
#if CONTROL_PID_TEMP_ACTIVO
  ControlPidTemp::procedimientoDesdeLoop();
#endif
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
    if (!wifiOk) return;
  }

  unsigned long ahora = millis();

  if (ahora - ultimoHeartbeat >= HEARTBEAT_MS) {
    ultimoHeartbeat = ahora;
    heartbeat();
  }

  if (ahora - ultimoHistorico >= HISTORICO_INTERVAL_MS) {
    ultimoHistorico = ahora;
    publicarHistorico();
  }

  if (ahora - ultimoEquipos >= EQUIPOS_INTERVAL_MS) {
    ultimoEquipos = ahora;
    aplicarEquiposDesdeFirebase();
#if CONTROL_PID_TEMP_ACTIVO
    leerSetupTemperaturaDesdeFirebase();
#endif
#if CONTROL_PID_HUMEDAD_ACTIVO
    leerSetupHumedadDesdeFirebase();
#endif
#if CONTROL_PID_OXIGENO_ACTIVO
    leerSetupOxigenoDesdeFirebase();
#endif
    leerSetupDstDesdeFirebase();
    leerSetupPhDesdeFirebase();
    leerSetupRopDesdeFirebase();
    actualizarLedsEstado();
  }

  delay(50);
}
