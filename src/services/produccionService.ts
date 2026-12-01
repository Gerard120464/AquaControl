import { obtenerDatabase } from "../config/firebase";
import type { ClaveVariableProduccion } from "../constants/variablesTanque";
import { calcularBiomasaKg } from "../constants/variablesTanque";
import type { ProduccionTanque } from "../types/tanque";
import { escrituraAppUpdate } from "./firebaseEscritura";
import { asegurarAccesoApp } from "./usuarioService";

export async function guardarProduccion(
  usuario: string,
  clave: string,
  tanqueId: string,
  valores: ProduccionTanque,
): Promise<void> {
  const db = obtenerDatabase();
  if (!db) throw new Error("Firebase no configurado");

  await asegurarAccesoApp(usuario, clave);

  const base = `${usuario}/TANQUES/${tanqueId}`;

  await escrituraAppUpdate(`${base}/produccion`, {
    biomasa: calcularBiomasaKg(valores.peces, valores.pesoPromedio),
    peces: valores.peces,
    pesoPromedio: valores.pesoPromedio,
    semanas: valores.semanas,
  });
  await escrituraAppUpdate(base, {
    produccionActualizado: new Date().toISOString(),
  });
}

/** Actualiza una sola variable de producción sin pisar las demás. */
export async function guardarVariableProduccion(
  usuario: string,
  clave: string,
  tanqueId: string,
  key: ClaveVariableProduccion,
  valor: number,
  contexto?: Pick<ProduccionTanque, "peces" | "pesoPromedio">,
): Promise<void> {
  const db = obtenerDatabase();
  if (!db) throw new Error("Firebase no configurado");

  await asegurarAccesoApp(usuario, clave);

  const base = `${usuario}/TANQUES/${tanqueId}`;

  const datos: Partial<ProduccionTanque> = { [key]: valor };

  if (key === "peces" || key === "pesoPromedio") {
    const peces = key === "peces" ? valor : (contexto?.peces ?? 0);
    const pesoPromedio =
      key === "pesoPromedio" ? valor : (contexto?.pesoPromedio ?? 0);
    datos.biomasa = calcularBiomasaKg(peces, pesoPromedio);
  }

  await escrituraAppUpdate(`${base}/produccion`, datos);
  await escrituraAppUpdate(base, {
    produccionActualizado: new Date().toISOString(),
  });
}
