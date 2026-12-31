/** Variables que la ESP32 escribe en Firebase (lectura automática). */
export const VARIABLES_ESP32 = [
  { key: "oxigeno", label: "O₂", unidad: "mg/L", icono: "💨" },
  { key: "tds", label: "DST", unidad: "ppm", icono: "💧" },
  { key: "ph", label: "pH", unidad: "", icono: "🧪" },
  { key: "orp", label: "ORP", unidad: "mV", icono: "⚡", optimo: "200 – 450 mV" },
  { key: "luminosidad", label: "Luminosidad", unidad: "%", icono: "☀" },
  { key: "temperatura", label: "Temp. agua", unidad: "°C", icono: "🌡" },
  {
    key: "temperaturaExterna",
    label: "Temp. externa",
    unidad: "°C",
    icono: "🌡",
  },
  { key: "flujo", label: "Flujo", unidad: "L/min", icono: "🌀" },
  { key: "humedad", label: "Humedad", unidad: "%", icono: "💦" },
  { key: "turbidez", label: "Turbidez", unidad: "%", icono: "🌫" },
] as const;

/** Sensores ESP32 en el grid principal (turbidez va al final, fila 3). */
export const VARIABLES_ESP32_GRID = VARIABLES_ESP32.filter(
  (item) => item.key !== "turbidez",
);

/** Biomasa (kg) = peces × peso promedio (g) / 1000 */
export function calcularBiomasaKg(peces: number, pesoPromedio: number): number {
  if (!Number.isFinite(peces) || !Number.isFinite(pesoPromedio)) return 0;
  return Math.round((peces * pesoPromedio) / 1000);
}

/** Nivel de calidad según la tabla de referencia del tanque. */
export type NivelCalidadAgua = "ideal" | "aceptable" | "alarma" | "peligroso";

/** Variables que el usuario ingresa manualmente en la app. */
export const VARIABLES_USUARIO = [
  {
    key: "nitritos",
    label: "Nitritos",
    formula: "NO₂⁻",
    unidad: "mg/L",
    icono: "🔬",
    min: 0,
    max: 0.6,
    step: 0.01,
    placeholder: "0",
    /** Texto del rango ideal mostrado bajo el valor. */
    optimo: "0 – 0,1 mg/L",
    rangos: {
      idealMax: 0.1,
      aceptableMax: 0.3,
      alarmaMax: 0.5,
      idealEstricto: false,
    },
  },
  {
    key: "nitratos",
    label: "Nitratos",
    formula: "NO₃⁻",
    unidad: "mg/L",
    icono: "🔬",
    min: 0,
    max: 120,
    step: 1,
    placeholder: "0",
    optimo: "< 20 mg/L",
    rangos: {
      idealMax: 20,
      aceptableMax: 50,
      alarmaMax: 100,
      idealEstricto: true,
    },
  },
  {
    key: "amoniaco",
    label: "Amoniaco",
    formula: "NH₃",
    unidad: "mg/L",
    icono: "🔬",
    min: 0,
    max: 0.15,
    step: 0.01,
    placeholder: "0",
    optimo: "0 – 0,02 mg/L",
    rangos: {
      idealMax: 0.02,
      aceptableMax: 0.05,
      alarmaMax: 0.1,
      idealEstricto: false,
    },
  },
  {
    key: "alimentacion",
    label: "Alimentación",
    formula: "",
    unidad: "g",
    icono: "🍽",
    min: 0,
    max: 500000,
    step: 1,
    placeholder: "0",
    optimo: "tabla × peces ÷ 7 (g/día)",
    ayuda: "Alimento semanal (tabla) × peces ÷ 7",
    soloLectura: true,
    rangos: {
      idealMax: 500000,
      aceptableMax: 500000,
      alarmaMax: 500000,
      idealEstricto: false,
    },
  },
] as const;

export function nivelCalidadUsuario(
  key: ClaveVariableUsuario,
  valor: number,
): NivelCalidadAgua {
  const meta = VARIABLES_USUARIO.find((item) => item.key === key);
  if (!meta) return "peligroso";

  const { idealMax, aceptableMax, alarmaMax, idealEstricto } = meta.rangos;
  const enIdeal = idealEstricto ? valor < idealMax : valor <= idealMax;

  if (enIdeal) return "ideal";
  if (valor <= aceptableMax) return "aceptable";
  if (valor <= alarmaMax) return "alarma";
  return "peligroso";
}

