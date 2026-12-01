import { useEffect, useRef, useState } from "react";
import {
  SETUP_POR_SENSOR,
  VARIABLES_CONTROL,
  VARIABLES_ESP32,
  VARIABLES_ESP32_GRID,
  VARIABLES_PRODUCCION,
  VARIABLES_USUARIO,
  calcularBiomasaKg,
  nivelCalidadUsuario,
  type ClaveVariableControl,
  type ClaveVariableEsp32,
  type ClaveVariableProduccion,
  type ClaveVariableUsuario,
  type NivelCalidadAgua,
} from "../../constants/variablesTanque";
import { guardarSetpointControl } from "../../services/variablesControlService";
import { guardarVariableUsuario } from "../../services/variablesUsuarioService";
import { guardarVariableProduccion } from "../../services/produccionService";
import {
  calcularAlimentacionDiariaG,
  textoBiomasaTeorica,
  textoConversionEstimada,
  textoConversionReal,
  conversionRealPorDebajoEstimada,
} from "../../constants/tablaBiomasaTeorica";
import { etiquetaEspecie } from "../../constants/especiesCultivo";
import { registrarOverrideControl } from "../../utils/controlOverrides";
import type {
  ProduccionTanque,
  SensoresEsp32,
  VariablesControl,
  VariablesUsuario,
} from "../../types/tanque";
import "./IndicadoresSensores.css";

type Props = {
  sensores: SensoresEsp32;
  control?: VariablesControl;
  variablesUsuario?: VariablesUsuario;
  produccion?: ProduccionTanque;
  especie?: string | null;
  compacto?: boolean;
  /** principales = sensores + alimentación (2 filas); secundarias = calidad/producción */
  seccion?: "todas" | "principales" | "secundarias";
  enUso?: boolean;
  usuario?: string | null;
  clave?: string | null;
  tanqueId?: string | null;
};

function formatoLectura(key: string, valor: number): string {
  if (
    key === "temperatura" ||
    key === "temperaturaExterna" ||
    key === "oxigeno" ||
    key === "ph"
  ) {
    return valor.toFixed(1);
  }
  if (key === "humedad" || key === "tds" || key === "orp" || key === "luminosidad" || key === "turbidez") {
    return valor.toFixed(0);
  }
  if (key === "alimentacion") {
    return String(Math.round(valor));
  }
  if (key === "nitritos" || key === "amoniaco") {
    return valor.toFixed(2);
  }
  if (key === "nitratos") {
    return valor.toFixed(0);
  }
  if (key === "conversion") {
    return valor.toFixed(2);
  }
  if (
    key === "biomasa" ||
    key === "peces" ||
    key === "pesoPromedio" ||
    key === "semanas"
  ) {
    return String(Math.round(valor));
  }
  return String(valor);
}

function toleranciaObjetivo(key: string): number {
  if (key === "humedad") return 0.5;
  if (key === "oxigeno") return 0.05;
  if (key === "temperatura") return 0.2;
  if (key === "ph") return 0.15;
  return 0;
}

/**
 * Verde (ok) / rojo (bajo) del setpoint en el indicador.
 * DST / ROP: rojo si lectura > setup (recirculador / nano+recirc ON); verde si ≤ setup.
 */
function objetivoAlcanzado(
  key: string,
  lectura: number,
  objetivo: number,
): boolean {
  const tol = toleranciaObjetivo(key);
  if (key === "tds" || key === "orp") {
    return lectura <= objetivo;
  }
  if (key === "ph") {
    return Math.abs(lectura - objetivo) <= tol;
  }
  return lectura >= objetivo - tol;
}

function metaEsp32(key: ClaveVariableEsp32) {
  return VARIABLES_ESP32.find((item) => item.key === key);
}

function metaSetup(setupKey: ClaveVariableControl) {
  return VARIABLES_CONTROL.find((item) => item.key === setupKey)!;
}

/** Resuelve el setpoint aunque Firebase aún no tenga la clave o use nombre antiguo. */
function valorObjetivoControl(
  control: VariablesControl,
  setupKey: ClaveVariableControl,
): number {
  const directo = control[setupKey];
  if (typeof directo === "number" && Number.isFinite(directo)) return directo;

  const legado = control as VariablesControl & {
    setup_tds?: number;
    setup_ph?: number;
    setup_ROP?: number;
  };
  if (setupKey === "setup_DST") {
    const v = legado.setup_tds;
    if (typeof v === "number" && Number.isFinite(v)) return v;
  }
  if (setupKey === "setup_PH") {
    const v = legado.setup_ph;
    if (typeof v === "number" && Number.isFinite(v)) return v;
  }
  if (setupKey === "setup_ORP") {
    const v = legado.setup_ROP;
    if (typeof v === "number" && Number.isFinite(v)) return v;
  }

  const meta = metaSetup(setupKey);
  const desdePlaceholder = Number(meta.placeholder);
  return Number.isFinite(desdePlaceholder) ? desdePlaceholder : meta.min;
}

