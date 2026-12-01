import { useEffect, useState, type CSSProperties } from "react";
import type { PuntoHistorico } from "../../utils/historicoSensores";
import "./HistoricoChart.css";

type Props = {
  chartId: string;
  titulo: string;
  valorActual: number;
  unidad: string;
  color: string;
  datos: PuntoHistorico[];
  periodoHoras?: number;
};

type ChartLayout = {
  ancho: number;
  alto: number;
  margen: { arriba: number; derecha: number; abajo: number; izquierda: number };
  grosorLinea: number;
  lineasGridY: number;
  maxEtiquetasX: number;
  mostrarTodosLosPuntos: boolean;
  radioPunto: number;
  radioUltimo: number;
  fontEjeY: number;
  fontEjeX: number;
  ampliado?: boolean;
};

const LAYOUT_COMPACTO: ChartLayout = {
  ancho: 320,
  alto: 130,
  margen: { arriba: 12, derecha: 12, abajo: 28, izquierda: 40 },
  grosorLinea: 2,
  lineasGridY: 3,
  maxEtiquetasX: 5,
  mostrarTodosLosPuntos: false,
  radioPunto: 1.5,
  radioUltimo: 3,
  fontEjeY: 10,
  fontEjeX: 10,
  ampliado: false,
};

const LAYOUT_AMPLIADO: ChartLayout = {
  ancho: 960,
  alto: 500,
  margen: { arriba: 36, derecha: 36, abajo: 56, izquierda: 72 },
  grosorLinea: 3,
  lineasGridY: 6,
  maxEtiquetasX: 10,
  mostrarTodosLosPuntos: true,
  radioPunto: 2.5,
  radioUltimo: 5,
  fontEjeY: 20, /* compacto 10 → ×2 */
  fontEjeX: 20,
  ampliado: true,
};

/** Colores más oscuros para buen contraste sobre fondo blanco. */
function colorContraste(base: string): string {
  const mapa: Record<string, string> = {
    "#ff8a65": "#d84315",
    "#ffb74d": "#e65100",
    "#4fc3f7": "#1565c0",
    "#d84315": "#bf360c",
    "#e65100": "#e65100",
    "#1565c0": "#0d47a1",
  };
  return mapa[base.toLowerCase()] ?? base;
}

function indicesEtiquetasEjeX(total: number, maximo: number): number[] {
  if (total <= 1) return [0];
  if (total <= 6) return [0, total - 1];

  const cantidad = Math.min(maximo, total);
  const ultimo = total - 1;
  const paso = ultimo / (cantidad - 1);

  const indices = Array.from({ length: cantidad }, (_, i) =>
    Math.min(ultimo, Math.round(i * paso)),
  );

  return [...new Set(indices)];
}

function etiquetaHoraCorta(hora: string): string {
  return hora.replace(/\s*(a\.?\s*m\.?|p\.?\s*m\.?)\.?/gi, "").trim();
}

function fraccionesGrid(cantidad: number): number[] {
  if (cantidad <= 1) return [0];
  return Array.from({ length: cantidad }, (_, i) => i / (cantidad - 1));
}

type ChartSvgProps = {
  chartId: string;
  color: string;
  datos: PuntoHistorico[];
  layout: ChartLayout;
};

