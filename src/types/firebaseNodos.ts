/**
 * Estructura Firebase — la APP crea y administra los nodos.
 * El administrador crea primero /{USUARIO}/clave en Firebase.
 *
 * GERARD/
 *   clave          ← acceso app (distinta a clave WiFi)
 *   configurado
 *   conectado
 *   TANQUES/
 *     T-01/
 *       nombre, enUso, estado, conectado, ultimoHeartbeat
 *       ── ESP32 (automático) ──
 *       oxigeno, tds, ph, orp, luminosidad, turbidez, temperatura, temperaturaExterna, flujo, humedad
 *       setup_temperatura ← objetivo TRIAC calentador (°C)
 *       setup_humedad ← objetivo humidificador ON/OFF (%)
 *       setup_oxigeno ← objetivo nanoburbujas ON/OFF (mg/L)
 *       setup_DST ← objetivo DST/TDS (ppm)
 *       setup_PH ← objetivo pH
 *       setup_ORP ← objetivo ORP (mV) — nanoburbujas + recirculador ON si ORP > setup_ORP
 *       ── Usuario (manual) ──
 *       nitritos, nitratos, amoniaco
 *       produccion/ ← biomasa, peces, pesoPromedio, conversion, semanas
 *       registro/  ← ficha de la tarjeta al vincularse (red, MAC…)
 *       historico/  ← tendencia cada 5 min, gráfica 24 h (288 puntos)
 *         temperatura, temperaturaExterna, humedad, oxigeno
 */

export interface RegistroTarjetaFirebase {
  red?: string;
  claveWifi?: string;
  tanque?: string;
  mac?: string;
  actualizado?: string;
}

export interface DiagnosticoTarjetaFirebase {
  estado?: string;
  mensaje?: string;
  tanque?: string;
  actualizado?: string | number;
}

export interface NodoTanqueFirebase {
  numero?: number;
  nombre?: string;
  /** Especie cultivada — biomasa teórica según tabla especie/semana */
  especie?: string;
  conectado?: string | number | boolean;
  /** ISO local o epoch — la ESP32 lo actualiza cada heartbeat (~30 s). */
  ultimoHeartbeat?: string | number;
  registro?: RegistroTarjetaFirebase;
  diagnostico?: DiagnosticoTarjetaFirebase;
  historico?: {
    temperatura?: Record<string, number>;
    temperaturaExterna?: Record<string, number>;
    humedad?: Record<string, number>;
    oxigeno?: Record<string, number>;
  };
  /** ESP32 */
  oxigeno?: number;
  tds?: number;
  ph?: number;
  temperatura?: number;
  temperaturaExterna?: number;
  flujo?: number;
  humedad?: number;
  orp?: number;
  /** @deprecated usar orp */
  rop?: number;
  luminosidad?: number;
  turbidez?: number;
  /** Usuario / setup */
  nitritos?: number;
  nitratos?: number;
  amoniaco?: number;
  /** Ración diaria de alimento (kg) — ingreso manual */
  alimentacion?: number;
  /** Setpoint calentador (°C) — TRIAC por ángulo de disparo */
  setup_temperatura?: number;
  /** Objetivo humedad (%) — humidificador ON/OFF */
  setup_humedad?: number;
  /** Objetivo oxígeno (mg/L) — nanoburbujas ON/OFF */
  setup_oxigeno?: number;
  /** Objetivo DST / TDS (ppm) */
  setup_DST?: number;
  /** Objetivo pH */
  setup_PH?: number;
  /** Objetivo ORP (mV) — nanoburbujas + recirculador si ORP > setup_ORP */
  setup_ORP?: number;
  /** @deprecated usar setup_ORP */
  setup_ROP?: number;
  /** Compatibilidad con nombres anteriores */
  setup_tds?: number;
  setup_ph?: number;
  /** ON/OFF — la ESP32 lee cada ~5 s y acciona salidas / habilita control */
  equipos?: Partial<Record<string, string>>;
  /** Producción — ingresada por el usuario desde la app */
  produccion?: {
    biomasa?: number;
    peces?: number;
    pesoPromedio?: number;
    conversion?: number;
    semanas?: number;
  };
  /** Compatibilidad con nodos antiguos (raíz del tanque) */
  biomasa?: number;
  peces?: number;
  pesoPromedio?: number;
  conversion?: number;
  semanas?: number;
  ec?: number;
  nh4?: number;
  enUso?: boolean | string;
  estado?: string;
}

export interface NodoUsuarioFirebase {
  clave?: string | number;
  /** Variante con mayúscula (ej. FINCA1/Clave). */
  Clave?: string | number;
  configurado?: boolean | string;
  conectado?: string;
  ultimoHeartbeat?: string | number;
  diagnostico?: DiagnosticoTarjetaFirebase;
  TANQUES?: Record<string, NodoTanqueFirebase>;
}
