import type { ConfiguracionTarjeta } from "./conexion";
import { formatearMensajeConfigTarjeta } from "./protocoloAquaControl";

export const PORTAL_SSID = "AquaControl-Setup";
export const PORTAL_PASS = "aquacontrol";
export const PORTAL_IP = "192.168.4.1";
export const PORTAL_BASE = `http://${PORTAL_IP}`;

/** Formato corto que acepta el sketch: RED,CLAVE_WIFI,TANQUE */
export function lineaRedClaveTanque(
  red: string,
  claveWifi: string,
  numeroTanque: number,
): string {
  return `${red.trim()},${claveWifi.trim()},${numeroTanque}`;
}

/** Línea completa con USUARIO y clave app */
export function lineaConfigTarjeta(config: ConfiguracionTarjeta): string {
  return formatearMensajeConfigTarjeta({
    red: config.red,
    claveWifi: config.claveWifi,
    usuario: config.usuario,
    claveApp: config.claveApp,
    numeroTanque: config.numeroTanque,
  });
}

/** URL del portal para enviar por WiFi local (GET /aplicar?linea=...) */
export function urlPortalAplicar(linea: string): string {
  return `${PORTAL_BASE}/aplicar?linea=${encodeURIComponent(linea.trim())}`;
}