function ChartSvg({ chartId, color, datos, layout }: ChartSvgProps) {
  const valores = datos.map((d) => d.valor);
  const minValor = Math.min(...valores);
  const maxValor = Math.max(...valores);
  const rango = maxValor - minValor || 1;

  const { ancho, alto, margen } = layout;
  const lineaColor = colorContraste(color);
  const areaAncho = ancho - margen.izquierda - margen.derecha;
  const areaAlto = alto - margen.arriba - margen.abajo;
  const divisor = Math.max(datos.length - 1, 1);

  const puntos = datos.map((punto, indice) => {
    const x = margen.izquierda + (indice / divisor) * areaAncho;
    const y =
      margen.arriba + areaAlto - ((punto.valor - minValor) / rango) * areaAlto;
    return { x, y, ...punto };
  });

  const linea = puntos
    .map((p, i) => `${i === 0 ? "M" : "L"} ${p.x} ${p.y}`)
    .join(" ");

  const areaBajo = `${linea} L ${puntos[puntos.length - 1].x} ${margen.arriba + areaAlto} L ${puntos[0].x} ${margen.arriba + areaAlto} Z`;

  const etiquetasEjeX = indicesEtiquetasEjeX(
    datos.length,
    layout.maxEtiquetasX,
  ).map((indice) => puntos[indice]);

  const muchosPuntos = puntos.length > 24 && !layout.mostrarTodosLosPuntos;

  return (
    <svg
      viewBox={`0 0 ${ancho} ${alto}`}
      className={`historico-chart__svg${
        layout.ampliado ? " historico-chart__svg--ampliado" : ""
      }`}
      preserveAspectRatio="xMidYMid meet"
    >
      <defs>
        <linearGradient id={`grad-${chartId}`} x1="0" y1="0" x2="0" y2="1">
          <stop
            offset="0%"
            stopColor={lineaColor}
            stopOpacity={layout.ampliado ? 0.42 : 0.28}
          />
          <stop
            offset="100%"
            stopColor={lineaColor}
            stopOpacity={layout.ampliado ? 0.06 : 0.03}
          />
        </linearGradient>
      </defs>

      <rect
        x={margen.izquierda}
        y={margen.arriba}
        width={areaAncho}
        height={areaAlto}
        className="historico-chart__area"
      />

      {fraccionesGrid(layout.lineasGridY).map((fraccion) => {
        const y = margen.arriba + areaAlto * (1 - fraccion);
        const valor = Math.round((minValor + rango * fraccion) * 10) / 10;
        return (
          <g key={fraccion}>
            <line
              x1={margen.izquierda}
              y1={y}
              x2={ancho - margen.derecha}
              y2={y}
              className={
                layout.ampliado
                  ? "historico-chart__grid historico-chart__grid--ampliado"
                  : "historico-chart__grid"
              }
            />
            <text
              x={margen.izquierda - (layout.ampliado ? 10 : 8)}
              y={y + (layout.ampliado ? 6 : 4)}
              textAnchor="end"
              className={
                layout.ampliado
                  ? "historico-chart__eje-y historico-chart__eje-y--ampliado"
                  : "historico-chart__eje-y"
              }
              fontSize={layout.fontEjeY}
              fontWeight={layout.ampliado ? 700 : 600}
            >
              {valor}
            </text>
          </g>
        );
      })}

      <path d={areaBajo} fill={`url(#grad-${chartId})`} />
      <path
        d={linea}
        className={
          layout.ampliado
            ? "historico-chart__linea historico-chart__linea--ampliado"
            : "historico-chart__linea"
        }
        stroke={lineaColor}
        strokeWidth={layout.grosorLinea}
        vectorEffect="non-scaling-stroke"
      />

      {puntos.map((punto, indice) => {
        const esUltimo = indice === puntos.length - 1;
        if (muchosPuntos && !esUltimo) return null;

        return (
          <circle
            key={`${punto.hora}-${indice}`}
            cx={punto.x}
            cy={punto.y}
            r={esUltimo ? layout.radioUltimo : layout.radioPunto}
            fill={esUltimo ? lineaColor : "#ffffff"}
            stroke={lineaColor}
            strokeWidth={esUltimo ? 2 : 1.25}
            vectorEffect="non-scaling-stroke"
            opacity={1}
          />
        );
      })}

      {etiquetasEjeX.map((punto, indice) => {
        const esPrimera = indice === 0;
        const esUltima = indice === etiquetasEjeX.length - 1;

        return (
          <text
            key={`${punto.hora}-x-${indice}`}
            x={punto.x}
            y={alto - (layout.ampliado ? 12 : 8)}
            textAnchor={esPrimera ? "start" : esUltima ? "end" : "middle"}
            className={
              layout.ampliado
                ? "historico-chart__eje-x historico-chart__eje-x--ampliado"
                : "historico-chart__eje-x"
            }
            fontSize={layout.fontEjeX}
            fontWeight={layout.ampliado ? 700 : 600}
          >
            {etiquetaHoraCorta(punto.hora)}
          </text>
        );
      })}
    </svg>
  );
}

