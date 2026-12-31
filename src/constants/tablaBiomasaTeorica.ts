/**
 * Tabla de conversión por especie (conversion por especie.xlsx).
 * Peso teórico por pez y alimento semanal/diario por semana de cultivo.
 */

import type { EspecieCultivo } from "./especiesCultivo";

export interface FilaConversionEspecie {
  semanas: number;
  pesoPromedioTeoricoG: number;
  alimentoSemanalG: number;
  alimentoDiarioG: number;
}

export const TABLA_CONVERSION_POR_ESPECIE: Record<EspecieCultivo, FilaConversionEspecie[]> = {
  tilapia: [
    { semanas: 1, pesoPromedioTeoricoG: 1.0, alimentoSemanalG: 0.56, alimentoDiarioG: 0.08 },
    { semanas: 2, pesoPromedioTeoricoG: 2.0, alimentoSemanalG: 1.12, alimentoDiarioG: 0.16 },
    { semanas: 3, pesoPromedioTeoricoG: 3.0, alimentoSemanalG: 1.58, alimentoDiarioG: 0.23 },
    { semanas: 4, pesoPromedioTeoricoG: 5.0, alimentoSemanalG: 2.45, alimentoDiarioG: 0.35 },
    { semanas: 5, pesoPromedioTeoricoG: 8.0, alimentoSemanalG: 3.5, alimentoDiarioG: 0.5 },
    { semanas: 6, pesoPromedioTeoricoG: 12.0, alimentoSemanalG: 4.62, alimentoDiarioG: 0.66 },
    { semanas: 7, pesoPromedioTeoricoG: 17.0, alimentoSemanalG: 5.95, alimentoDiarioG: 0.85 },
    { semanas: 8, pesoPromedioTeoricoG: 23.0, alimentoSemanalG: 7.25, alimentoDiarioG: 1.04 },
    { semanas: 9, pesoPromedioTeoricoG: 30.0, alimentoSemanalG: 8.4, alimentoDiarioG: 1.2 },
    { semanas: 10, pesoPromedioTeoricoG: 38.0, alimentoSemanalG: 9.98, alimentoDiarioG: 1.43 },
    { semanas: 11, pesoPromedioTeoricoG: 48.0, alimentoSemanalG: 11.76, alimentoDiarioG: 1.68 },
    { semanas: 12, pesoPromedioTeoricoG: 60.0, alimentoSemanalG: 12.6, alimentoDiarioG: 1.8 },
    { semanas: 13, pesoPromedioTeoricoG: 75.0, alimentoSemanalG: 13.13, alimentoDiarioG: 1.88 },
    { semanas: 14, pesoPromedioTeoricoG: 90.0, alimentoSemanalG: 14.18, alimentoDiarioG: 2.03 },
    { semanas: 15, pesoPromedioTeoricoG: 110.0, alimentoSemanalG: 15.4, alimentoDiarioG: 2.2 },
    { semanas: 16, pesoPromedioTeoricoG: 135.0, alimentoSemanalG: 16.07, alimentoDiarioG: 2.3 },
    { semanas: 17, pesoPromedioTeoricoG: 160.0, alimentoSemanalG: 16.8, alimentoDiarioG: 2.4 },
    { semanas: 18, pesoPromedioTeoricoG: 190.0, alimentoSemanalG: 17.1, alimentoDiarioG: 2.44 },
    { semanas: 19, pesoPromedioTeoricoG: 220.0, alimentoSemanalG: 16.94, alimentoDiarioG: 2.42 },
    { semanas: 20, pesoPromedioTeoricoG: 250.0, alimentoSemanalG: 16.25, alimentoDiarioG: 2.32 },
    { semanas: 21, pesoPromedioTeoricoG: 280.0, alimentoSemanalG: 16.17, alimentoDiarioG: 2.31 },
    { semanas: 22, pesoPromedioTeoricoG: 310.0, alimentoSemanalG: 15.81, alimentoDiarioG: 2.26 },
    { semanas: 23, pesoPromedioTeoricoG: 340.0, alimentoSemanalG: 15.19, alimentoDiarioG: 2.17 },
    { semanas: 24, pesoPromedioTeoricoG: 370.0, alimentoSemanalG: 14.8, alimentoDiarioG: 2.11 },
    { semanas: 25, pesoPromedioTeoricoG: 400.0, alimentoSemanalG: 14.0, alimentoDiarioG: 2.0 },
    { semanas: 26, pesoPromedioTeoricoG: 430.0, alimentoSemanalG: 13.55, alimentoDiarioG: 1.94 },
    { semanas: 27, pesoPromedioTeoricoG: 460.0, alimentoSemanalG: 13.34, alimentoDiarioG: 1.91 },
    { semanas: 28, pesoPromedioTeoricoG: 490.0, alimentoSemanalG: 14.21, alimentoDiarioG: 2.03 },
    { semanas: 29, pesoPromedioTeoricoG: 520.0, alimentoSemanalG: 14.56, alimentoDiarioG: 2.08 },
    { semanas: 30, pesoPromedioTeoricoG: 550.0, alimentoSemanalG: 14.3, alimentoDiarioG: 2.04 },
  ],
  cachama: [
    { semanas: 1, pesoPromedioTeoricoG: 0.5, alimentoSemanalG: 0.47, alimentoDiarioG: 0.07 },
    { semanas: 2, pesoPromedioTeoricoG: 1.5, alimentoSemanalG: 1.16, alimentoDiarioG: 0.17 },
    { semanas: 3, pesoPromedioTeoricoG: 3.5, alimentoSemanalG: 2.4, alimentoDiarioG: 0.34 },
    { semanas: 4, pesoPromedioTeoricoG: 7.5, alimentoSemanalG: 4.62, alimentoDiarioG: 0.66 },
    { semanas: 5, pesoPromedioTeoricoG: 13.5, alimentoSemanalG: 7.66, alimentoDiarioG: 1.09 },
    { semanas: 6, pesoPromedioTeoricoG: 21.0, alimentoSemanalG: 10.88, alimentoDiarioG: 1.55 },
    { semanas: 7, pesoPromedioTeoricoG: 30.0, alimentoSemanalG: 14.49, alimentoDiarioG: 2.07 },
    { semanas: 8, pesoPromedioTeoricoG: 40.0, alimentoSemanalG: 18.2, alimentoDiarioG: 2.6 },
    { semanas: 9, pesoPromedioTeoricoG: 52.0, alimentoSemanalG: 21.84, alimentoDiarioG: 3.12 },
    { semanas: 10, pesoPromedioTeoricoG: 70.0, alimentoSemanalG: 25.97, alimentoDiarioG: 3.71 },
    { semanas: 11, pesoPromedioTeoricoG: 90.0, alimentoSemanalG: 30.87, alimentoDiarioG: 4.41 },
    { semanas: 12, pesoPromedioTeoricoG: 110.0, alimentoSemanalG: 34.65, alimentoDiarioG: 4.95 },
    { semanas: 13, pesoPromedioTeoricoG: 130.0, alimentoSemanalG: 37.31, alimentoDiarioG: 5.33 },
    { semanas: 14, pesoPromedioTeoricoG: 157.0, alimentoSemanalG: 41.89, alimentoDiarioG: 5.98 },
    { semanas: 15, pesoPromedioTeoricoG: 187.0, alimentoSemanalG: 45.82, alimentoDiarioG: 6.55 },
    { semanas: 16, pesoPromedioTeoricoG: 217.0, alimentoSemanalG: 49.73, alimentoDiarioG: 7.1 },
    { semanas: 17, pesoPromedioTeoricoG: 247.0, alimentoSemanalG: 53.1, alimentoDiarioG: 7.59 },
    { semanas: 18, pesoPromedioTeoricoG: 282.0, alimentoSemanalG: 59.22, alimentoDiarioG: 8.46 },
    { semanas: 19, pesoPromedioTeoricoG: 318.0, alimentoSemanalG: 44.52, alimentoDiarioG: 6.36 },
    { semanas: 20, pesoPromedioTeoricoG: 352.0, alimentoSemanalG: 49.28, alimentoDiarioG: 7.04 },
    { semanas: 21, pesoPromedioTeoricoG: 390.0, alimentoSemanalG: 51.87, alimentoDiarioG: 7.41 },
    { semanas: 22, pesoPromedioTeoricoG: 430.0, alimentoSemanalG: 54.18, alimentoDiarioG: 7.74 },
    { semanas: 23, pesoPromedioTeoricoG: 470.0, alimentoSemanalG: 55.93, alimentoDiarioG: 7.99 },
    { semanas: 24, pesoPromedioTeoricoG: 512.0, alimentoSemanalG: 57.34, alimentoDiarioG: 8.19 },
    { semanas: 25, pesoPromedioTeoricoG: 560.0, alimentoSemanalG: 62.72, alimentoDiarioG: 8.96 },
    { semanas: 26, pesoPromedioTeoricoG: 613.0, alimentoSemanalG: 64.37, alimentoDiarioG: 9.2 },
    { semanas: 27, pesoPromedioTeoricoG: 670.0, alimentoSemanalG: 70.35, alimentoDiarioG: 10.05 },
    { semanas: 28, pesoPromedioTeoricoG: 730.0, alimentoSemanalG: 73.0, alimentoDiarioG: 10.43 },
  ],
  yamu: [
    { semanas: 1, pesoPromedioTeoricoG: 1.0, alimentoSemanalG: 0.7, alimentoDiarioG: 0.1 },
    { semanas: 2, pesoPromedioTeoricoG: 2.0, alimentoSemanalG: 1.4, alimentoDiarioG: 0.2 },
    { semanas: 3, pesoPromedioTeoricoG: 4.0, alimentoSemanalG: 2.8, alimentoDiarioG: 0.4 },
    { semanas: 4, pesoPromedioTeoricoG: 7.0, alimentoSemanalG: 4.9, alimentoDiarioG: 0.7 },
    { semanas: 5, pesoPromedioTeoricoG: 11.0, alimentoSemanalG: 7.7, alimentoDiarioG: 1.1 },
    { semanas: 6, pesoPromedioTeoricoG: 16.0, alimentoSemanalG: 11.2, alimentoDiarioG: 1.6 },
    { semanas: 7, pesoPromedioTeoricoG: 22.0, alimentoSemanalG: 15.4, alimentoDiarioG: 2.2 },
    { semanas: 8, pesoPromedioTeoricoG: 30.0, alimentoSemanalG: 21.0, alimentoDiarioG: 3.0 },
    { semanas: 9, pesoPromedioTeoricoG: 40.0, alimentoSemanalG: 28.0, alimentoDiarioG: 4.0 },
    { semanas: 10, pesoPromedioTeoricoG: 52.0, alimentoSemanalG: 36.4, alimentoDiarioG: 5.2 },
    { semanas: 11, pesoPromedioTeoricoG: 67.0, alimentoSemanalG: 46.9, alimentoDiarioG: 6.7 },
    { semanas: 12, pesoPromedioTeoricoG: 85.0, alimentoSemanalG: 59.5, alimentoDiarioG: 8.5 },
    { semanas: 13, pesoPromedioTeoricoG: 105.0, alimentoSemanalG: 73.5, alimentoDiarioG: 10.5 },
    { semanas: 14, pesoPromedioTeoricoG: 130.0, alimentoSemanalG: 91.0, alimentoDiarioG: 13.0 },
    { semanas: 15, pesoPromedioTeoricoG: 160.0, alimentoSemanalG: 112.0, alimentoDiarioG: 16.0 },
    { semanas: 16, pesoPromedioTeoricoG: 195.0, alimentoSemanalG: 136.5, alimentoDiarioG: 19.5 },
    { semanas: 17, pesoPromedioTeoricoG: 235.0, alimentoSemanalG: 164.5, alimentoDiarioG: 23.5 },
    { semanas: 18, pesoPromedioTeoricoG: 280.0, alimentoSemanalG: 196.0, alimentoDiarioG: 28.0 },
    { semanas: 19, pesoPromedioTeoricoG: 330.0, alimentoSemanalG: 231.0, alimentoDiarioG: 33.0 },
    { semanas: 20, pesoPromedioTeoricoG: 385.0, alimentoSemanalG: 269.5, alimentoDiarioG: 38.5 },
    { semanas: 21, pesoPromedioTeoricoG: 445.0, alimentoSemanalG: 311.5, alimentoDiarioG: 44.5 },
    { semanas: 22, pesoPromedioTeoricoG: 510.0, alimentoSemanalG: 357.0, alimentoDiarioG: 51.0 },
    { semanas: 23, pesoPromedioTeoricoG: 575.0, alimentoSemanalG: 402.5, alimentoDiarioG: 57.5 },
    { semanas: 24, pesoPromedioTeoricoG: 640.0, alimentoSemanalG: 448.0, alimentoDiarioG: 64.0 },
    { semanas: 25, pesoPromedioTeoricoG: 710.0, alimentoSemanalG: 497.0, alimentoDiarioG: 71.0 },
    { semanas: 26, pesoPromedioTeoricoG: 785.0, alimentoSemanalG: 549.5, alimentoDiarioG: 78.5 },
    { semanas: 27, pesoPromedioTeoricoG: 865.0, alimentoSemanalG: 605.5, alimentoDiarioG: 86.5 },
    { semanas: 28, pesoPromedioTeoricoG: 950.0, alimentoSemanalG: 665.0, alimentoDiarioG: 95.0 },
    { semanas: 29, pesoPromedioTeoricoG: 1040.0, alimentoSemanalG: 728.0, alimentoDiarioG: 104.0 },
    { semanas: 30, pesoPromedioTeoricoG: 1130.0, alimentoSemanalG: 791.0, alimentoDiarioG: 113.0 },
  ],
  trucha: [
    { semanas: 1, pesoPromedioTeoricoG: 1.0, alimentoSemanalG: 0.43, alimentoDiarioG: 0.06 },
    { semanas: 2, pesoPromedioTeoricoG: 1.4, alimentoSemanalG: 0.6, alimentoDiarioG: 0.09 },
    { semanas: 3, pesoPromedioTeoricoG: 2.0, alimentoSemanalG: 0.86, alimentoDiarioG: 0.12 },
    { semanas: 4, pesoPromedioTeoricoG: 3.0, alimentoSemanalG: 1.29, alimentoDiarioG: 0.18 },
    { semanas: 5, pesoPromedioTeoricoG: 4.0, alimentoSemanalG: 1.72, alimentoDiarioG: 0.25 },
    { semanas: 6, pesoPromedioTeoricoG: 5.5, alimentoSemanalG: 2.36, alimentoDiarioG: 0.34 },
    { semanas: 7, pesoPromedioTeoricoG: 7.5, alimentoSemanalG: 3.23, alimentoDiarioG: 0.46 },
    { semanas: 8, pesoPromedioTeoricoG: 10.0, alimentoSemanalG: 4.3, alimentoDiarioG: 0.61 },
    { semanas: 9, pesoPromedioTeoricoG: 13.0, alimentoSemanalG: 5.59, alimentoDiarioG: 0.8 },
    { semanas: 10, pesoPromedioTeoricoG: 17.0, alimentoSemanalG: 7.31, alimentoDiarioG: 1.04 },
    { semanas: 11, pesoPromedioTeoricoG: 22.0, alimentoSemanalG: 9.46, alimentoDiarioG: 1.35 },
    { semanas: 12, pesoPromedioTeoricoG: 28.0, alimentoSemanalG: 12.04, alimentoDiarioG: 1.72 },
    { semanas: 13, pesoPromedioTeoricoG: 35.0, alimentoSemanalG: 15.05, alimentoDiarioG: 2.15 },
    { semanas: 14, pesoPromedioTeoricoG: 44.0, alimentoSemanalG: 18.92, alimentoDiarioG: 2.7 },
    { semanas: 15, pesoPromedioTeoricoG: 55.0, alimentoSemanalG: 23.65, alimentoDiarioG: 3.38 },
    { semanas: 16, pesoPromedioTeoricoG: 68.0, alimentoSemanalG: 29.24, alimentoDiarioG: 4.18 },
    { semanas: 17, pesoPromedioTeoricoG: 82.0, alimentoSemanalG: 35.26, alimentoDiarioG: 5.04 },
    { semanas: 18, pesoPromedioTeoricoG: 100.0, alimentoSemanalG: 43.0, alimentoDiarioG: 6.14 },
    { semanas: 19, pesoPromedioTeoricoG: 122.0, alimentoSemanalG: 51.24, alimentoDiarioG: 7.32 },
    { semanas: 20, pesoPromedioTeoricoG: 148.0, alimentoSemanalG: 62.16, alimentoDiarioG: 8.88 },
    { semanas: 21, pesoPromedioTeoricoG: 178.0, alimentoSemanalG: 74.76, alimentoDiarioG: 10.68 },
    { semanas: 22, pesoPromedioTeoricoG: 210.0, alimentoSemanalG: 88.2, alimentoDiarioG: 12.6 },
    { semanas: 23, pesoPromedioTeoricoG: 245.0, alimentoSemanalG: 102.9, alimentoDiarioG: 14.7 },
    { semanas: 24, pesoPromedioTeoricoG: 285.0, alimentoSemanalG: 119.7, alimentoDiarioG: 17.1 },
    { semanas: 25, pesoPromedioTeoricoG: 330.0, alimentoSemanalG: 138.6, alimentoDiarioG: 19.8 },
    { semanas: 26, pesoPromedioTeoricoG: 380.0, alimentoSemanalG: 159.6, alimentoDiarioG: 22.8 },
    { semanas: 27, pesoPromedioTeoricoG: 435.0, alimentoSemanalG: 182.7, alimentoDiarioG: 26.1 },
    { semanas: 28, pesoPromedioTeoricoG: 495.0, alimentoSemanalG: 207.9, alimentoDiarioG: 29.7 },
    { semanas: 29, pesoPromedioTeoricoG: 560.0, alimentoSemanalG: 235.2, alimentoDiarioG: 33.6 },
    { semanas: 30, pesoPromedioTeoricoG: 630.0, alimentoSemanalG: 264.6, alimentoDiarioG: 37.8 },
  ],
  bagre: [
    { semanas: 1, pesoPromedioTeoricoG: 0.5, alimentoSemanalG: 0.35, alimentoDiarioG: 0.05 },
    { semanas: 2, pesoPromedioTeoricoG: 1.0, alimentoSemanalG: 0.7, alimentoDiarioG: 0.1 },
    { semanas: 3, pesoPromedioTeoricoG: 2.0, alimentoSemanalG: 1.4, alimentoDiarioG: 0.2 },
    { semanas: 4, pesoPromedioTeoricoG: 3.0, alimentoSemanalG: 2.1, alimentoDiarioG: 0.3 },
    { semanas: 5, pesoPromedioTeoricoG: 5.0, alimentoSemanalG: 3.5, alimentoDiarioG: 0.5 },
    { semanas: 6, pesoPromedioTeoricoG: 8.0, alimentoSemanalG: 5.6, alimentoDiarioG: 0.8 },
    { semanas: 7, pesoPromedioTeoricoG: 12.0, alimentoSemanalG: 8.4, alimentoDiarioG: 1.2 },
    { semanas: 8, pesoPromedioTeoricoG: 17.0, alimentoSemanalG: 11.9, alimentoDiarioG: 1.7 },
    { semanas: 9, pesoPromedioTeoricoG: 23.0, alimentoSemanalG: 16.1, alimentoDiarioG: 2.3 },
    { semanas: 10, pesoPromedioTeoricoG: 30.0, alimentoSemanalG: 21.0, alimentoDiarioG: 3.0 },
    { semanas: 11, pesoPromedioTeoricoG: 40.0, alimentoSemanalG: 28.0, alimentoDiarioG: 4.0 },
    { semanas: 12, pesoPromedioTeoricoG: 52.0, alimentoSemanalG: 36.4, alimentoDiarioG: 5.2 },
    { semanas: 13, pesoPromedioTeoricoG: 65.0, alimentoSemanalG: 45.5, alimentoDiarioG: 6.5 },
    { semanas: 14, pesoPromedioTeoricoG: 80.0, alimentoSemanalG: 56.0, alimentoDiarioG: 8.0 },
    { semanas: 15, pesoPromedioTeoricoG: 100.0, alimentoSemanalG: 70.0, alimentoDiarioG: 10.0 },
    { semanas: 16, pesoPromedioTeoricoG: 125.0, alimentoSemanalG: 87.5, alimentoDiarioG: 12.5 },
    { semanas: 17, pesoPromedioTeoricoG: 155.0, alimentoSemanalG: 108.5, alimentoDiarioG: 15.5 },
    { semanas: 18, pesoPromedioTeoricoG: 190.0, alimentoSemanalG: 133.0, alimentoDiarioG: 19.0 },
    { semanas: 19, pesoPromedioTeoricoG: 230.0, alimentoSemanalG: 161.0, alimentoDiarioG: 23.0 },
    { semanas: 20, pesoPromedioTeoricoG: 275.0, alimentoSemanalG: 192.5, alimentoDiarioG: 27.5 },
    { semanas: 21, pesoPromedioTeoricoG: 320.0, alimentoSemanalG: 224.0, alimentoDiarioG: 32.0 },
    { semanas: 22, pesoPromedioTeoricoG: 365.0, alimentoSemanalG: 255.5, alimentoDiarioG: 36.5 },
    { semanas: 23, pesoPromedioTeoricoG: 410.0, alimentoSemanalG: 287.0, alimentoDiarioG: 41.0 },
    { semanas: 24, pesoPromedioTeoricoG: 455.0, alimentoSemanalG: 318.5, alimentoDiarioG: 45.5 },
    { semanas: 25, pesoPromedioTeoricoG: 500.0, alimentoSemanalG: 350.0, alimentoDiarioG: 50.0 },
    { semanas: 26, pesoPromedioTeoricoG: 550.0, alimentoSemanalG: 385.0, alimentoDiarioG: 55.0 },
    { semanas: 27, pesoPromedioTeoricoG: 600.0, alimentoSemanalG: 420.0, alimentoDiarioG: 60.0 },
    { semanas: 28, pesoPromedioTeoricoG: 650.0, alimentoSemanalG: 455.0, alimentoDiarioG: 65.0 },
    { semanas: 29, pesoPromedioTeoricoG: 700.0, alimentoSemanalG: 490.0, alimentoDiarioG: 70.0 },
    { semanas: 30, pesoPromedioTeoricoG: 750.0, alimentoSemanalG: 525.0, alimentoDiarioG: 75.0 },
  ],
};

