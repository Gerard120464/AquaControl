import { obtenerDatabase } from "../config/firebase";
import type { EspecieCultivo } from "../constants/especiesCultivo";
import { escrituraAppUpdate } from "./firebaseEscritura";
import { asegurarAccesoApp } from "./usuarioService";

export async function guardarEspecieTanque(
  usuario: string,
  clave: string,
  tanqueId: string,
  especie: EspecieCultivo | "",
): Promise<void> {
  const db = obtenerDatabase();
  if (!db) throw new Error("Firebase no configurado");

  await asegurarAccesoApp(usuario, clave);

  const base = `${usuario}/TANQUES/${tanqueId}`;
  await escrituraAppUpdate(base, {
    especie: especie || null,
    especieActualizado: new Date().toISOString(),
  });
}