function metaUsuario(key: ClaveVariableUsuario) {
  return VARIABLES_USUARIO.find((item) => item.key === key)!;
}

function metaProduccion(key: ClaveVariableProduccion) {
  return VARIABLES_PRODUCCION.find((item) => item.key === key)!;
}

function limitarSetpoint(valor: number, min: number, max: number): number {
  return Math.min(max, Math.max(min, valor));
}

function decimalesDesdePaso(step: number): number {
  const texto = String(step);
  const punto = texto.indexOf(".");
  return punto === -1 ? 0 : texto.length - punto - 1;
}

function redondearPaso(valor: number, step: number): number {
  const decimales = decimalesDesdePaso(step);
  const factor = 10 ** decimales;
  return Math.round(valor * factor) / factor;
}

function formatoUsuario(key: string, valor: number, step: number): string {
  if (key === "nitratos") return redondearPaso(valor, step).toFixed(0);
  if (key === "nitritos" || key === "amoniaco") {
    return redondearPaso(valor, step).toFixed(2);
  }
  if (key === "conversion") return redondearPaso(valor, step).toFixed(2);
  return String(redondearPaso(valor, step));
}

function valorParaEdicion(key: string, valor: number, step: number): string {
  return formatoUsuario(key, valor, step);
}

function valorParaEdicionSetpoint(sensorKey: string, valor: number): string {
  if (sensorKey === "humedad" || sensorKey === "tds") {
    return String(Math.round(valor));
  }
  return String(valor);
}

function claseCalidadAgua(nivel: NivelCalidadAgua): string {
  return `indicador-calidad--${nivel}`;
}

function BotonGuardarCambio({
  visible,
  guardando,
  onGuardar,
}: {
  visible: boolean;
  guardando: boolean;
  onGuardar: () => void;
}) {
  if (!visible) return null;
  return (
    <button
      type="button"
      className="indicador-guardar-btn"
      disabled={guardando}
      onClick={onGuardar}
    >
      {guardando ? "…" : "Guardar"}
    </button>
  );
}

type SetpointEditorProps = {
  sensorKey: ClaveVariableEsp32;
  setupKey: ClaveVariableControl;
  lectura: number;
  valor: number;
  editable: boolean;
  usuario: string;
  clave: string;
  tanqueId: string;
};

