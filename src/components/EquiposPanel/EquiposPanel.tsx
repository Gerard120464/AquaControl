import { useEffect, useRef, useState } from "react";
import { EQUIPOS_TANQUE } from "../../constants/equiposTanque";
import { guardarEstadoEquipo } from "../../services/equiposService";
import type { ClaveEquipo, EquiposTanque, EstadoEquipo } from "../../types/tanque";
import {
  claseEquipo,
  equipoEncendido,
  etiquetaEquipo,
} from "../../utils/estadoEquipo";
import "./EquiposPanel.css";

type Props = {
  tanqueId: string;
  tanqueNombre: string;
  equipos: EquiposTanque;
  enUso?: boolean;
  usuario: string;
  clave: string;
};

export default function EquiposPanel({
  tanqueId,
  tanqueNombre,
  equipos,
  enUso = true,
  usuario,
  clave,
}: Props) {
  const [vista, setVista] = useState(equipos);
  const [guardando, setGuardando] = useState<ClaveEquipo | null>(null);
  const [error, setError] = useState("");
  /** Evita que Firebase obsoleto pise un toggle recién guardado. */
  const pendienteRef = useRef<Partial<Record<ClaveEquipo, EstadoEquipo>>>({});

  useEffect(() => {
    pendienteRef.current = {};
    setVista(() => {
      const next = { ...equipos };
      for (const [clave, estadoPendiente] of Object.entries(
        pendienteRef.current,
      )) {
        const key = clave as ClaveEquipo;
        if (equipos[key] === estadoPendiente) {
          delete pendienteRef.current[key];
        } else {
          next[key] = estadoPendiente;
        }
      }
      return next;
    });
  }, [equipos, tanqueId]);

  const alternar = async (equipo: ClaveEquipo) => {
    if (!enUso || guardando) return;

    const encendido = !equipoEncendido(vista[equipo]);
    const siguiente: EstadoEquipo = encendido ? "encendido" : "apagado";

    pendienteRef.current[equipo] = siguiente;
    setVista((prev) => ({ ...prev, [equipo]: siguiente }));
    setGuardando(equipo);
    setError("");

    try {
      await guardarEstadoEquipo(usuario, clave, tanqueId, equipo, encendido);
    } catch (e) {
      delete pendienteRef.current[equipo];
      setVista(equipos);
      setError(e instanceof Error ? e.message : "No se pudo guardar el equipo");
    } finally {
      setGuardando(null);
    }
  };

  return (
    <div className="panel equipos-panel">
      <h3>Equipos — {tanqueNombre}</h3>
      <p className="equipos-panel__ayuda">
        Enciende o apaga cada salida por separado. Si el equipo está ENCENDIDO,
        la ESP32 actúa sola: humidificador (GPIO23) solo si humedad &lt;
        setup_humedad; nanoburbujas (GPIO14) si O₂ &lt; setup_oxigeno o ORP &gt;
        setup_ORP; recirculador (GPIO19) si DST &gt; setup_DST o ORP &gt;
        setup_ORP (ORP alto enciende nano y recirc). El cambio se aplica en unos
        segundos.
      </p>

      <table className="tablaEquipos">
        <tbody>
          {EQUIPOS_TANQUE.map((item) => {
            const estado = vista[item.key];
            const encendido = equipoEncendido(estado);
            const ocupado = guardando === item.key;

            return (
              <tr key={item.key}>
                <td>
                  {item.label}
                  {item.triac && (
                    <span className="equipos-panel__triac"> TRIAC</span>
                  )}
                </td>
                <td>
                  <button
                    type="button"
                    className={`equipo-toggle ${encendido ? "equipo-toggle--on" : "equipo-toggle--off"} ${claseEquipo(estado)}`}
                    disabled={!enUso || Boolean(guardando)}
                    aria-pressed={encendido}
                    aria-label={`${encendido ? "Apagar" : "Encender"} ${item.label}`}
                    onClick={() => void alternar(item.key)}
                  >
                    {ocupado ? "…" : etiquetaEquipo(estado)}
                  </button>
                </td>
              </tr>
            );
          })}
        </tbody>
      </table>

      {error && (
        <p className="equipos-panel__error" role="alert">
          {error}
        </p>
      )}
    </div>
  );
}
