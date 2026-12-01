import type { ClaveEquipo } from "../types/tanque";

export const EQUIPOS_TANQUE: {
  key: ClaveEquipo;
  label: string;
  /** Solo el calentador usa ángulo de disparo TRIAC */
  triac?: boolean;
}[] = [
  { key: "calentador", label: "Calentador", triac: true },
  { key: "humedificador", label: "Humidificador" },
  { key: "nanoburbujas", label: "Nanoburbujas" },
  { key: "recirculador", label: "Recirculador" },
  { key: "correctorPh", label: "Corrector pH" },
  { key: "alimentador", label: "Alimentador" },
  { key: "iluminacion", label: "Iluminación" },
  { key: "reserva", label: "Reserva (hum.)" },
];