function SetpointEditor({
  sensorKey,
  setupKey,
  lectura,
  valor,
  editable,
  usuario,
  clave,
  tanqueId,
}: SetpointEditorProps) {
  const meta = metaSetup(setupKey);
  const [local, setLocal] = useState(valor);
  const [manual, setManual] = useState<string | null>(null);
  const [guardando, setGuardando] = useState(false);
  const [error, setError] = useState("");
  const valorRef = useRef(valor);
  /** Valor ya guardado en Firebase, pendiente de confirmación por el listener. */
  const pendienteRef = useRef<number | null>(null);
  /** Solo guardar tras interacción explícita (arrastrar slider, editar campo). */
  const interaccionUsuarioRef = useRef(false);
  const montadoRef = useRef(true);

  useEffect(() => {
    montadoRef.current = true;
    interaccionUsuarioRef.current = false;
    return () => {
      montadoRef.current = false;
    };
  }, [tanqueId, setupKey]);

  useEffect(() => {
    if (manual !== null || guardando) return;

    if (pendienteRef.current !== null) {
      const tol = Math.max(meta.step, 0.05);
      if (Math.abs(valor - pendienteRef.current) <= tol) {
        pendienteRef.current = null;
        valorRef.current = valor;
        setLocal(valor);
        setError("");
      } else {
        setLocal(valorRef.current);
      }
      return;
    }

    if (Math.abs(valor - valorRef.current) < meta.step / 10) {
      setLocal(valorRef.current);
      return;
    }

    setLocal(valor);
    valorRef.current = valor;
    setError("");
  }, [valor, setupKey, manual, guardando, meta.step]);

  const alcanzado = objetivoAlcanzado(sensorKey, lectura, local);
  const estadoClass = alcanzado
    ? "indicador-objetivo indicador-objetivo--ok"
    : "indicador-objetivo indicador-objetivo--bajo";

  const guardar = async (nuevo: number) => {
    if (!editable || guardando || !interaccionUsuarioRef.current) return;

    const final = redondearPaso(
      limitarSetpoint(nuevo, meta.min, meta.max),
      meta.step,
    );

    if (Math.abs(final - valorRef.current) < meta.step / 10) {
      setManual(null);
      setLocal(valorRef.current);
      interaccionUsuarioRef.current = false;
      return;
    }

    setGuardando(true);
    setError("");
    setLocal(final);
    setManual(null);

    try {
      await guardarSetpointControl(
        usuario,
        clave,
        tanqueId,
        setupKey,
        final,
      );
      valorRef.current = final;
      pendienteRef.current = final;
      registrarOverrideControl(tanqueId, setupKey, final);
    } catch (e) {
      pendienteRef.current = null;
      setLocal(valorRef.current);
      setError(e instanceof Error ? e.message : "No se pudo guardar");
    } finally {
      setGuardando(false);
      interaccionUsuarioRef.current = false;
    }
  };

  const confirmarManual = () => {
    if (!montadoRef.current || manual === null) return;

    const texto = manual.trim().replace(",", ".");

    if (texto === "") {
      setManual(null);
      setLocal(valorRef.current);
      interaccionUsuarioRef.current = false;
      return;
    }

    const parsed = Number(texto);
    if (Number.isNaN(parsed)) {
      setManual(null);
      setLocal(valorRef.current);
      setError("Valor no válido");
      interaccionUsuarioRef.current = false;
      return;
    }

    void guardar(parsed);
  };

  const sliderValue = limitarSetpoint(local, meta.min, meta.max);
  const sucio = Math.abs(local - valorRef.current) >= meta.step / 10;
  const metaSensor = metaEsp32(sensorKey);
  const guardarExplicito = () => {
    interaccionUsuarioRef.current = true;
    void guardar(local);
  };

  return (
    <div
      className={`indicador-setpoint ${
        alcanzado ? "indicador-setpoint--ok" : "indicador-setpoint--bajo"
      }`}
    >
      <div className="indicador-setpoint-linea">
        <input
          type="text"
          inputMode="decimal"
          className={`indicador-setpoint-valor indicador-setpoint-input ${estadoClass}`}
          value={manual ?? formatoLectura(sensorKey, local)}
          disabled={!editable || guardando}
          title={`Editar ${meta.label} manualmente`}
          aria-label={`Editar ${meta.label}`}
          onFocus={() => {
            if (!editable || guardando) return;
            interaccionUsuarioRef.current = true;
            setManual(valorParaEdicionSetpoint(sensorKey, local));
            setError("");
          }}
          onChange={(e) => {
            setManual(e.target.value);
            const parsed = Number(e.target.value.replace(",", "."));
            if (!Number.isNaN(parsed)) {
              setLocal(parsed);
            }
          }}
          onBlur={confirmarManual}
          onKeyDown={(e) => {
            if (e.key === "Enter") {
              e.preventDefault();
              confirmarManual();
              (e.target as HTMLInputElement).blur();
            }
            if (e.key === "Escape") {
              setManual(null);
              setLocal(valorRef.current);
              setError("");
              (e.target as HTMLInputElement).blur();
            }
          }}
        />
        {meta.unidad && (
          <span className={`indicador-setpoint-unidad ${estadoClass}`}>
            {meta.unidad}
          </span>
        )}
        {guardando && (
          <span className="indicador-guardando" aria-live="polite">
            …
          </span>
        )}
      </div>
      {metaSensor && "optimo" in metaSensor && metaSensor.optimo && (
        <span className="indicador-rango-optimo" title="Rango ideal según tabla de referencia">
          Óptimo: {metaSensor.optimo}
        </span>
      )}
      <input
        type="range"
        className="indicador-setpoint-slider"
        min={meta.min}
        max={meta.max}
        step={meta.step}
        value={sliderValue}
        disabled={!editable || guardando}
        title={`Ajustar ${meta.label} con la barra (pulsa Guardar para enviar)`}
        aria-label={`Ajustar ${meta.label} con la barra`}
        onPointerDown={() => {
          interaccionUsuarioRef.current = true;
        }}
        onChange={(e) => {
          setManual(null);
          setLocal(redondearPaso(Number(e.target.value), meta.step));
        }}
      />
      <BotonGuardarCambio
        visible={editable && sucio}
        guardando={guardando}
        onGuardar={guardarExplicito}
      />
      {error && (
        <span className="indicador-error" role="alert">
          {error}
        </span>
      )}
    </div>
  );
}

type UsuarioEditorProps = {
  variableKey: ClaveVariableUsuario;
  valor: number;
  editable: boolean;
  usuario: string;
  clave: string;
  tanqueId: string;
};

