/**
 * Puente local PC ↔ portal ESP32.
 * Windows: guarda red → AquaControl-Setup (interfaz 2.4 GHz) → /aplicar → restaura WiFi.
 */
import type { Plugin } from "vite";
import { execFile } from "node:child_process";
import { promisify } from "node:util";
import { writeFile, unlink } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";

const execFileAsync = promisify(execFile);

const PORTAL_SSID = "AquaControl-Setup";
const PORTAL_PASS = "aquacontrol";
const PORTAL_APLICAR = "http://192.168.4.1/aplicar";

type BodyEnvio = {
  red?: string;
  claveWifi?: string;
  numeroTanque?: number;
};

type InterfazWifi = {
  nombre: string;
  ssid: string;
  banda: string;
};

function sleep(ms: number) {
  return new Promise((r) => setTimeout(r, ms));
}

async function netsh(...args: string[]): Promise<string> {
  try {
    const { stdout, stderr } = await execFileAsync("netsh", args, {
      windowsHide: true,
      encoding: "utf8",
      timeout: 45_000,
    });
    return `${stdout || ""}${stderr || ""}`.trim();
  } catch (e: unknown) {
    const err = e as { stdout?: string; stderr?: string; message?: string };
    const detalle = `${err.stdout || ""}${err.stderr || ""}`.trim();
    throw new Error(detalle || err.message || "netsh falló");
  }
}

function parsearInterfaces(out: string): InterfazWifi[] {
  const bloques = out.split(/\r?\n\r?\n/);
  const lista: InterfazWifi[] = [];

  for (const bloque of bloques) {
    const nombre = bloque.match(/^\s*Nombre\s*:\s*(.+)$/im)?.[1]?.trim();
    if (!nombre) continue;
    const ssid = bloque.match(/^\s*SSID\s*:\s*(.+)$/im)?.[1]?.trim() || "";
    const banda =
      bloque.match(/^\s*Banda\s*:\s*(.+)$/im)?.[1]?.trim() ||
      bloque.match(/^\s*Band\s*:\s*(.+)$/im)?.[1]?.trim() ||
      "";
    lista.push({ nombre, ssid, banda });
  }

  return lista;
}

/** Preferir adaptador 2.4 GHz (portal ESP32). */
async function obtenerInterfazPortal(): Promise<string> {
  const out = await netsh("wlan", "show", "interfaces");
  const interfaces = parsearInterfaces(out);
  if (interfaces.length === 0) {
    throw new Error("No hay adaptador WiFi en este PC.");
  }

  const banda24 = interfaces.find((i) => /2[,.]4/i.test(i.banda));
  if (banda24) return banda24.nombre;

  const sin5g = interfaces.find((i) => !/5\s*GHz|5GHz/i.test(i.banda));
  return sin5g?.nombre || interfaces[0].nombre;
}

async function obtenerSsidEnInterfaz(interfaz: string): Promise<string> {
  const out = await netsh("wlan", "show", "interfaces");
  const interfaces = parsearInterfaces(out);
  const actual = interfaces.find((i) => i.nombre === interfaz);
  const ssid = actual?.ssid?.trim() || "";
  if (!ssid || /^AquaControl-Setup$/i.test(ssid)) return "";
  return ssid;
}

