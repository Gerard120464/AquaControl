import { obtenerDatabase } from "../config/firebase";
import type { ConfiguracionTarjeta } from "../types/conexion";
import {
  PORTAL_BASE,
  lineaRedClaveTanque,
  urlPortalAplicar,
} from "../types/portalEsp32";
import { idTanque } from "./tanquesAdminService";
import type { NodoTanqueFirebase } from "../types/firebaseNodos";
import { tarjetaEnLinea } from "../utils/conexionTarjeta";
import { get, ref } from "firebase/database";

export type ResultadoEnvioTarjeta =
  | {
      ok: true;
      modo: "auto_pc" | "wifi" | "wifi_navegacion";
      mensaje: string;
      url?: string;
    }
  | { ok: false; error: string };

/**
 * Envío a la tarjeta.
 * En PC con `npm run dev`: el sistema cambia a AquaControl-Setup, envía y
 * restaura el WiFi anterior (sin intervención del usuario).
 */
export async function enviarConfiguracionTarjetaBluetooth(
  config: ConfiguracionTarjeta,
): Promise<ResultadoEnvioTarjeta> {
  return enviarConfiguracionPortalWifi(config);
}

export async function enviarConfiguracionPortalWifi(
  config: ConfiguracionTarjeta,
): Promise<ResultadoEnvioTarjeta> {
  const linea = lineaRedClaveTanque(
    config.red,
    config.claveWifi,
    config.numeroTanque,
  );
  const url = urlPortalAplicar(linea);

  // 1) Puente automático en el PC (Vite): cambia WiFi, envía, restaura
  try {
    const ctrl = new AbortController();
    const timer = window.setTimeout(() => ctrl.abort(), 90_000);
    const res = await fetch("/api/enviar-tarjeta", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({
        red: config.red.trim(),
        claveWifi: config.claveWifi.trim(),
        numeroTanque: config.numeroTanque,
      }),
      signal: ctrl.signal,
    });
    window.clearTimeout(timer);

    const data = (await res.json()) as {
      ok?: boolean;
      mensaje?: string;
      error?: string;
    };

    if (res.ok && data.ok) {
      return {
        ok: true,
        modo: "auto_pc",
        mensaje:
          data.mensaje ||
          `Enviado automáticamente a la tarjeta. Conectará a «${config.red}».`,
        url,
      };
    }

    if (data.error) {
      // Si el puente existe pero falló (tarjeta apagada), no abrir pestaña al azar
      return { ok: false, error: data.error };
    }
  } catch {
    // Sin puente (app publicada en GitHub Pages, etc.) → intento directo
  }

  // 2) Ya estás en AquaControl-Setup: HTTP directo
  try {
    const ctrl = new AbortController();
    const timer = window.setTimeout(() => ctrl.abort(), 6_000);
    const res = await fetch(url, {
      method: "GET",
      mode: "cors",
      cache: "no-store",
      signal: ctrl.signal,
    });
    window.clearTimeout(timer);

    if (res.ok) {
      return {
        ok: true,
        modo: "wifi",
        url,
        mensaje: `Enviado a ${PORTAL_BASE}. La tarjeta conectará a «${config.red}».`,
      };
    }
  } catch {
    /* portal no alcanzable */
  }

  return {
    ok: false,
    error:
      "No se pudo enviar a la tarjeta. Usa la app en el PC con «npm run dev» " +
      "(envío automático) y enciende la tarjeta en modo portal. " +
      `Portal: ${PORTAL_BASE}`,
  };
}

export async function esperarTarjetaEnLinea(
  usuario: string,
  numeroTanque: number,
  opciones?: { timeoutMs?: number; intervaloMs?: number },
): Promise<boolean> {
  const db = obtenerDatabase();
  if (!db) return false;

  const tanqueId = idTanque(numeroTanque);
  const timeoutMs = opciones?.timeoutMs ?? 90_000;
  const intervaloMs = opciones?.intervaloMs ?? 2_000;
  const inicio = Date.now();
  const ruta = `${usuario}/TANQUES/${tanqueId}`;

  while (Date.now() - inicio < timeoutMs) {
    const snapshot = await get(ref(db, ruta));
    const nodo = snapshot.val() as NodoTanqueFirebase | null;
    if (nodo && tarjetaEnLinea(nodo)) return true;
    await esperar(intervaloMs);
  }

  return false;
}

function esperar(ms: number): Promise<void> {
  return new Promise((resolve) => setTimeout(resolve, ms));
}
