/**
 * Normaliza lecturas numéricas de Firebase RTDB.
 * Acepta number, string y objetos { claveTiempo: valor } (histórico mal ubicado).
 */
export function leerValorSensor(valor: unknown, fallback = 0): number {
  if (typeof valor === "number" && Number.isFinite(valor)) return valor;

  if (typeof valor === "string") {
    const limpio = valor.trim();
    if (limpio.length === 0) return fallback;
    const n = Number(limpio);
    return Number.isFinite(n) ? n : fallback;
  }

  if (valor && typeof valor === "object" && !Array.isArray(valor)) {
    const entries = Object.entries(valor as Record<string, unknown>)
      .map(([clave, v]) => ({
        clave,
        n: leerValorSensor(v, Number.NaN),
      }))
      .filter((e) => Number.isFinite(e.n));

    if (entries.length > 0) {
      entries.sort((a, b) => a.clave.localeCompare(b.clave));
      return entries[entries.length - 1]!.n;
    }
  }

  return fallback;
}
