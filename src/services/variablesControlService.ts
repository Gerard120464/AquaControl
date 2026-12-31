import { obtenerDatabase } from "../config/firebase";
import {
  VARIABLES_CONTROL,
  type ClaveVariableControl,
} from "../constants/variablesTanque";
import type { VariablesControl } from "../types/tanque";
import { escrituraAppSet, escrituraAppUpdate } from "./firebaseEscritura";
import { asegurarAccesoApp } from "./usuarioService";

function limitar(valor: number, min: number, max: number): number {
  return Math.min(max, Math.max(min, valor));
}

function limitarSegunMeta(
  key: ClaveVariableControl,
  valor: number,
): number {
  const meta = VARIABLES_CONTROL.find((item) => item.key === key);
  if (!meta) return valor;
  return limitar(valor, meta.min, meta.max);
}

export async function guardarVariablesControl(
  usuario: string,
  clave: string,
  tanqueId: string,
  valores: VariablesControl,
): Promise<void> {
  const db = obtenerDatabase();
  if (!db) throw new Error("Firebase no configurado");

  await asegurarAccesoApp(usuario, clave);

  const setup_temperatura = limitarSegunMeta(
    "setup_temperatura",
    valores.setup_temperatura,
  );
  const setup_humedad = limitarSegunMeta("setup_humedad", valores.setup_humedad);
  const setup_oxigeno = limitarSegunMeta("setup_oxigeno", valores.setup_oxigeno);
  const setup_DST = limitarSegunMeta("setup_DST", valores.setup_DST);
  const setup_PH = limitarSegunMeta("setup_PH", valores.setup_PH);
  const setup_ORP = limitarSegunMeta("setup_ORP", valores.setup_ORP);

  await escrituraAppUpdate(`${usuario}/TANQUES/${tanqueId}`, {
    setup_temperatura,
    setup_humedad,
    setup_oxigeno,
    setup_DST,
    setup_PH,
    setup_ORP,
    controlActualizado: new Date().toISOString(),
  });
}

/** Actualiza un solo setpoint. Sincroniza alias antiguos para que no “ganen” el valor viejo. */
export async function guardarSetpointControl(
  usuario: string,
  clave: string,
  tanqueId: string,
  key: ClaveVariableControl,
  valor: number,
  _actuales?: VariablesControl,
): Promise<void> {
  const db = obtenerDatabase();
  if (!db) throw new Error("Firebase no configurado");

  await asegurarAccesoApp(usuario, clave);

  const final = limitarSegunMeta(key, valor);
  const base = `${usuario}/TANQUES/${tanqueId}`;

  await escrituraAppSet(`${base}/${key}`, final);

  await escrituraAppUpdate(base, {
    controlActualizado: new Date().toISOString(),
  });
}
