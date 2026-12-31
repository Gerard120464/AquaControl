import type { Tanque } from "../../types/tanque";
import { useHistoricoSensor } from "../../hooks/useHistoricoSensor";
import {
  combinarHistoricoConEnVivo,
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
  const historicoOxigeno = useHistoricoSensor(usuario, tanque.id, "oxigeno");
  const historicoTds = useHistoricoSensor(usuario, tanque.id, "tds");
  const historicoPh = useHistoricoSensor(usuario, tanque.id, "ph");

  const lecturaEnVivo = tanqueTieneLecturaEnVivo(tanque);
  const sensoresReportados = tanqueTieneSensoresReportados(tanque);
  const tieneHistorico = tanqueTieneHistorico({
    temperatura: historicoTemperatura,
    temperaturaExterna: historicoTemperaturaExterna,
    humedad: historicoHumedad,
    oxigeno: historicoOxigeno,
    tds: historicoTds,
    ph: historicoPh,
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
  const valorOxigeno = lecturaEnVivo
    ? tanque.sensores.oxigeno
    : ultimoValor(historicoOxigeno, tanque.sensores.oxigeno);
  const valorTds = lecturaEnVivo
    ? tanque.sensores.tds
    : ultimoValor(historicoTds, tanque.sensores.tds);
  const valorPh = lecturaEnVivo
    ? tanque.sensores.ph
    : ultimoValor(historicoPh, tanque.sensores.ph);

  const serieTemperatura = combinarHistoricoConEnVivo(
    historicoTemperatura,
    valorTemperatura,
    lecturaEnVivo,
  );
  const serieTemperaturaExterna = combinarHistoricoConEnVivo(
    historicoTemperaturaExterna,
    valorTemperaturaExterna,
    lecturaEnVivo,
  );
  const serieHumedad = combinarHistoricoConEnVivo(
    historicoHumedad,
    valorHumedad,
    lecturaEnVivo,
  );
  const serieOxigeno = combinarHistoricoConEnVivo(
    historicoOxigeno,
    valorOxigeno,
    lecturaEnVivo,
  );
  const serieTds = combinarHistoricoConEnVivo(
    historicoTds,
    valorTds,
    lecturaEnVivo,
  );
  const seriePh = combinarHistoricoConEnVivo(
    historicoPh,
    valorPh,
    lecturaEnVivo,
  );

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
            Lectura actual: T {tanque.sensores.temperatura}°C · O₂{" "}
            {tanque.sensores.oxigeno} · DST {tanque.sensores.tds} · pH{" "}
            {tanque.sensores.ph}
          </p>
          <small>
            El histórico se acumula cada 5 min. La gráfica aparece al acumular
            puntos.
          </small>
        </div>
      ) : (
        <div className="panel-graficas__contenido">
          <HistoricoChart
            chartId={`${tanque.id}-temperatura`}
            titulo="🌡 Temp. agua"
            valorActual={valorTemperatura}
            unidad="°C"
            color="#d84315"
            datos={serieTemperatura}
            periodoHoras={24}
          />

          <HistoricoChart
            chartId={`${tanque.id}-temperatura-externa`}
            titulo="🌤 Temp. externa"
            valorActual={valorTemperaturaExterna}
            unidad="°C"
            color="#e65100"
            datos={serieTemperaturaExterna}
            periodoHoras={24}
          />

          <HistoricoChart
            chartId={`${tanque.id}-humedad`}
            titulo="💦 Humedad"
            valorActual={valorHumedad}
            unidad="%"
            color="#1565c0"
            datos={serieHumedad}
            periodoHoras={24}
          />

          <HistoricoChart
            chartId={`${tanque.id}-oxigeno`}
            titulo="💨 O₂"
            valorActual={valorOxigeno}
            unidad="mg/L"
            color="#00897b"
            datos={serieOxigeno}
            periodoHoras={24}
          />

          <HistoricoChart
            chartId={`${tanque.id}-tds`}
            titulo="💧 DST"
            valorActual={valorTds}
            unidad="ppm"
            color="#5e35b1"
            datos={serieTds}
            periodoHoras={24}
          />

          <HistoricoChart
            chartId={`${tanque.id}-ph`}
            titulo="🧪 pH"
            valorActual={valorPh}
            unidad=""
            color="#c62828"
            datos={seriePh}
            periodoHoras={24}
          />
        </div>
      )}
    </div>
  );
}
