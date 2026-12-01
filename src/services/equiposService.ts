import { obtenerDatabase } from "../config/firebase";
import type { ClaveEquipo } from "../types/tanque";
import { estadoEquipoParaFirebase } from "../utils/estadoEquipo";
import { escrituraAppSet, escrituraAppUpdate } from "./firebaseEscritura";
import { asegurarAccesoApp } from "./usuarioService";

export async function guardarEstadoEquipo(
  usuario: string,
  clave: string,
  tanqueId: string,
  equipo: ClaveEquipo,
  encendido: boolean,
): Promise<void> {
  const db = obtenerDatabase();
  if (!db) throw new Error("Firebase no configurado");

  await asegurarAccesoApp(usuario, clave);

  const base = `${usuario}/TANQUES/${tanqueId}`;
  const estado = estadoEquipoParaFirebase(encendido);

  await escrituraAppSet(`${base}/equipos/${equipo}`, estado);
  await escrituraAppUpdate(base, {
    equiposActualizado: new Date().toISOString(),
  });
}
