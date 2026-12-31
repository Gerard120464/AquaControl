import { get, ref } from "firebase/database";
import { obtenerDatabase } from "../config/firebase";
import type { NodoTanqueFirebase } from "../types/firebaseNodos";
import { tarjetaEnLinea } from "../utils/conexionTarjeta";
import {
  escrituraAppRemove,
  escrituraAppSetTanqueNuevo,
  escrituraAppSetTanques,
  escrituraAppUpdateUsuario,
} from "./firebaseEscritura";
import { asegurarAccesoApp, marcarConfigurado } from "./usuarioService";

export function idTanque(numero: number): string {
  return `T-${String(numero).padStart(2, "0")}`;
}

export function numeroDesdeIdTanque(id: string): number {
  const match = id.match(/^T-(\d+)$/i);
  return match ? Number(match[1]) : 0;
}

export function plantillaTanque(numero: number): NodoTanqueFirebase {
  const id = idTanque(numero);
  return {
    numero,
    nombre: id,
    enUso: true,
    estado: "normal",
    conectado: "0",
    /* Sensores y setup_* los crea la ESP32 al conectar — la app no los escribe */
    nitritos: 0,
    nitratos: 0,
    amoniaco: 0,
    alimentacion: 0,
    equipos: {
      calentador: "apagado",
      humedificador: "apagado",
      nanoburbujas: "apagado",
      recirculador: "apagado",
      correctorPh: "apagado",
      alimentador: "apagado",
      iluminacion: "apagado",
      reserva: "apagado",
    },
    produccion: {
      biomasa: 0,
      peces: 0,
      pesoPromedio: 0,
      conversion: 0,
      semanas: 0,
    },
  };
}

export async function listarIdsTanques(usuario: string): Promise<string[]> {
  const db = obtenerDatabase();
  if (!db) return [];

  const snapshot = await get(ref(db, `${usuario}/TANQUES`));
  if (!snapshot.exists()) return [];

  return Object.keys(snapshot.val() as Record<string, unknown>).sort(
    (a, b) => numeroDesdeIdTanque(a) - numeroDesdeIdTanque(b),
  );
}

/**
 * Crea T-01 … T-N y variables en Firebase.
 * Solo si USUARIO + clave coinciden con lo registrado en Firebase.
 */
export async function crearTanquesIniciales(
  usuario: string,
  clave: string,
  cantidad: number,
): Promise<string[]> {
  const db = obtenerDatabase();
  if (!db) throw new Error("Firebase no configurado");
  await asegurarAccesoApp(usuario, clave);

  if (cantidad < 1 || cantidad > 24) {
    throw new Error("El número de tanques debe estar entre 1 y 24");
  }

  const existentes = await listarIdsTanques(usuario);
  if (existentes.length > 0) {
    throw new Error("Ya existen tanques. Usa Tanque (+) para agregar más.");
  }

  const ids: string[] = [];
  const payload: Record<string, NodoTanqueFirebase> = {};

  for (let i = 1; i <= cantidad; i++) {
    const id = idTanque(i);
    ids.push(id);
    payload[id] = plantillaTanque(i);
  }

  await escrituraAppSetTanques(`${usuario}/TANQUES`, payload);
  await escrituraAppUpdateUsuario(usuario, { configurado: true, conectado: "0" });
  await marcarConfigurado(usuario);

  return ids;
}

/** Crea el tanque T-0N si aún no existe (p. ej. al configurar tarjeta nueva). */
export async function crearTanqueSiFalta(
  usuario: string,
  clave: string,
  numero: number,
): Promise<string> {
  const db = obtenerDatabase();
  if (!db) throw new Error("Firebase no configurado");
  await asegurarAccesoApp(usuario, clave);

  const id = idTanque(numero);
  const existente = await leerNodoTanque(usuario, id);
  if (existente) return id;

  await escrituraAppSetTanqueNuevo(`${usuario}/TANQUES/${id}`, plantillaTanque(numero));
  return id;
}

/** Agrega un tanque nuevo (Tanque +). Requiere USUARIO + clave válidos. */
export async function agregarTanque(
  usuario: string,
  clave: string,
): Promise<string> {
  const db = obtenerDatabase();
  if (!db) throw new Error("Firebase no configurado");
  await asegurarAccesoApp(usuario, clave);

  const existentes = await listarIdsTanques(usuario);
  const siguiente =
    existentes.reduce(
      (max, id) => Math.max(max, numeroDesdeIdTanque(id)),
      0,
    ) + 1;

  const id = idTanque(siguiente);
  await escrituraAppSetTanqueNuevo(`${usuario}/TANQUES/${id}`, plantillaTanque(siguiente));
  return id;
}

/** Tanque sin tarjeta vinculada y sin lecturas de sensores de la ESP32. */
export function esTanqueVacio(nodo: NodoTanqueFirebase): boolean {
  if (tarjetaEnLinea(nodo)) return false;

  if (nodo.registro && Object.keys(nodo.registro).length > 0) return false;

  const camposEsp32: (keyof NodoTanqueFirebase)[] = [
    "oxigeno",
    "tds",
    "ph",
    "temperatura",
    "temperaturaExterna",
    "flujo",
    "humedad",
    "orp",
    "luminosidad",
    "turbidez",
  ];

  for (const campo of camposEsp32) {
    const valor = nodo[campo];
    if (valor === undefined || valor === null) continue;
    if (Number(valor) !== 0) return false;
  }

  return true;
}

export async function leerNodoTanque(
  usuario: string,
  tanqueId: string,
): Promise<NodoTanqueFirebase | null> {
  const db = obtenerDatabase();
  if (!db) return null;

  const snapshot = await get(ref(db, `${usuario}/TANQUES/${tanqueId}`));
  if (!snapshot.exists()) return null;
  return snapshot.val() as NodoTanqueFirebase;
}

export async function evaluarEliminacionTanque(
  usuario: string,
  tanqueId: string,
): Promise<{ puede: true } | { puede: false; motivo: string }> {
  const nodo = await leerNodoTanque(usuario, tanqueId);
  if (!nodo) {
    return { puede: false, motivo: "El tanque no existe en Firebase." };
  }

  if (!esTanqueVacio(nodo)) {
    return {
      puede: false,
      motivo:
        "No se puede borrar: tiene tarjeta vinculada o datos de sensores. Solo tanques vacíos.",
    };
  }

  const todos = await listarIdsTanques(usuario);
  if (todos.length <= 1) {
    return {
      puede: false,
      motivo: "Debe quedar al menos un tanque en la instalación.",
    };
  }

  return { puede: true };
}

/** Elimina un tanque vacío (sin tarjeta ni datos). Requiere USUARIO + clave válidos. */
export async function eliminarTanque(
  usuario: string,
  clave: string,
  tanqueId: string,
): Promise<void> {
  const db = obtenerDatabase();
  if (!db) throw new Error("Firebase no configurado");

  await asegurarAccesoApp(usuario, clave);

  const evaluacion = await evaluarEliminacionTanque(usuario, tanqueId);
  if (!evaluacion.puede) {
    throw new Error(evaluacion.motivo);
  }

  await escrituraAppRemove(`${usuario}/TANQUES/${tanqueId}`);
}