/** Setpoints automáticos (Firebase setup_*). Solo temperatura modula TRIAC. */
export const VARIABLES_CONTROL = [
  {
    key: "setup_temperatura",
    label: "Temperatura objetivo",
    unidad: "°C",
    icono: "🌡",
    min: 5,
    max: 45,
    step: 0.1,
    placeholder: "28",
    triac: true,
  },
  {
    key: "setup_humedad",
    label: "Humedad objetivo",
    unidad: "%",
    icono: "💦",
    min: 10,
    max: 99,
    step: 1,
    placeholder: "70",
  },
  {
    key: "setup_oxigeno",
    label: "Oxígeno objetivo",
    unidad: "mg/L",
    icono: "💨",
    min: 3,
    max: 15,
    step: 0.1,
    placeholder: "7",
  },
  {
    key: "setup_DST",
    label: "DST objetivo",
    unidad: "ppm",
    icono: "💧",
    min: 0,
    max: 2000,
    step: 1,
    placeholder: "400",
  },
  {
    key: "setup_PH",
    label: "pH objetivo",
    unidad: "",
    icono: "🧪",
    min: 5,
    max: 9,
    step: 0.1,
    placeholder: "7.0",
  },
  {
    key: "setup_ORP",
    label: "ORP objetivo",
    unidad: "mV",
    icono: "⚡",
    min: 0,
    max: 2000,
    step: 1,
    placeholder: "400",
  },
] as const;

/** Sensor ESP32 ↔ setpoint Firebase (control automático). */
export const SETUP_POR_SENSOR: Partial<
  Record<ClaveVariableEsp32, ClaveVariableControl>
> = {
  temperatura: "setup_temperatura",
  humedad: "setup_humedad",
  oxigeno: "setup_oxigeno",
  tds: "setup_DST",
  ph: "setup_PH",
  orp: "setup_ORP",
};

/** Producción — ingreso manual (mismo tratamiento que nitritos/nitratos). */
export const VARIABLES_PRODUCCION = [
  {
    key: "biomasa",
    label: "Biomasa real",
    unidad: "kg",
    icono: "⚖",
    min: 0,
    max: 5000,
    step: 1,
    placeholder: "0",
    ayudaReal: "Peces × peso promedio",
    ayudaTeorica: "Tabla según especie y semanas",
    ayuda: "",
    soloLectura: true,
  },
  {
    key: "peces",
    label: "Peces",
    unidad: "",
    icono: "🐟",
    min: 0,
    max: 50000,
    step: 1,
    placeholder: "0",
    ayuda: "Cantidad de individuos",
  },
  {
    key: "pesoPromedio",
    label: "Peso promedio",
    unidad: "g",
    icono: "📏",
    min: 0,
    max: 5000,
    step: 1,
    placeholder: "0",
    ayuda: "Peso medio por pez",
  },
  {
    key: "conversion",
    label: "Conversión",
    unidad: "",
    icono: "🔄",
    min: 0,
    max: 5,
    step: 0.001,
    placeholder: "0",
    ayudaReal: "Peso real ÷ alimento semanal acumulado",
    ayudaTeorica: "Peso estimado ÷ alimento semanal acumulado",
    ayuda: "",
    soloLectura: true,
  },
  {
    key: "semanas",
    label: "Semanas",
    unidad: "",
    icono: "📅",
    min: 0,
    max: 104,
    step: 1,
    placeholder: "0",
    ayuda: "Semanas de cultivo",
  },
] as const;

export type ClaveVariableEsp32 = (typeof VARIABLES_ESP32)[number]["key"];
export type ClaveVariableUsuario = (typeof VARIABLES_USUARIO)[number]["key"];
export type ClaveVariableControl = (typeof VARIABLES_CONTROL)[number]["key"];
export type ClaveVariableProduccion =
  (typeof VARIABLES_PRODUCCION)[number]["key"];