type ChartCuerpoProps = {
  chartId: string;
  titulo: string;
  valorActual: number;
  unidad: string;
  color: string;
  datos: PuntoHistorico[];
  periodoHoras: number;
  layout: ChartLayout;
  ampliado?: boolean;
};

function ChartCuerpo({
  chartId,
  titulo,
  valorActual,
  unidad,
  color,
  datos,
  periodoHoras,
  layout,
  ampliado = false,
}: ChartCuerpoProps) {
  const colorValor = colorContraste(color);

  return (
    <>
      <div className="historico-chart__header">
        <h3>{titulo}</h3>
        <span
          className="historico-chart__valor"
          style={{ color: colorValor }}
        >
          {valorActual} {unidad}
        </span>
      </div>

      <ChartSvg
        chartId={chartId}
        color={color}
        datos={datos}
        layout={layout}
      />

      <span className="historico-chart__periodo">
        Últimas {periodoHoras} horas
        {!ampliado && datos.length > 0 && (
          <span className="historico-chart__hint"> · Clic para ampliar</span>
        )}
      </span>
    </>
  );
}

export default function HistoricoChart({
  chartId,
  titulo,
  valorActual,
  unidad,
  color,
  datos,
  periodoHoras = 24,
}: Props) {
  const [ampliado, setAmpliado] = useState(false);

  useEffect(() => {
    setAmpliado(false);
  }, [chartId]);

  useEffect(() => {
    if (!ampliado) return;

    const onKeyDown = (e: KeyboardEvent) => {
      if (e.key === "Escape") setAmpliado(false);
    };

    document.body.style.overflow = "hidden";
    window.addEventListener("keydown", onKeyDown);
    return () => {
      document.body.style.overflow = "";
      window.removeEventListener("keydown", onKeyDown);
    };
  }, [ampliado]);

  if (datos.length === 0) {
    return (
      <div className="historico-chart historico-chart--vacio">
        <div className="historico-chart__header">
          <h3>{titulo}</h3>
          <span className="historico-chart__valor" style={{ color }}>
            {valorActual} {unidad}
          </span>
        </div>
        <p className="historico-chart__vacio-texto">Sin puntos en el período</p>
      </div>
    );
  }

  return (
    <>
      <div
        className="historico-chart historico-chart--clic"
        role="button"
        tabIndex={0}
        title="Clic para ampliar la gráfica"
        aria-label={`Ampliar gráfica: ${titulo}`}
        onClick={() => setAmpliado(true)}
        onKeyDown={(e) => {
          if (e.key === "Enter" || e.key === " ") {
            e.preventDefault();
            setAmpliado(true);
          }
        }}
      >
        <ChartCuerpo
          chartId={chartId}
          titulo={titulo}
          valorActual={valorActual}
          unidad={unidad}
          color={color}
          datos={datos}
          periodoHoras={periodoHoras}
          layout={LAYOUT_COMPACTO}
        />
      </div>

      {ampliado && (
        <div
          className="historico-chart-modal"
          role="presentation"
          onClick={() => setAmpliado(false)}
        >
          <div
            className="historico-chart-modal__contenido"
            role="dialog"
            aria-modal="true"
            aria-label={titulo}
            onClick={(e) => e.stopPropagation()}
          >
            <button
              type="button"
              className="historico-chart-modal__cerrar"
              aria-label="Cerrar gráfica ampliada"
              onClick={() => setAmpliado(false)}
            >
              ×
            </button>

            <div
              className="historico-chart historico-chart--ampliado"
              style={{ "--chart-accent": colorContraste(color) } as CSSProperties}
            >
              <ChartCuerpo
                chartId={`${chartId}-ampliado`}
                titulo={titulo}
                valorActual={valorActual}
                unidad={unidad}
                color={color}
                datos={datos}
                periodoHoras={periodoHoras}
                layout={LAYOUT_AMPLIADO}
                ampliado
              />
            </div>
          </div>
        </div>
      )}
    </>
  );
}