function UsuarioEditor({
  variableKey,
  valor,
  editable,
  usuario,
  clave,
  tanqueId,
}: UsuarioEditorProps) {
  const meta = metaUsuario(variableKey);
  const [local, setLocal] = useState(valor);
  const [manual, setManual] = useState<string | null>(null);
  const [guardando, setGuardando] = useState(false);
  const [error, setError] = useState("");
  const valorRef = useRef(valor);
  /** Valor guardado en Firebase pendiente de confirmación por el listener. */
  const pendienteRef = useRef<number | null>(null);
  const interaccionUsuarioRef = useRef(false);
  const montadoRef = useRef(true);

  useEffect(() => {
    montadoRef.current = true;
    interaccionUsuarioRef.current = false;
    return () => {
      montadoRef.current = false;
    };
  }, [tanqueId, variableKey]);

  useEffect(() => {
    if (manual !== null || guardando) return;

    if (pendienteRef.current !== null) {
      if (Math.abs(valor - pendienteRef.current) < meta.step / 10) {
        pendienteRef.current = null;
        valorRef.current = valor;
        setLocal(valor);
        setError("");
      } else {
        setLocal(valorRef.current);
      }
      return;
    }

    if (Math.abs(valor - valorRef.current) < meta.step / 10) {
      setLocal(valorRef.current);
      return;
    }

    setLocal(valor);
    valorRef.current = valor;
    setError("");
  }, [valor, variableKey, manual, guardando, meta.step]);

  const guardar = async (nuevo: number) => {
    if (!editable || guardando || !interaccionUsuarioRef.current) return;

    const final = redondearPaso(
      limitarSetpoint(nuevo, meta.min, meta.max),
      meta.step,
    );

    if (Math.abs(final - valorRef.current) < meta.step / 10) {
      setManual(null);
      setLocal(valorRef.current);
      interaccionUsuarioRef.current = false;
      return;
    }

    setGuardando(true);
    setError("");
    setLocal(final);
    setManual(null);

    try {
      await guardarVariableUsuario(
        usuario,
        clave,
        tanqueId,
        variableKey,
        final,
      );
      valorRef.current = final;
      pendienteRef.current = final;
    } catch (e) {
      pendienteRef.current = null;
      setLocal(valorRef.current);
      setError(e instanceof Error ? e.message : "No se pudo guardar");
    } finally {
      setGuardando(false);
      interaccionUsuarioRef.current = false;
    }
  };

  const confirmarManual = () => {
    if (!montadoRef.current || manual === null) return;

    const texto = manual.trim().replace(",", ".");

    if (texto === "") {
      setManual(null);
      setLocal(valorRef.current);
      interaccionUsuarioRef.current = false;
      return;
    }

    const parsed = Number(texto);
    if (Number.isNaN(parsed)) {
      setManual(null);
      setLocal(valorRef.current);
      setError("Valor no válido");
      interaccionUsuarioRef.current = false;
      return;
    }

    void guardar(parsed);
  };

  const nivel = nivelCalidadUsuario(variableKey, local);
  const claseCalidad = claseCalidadAgua(nivel);
  const sucio = Math.abs(local - valorRef.current) >= meta.step / 10;
  const guardarExplicito = () => {
    interaccionUsuarioRef.current = true;
    void guardar(local);
  };

  return (
    <div
      className={`indicador-setpoint indicador-setpoint--usuario ${claseCalidad}`}
    >
      <div className="indicador-setpoint-linea">
        <input
          type="text"
          inputMode="decimal"
          className={`indicador-setpoint-valor indicador-setpoint-input indicador-valor-usuario ${claseCalidad}`}
          value={manual ?? formatoUsuario(variableKey, local, meta.step)}
          disabled={!editable || guardando}
          title={`Editar ${meta.label} manualmente`}
          aria-label={`Editar ${meta.label}`}
          onFocus={() => {
            if (!editable || guardando) return;
            interaccionUsuarioRef.current = true;
            setManual(valorParaEdicion(variableKey, local, meta.step));
            setError("");
          }}
          onChange={(e) => {
            setManual(e.target.value);
            const parsed = Number(e.target.value.replace(",", "."));
            if (!Number.isNaN(parsed)) {
              setLocal(parsed);
            }
          }}
          onBlur={confirmarManual}
          onKeyDown={(e) => {
            if (e.key === "Enter") {
              e.preventDefault();
              confirmarManual();
              (e.target as HTMLInputElement).blur();
            }
            if (e.key === "Escape") {
              setManual(null);
              setLocal(valorRef.current);
              setError("");
              interaccionUsuarioRef.current = false;
              (e.target as HTMLInputElement).blur();
            }
          }}
        />
        {meta.unidad && (
          <span
            className={`indicador-setpoint-unidad indicador-valor-usuario ${claseCalidad}`}
          >
            {meta.unidad}
          </span>
        )}
        {guardando && (
          <span className="indicador-guardando" aria-live="polite">
            …
          </span>
        )}
      </div>
      <span className="indicador-rango-optimo" title="Rango ideal según tabla de referencia">
        Óptimo: {meta.optimo}
      </span>
      <input
        type="range"
        className={`indicador-setpoint-slider ${claseCalidad}`}
        min={meta.min}
        max={meta.max}
        step={meta.step}
        value={local}
        disabled={!editable || guardando}
        title={`Ajustar ${meta.label} con la barra (pulsa Guardar para enviar)`}
        aria-label={`Ajustar ${meta.label} con la barra`}
        onPointerDown={() => {
          interaccionUsuarioRef.current = true;
        }}
        onChange={(e) => {
          setManual(null);
          setLocal(redondearPaso(Number(e.target.value), meta.step));
        }}
      />
      <BotonGuardarCambio
        visible={editable && sucio}
        guardando={guardando}
        onGuardar={guardarExplicito}
      />
      {error && (
        <span className="indicador-error" role="alert">
          {error}
        </span>
      )}
    </div>
  );
}

