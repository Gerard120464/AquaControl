import type { EstadoEquipo } from "../types/tanque";

const etiquetasEquipo: Record<EstadoEquipo, string> = {
  encendido: "ENCENDIDO",
  apagado: "APAGADO",
  espera: "ESPERA",
  activa: "ACTIVA",
};

export function etiquetaEquipo(estado: EstadoEquipo): string {
  return etiquetasEquipo[estado];
}

export function claseEquipo(estado: EstadoEquipo): "on" | "off" {
  return estado === "apagado" || estado === "espera" ? "off" : "on";
}

export function equipoEncendido(estado: EstadoEquipo): boolean {
  return claseEquipo(estado) === "on";
}

/** Normaliza texto Firebase → estado de la app. */
export function normalizarEstadoEquipo(valor: unknown): EstadoEquipo {
  const v = String(valor ?? "apagado")
    .trim()
    .toLowerCase();

  if (v === "activa") return "activa";
  if (v === "espera") return "espera";
  if (
    v === "encendido" ||
    v === "on" ||
    v === "1" ||
    v === "true" ||
    v === "si"
  ) {
    return "encendido";
  }
  return "apagado";
}

export function estadoEquipoParaFirebase(encendido: boolean): "encendido" | "apagado" {
  return encendido ? "encendido" : "apagado";
}