function filasEspecie(especie: string | null | undefined): FilaConversionEspecie[] | null {
  if (!especie?.trim()) return null;
  const filas = TABLA_CONVERSION_POR_ESPECIE[especie.trim().toLowerCase() as EspecieCultivo];
  return filas?.length ? filas : null;
}

export function filaConversion(
  especie: string | null | undefined,
  semanas: number,
): FilaConversionEspecie | null {
  const filas = filasEspecie(especie);
  if (!filas || !Number.isFinite(semanas) || semanas < 1) return null;
  const exacta = filas.find((f) => f.semanas === semanas);
  if (exacta) return exacta;
  let inferior: FilaConversionEspecie | null = null;
  for (const fila of filas) {
    if (fila.semanas <= semanas) inferior = fila;
    if (fila.semanas > semanas) break;
  }
  return inferior;
}

export function pesoTeoricoPorPez(
  especie: string | null | undefined,
  semanas: number,
): number | null {
  return filaConversion(especie, semanas)?.pesoPromedioTeoricoG ?? null;
}

export function calcularBiomasaTeoricaKg(
  peces: number,
  especie: string | null | undefined,
  semanas: number,
): number | null {
  if (!Number.isFinite(peces) || peces <= 0) return null;
  const peso = pesoTeoricoPorPez(especie, semanas);
  if (peso === null) return null;
  return Math.round((peces * peso) / 1000);
}

