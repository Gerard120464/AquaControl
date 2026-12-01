/** Especies disponibles en la tabla de conversión. */
export const ESPECIES_CULTIVO = [
  { id: "tilapia", label: "Tilapia" },
  { id: "cachama", label: "Cachama" },
  { id: "yamu", label: "Yamu" },
  { id: "trucha", label: "Trucha" },
  { id: "bagre", label: "Bagre" },
] as const;

export type EspecieCultivo = (typeof ESPECIES_CULTIVO)[number]["id"];

export function etiquetaEspecie(
  especie: string | null | undefined,
): string | null {
  if (!especie?.trim()) return null;
  const id = especie.trim().toLowerCase();
  return ESPECIES_CULTIVO.find((item) => item.id === id)?.label ?? especie;
}

export function esEspecieCultivo(valor: string): valor is EspecieCultivo {
  return ESPECIES_CULTIVO.some((item) => item.id === valor);
}
