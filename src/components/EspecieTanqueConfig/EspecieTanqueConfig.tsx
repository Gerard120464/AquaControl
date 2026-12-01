import { useEffect, useState } from "react";
import {
  ESPECIES_CULTIVO,
  esEspecieCultivo,
  etiquetaEspecie,
  type EspecieCultivo,
} from "../../constants/especiesCultivo";
import { leerNodoTanque } from "../../services/tanquesAdminService";
import { guardarEspecieTanque } from "../../services/tanqueEspecieService";
import "./EspecieTanqueConfig.css";

type Props = {
  usuario: string;
  clave: string;
  tanqueIds: string[];
  cargandoGlobal?: boolean;
};

type EstadoTanque = {
  especie: EspecieCultivo | "";
  guardando: boolean;
  mensaje: string;
};

export default function EspecieTanqueConfig({
  usuario,
  clave,
  tanqueIds,
  cargandoGlobal = false,
}: Props) {
  const [porTanque, setPorTanque] = useState<Record<string, EstadoTanque>>({});

  useEffect(() => {
    let cancelado = false;

    async function cargar() {
      const siguiente: Record<string, EstadoTanque> = {};
      for (const id of tanqueIds) {
        const nodo = await leerNodoTanque(usuario, id);
        const raw = typeof nodo?.especie === "string" ? nodo.especie : "";
        siguiente[id] = {
          especie: esEspecieCultivo(raw) ? raw : "",
          guardando: false,
          mensaje: "",
        };
      }
      if (!cancelado) setPorTanque(siguiente);
    }

    if (tanqueIds.length > 0) void cargar();
    else setPorTanque({});

    return () => {
      cancelado = true;
    };
  }, [usuario, tanqueIds]);

  const cambiarEspecie = (tanqueId: string, valor: string) => {
    setPorTanque((prev) => ({
      ...prev,
      [tanqueId]: {
        especie: esEspecieCultivo(valor) ? valor : "",
        guardando: false,
        mensaje: "",
      },
    }));
  };

  const guardar = async (tanqueId: string) => {
    const estado = porTanque[tanqueId];
    if (!estado) return;

    setPorTanque((prev) => ({
      ...prev,
      [tanqueId]: { ...estado, guardando: true, mensaje: "" },
    }));

    try {
      await guardarEspecieTanque(usuario, clave, tanqueId, estado.especie);
      setPorTanque((prev) => ({
        ...prev,
        [tanqueId]: {
          ...estado,
          guardando: false,
          mensaje: estado.especie
            ? `Guardado: ${etiquetaEspecie(estado.especie)}`
            : "Especie eliminada",
        },
      }));
    } catch (error) {
      setPorTanque((prev) => ({
        ...prev,
        [tanqueId]: {
          ...estado,
          guardando: false,
          mensaje:
            error instanceof Error ? error.message : "No se pudo guardar",
        },
      }));
    }
  };

  if (tanqueIds.length === 0) return null;

  return (
    <section className="especie-tanque">
      <h3>Especie a cultivar por tanque</h3>
      <p>
        Define la especie para calcular biomasa y alimentación teórica según la
        tabla de conversión (semanas 1–30).
      </p>
      <ul className="especie-tanque__lista">
        {tanqueIds.map((id) => {
          const estado = porTanque[id];
          const deshabilitado = cargandoGlobal || !estado || estado.guardando;

          return (
            <li key={id} className="especie-tanque__item">
              <span className="especie-tanque__id">{id}</span>
              <select
                className="especie-tanque__select"
                value={estado?.especie ?? ""}
                disabled={deshabilitado}
                onChange={(e) => cambiarEspecie(id, e.target.value)}
                aria-label={`Especie de ${id}`}
              >
                <option value="">— Seleccionar especie —</option>
                {ESPECIES_CULTIVO.map((item) => (
                  <option key={item.id} value={item.id}>
                    {item.label}
                  </option>
                ))}
              </select>
              <button
                type="button"
                className="especie-tanque__btn"
                disabled={deshabilitado}
                onClick={() => void guardar(id)}
              >
                {estado?.guardando ? "…" : "Guardar"}
              </button>
              {estado?.mensaje && (
                <span className="especie-tanque__mensaje">{estado.mensaje}</span>
              )}
            </li>
          );
        })}
      </ul>
    </section>
  );
}