export function calcularAlimentoDiarioTeoricoKg(
  peces: number,
  especie: string | null | undefined,
  semanas: number,
): number | null {
  const gramos = calcularAlimentacionDiariaG(peces, especie, semanas);
  if (gramos === null) return null;
  return Math.round((gramos / 1000) * 10) / 10;
}

/** Alimentación diaria (g) = alimento semanal tabla (g/pez) × peces ÷ 7 */
export function calcularAlimentacionDiariaG(
  peces: number,
  especie: string | null | undefined,
  semanas: number,
): number | null {
  if (!Number.isFinite(peces) || peces <= 0) return null;
  const fila = filaConversion(especie, semanas);
  if (!fila) return null;
  return Math.round((fila.alimentoSemanalG * peces) / 7);
}

export function textoBiomasaTeorica(
  peces: number,
  especie: string | null | undefined,
  semanas: number,
): string {
  const kg = calcularBiomasaTeoricaKg(peces, especie, semanas);
  return kg !== null ? `${kg} kg` : "—";
}

export function textoAlimentoDiarioTeorico(
  peces: number,
  especie: string | null | undefined,
  semanas: number,
): string {
  const kg = calcularAlimentoDiarioTeoricoKg(peces, especie, semanas);
  return kg !== null ? `${kg} kg/día` : "—";
}

