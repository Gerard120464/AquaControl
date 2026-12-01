import type { EspecieCultivo } from "../constants/especiesCultivo";

export type EstadoTanque = "normal" | "alarma";

export type EstadoEquipo = "encendido" | "apagado" | "espera" | "activa";

export type ClaveEquipo =
  | "calentador"
  | "humedificador"
  | "nanoburbujas"
  | "recirculador"
  | "correctorPh"
  | "alimentador"
  | "iluminacion"
  | "reserva";

/** Lecturas automáticas desde la tarjeta ESP32. */
export interface SensoresEsp32 {
  oxigeno: number;
  tds: number;
  ph: number;
  temperatura: number;
  temperaturaExterna: number;
  flujo: number;
  humedad: number;
  orp: number;
  luminosidad: number;
  turbidez: number;
}

/** Valores de calidad del agua ingresados por el usuario. */
export interface VariablesUsuario {
  nitritos: number;
  nitratos: number;
  amoniaco: number;
  alimentacion: number;
}

/** Setpoints (Firebase setup_*). Temperatura → TRIAC; humedad/O₂ → ON/OFF; DST/pH → objetivo. */
export interface VariablesControl {
  setup_temperatura: number;
  setup_humedad: number;
  setup_oxigeno: number;
  setup_DST: number;
  setup_PH: number;
  setup_ORP: number;
}

export interface Sensores extends SensoresEsp32, VariablesUsuario {}

export interface EquiposTanque {
  calentador: EstadoEquipo;
  humedificador: EstadoEquipo;
  nanoburbujas: EstadoEquipo;
  recirculador: EstadoEquipo;
  correctorPh: EstadoEquipo;
  alimentador: EstadoEquipo;
  iluminacion: EstadoEquipo;
  reserva: EstadoEquipo;
}

/** Datos de producción ingresados por el usuario (manual, como nitritos). */
export interface ProduccionTanque {
  biomasa: number;
  peces: number;
  pesoPromedio: number;
  conversion: number;
  semanas: number;
}

export interface AlarmaTanque {
  mensaje: string;
  tipo: "ok" | "info" | "alerta";
}

export interface Tanque {
  id: string;
  nombre: string;
  /** Especie cultivada (tabla de conversión). */
  especie?: EspecieCultivo;
  enUso: boolean;
  estado: EstadoTanque;
  /** Tarjeta ESP32 reportando en Firebase */
  conectado: boolean;
  sensores: Sensores;
  control: VariablesControl;
  equipos: EquiposTanque;
  produccion: ProduccionTanque;
  alarmas: AlarmaTanque[];
}
