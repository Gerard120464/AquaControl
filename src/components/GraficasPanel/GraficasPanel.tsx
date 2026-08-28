import type { Tanque } from "../../types/tanque";
import { useHistoricoSensor } from "../../hooks/useHistoricoSensor";
import {
  tanqueTieneHistorico,
  tanqueTieneLecturaEnVivo,
  tanqueTieneSensoresReportados,
} from "../../utils/historicoSensores";
import HistoricoChart from "../HistoricoChart/HistoricoChart";
import "./GraficasPanel.css";

type Props = {
  tanque: Tanque;
  usuario: string | null;
};

function ultimoValor(
  historico: { hora: string; valor: number }[],
  fallback: number,
): number {
  return historico.at(-1)?.valor ?? fallback;
}

export default function GraficasPanel({ tanque, usuario }: Props) {
  const historicoTemperatura = useHistoricoSensor(
    usuario,
    tanque.id,
    "temperatura",
  );
  const historicoTemperaturaExterna = useHistoricoSensor(
    usuario,
    tanque.id,
    "temperaturaExterna",
  );
  const historicoHumedad = useHistoricoSensor(usuario, tanque.id, "humedad");

  const lecturaEnVivo = tanqueTieneLecturaEnVivo(tanque);
  const sensoresReportados = tanqueTieneSensoresReportados(tanque);
  const tieneHistorico = tanqueTieneHistorico({
    temperatura: historicoTemperatura,
    temperaturaExterna: historicoTemperaturaExterna,
    humedad: historicoHumedad,
  });

  const valorTemperatura = lecturaEnVivo
    ? tanque.sensores.temperatura
    : ultimoValor(historicoTemperatura, tanque.sensores.temperatura);
  const valorTemperaturaExterna = lecturaEnVivo
    ? tanque.sensores.temperaturaExterna
    : ultimoValor(
        historicoTemperaturaExterna,
        tanque.sensores.temperaturaExterna,
      );
  const valorHumedad = lecturaEnVivo
    ? tanque.sensores.humedad
    : ultimoValor(historicoHumedad, tanque.sensores.humedad);

  return (
    <div className="panel-graficas">
      <div className="panel-graficas__titulo">
        <h2>Últimas 24 horas — {tanque.nombre}</h2>
        {tieneHistorico && !lecturaEnVivo && (
          <small className="panel-graficas__aviso-prueba">
            Histórico guardado — tarjeta sin señal reciente
          </small>
        )}
      </div>

      {!tieneHistorico && !sensoresReportados ? (
        <div className="panel-graficas__sin-datos">
          <p>Sin datos de sensores para este tanque.</p>
          <small>
            Ruta en Firebase:{" "}
            <code>
              {usuario ?? "?"}/TANQUES/{tanque.id}/historico/
            </code>
            . La tarjeta guarda un punto cada 5 min (288/día).
          </small>
        </div>
      ) : !tieneHistorico ? (
        <div className="panel-graficas__sin-datos">
          <p>
            Lectura actual: T agua {tanque.sensores.temperatura}°C · T ext.{" "}
            {tanque.sensores.temperaturaExterna}°C · Hum{" "}
            {tanque.sensores.humedad}%
          </p>
          <small>
            El histórico se acumula en{" "}
            <code>historico/temperatura</code>,{" "}
            <code>historico/temperaturaExterna</code> y{" "}
            <code>historico/humedad</code> (cada 5 min). La gráfica aparece al
            acumular puntos.
          </small>
        </div>
      ) : (
        <div className="panel-graficas__contenido">
          <HistoricoChart
            chartId={`${tanque.id}-temperatura`}
            titulo="🌡 Temperatura del agua"
            valorActual={valorTemperatura}
            unidad="°C"
            color="#ff8a65"
            datos={historicoTemperatura}
            periodoHoras={24}
          />

          <HistoricoChart
            chartId={`${tanque.id}-temperatura-externa`}
            titulo="🌤 Temperatura externa"
            valorActual={valorTemperaturaExterna}
            unidad="°C"
            color="#ffb74d"
            datos={historicoTemperaturaExterna}
            periodoHoras={24}
          />

          <HistoricoChart
            chartId={`${tanque.id}-humedad`}
            titulo="💦 Humedad ambiente"
            valorActual={valorHumedad}
            unidad="%"
            color="#4fc3f7"
            datos={historicoHumedad}
            periodoHoras={24}
          />
        </div>
      )}
    </div>
  );
}