/** Suma alimento semanal (g/pez) de la semana 1 hasta la semana indicada. */
export function alimentoSemanalAcumuladoG(
  especie: string | null | undefined,
  semanas: number,
): number | null {
  const filas = filasEspecie(especie);
  if (!filas || !Number.isFinite(semanas) || semanas < 1) return null;

  let suma = 0;
  for (const fila of filas) {
    if (fila.semanas > semanas) break;
    suma += fila.alimentoSemanalG;
  }

  return suma > 0 ? Math.round(suma * 100) / 100 : null;
}

function redondearConversion(valor: number): number {
  return Math.round(valor * 1000) / 1000;
}

/** Conversión estimada = peso estimado ÷ alimento semanal acumulado (tabla). */
export function calcularConversionEstimada(
  especie: string | null | undefined,
  semanas: number,
): number | null {
  const peso = pesoTeoricoPorPez(especie, semanas);
  const alimento = alimentoSemanalAcumuladoG(especie, semanas);
  if (peso === null || alimento === null || alimento <= 0) return null;
  return redondearConversion(peso / alimento);
}

/** Conversión real = peso real (g) ÷ alimento semanal acumulado (tabla). */
export function calcularConversionReal(
  pesoPromedioG: number,
  especie: string | null | undefined,
  semanas: number,
): number | null {
  if (!Number.isFinite(pesoPromedioG) || pesoPromedioG <= 0) return null;
  const alimento = alimentoSemanalAcumuladoG(especie, semanas);
  if (alimento === null || alimento <= 0) return null;
  return redondearConversion(pesoPromedioG / alimento);
}

export function textoConversionEstimada(
  especie: string | null | undefined,
  semanas: number,
): string {
  const valor = calcularConversionEstimada(especie, semanas);
  return valor !== null ? valor.toFixed(3) : "—";
}

export function textoConversionReal(
  pesoPromedioG: number,
  especie: string | null | undefined,
  semanas: number,
): string {
  const valor = calcularConversionReal(pesoPromedioG, especie, semanas);
  return valor !== null ? valor.toFixed(3) : "—";
}

/** true si conversión real < estimada × umbral (por defecto 95 %). */
export function conversionRealPorDebajoEstimada(
  pesoPromedioG: number,
  especie: string | null | undefined,
  semanas: number,
  umbral = 0.95,
): boolean {
  const real = calcularConversionReal(pesoPromedioG, especie, semanas);
  const estimada = calcularConversionEstimada(especie, semanas);
  if (real === null || estimada === null) return false;
  return real < estimada * umbral;
}
