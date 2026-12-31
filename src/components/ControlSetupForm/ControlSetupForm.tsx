import { useEffect, useState } from "react";
import { VARIABLES_CONTROL } from "../../constants/variablesTanque";
import { guardarVariablesControl } from "../../services/variablesControlService";
import type { VariablesControl } from "../../types/tanque";
import "./ControlSetupForm.css";

type Props = {
  usuario: string;
  clave: string;
  tanqueId: string;
  tanqueNombre: string;
  valores: VariablesControl;
  enUso?: boolean;
};

export default function ControlSetupForm({
  usuario,
  clave,
  tanqueId,
  tanqueNombre,
  valores,
  enUso = true,
}: Props) {
  const [form, setForm] = useState<VariablesControl>(valores);
  const [guardando, setGuardando] = useState(false);
  const [mensaje, setMensaje] = useState("");

  useEffect(() => {
    setForm(valores);
  }, [valores, tanqueId]);

  const actualizarCampo = (key: keyof VariablesControl, texto: string) => {
    const numero = texto === "" ? 0 : Number(texto);
    setForm((prev) => ({
      ...prev,
      [key]: Number.isFinite(numero) ? numero : prev[key],
    }));
  };

  const guardar = async () => {
    setGuardando(true);
    setMensaje("");
    try {
      await guardarVariablesControl(usuario, clave, tanqueId, form);
      setMensaje("Setpoints guardados en Firebase.");
    } catch (error) {
      setMensaje(
        error instanceof Error ? error.message : "No se pudo guardar.",
      );
    } finally {
      setGuardando(false);
    }
  };

  return (
    <section className="control-setup">
      <header className="control-setup__header">
        <h3>⚙ Objetivos de control — {tanqueNombre}</h3>
        <p>
          Ajusta los objetivos en Firebase (
          <code>setup_temperatura</code>, <code>setup_humedad</code>,{" "}
          <code>setup_oxigeno</code>, <code>setup_DST</code>,{" "}
          <code>setup_PH</code>, <code>setup_ORP</code>).
        </p>
      </header>

      <div className="control-setup__grid">
        {VARIABLES_CONTROL.map((item) => (
          <label className="control-setup__campo" key={item.key}>
            <span>
              {item.icono} {item.label}
              {item.unidad && ` (${item.unidad})`}
            </span>
            <input
              type="number"
              step={item.step}
              min={item.min}
              max={item.max}
              disabled={!enUso || guardando}
              value={form[item.key] === 0 ? "" : form[item.key]}
              placeholder={item.placeholder}
              onChange={(e) => actualizarCampo(item.key, e.target.value)}
            />
          </label>
        ))}
      </div>

      <div className="control-setup__acciones">
        <button
          type="button"
          className="control-setup__btn"
          disabled={!enUso || guardando}
          onClick={guardar}
        >
          {guardando ? "Guardando…" : "Guardar setpoints"}
        </button>
        {mensaje && (
          <p
            className={`control-setup__mensaje${
              mensaje.includes("guardados")
                ? " control-setup__mensaje--ok"
                : ""
            }`}
          >
            {mensaje}
          </p>
        )}
      </div>
    </section>
  );
}
