export interface PuntoHistorico {
  hora: string;
  valor: number;
}

export function tanqueTieneSensoresReportados(tanque: {
  sensores: {
    oxigeno: number;
    temperatura: number;
    temperaturaExterna: number;
    humedad: number;
  };
}): boolean {
  return (
    tanque.sensores.oxigeno > 0 ||
    tanque.sensores.temperatura > 0 ||
    tanque.sensores.temperaturaExterna > 0 ||
    tanque.sensores.humedad > 0
  );
}

export function tanqueTieneLecturaEnVivo(tanque: {
  conectado: boolean;
  sensores: {
    oxigeno: number;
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
}): boolean {
  return (
    historico.temperatura.length > 0 ||
    historico.temperaturaExterna.length > 0 ||
    historico.humedad.length > 0 ||
    (historico.oxigeno?.length ?? 0) > 0
  );
}
