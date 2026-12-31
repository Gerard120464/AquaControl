import type { ClaveVariableControl } from "../constants/variablesTanque";
import type { Tanque, VariablesControl } from "../types/tanque";

type OverrideControl = {
  valor: number;
  /** Epoch ms — se descarta si Firebase ya confirmó o expiró. */
  hasta: number;
};

const overrides = new Map<string, OverrideControl>();
const TTL_MS = 30_000;

function claveOverride(tanqueId: string, key: ClaveVariableControl): string {
  return `${tanqueId}::${key}`;
}

/** Marca un setup_* como valor local hasta que Firebase lo confirme. */
export function registrarOverrideControl(
  tanqueId: string,
  key: ClaveVariableControl,
  valor: number,
): void {
  overrides.set(claveOverride(tanqueId, key), {
    valor,
    hasta: Date.now() + TTL_MS,
  });
}

function overrideActivo(
  tanqueId: string,
  key: ClaveVariableControl,
): number | null {
  const id = claveOverride(tanqueId, key);
  const item = overrides.get(id);
  if (!item) return null;
  if (Date.now() > item.hasta) {
    overrides.delete(id);
    return null;
  }
  return item.valor;
}

function limpiarSiCoincide(
  tanqueId: string,
  key: ClaveVariableControl,
  remoto: number,
): void {
  const id = claveOverride(tanqueId, key);
  const item = overrides.get(id);
  if (!item) return;
  if (Math.abs(remoto - item.valor) <= 0.05) {
    overrides.delete(id);
  }
}

/** Aplica overrides locales sobre el control leído de Firebase. */
export function aplicarOverridesControl(tanque: Tanque): Tanque {
  const control: VariablesControl = { ...tanque.control };
  let cambio = false;

  (Object.keys(control) as ClaveVariableControl[]).forEach((key) => {
    const remoto = control[key];
    limpiarSiCoincide(tanque.id, key, remoto);
    const local = overrideActivo(tanque.id, key);
    if (local !== null && Math.abs(local - remoto) > 0.05) {
      control[key] = local;
      cambio = true;
    }
  });

  return cambio ? { ...tanque, control } : tanque;
}

export function aplicarOverridesLista(tanques: Tanque[]): Tanque[] {
  if (overrides.size === 0) return tanques;
  return tanques.map(aplicarOverridesControl);
}