type ProduccionEditorProps = {
  variableKey: ClaveVariableProduccion;
  valor: number;
  produccion: ProduccionTanque;
  editable: boolean;
  usuario: string;
  clave: string;
  tanqueId: string;
};

function ProduccionEditor({
  variableKey,
  valor,
  produccion,
  editable,
  usuario,
  clave,
  tanqueId,
}: ProduccionEditorProps) {
  const meta = metaProduccion(variableKey);
  const [local, setLocal] = useState(valor);
  const [manual, setManual] = useState<string | null>(null);
  const [guardando, setGuardando] = useState(false);
  const [error, setError] = useState("");
  const valorRef = useRef(valor);
  const pendienteRef = useRef<number | null>(null);
  const interaccionUsuarioRef = useRef(false);
  const montadoRef = useRef(true);

  useEffect(() => {
    montadoRef.current = true;
    interaccionUsuarioRef.current = false;
    return () => {
      montadoRef.current = false;
    };
  }, [tanqueId, variableKey]);

  useEffect(() => {
    if (manual !== null || guardando) return;

    if (pendienteRef.current !== null) {
      if (Math.abs(valor - pendienteRef.current) < meta.step / 10) {
        pendienteRef.current = null;
        valorRef.current = valor;
        setLocal(valor);
        setError("");
      } else {
        setLocal(valorRef.current);
      }
      return;
    }

    if (Math.abs(valor - valorRef.current) < meta.step / 10) {
      setLocal(valorRef.current);
      return;
    }

    setLocal(valor);
    valorRef.current = valor;
    setError("");
  }, [valor, variableKey, manual, guardando, meta.step]);

  const guardar = async (nuevo: number) => {
    if (!editable || guardando || !interaccionUsuarioRef.current) return;

    const final = redondearPaso(
      limitarSetpoint(nuevo, meta.min, meta.max),
      meta.step,
    );

    if (Math.abs(final - valorRef.current) < meta.step / 10) {
      setManual(null);
      setLocal(valorRef.current);
      interaccionUsuarioRef.current = false;
      return;
    }

    setGuardando(true);
    setError("");
    setLocal(final);
    setManual(null);

    try {
      await guardarVariableProduccion(
        usuario,
        clave,
        tanqueId,
        variableKey,
        final,
        {
          peces: variableKey === "peces" ? final : produccion.peces,
          pesoPromedio:
            variableKey === "pesoPromedio" ? final : produccion.pesoPromedio,
        },
      );
      valorRef.current = final;
      pendienteRef.current = final;
    } catch (e) {
      pendienteRef.current = null;
      setLocal(valorRef.current);
      setError(e instanceof Error ? e.message : "No se pudo guardar");
    } finally {
      setGuardando(false);
      interaccionUsuarioRef.current = false;
    }
  };

  const confirmarManual = () => {
    if (!montadoRef.current || manual === null) return;

    const texto = manual.trim().replace(",", ".");

    if (texto === "") {
      setManual(null);
      setLocal(valorRef.current);
      interaccionUsuarioRef.current = false;
      return;
    }

    const parsed = Number(texto);
    if (Number.isNaN(parsed)) {
      setManual(null);
      setLocal(valorRef.current);
      setError("Valor no válido");
      interaccionUsuarioRef.current = false;
      return;
    }

    void guardar(parsed);
  };

  const sliderValue = limitarSetpoint(local, meta.min, meta.max);
  const sucio = Math.abs(local - valorRef.current) >= meta.step / 10;
  const guardarExplicito = () => {
    interaccionUsuarioRef.current = true;
    void guardar(local);
  };

  return (
    <div className="indicador-setpoint indicador-setpoint--usuario">
      <div className="indicador-setpoint-linea">
        <input
          type="text"
          inputMode="decimal"
          className="indicador-setpoint-valor indicador-setpoint-input indicador-valor-usuario"
          value={manual ?? formatoUsuario(variableKey, local, meta.step)}
          disabled={!editable || guardando}
          title={`Editar ${meta.label} manualmente`}
          aria-label={`Editar ${meta.label}`}
          onFocus={() => {
            if (!editable || guardando) return;
            interaccionUsuarioRef.current = true;
            setManual(valorParaEdicion(variableKey, local, meta.step));
            setError("");
          }}
          onChange={(e) => {
            setManual(e.target.value);
            const parsed = Number(e.target.value.replace(",", "."));
            if (!Number.isNaN(parsed)) setLocal(parsed);
          }}
          onBlur={confirmarManual}
          onKeyDown={(e) => {
            if (e.key === "Enter") {
              e.preventDefault();
              confirmarManual();
              (e.target as HTMLInputElement).blur();
            }
            if (e.key === "Escape") {
              setManual(null);
              setLocal(valorRef.current);
              setError("");
              interaccionUsuarioRef.current = false;
              (e.target as HTMLInputElement).blur();
            }
          }}
        />
        {meta.unidad ? (
          <span className="indicador-setpoint-unidad indicador-valor-usuario">
            {meta.unidad}
          </span>
        ) : null}
        {guardando && (
          <span className="indicador-guardando" aria-live="polite">
            …
          </span>
        )}
      </div>
      <span className="indicador-rango-optimo" title={meta.ayuda}>
        {meta.ayuda}
      </span>
      <input
        type="range"
        className="indicador-setpoint-slider"
        min={meta.min}
        max={meta.max}
        step={meta.step}
        value={sliderValue}
        disabled={!editable || guardando}
        title={`Ajustar ${meta.label} con la barra (pulsa Guardar para enviar)`}
        aria-label={`Ajustar ${meta.label} con la barra`}
        onPointerDown={() => {
          interaccionUsuarioRef.current = true;
        }}
        onChange={(e) => {
          setManual(null);
          setLocal(redondearPaso(Number(e.target.value), meta.step));
        }}
      />
      <BotonGuardarCambio
        visible={editable && sucio}
        guardando={guardando}
        onGuardar={guardarExplicito}
      />
      {error && (
        <span className="indicador-error" role="alert">
          {error}
        </span>
      )}
    </div>
  );
}

