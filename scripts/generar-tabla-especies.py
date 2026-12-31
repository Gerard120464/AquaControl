from openpyxl import load_workbook
from pathlib import Path
import shutil
import tempfile
import os

src = Path(r"c:\Users\USUARIO\OneDrive\Pisicultura\conversion por especie.xlsx")
tmp = Path(tempfile.gettempdir()) / "conversion_especie.xlsx"
shutil.copy2(src, tmp)

wb = load_workbook(tmp, data_only=True)
ws = wb.active
species = [
    ("tilapia", 2, 3),
    ("cachama", 4, 5),
    ("yamu", 6, 7),
    ("trucha", 8, 9),
    ("bagre", 10, 11),
]
data = {s: [] for s, _, _ in species}
for r in range(2, ws.max_row + 1):
    semana = ws.cell(r, 1).value
    if semana is None:
        continue
    for key, col_p, col_a in species:
        p = ws.cell(r, col_p).value
        a = ws.cell(r, col_a).value
        if isinstance(p, (int, float)) and isinstance(a, (int, float)):
            ag = round(float(a) / 7, 2)
            data[key].append((int(semana), round(float(p), 2), round(float(a), 2), ag))

out = Path(__file__).resolve().parent.parent / "src" / "constants" / "tablaBiomasaTeorica.ts"
lines = [
    "/**",
    " * Tabla de conversión por especie (conversion por especie.xlsx).",
    " * Peso teórico por pez y alimento semanal/diario por semana de cultivo.",
    " */",
    "",
    'import type { EspecieCultivo } from "./especiesCultivo";',
    "",
    "export interface FilaConversionEspecie {",
    "  semanas: number;",
    "  pesoPromedioTeoricoG: number;",
    "  alimentoSemanalG: number;",
    "  alimentoDiarioG: number;",
    "}",
    "",
    "export const TABLA_CONVERSION_POR_ESPECIE: Record<EspecieCultivo, FilaConversionEspecie[]> = {",
]
for key, _, _ in species:
    lines.append(f"  {key}: [")
    for sem, p, a, ag in data[key]:
        lines.append(
            f"    {{ semanas: {sem}, pesoPromedioTeoricoG: {p}, alimentoSemanalG: {a}, alimentoDiarioG: {ag} }},"
        )
    lines.append("  ],")
lines += [
    "};",
    "",
    "function filasEspecie(especie: string | null | undefined): FilaConversionEspecie[] | null {",
    "  if (!especie?.trim()) return null;",
    "  const filas = TABLA_CONVERSION_POR_ESPECIE[especie.trim().toLowerCase() as EspecieCultivo];",
    "  return filas?.length ? filas : null;",
    "}",
    "",
    "export function filaConversion(",
    "  especie: string | null | undefined,",
    "  semanas: number,",
    "): FilaConversionEspecie | null {",
    "  const filas = filasEspecie(especie);",
    "  if (!filas || !Number.isFinite(semanas) || semanas < 1) return null;",
    "  const exacta = filas.find((f) => f.semanas === semanas);",
    "  if (exacta) return exacta;",
    "  let inferior: FilaConversionEspecie | null = null;",
    "  for (const fila of filas) {",
    "    if (fila.semanas <= semanas) inferior = fila;",
    "    if (fila.semanas > semanas) break;",
    "  }",
    "  return inferior;",
    "}",
    "",
    "export function pesoTeoricoPorPez(",
    "  especie: string | null | undefined,",
    "  semanas: number,",
    "): number | null {",
    "  return filaConversion(especie, semanas)?.pesoPromedioTeoricoG ?? null;",
    "}",
    "",
    "export function calcularBiomasaTeoricaKg(",
    "  peces: number,",
    "  especie: string | null | undefined,",
    "  semanas: number,",
    "): number | null {",
    "  if (!Number.isFinite(peces) || peces <= 0) return null;",
    "  const peso = pesoTeoricoPorPez(especie, semanas);",
    "  if (peso === null) return null;",
    "  return Math.round((peces * peso) / 1000);",
    "}",
    "",
    "export function calcularAlimentoDiarioTeoricoKg(",
    "  peces: number,",
    "  especie: string | null | undefined,",
    "  semanas: number,",
    "): number | null {",
    "  if (!Number.isFinite(peces) || peces <= 0) return null;",
    "  const fila = filaConversion(especie, semanas);",
    "  if (!fila) return null;",
    "  return Math.round(((peces * fila.alimentoDiarioG) / 1000) * 10) / 10;",
    "}",
    "",
    "export function textoBiomasaTeorica(",
    "  peces: number,",
    "  especie: string | null | undefined,",
    "  semanas: number,",
    "): string {",
    "  const kg = calcularBiomasaTeoricaKg(peces, especie, semanas);",
    '  return kg !== null ? `${kg} kg` : "—";',
    "}",
    "",
    "export function textoAlimentoDiarioTeorico(",
    "  peces: number,",
    "  especie: string | null | undefined,",
    "  semanas: number,",
    "): string {",
    "  const kg = calcularAlimentoDiarioTeoricoKg(peces, especie, semanas);",
    '  return kg !== null ? `${kg} kg/día` : "—";',
    "}",
    "",
]
out.write_text("\n".join(lines), encoding="utf-8")
print(f"Generado {out} ({len(lines)} líneas)")
