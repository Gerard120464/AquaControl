import { obtenerDatabase } from "../config/firebase";
import type { ClaveVariableUsuario } from "../constants/variablesTanque";
import type { VariablesUsuario } from "../types/tanque";
import { escrituraAppSet, escrituraAppUpdate } from "./firebaseEscritura";
import { asegurarAccesoApp } from "./usuarioService";

export async function guardarVariablesUsuario(
  usuario: string,
  clave: string,
  tanqueId: string,
  valores: VariablesUsuario,
): Promise<void> {
  const db = obtenerDatabase();
  if (!db) throw new Error("Firebase no configurado");

  await asegurarAccesoApp(usuario, clave);

  const base = `${usuario}/TANQUES/${tanqueId}`;

  await escrituraAppUpdate(base, {
    nitritos: valores.nitritos,
    nitratos: valores.nitratos,
    amoniaco: valores.amoniaco,
    variablesUsuarioActualizado: new Date().toISOString(),
  });
}

/** Actualiza una sola variable manual sin pisar las demás en Firebase. */
export async function guardarVariableUsuario(
  usuario: string,
  clave: string,
  tanqueId: string,
  key: ClaveVariableUsuario,
  valor: number,
): Promise<void> {
  const db = obtenerDatabase();
  if (!db) throw new Error("Firebase no configurado");

  await asegurarAccesoApp(usuario, clave);

  const base = `${usuario}/TANQUES/${tanqueId}`;

  await escrituraAppSet(`${base}/${key}`, valor);
  await escrituraAppUpdate(base, {
    variablesUsuarioActualizado: new Date().toISOString(),
  });
}