export default function IndicadoresSensores({
  sensores,
  control,
  variablesUsuario,
  produccion,
  especie = null,
  compacto = false,
  seccion = "todas",
  enUso = true,
  usuario = null,
  clave = null,
  tanqueId = null,
}: Props) {
  const editableControl = Boolean(
    enUso && usuario && clave && tanqueId && control,
  );
  const editableUsuario = Boolean(
    enUso && usuario && clave && tanqueId && variablesUsuario,
  );
  const editableProduccion = Boolean(
    enUso && usuario && clave && tanqueId && produccion,
  );

  const mostrarPrincipales = seccion === "todas" || seccion === "principales";
  const mostrarSecundarias = seccion === "todas" || seccion === "secundarias";

  /** Calidad (nitritos…) va en el bloque de 3 filas con los sensores. */
  const usuariosCalidad = VARIABLES_USUARIO.filter((item) =>
    ["nitritos", "nitratos", "amoniaco"].includes(item.key),
  );
  const metaAlimentacion = VARIABLES_USUARIO.find(
    (item) => item.key === "alimentacion",
  );
  const metaTurbidez = VARIABLES_ESP32.find((item) => item.key === "turbidez");

  return (
    <section
      className={`indicadores ${compacto ? "indicadores--compacto" : ""} ${
        seccion === "principales" || seccion === "todas"
          ? "indicadores--principales"
          : ""
      } ${seccion === "secundarias" ? "indicadores--secundarias" : ""}`}
      aria-label={
        seccion === "secundarias"
          ? "Producción"
          : "Sensores y variables del tanque"
      }
    >
      {mostrarPrincipales &&
        VARIABLES_ESP32_GRID.map((item) => {
          const setupKey = SETUP_POR_SENSOR[item.key];
          const enControl = Boolean(setupKey && control);
          const objetivo =
            enControl && setupKey && control
              ? valorObjetivoControl(control, setupKey)
              : undefined;
          const lectura = sensores[item.key];

          return (
            <div
              className={`cardIndicador${enControl ? " cardIndicador--control" : ""}`}
              key={item.key}
            >
              <span>
                {item.icono} {item.label}
              </span>
              <h2 className={enControl ? "indicador-valores" : undefined}>
                {!enUso ? (
                  "—"
                ) : enControl &&
                  setupKey &&
                  control &&
                  objetivo !== undefined ? (
                  <>
                    <span className="indicador-lectura">
                      {formatoLectura(item.key, lectura)}
                      {item.unidad && ` ${item.unidad}`}
                    </span>
                    <span className="indicador-flecha" aria-hidden="true">
                      <svg
                        className="indicador-flecha__svg"
                        viewBox="0 0 40 20"
                        width="28"
                        height="14"
                        focusable="false"
                      >
                        <path
                          d="M2 10 H28 M22 3 L35 10 L22 17"
                          fill="none"
                          stroke="currentColor"
                          strokeWidth="4.5"
                          strokeLinecap="round"
                          strokeLinejoin="round"
                        />
                      </svg>
                    </span>
                    {editableControl ? (
                      <SetpointEditor
                        sensorKey={item.key}
                        setupKey={setupKey}
                        lectura={lectura}
                        valor={objetivo}
                        editable={editableControl}
                        usuario={usuario!}
                        clave={clave!}
                        tanqueId={tanqueId!}
                      />
                    ) : (
                      <span
                        className={
                          objetivoAlcanzado(item.key, lectura, objetivo)
                            ? "indicador-objetivo indicador-objetivo--ok"
                            : "indicador-objetivo indicador-objetivo--bajo"
                        }
                      >
                        {formatoLectura(item.key, objetivo)}
                        {item.unidad && ` ${item.unidad}`}
                      </span>
                    )}
                  </>
                ) : (
                  <>
                    {formatoLectura(item.key, sensores[item.key])}
                    {item.unidad && ` ${item.unidad}`}
                    {"optimo" in item && item.optimo && (
                      <span className="indicador-rango-optimo">
                        Óptimo: {item.optimo}
                      </span>
                    )}
                  </>
                )}
              </h2>
            </div>
          );
        })}

      {mostrarPrincipales && variablesUsuario && metaAlimentacion && produccion && (
        <div
          className="cardIndicador cardIndicador--usuario cardIndicador--solo-lectura cardIndicador--dato-calculado"
          key="alimentacion"
        >
          <span>
            {metaAlimentacion.icono} {metaAlimentacion.label}
          </span>
          <h2 className="indicador-valores indicador-valores--usuario">
            {!enUso ? (
              "—"
            ) : (
              <>
                <span className="indicador-valor-calculado">
                  {(() => {
                    const gramos = calcularAlimentacionDiariaG(
                      produccion.peces,
                      especie,
                      produccion.semanas,
                    );
                    return gramos !== null
                      ? `${formatoLectura("alimentacion", gramos)} ${metaAlimentacion.unidad}`
                      : "—";
                  })()}
                </span>
                <span className="indicador-rango-optimo" title="Cálculo automático">
                  {metaAlimentacion.ayuda}
                  {especie && etiquetaEspecie(especie)
                    ? ` (${etiquetaEspecie(especie)}, sem. ${produccion.semanas})`
                    : especie
                      ? ""
                      : " — elige especie en Configuración"}
                </span>
              </>
            )}
          </h2>
        </div>
      )}

      {mostrarPrincipales &&
        variablesUsuario &&
        usuariosCalidad.map((item) => {
          const valor = variablesUsuario[item.key];

          return (
            <div
              className="cardIndicador cardIndicador--usuario"
              key={item.key}
            >
              <span>
                {item.icono} {item.label}
                {item.formula ? ` (${item.formula})` : ""}
              </span>
              <h2 className="indicador-valores indicador-valores--usuario">
                {!enUso ? (
                  "—"
                ) : editableUsuario ? (
                  <UsuarioEditor
                    variableKey={item.key}
                    valor={valor}
                    editable={editableUsuario}
                    usuario={usuario!}
                    clave={clave!}
                    tanqueId={tanqueId!}
                  />
                ) : (
                  <>
                    <span
                      className={claseCalidadAgua(
                        nivelCalidadUsuario(item.key, valor),
                      )}
                    >
                      {formatoLectura(item.key, valor)}
                      {item.unidad && ` ${item.unidad}`}
                    </span>
                    <span className="indicador-rango-optimo">
                      Óptimo: {item.optimo}
                    </span>
                  </>
                )}
              </h2>
            </div>
          );
        })}

      {mostrarSecundarias &&
        produccion &&
        VARIABLES_PRODUCCION.map((item) => {
          if (item.key === "biomasa") {
            const biomasaReal = calcularBiomasaKg(
              produccion.peces,
              produccion.pesoPromedio,
            );
            const biomasaTeorica = textoBiomasaTeorica(
              produccion.peces,
              especie,
              produccion.semanas,
            );

            return (
              <div
                className="cardIndicador cardIndicador--usuario cardIndicador--solo-lectura cardIndicador--dato-calculado"
                key={item.key}
              >
                <span>
                  {item.icono} {item.label}
                </span>
                <h2 className="indicador-valores indicador-valores--usuario">
                  {!enUso ? (
                    "—"
                  ) : (
                    <>
                      <span className="indicador-valor-calculado">
                        {formatoLectura(item.key, biomasaReal)}
                        {item.unidad ? ` ${item.unidad}` : ""}
                      </span>
                      <span
                        className="indicador-rango-optimo"
                        title="Cálculo automático"
                      >
                        Real: {item.ayudaReal}
                      </span>
                      <span
                        className="indicador-rango-optimo"
                        title={item.ayudaTeorica}
                      >
                        Teórica:{" "}
                        <span className="indicador-dato-calculado-detalle">
                          {biomasaTeorica === "—"
                            ? especie
                              ? "tabla según semanas de cultivo"
                              : "elige especie en Configuración"
                            : biomasaTeorica}
                        </span>
                        {especie && etiquetaEspecie(especie)
                          ? ` (${etiquetaEspecie(especie)}, sem. ${produccion.semanas})`
                          : ""}
                      </span>
                    </>
                  )}
                </h2>
              </div>
            );
          }

          if (item.key === "conversion") {
            const conversionReal = textoConversionReal(
              produccion.pesoPromedio,
              especie,
              produccion.semanas,
            );
            const conversionEstimada = textoConversionEstimada(
              especie,
              produccion.semanas,
            );
            const conversionBaja = conversionRealPorDebajoEstimada(
              produccion.pesoPromedio,
              especie,
              produccion.semanas,
            );

            return (
              <div
                className={`cardIndicador cardIndicador--usuario cardIndicador--solo-lectura${
                  conversionBaja ? " cardIndicador--conversion-baja" : ""
                }`}
                key={item.key}
              >
                <span>
                  {item.icono} {item.label}
                </span>
                <h2 className="indicador-valores indicador-valores--usuario">
                  {!enUso ? (
                    "—"
                  ) : (
                    <>
                      <span className="indicador-valor-usuario indicador-valor-conversion">
                        <span className="indicador-conversion-linea">
                          Real: {conversionReal}
                        </span>
                        <span className="indicador-conversion-linea">
                          Estimada:{" "}
                          {conversionEstimada === "—"
                            ? especie
                              ? "tabla según semanas"
                              : "elige especie en Configuración"
                            : conversionEstimada}
                        </span>
                      </span>
                      <span
                        className="indicador-rango-optimo"
                        title="Cálculo automático"
                      >
                        Real: {item.ayudaReal}
                      </span>
                      <span
                        className="indicador-rango-optimo"
                        title={item.ayudaTeorica}
                      >
                        Estimada: {item.ayudaTeorica}
                        {especie && etiquetaEspecie(especie)
                          ? ` (${etiquetaEspecie(especie)}, sem. ${produccion.semanas})`
                          : ""}
                      </span>
                    </>
                  )}
                </h2>
              </div>
            );
          }

          const valor = produccion[item.key];

          return (
            <div
              className="cardIndicador cardIndicador--usuario"
              key={item.key}
            >
              <span>
                {item.icono} {item.label}
              </span>
              <h2 className="indicador-valores indicador-valores--usuario">
                {!enUso ? (
                  "—"
                ) : editableProduccion ? (
                  <ProduccionEditor
                    variableKey={item.key}
                    valor={valor}
                    produccion={produccion}
                    editable={editableProduccion}
                    usuario={usuario!}
                    clave={clave!}
                    tanqueId={tanqueId!}
                  />
                ) : (
                  <>
                    <span className="indicador-valor-usuario">
                      {formatoLectura(item.key, valor)}
                      {item.unidad ? ` ${item.unidad}` : ""}
                    </span>
                    <span className="indicador-rango-optimo">{item.ayuda}</span>
                  </>
                )}
              </h2>
            </div>
          );
        })}

      {mostrarPrincipales && metaTurbidez && (
        <div className="cardIndicador" key="turbidez">
          <span>
            {metaTurbidez.icono} {metaTurbidez.label}
          </span>
          <h2>
            {!enUso ? (
              "—"
            ) : (
              <>
                {formatoLectura("turbidez", sensores.turbidez)}
                {metaTurbidez.unidad && ` ${metaTurbidez.unidad}`}
              </>
            )}
          </h2>
        </div>
      )}
    </section>
  );
}