async function asegurarPerfilPortal(interfaz: string): Promise<void> {
  try {
    await netsh("wlan", "delete", "profile", `name=${PORTAL_SSID}`, `interface=${interfaz}`);
  } catch {
    /* puede no existir */
  }

  const xml = `<?xml version="1.0"?>
<WLANProfile xmlns="http://www.microsoft.com/networking/WLAN/profile/v1">
  <name>${PORTAL_SSID}</name>
  <SSIDConfig>
    <SSID>
      <name>${PORTAL_SSID}</name>
    </SSID>
  </SSIDConfig>
  <connectionType>ESS</connectionType>
  <connectionMode>manual</connectionMode>
  <MSM>
    <security>
      <authEncryption>
        <authentication>WPA2PSK</authentication>
        <encryption>AES</encryption>
        <useOneX>false</useOneX>
      </authEncryption>
      <sharedKey>
        <keyType>passPhrase</keyType>
        <protected>false</protected>
        <keyMaterial>${PORTAL_PASS}</keyMaterial>
      </sharedKey>
    </security>
  </MSM>
</WLANProfile>`;

  const ruta = join(tmpdir(), `aquacontrol-portal-${Date.now()}.xml`);
  try {
    await writeFile(ruta, xml, "utf8");
    await netsh(
      "wlan",
      "add",
      "profile",
      `filename=${ruta}`,
      `interface=${interfaz}`,
      "user=current",
    );
  } finally {
    try {
      await unlink(ruta);
    } catch {
      /* ignore */
    }
  }
}

async function conectarWifi(
  ssid: string,
  interfaz: string,
  intentos = 4,
): Promise<void> {
  let ultimoError = "";

  for (let i = 0; i < intentos; i++) {
    try {
      const out = await netsh(
        "wlan",
        "connect",
        `name=${ssid}`,
        `ssid=${ssid}`,
        `interface=${interfaz}`,
      );
      if (/complet/i.test(out) || /success/i.test(out) || out.length === 0) {
        await sleep(2_500);
        const actual = await obtenerSsidEnInterfaz(interfaz);
        if (actual === ssid || /^AquaControl-Setup$/i.test(ssid)) {
          if (/^AquaControl-Setup$/i.test(ssid) || actual === ssid) return;
        }
        if (/^AquaControl-Setup$/i.test(ssid)) {
          // A veces netsh responde OK antes de cambiar SSID visible
          await sleep(1_500);
          return;
        }
      }
      ultimoError = out || "Sin respuesta de netsh";
    } catch (e) {
      ultimoError = e instanceof Error ? e.message : String(e);
    }
    await sleep(1_500);
  }

  throw new Error(
    `No se pudo conectar a «${ssid}» (${interfaz}). ${ultimoError} ` +
      `¿Tarjeta encendida con portal AquaControl-Setup?`,
  );
}

async function esperarPortal(maxMs = 30_000): Promise<boolean> {
  const inicio = Date.now();
  while (Date.now() - inicio < maxMs) {
    try {
      const ctrl = new AbortController();
      const t = setTimeout(() => ctrl.abort(), 3_000);
      const res = await fetch("http://192.168.4.1/", {
        signal: ctrl.signal,
        cache: "no-store",
      });
      clearTimeout(t);
      if (res.ok) return true;
    } catch {
      /* aún no */
    }
    await sleep(1_000);
  }
  return false;
}

async function enviarLinea(linea: string): Promise<{ ok: boolean; detalle: string }> {
  const url = `${PORTAL_APLICAR}?linea=${encodeURIComponent(linea)}`;
  try {
    const ctrl = new AbortController();
    const t = setTimeout(() => ctrl.abort(), 10_000);
    const res = await fetch(url, { signal: ctrl.signal, cache: "no-store" });
    clearTimeout(t);
    const texto = await res.text().catch(() => "");
    return {
      ok: res.ok,
      detalle: res.ok ? texto.trim() || "OK" : `HTTP ${res.status} ${texto}`.trim(),
    };
  } catch (e) {
    return {
      ok: false,
      detalle: e instanceof Error ? e.message : "Sin respuesta del portal",
    };
  }
}

