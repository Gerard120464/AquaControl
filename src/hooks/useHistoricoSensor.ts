import { useEffect, useState } from "react";
import {
  cargarHistoricoSensorHttp,
  suscribirHistoricoSensor,
  type SensorHistorico,
} from "../services/historicoFirebase";
import type { PuntoHistorico } from "../utils/historicoSensores";

/** Lecturas desde Firebase historico/{sensor}/ (SDK + respaldo HTTP). */
export function useHistoricoSensor(
  usuario: string | null,
  tanqueId: string,
  sensor: SensorHistorico,
) {
  const [datos, setDatos] = useState<PuntoHistorico[]>([]);

  useEffect(() => {
    if (!usuario?.trim() || !tanqueId.trim()) {
      setDatos([]);
      return;
    }

    const usuarioNorm = usuario.trim().toUpperCase();
    const tanqueActual = tanqueId.trim();
    let activo = true;

    setDatos([]);

    const actualizar = (puntos: PuntoHistorico[]) => {
      if (!activo) return;
      setDatos(puntos);
    };

    const cancelar = suscribirHistoricoSensor(
      usuarioNorm,
      tanqueActual,
      sensor,
      actualizar,
    );

    const cargarHttp = () => {
      void cargarHistoricoSensorHttp(usuarioNorm, tanqueActual, sensor).then(
        (puntos) => {
          if (activo) actualizar(puntos);
        },
      );
    };

    cargarHttp();
    const intervalo = window.setInterval(cargarHttp, 10_000);

    return () => {
      activo = false;
      cancelar?.();
      window.clearInterval(intervalo);
    };
  }, [usuario, tanqueId, sensor]);

  return datos;
}
