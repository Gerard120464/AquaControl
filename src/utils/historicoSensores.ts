export interface PuntoHistorico {
  hora: string;
  valor: number;
}

export function tanqueTieneSensoresReportados(tanque: {
  sensores: {
    oxigeno: number;
    tds: number;
    ph: number;
    temperatura: number;
    temperaturaExterna: number;
    humedad: number;
  };
}): boolean {
  return (
    tanque.sensores.oxigeno > 0 ||
    tanque.sensores.tds > 0 ||
    tanque.sensores.ph > 0 ||
    tanque.sensores.temperatura > 0 ||
    tanque.sensores.temperaturaExterna > 0 ||
    tanque.sensores.humedad > 0
  );
}

export function tanqueTieneLecturaEnVivo(tanque: {
  conectado: boolean;
  sensores: {
    oxigeno: number;
    tds: number;
    ph: number;
    temperatura: number;
    temperaturaExterna: number;
    humedad: number;
  };
}): boolean {
  if (!tanque.conectado) return false;
  return tanqueTieneSensoresReportados(tanque);
}

export function tanqueTieneHistorico(historico: {
  temperatura: PuntoHistorico[];
  temperaturaExterna: PuntoHistorico[];
  humedad: PuntoHistorico[];
  oxigeno?: PuntoHistorico[];
  tds?: PuntoHistorico[];
  ph?: PuntoHistorico[];
}): boolean {
  return (
    historico.temperatura.length > 0 ||
    historico.temperaturaExterna.length > 0 ||
    historico.humedad.length > 0 ||
    (historico.oxigeno?.length ?? 0) > 0 ||
    (historico.tds?.length ?? 0) > 0 ||
    (historico.ph?.length ?? 0) > 0
  );
}

/** Añade o actualiza el valor en vivo al final de la serie (gráfica sin esperar 5 min). */
export function combinarHistoricoConEnVivo(
  historico: PuntoHistorico[],
  valor: number,
  enVivo: boolean,
): PuntoHistorico[] {
  if (!enVivo || !Number.isFinite(valor) || valor <= 0) return historico;

  const hora = new Date().toLocaleTimeString("es-CO", {
    day: "2-digit",
    month: "2-digit",
    hour: "2-digit",
    minute: "2-digit",
  });

  if (historico.length === 0) {
    return [{ hora, valor }];
  }

  const ultimo = historico.at(-1)!;
  if (ultimo.hora === hora) {
    if (ultimo.valor === valor) return historico;
    return [...historico.slice(0, -1), { hora, valor }];
  }

  return [...historico, { hora, valor }];
}