async function enviarAutomatico(body: BodyEnvio) {
  const red = String(body.red || "").trim();
  const claveWifi = String(body.claveWifi || "").trim();
  const numeroTanque = Number(body.numeroTanque);

  if (!red || !claveWifi || !Number.isInteger(numeroTanque) || numeroTanque < 1) {
    return { ok: false as const, error: "Faltan RED, clave WiFi o tanque." };
  }

  if (process.platform !== "win32") {
    return {
      ok: false as const,
      error: "El envío automático WiFi solo está disponible en Windows (PC).",
    };
  }

  const linea = `${red},${claveWifi},${numeroTanque}`;
  let interfaz = "";
  let ssidAnterior = "";

  try {
    interfaz = await obtenerInterfazPortal();
    ssidAnterior = await obtenerSsidEnInterfaz(interfaz);

    await asegurarPerfilPortal(interfaz);
    await conectarWifi(PORTAL_SSID, interfaz);

    const portalOk = await esperarPortal();
    if (!portalOk) {
      return {
        ok: false as const,
        error:
          "Conectado al WiFi de la tarjeta pero el portal no responde. " +
          "Flashea el firmware con /aplicar y reinicia la tarjeta.",
        ssidAnterior,
        interfaz,
      };
    }

    const envio = await enviarLinea(linea);
    if (!envio.ok) {
      return {
        ok: false as const,
        error:
          envio.detalle.includes("404") || envio.detalle.includes("Not Found")
            ? "La tarjeta no tiene firmware nuevo (/aplicar). Sube el sketch actualizado."
            : `Portal respondió error: ${envio.detalle}`,
        ssidAnterior,
        interfaz,
      };
    }

    return {
      ok: true as const,
      mensaje: `Datos enviados a la tarjeta (tanque ${numeroTanque}). Conectará a «${red}».`,
      linea,
      ssidAnterior,
      interfaz,
    };
  } catch (e) {
    return {
      ok: false as const,
      error: e instanceof Error ? e.message : "Error en puente WiFi",
      ssidAnterior,
      interfaz,
    };
  } finally {
    if (ssidAnterior && interfaz) {
      try {
        await conectarWifi(ssidAnterior, interfaz, 3);
      } catch {
        /* el usuario puede volver manualmente */
      }
    }
  }
}

export function puenteEsp32WifiPlugin(): Plugin {
  return {
    name: "aquacontrol-puente-esp32-wifi",
    configureServer(server) {
      server.middlewares.use(async (req, res, next) => {
        if (!req.url?.startsWith("/api/enviar-tarjeta")) {
          next();
          return;
        }

        if (req.method === "OPTIONS") {
          res.statusCode = 204;
          res.setHeader("Access-Control-Allow-Origin", "*");
          res.setHeader("Access-Control-Allow-Methods", "POST, OPTIONS");
          res.setHeader("Access-Control-Allow-Headers", "Content-Type");
          res.end();
          return;
        }

        if (req.method !== "POST") {
          res.statusCode = 405;
          res.setHeader("Content-Type", "application/json");
          res.end(JSON.stringify({ ok: false, error: "POST requerido" }));
          return;
        }

        const chunks: Buffer[] = [];
        for await (const chunk of req) {
          chunks.push(Buffer.isBuffer(chunk) ? chunk : Buffer.from(chunk));
        }

        let body: BodyEnvio = {};
        try {
          body = JSON.parse(Buffer.concat(chunks).toString("utf8") || "{}") as BodyEnvio;
        } catch {
          res.statusCode = 400;
          res.setHeader("Content-Type", "application/json");
          res.end(JSON.stringify({ ok: false, error: "JSON inválido" }));
          return;
        }

        try {
          const resultado = await enviarAutomatico(body);
          res.statusCode = resultado.ok ? 200 : 502;
          res.setHeader("Content-Type", "application/json");
          res.setHeader("Access-Control-Allow-Origin", "*");
          res.end(JSON.stringify(resultado));
        } catch (e) {
          res.statusCode = 500;
          res.setHeader("Content-Type", "application/json");
          res.end(
            JSON.stringify({
              ok: false,
              error: e instanceof Error ? e.message : "Error en puente WiFi",
            }),
          );
        }
      });
    },
  };
}
