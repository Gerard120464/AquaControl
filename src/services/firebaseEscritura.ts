import {
  ref,
  remove,
  set,
  update,
  type DatabaseReference,
} from "firebase/database";
import { obtenerDatabase } from "../config/firebase";
import type { NodoTanqueFirebase } from "../types/firebaseNodos";

/**
 * La app solo escribe nodos que el usuario edita explícitamente.
 * Sensores, heartbeat e histórico los escribe la ESP32.
 */
const SEGMENTOS_SOLO_ESP32 = new Set([
  "oxigeno",
  "tds",
  "ph",
  "orp",
  "temperatura",
  "temperaturaExterna",
  "flujo",
  "humedad",
  "luminosidad",
  "turbidez",
  "humedadSuelo",
  "conectado",
  "ultimoHeartbeat",
  "historico",
  "diagnostico",
  "registro",
  "ec",
  "nh4",
]);

/** Claves permitidas en /TANQUES/{id}/ (raíz del tanque). */
const CLAVES_RAIZ_TANQUE_APP = new Set([
  "numero",
  "nombre",
  "enUso",
  "estado",
  "nitritos",
  "nitratos",
  "amoniaco",
  "alimentacion",
  "setup_temperatura",
  "setup_humedad",
  "setup_oxigeno",
  "setup_DST",
  "setup_PH",
  "setup_ORP",
  "controlActualizado",
  "equiposActualizado",
  "variablesUsuarioActualizado",
  "produccionActualizado",
  "especie",
  "especieActualizado",
]);

const CLAVES_EQUIPO_APP = new Set([
  "calentador",
  "humedificador",
  "nanoburbujas",
  "recirculador",
  "correctorPh",
  "alimentador",
  "iluminacion",
  "reserva",
]);

const CLAVES_PRODUCCION_APP = new Set([
  "biomasa",
  "peces",
  "pesoPromedio",
  "conversion",
  "semanas",
]);

function segmentosRuta(rutaRelativa: string): string[] {
  return rutaRelativa.replace(/^\/+/, "").split("/").filter(Boolean);
}

function indiceTanque(segmentos: string[]): number {
  return segmentos.indexOf("TANQUES");
}

function validarSegmentoTanque(segmentos: string[]): void {
  const idx = indiceTanque(segmentos);
  if (idx < 0 || idx + 1 >= segmentos.length) return;

  const resto = segmentos.slice(idx + 2);

  if (resto.length === 0) {
    throw new Error("La app no puede reemplazar un tanque completo.");
  }

  if (resto.length === 1) {
    const clave = resto[0]!;
    if (!CLAVES_RAIZ_TANQUE_APP.has(clave)) {
      throw new Error(
        `La app no puede escribir /${clave} en el tanque (clave no permitida).`,
      );
    }
    return;
  }

  if (resto[0] === "equipos" && resto.length === 2) {
    if (!CLAVES_EQUIPO_APP.has(resto[1]!)) {
      throw new Error(`Equipo no reconocido: ${resto[1]}`);
    }
    return;
  }

  if (resto[0] === "produccion") {
    if (resto.length === 1) return;
    if (resto.length === 2 && CLAVES_PRODUCCION_APP.has(resto[1]!)) return;
  }

  throw new Error(
    `Ruta de escritura no permitida para la app: /${resto.join("/")}`,
  );
}

/** Bloquea escrituras de la app en rutas reservadas a la tarjeta ESP32. */
export function validarEscrituraApp(rutaRelativa: string): void {
  const segmentos = segmentosRuta(rutaRelativa);
  for (const seg of segmentos) {
    if (SEGMENTOS_SOLO_ESP32.has(seg)) {
      throw new Error(
        `La app no puede modificar /${seg} en Firebase (solo la ESP32).`,
      );
    }
  }

  validarSegmentoTanque(segmentos);
}

function registrarEscritura(metodo: string, ruta: string, datos?: unknown): void {
  console.info(`[AquaControl · ESCRITURA APP] ${metodo}`, ruta, datos ?? "");
}

function refDb(rutaRelativa: string): DatabaseReference {
  const db = obtenerDatabase();
  if (!db) throw new Error("Firebase no configurado");
  return ref(db, rutaRelativa);
}

export async function escrituraAppSet(
  rutaRelativa: string,
  valor: unknown,
): Promise<void> {
  validarEscrituraApp(rutaRelativa);
  registrarEscritura("set", rutaRelativa, valor);
  await set(refDb(rutaRelativa), valor);
}

export async function escrituraAppUpdate(
  rutaRelativa: string,
  patch: Record<string, unknown>,
): Promise<void> {
  const base = rutaRelativa.replace(/\/+$/, "");
  for (const clave of Object.keys(patch)) {
    validarEscrituraApp(`${base}/${clave}`);
  }
  registrarEscritura("update", rutaRelativa, patch);
  await update(refDb(rutaRelativa), patch);
}

export async function escrituraAppRemove(rutaRelativa: string): Promise<void> {
  validarEscrituraApp(rutaRelativa);
  registrarEscritura("remove", rutaRelativa);
  await remove(refDb(rutaRelativa));
}

/** Creación inicial de tanque (Configuración / ESP32). Solo metadatos, sin sensores. */
export async function escrituraAppSetTanqueNuevo(
  rutaTanque: string,
  nodo: NodoTanqueFirebase | Record<string, unknown>,
): Promise<void> {
  for (const clave of Object.keys(nodo)) {
    if (SEGMENTOS_SOLO_ESP32.has(clave)) {
      throw new Error(`La app no puede inicializar /${clave} (solo la ESP32).`);
    }
  }
  registrarEscritura("set (tanque nuevo)", rutaTanque, nodo);
  await set(refDb(rutaTanque), nodo);
}

export async function escrituraAppSetTanques(
  rutaTanques: string,
  payload: Record<string, NodoTanqueFirebase | Record<string, unknown>>,
): Promise<void> {
  for (const nodo of Object.values(payload)) {
    for (const clave of Object.keys(nodo)) {
      if (SEGMENTOS_SOLO_ESP32.has(clave)) {
        throw new Error(`La app no puede inicializar /${clave} (solo la ESP32).`);
      }
    }
  }
  registrarEscritura("set (tanques)", rutaTanques, Object.keys(payload));
  await set(refDb(rutaTanques), payload);
}

export async function escrituraAppUpdateUsuario(
  rutaUsuario: string,
  patch: Record<string, unknown>,
): Promise<void> {
  registrarEscritura("update (usuario)", rutaUsuario, patch);
  await update(refDb(rutaUsuario), patch);
}
