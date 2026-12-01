import { onValue, ref, type Unsubscribe } from "firebase/database";
import { FIREBASE_DATABASE_URL, obtenerDatabase } from "../config/firebase";
import type { NodoTanqueFirebase } from "../types/firebaseNodos";
import type {
  AlarmaTanque,
  ClaveEquipo,
  EquiposTanque,
  ProduccionTanque,
  Sensores,
  SensoresEsp32,
  Tanque,
  VariablesControl,
} from "../types/tanque";
import {
  contarTanquesEnLinea,
  INTERVALO_REVISION_CONEXION_MS,
  tarjetaEnLinea,
} from "../utils/conexionTarjeta";
import { normalizarEstadoEquipo } from "../utils/estadoEquipo";
import { leerValorSensor } from "../utils/firebaseNumeros";
import { calcularBiomasaKg } from "../constants/variablesTanque";
import {
  calcularAlimentacionDiariaG,
  calcularConversionReal,
} from "../constants/tablaBiomasaTeorica";
import { esEspecieCultivo, type EspecieCultivo } from "../constants/especiesCultivo";

const controlVacio: VariablesControl = {
  setup_temperatura: 28,
  setup_humedad: 70,
  setup_oxigeno: 7,
  setup_DST: 400,
  setup_PH: 7,
  setup_ORP: 400,
};

const sensoresVacios: Sensores = {
  oxigeno: 0,
  tds: 0,
  ph: 0,
  temperatura: 0,
  temperaturaExterna: 0,
  flujo: 0,
  humedad: 0,
  orp: 0,
  luminosidad: 0,
  turbidez: 0,
  nitritos: 0,
  nitratos: 0,
  amoniaco: 0,
  alimentacion: 0,
};

const equiposVacios: EquiposTanque = {
  calentador: "apagado",
  humedificador: "apagado",
  nanoburbujas: "apagado",
  recirculador: "apagado",
  correctorPh: "apagado",
  alimentador: "apagado",
  iluminacion: "apagado",
  reserva: "apagado",
};

const clavesEquipos: ClaveEquipo[] = [
  "calentador",
  "humedificador",
  "nanoburbujas",
  "recirculador",
  "correctorPh",
  "alimentador",
  "iluminacion",
  "reserva",
];

/** Lecturas en vivo en la raíz del tanque (no historico/). */
const LECTURAS_EN_VIVO: (keyof SensoresEsp32)[] = [
  "oxigeno",
  "tds",
  "ph",
  "temperatura",
  "temperaturaExterna",
  "humedad",
  "flujo",
  "orp",
  "luminosidad",
  "turbidez",
];

const INTERVALO_POLL_LECTURAS_MS = 10_000;

function mapearEquipos(nodo: NodoTanqueFirebase): EquiposTanque {
  const remoto = nodo.equipos ?? {};
  const equipos = { ...equiposVacios };

  for (const clave of clavesEquipos) {
    if (remoto[clave] !== undefined) {
      equipos[clave] = normalizarEstadoEquipo(remoto[clave]);
    }
  }

  return equipos;
}

const produccionVacia: ProduccionTanque = {
  biomasa: 0,
  peces: 0,
  pesoPromedio: 0,
  conversion: 0,
  semanas: 0,
};

function mapearProduccion(
  nodo: NodoTanqueFirebase,
  especie?: EspecieCultivo,
): ProduccionTanque {
  const remoto = nodo.produccion ?? {};
  const peces = numero(remoto.peces ?? nodo.peces, produccionVacia.peces);
  const pesoPromedio = numero(
    remoto.pesoPromedio ?? nodo.pesoPromedio,
    produccionVacia.pesoPromedio,
  );
  const semanas = numero(
    remoto.semanas ?? nodo.semanas,
    produccionVacia.semanas,
  );
  return {
    biomasa: calcularBiomasaKg(peces, pesoPromedio),
    peces,
    pesoPromedio,
    conversion:
      calcularConversionReal(pesoPromedio, especie, semanas) ??
      produccionVacia.conversion,
    semanas,
  };
}

function numero(valor: unknown, fallback = 0): number {
  const n = Number(valor);
  return Number.isFinite(n) ? n : fallback;
}

function boolEnUso(valor: unknown): boolean {
  if (typeof valor === "boolean") return valor;
  if (typeof valor === "string") {
    const v = valor.toLowerCase();
    return v === "1" || v === "true" || v === "on" || v === "si";
  }
  if (typeof valor === "number") return valor === 1;
  return true;
}

function mapearTanque(id: string, nodo: NodoTanqueFirebase, ahora: number): Tanque {
  const rawEspecie = typeof nodo.especie === "string" ? nodo.especie.trim() : "";
  const especie: EspecieCultivo | undefined = esEspecieCultivo(rawEspecie)
    ? rawEspecie
    : undefined;
  const produccion = mapearProduccion(nodo, especie);
  const alimentacionCalculada = calcularAlimentacionDiariaG(
    produccion.peces,
    especie,
    produccion.semanas,
  );

  const sensores: Sensores = {
    oxigeno: leerValorSensor(nodo.oxigeno, sensoresVacios.oxigeno),
    tds: leerValorSensor(nodo.tds, sensoresVacios.tds),
    ph: leerValorSensor(nodo.ph, sensoresVacios.ph),
    temperatura: leerValorSensor(nodo.temperatura, sensoresVacios.temperatura),
    temperaturaExterna: leerValorSensor(
      nodo.temperaturaExterna,
      sensoresVacios.temperaturaExterna,
    ),
    flujo: leerValorSensor(nodo.flujo, sensoresVacios.flujo),
    humedad: leerValorSensor(nodo.humedad, sensoresVacios.humedad),
    orp: leerValorSensor(nodo.orp ?? nodo.rop, sensoresVacios.orp),
    luminosidad: leerValorSensor(nodo.luminosidad, sensoresVacios.luminosidad),
    turbidez: leerValorSensor(nodo.turbidez, sensoresVacios.turbidez),
    nitritos: numero(nodo.nitritos, sensoresVacios.nitritos),
    nitratos: numero(nodo.nitratos, sensoresVacios.nitratos),
    amoniaco: numero(nodo.amoniaco ?? nodo.nh4, sensoresVacios.amoniaco),
    alimentacion:
      alimentacionCalculada ??
      numero(nodo.alimentacion, sensoresVacios.alimentacion),
  };

  const control: VariablesControl = {
    setup_temperatura: numero(
      nodo.setup_temperatura,
      controlVacio.setup_temperatura,
    ),
    setup_humedad: numero(nodo.setup_humedad, controlVacio.setup_humedad),
    setup_oxigeno: numero(nodo.setup_oxigeno, controlVacio.setup_oxigeno),
    setup_DST: numero(
      nodo.setup_DST !== undefined && nodo.setup_DST !== null
        ? nodo.setup_DST
        : nodo.setup_tds,
      controlVacio.setup_DST,
    ),
    setup_PH: numero(
      nodo.setup_PH !== undefined && nodo.setup_PH !== null
        ? nodo.setup_PH
        : nodo.setup_ph,
      controlVacio.setup_PH,
    ),
    setup_ORP: numero(
      nodo.setup_ORP ?? nodo.setup_ROP,
      controlVacio.setup_ORP,
    ),
  };

  const enUso = boolEnUso(nodo.enUso);
  const estadoRaw = String(nodo.estado ?? "normal").toLowerCase();
  const estado = estadoRaw === "alarma" ? "alarma" : "normal";
  const nombre = nodo.nombre ?? id;
  const online = tarjetaEnLinea(nodo, ahora);

  const alarmas: AlarmaTanque[] = [];
  if (online) {
    alarmas.push({ mensaje: "Tarjeta en línea", tipo: "ok" });
  } else {
    alarmas.push({ mensaje: "Tarjeta sin señal", tipo: "alerta" });
  }
  if (!enUso) {
    alarmas.push({ mensaje: "Tanque fuera de uso", tipo: "info" });
  }
  if (nodo.registro?.actualizado) {
    alarmas.push({
      mensaje: `Registro: ${nodo.registro.red} / ${nodo.registro.tanque}`,
      tipo: "info",
    });
  }

  return {
    id,
    nombre,
    especie,
    enUso,
    estado,
    conectado: online,
    sensores,
    control,
    equipos: mapearEquipos(nodo),
    produccion,
    alarmas,
  };
}

function mapearTanques(
  nodos: Record<string, NodoTanqueFirebase>,
  ahora: number,
): Tanque[] {
  return Object.entries(nodos)
    .map(([id, nodo]) => mapearTanque(id, nodo ?? {}, ahora))
    .sort((a, b) => a.nombre.localeCompare(b.nombre));
}

function suscribirConRevision(
  emitir: () => void,
  onUnsubscribe: Unsubscribe,
  extraCleanup?: () => void,
): Unsubscribe {
  const intervalo = window.setInterval(emitir, INTERVALO_REVISION_CONEXION_MS);
  return () => {
    window.clearInterval(intervalo);
    extraCleanup?.();
    onUnsubscribe();
  };
}

function claveListenerSensor(tanqueId: string, sensor: keyof SensoresEsp32): string {
  return `${tanqueId}::${sensor}`;
}

/** Escucha cada lectura en vivo por separado (O₂, DST, pH…) sin depender del árbol historico/. */
function sincronizarListenersLecturas(
  usuario: string,
  tanqueIds: string[],
  ultimosNodos: Record<string, NodoTanqueFirebase>,
  emitir: () => void,
  activos: Map<string, Unsubscribe>,
): void {
  const db = obtenerDatabase();
  if (!db) return;

  const necesarios = new Set<string>();

  for (const tanqueId of tanqueIds) {
    for (const sensor of LECTURAS_EN_VIVO) {
      const id = claveListenerSensor(tanqueId, sensor);
      necesarios.add(id);

      if (activos.has(id)) continue;

      const cancelar = onValue(
        ref(db, `${usuario}/TANQUES/${tanqueId}/${sensor}`),
        (snapshot) => {
          const nodo = ultimosNodos[tanqueId] ?? (ultimosNodos[tanqueId] = {});
          (nodo as Record<string, unknown>)[sensor] = snapshot.val();
          emitir();
        },
      );
      activos.set(id, cancelar);
    }
  }

  for (const [id, cancelar] of activos) {
    if (!necesarios.has(id)) {
      cancelar();
      activos.delete(id);
    }
  }
}

async function pollLecturasHttp(
  usuario: string,
  tanqueIds: string[],
  ultimosNodos: Record<string, NodoTanqueFirebase>,
  emitir: () => void,
): Promise<void> {
  await Promise.all(
    tanqueIds.flatMap((tanqueId) =>
      LECTURAS_EN_VIVO.map(async (sensor) => {
        const url = `${FIREBASE_DATABASE_URL}/${usuario}/TANQUES/${tanqueId}/${sensor}.json`;
        try {
          const res = await fetch(url, { cache: "no-store" });
          if (!res.ok) return;
          const valor = await res.json();
          const nodo = ultimosNodos[tanqueId] ?? (ultimosNodos[tanqueId] = {});
          (nodo as Record<string, unknown>)[sensor] = valor;
        } catch {
          /* sin red */
        }
      }),
    ),
  );
  emitir();
}

export function suscribirTanques(
  usuario: string,
  onDatos: (tanques: Tanque[]) => void,
  onError?: (error: Error) => void,
): Unsubscribe | null {
  const db = obtenerDatabase();
  if (!db) return null;

  const usuarioNorm = usuario.trim().toUpperCase();
  let ultimosNodos: Record<string, NodoTanqueFirebase> | null = null;
  const listenersSensores = new Map<string, Unsubscribe>();
  let pollLecturas: ReturnType<typeof setInterval> | null = null;

  const emitir = () => {
    if (!ultimosNodos) return;
    onDatos(mapearTanques(ultimosNodos, Date.now()));
  };

  const iniciarPoll = (ids: string[]) => {
    if (pollLecturas) window.clearInterval(pollLecturas);
    if (ids.length === 0) {
      pollLecturas = null;
      return;
    }

    const ejecutar = () => {
      if (!ultimosNodos) return;
      void pollLecturasHttp(usuarioNorm, ids, ultimosNodos, emitir);
    };

    ejecutar();
    pollLecturas = window.setInterval(ejecutar, INTERVALO_POLL_LECTURAS_MS);
  };

  const ruta = ref(db, `${usuarioNorm}/TANQUES`);
  const cancelarValor = onValue(
    ruta,
    (snapshot) => {
      if (!snapshot.exists()) {
        ultimosNodos = null;
        sincronizarListenersLecturas(
          usuarioNorm,
          [],
          {},
          emitir,
          listenersSensores,
        );
        iniciarPoll([]);
        onDatos([]);
        return;
      }

      ultimosNodos = snapshot.val() as Record<string, NodoTanqueFirebase>;
      const ids = Object.keys(ultimosNodos);
      sincronizarListenersLecturas(
        usuarioNorm,
        ids,
        ultimosNodos,
        emitir,
        listenersSensores,
      );
      iniciarPoll(ids);
      emitir();
    },
    (error) => onError?.(error),
  );

  return suscribirConRevision(
    emitir,
    cancelarValor,
    () => {
      if (pollLecturas) window.clearInterval(pollLecturas);
      for (const cancelar of listenersSensores.values()) cancelar();
      listenersSensores.clear();
    },
  );
}

export function suscribirEstadoEsp32(
  usuario: string,
  onEstado: (online: boolean, tanquesOnline: number) => void,
): Unsubscribe | null {
  const db = obtenerDatabase();
  if (!db) return null;

  let ultimosNodos: Record<string, NodoTanqueFirebase> | null = null;

  const emitir = () => {
    if (!ultimosNodos) {
      onEstado(false, 0);
      return;
    }

    const cantidad = contarTanquesEnLinea(ultimosNodos, Date.now());
    onEstado(cantidad > 0, cantidad);
  };

  const cancelarValor = onValue(ref(db, `${usuario.trim().toUpperCase()}/TANQUES`), (snapshot) => {
    if (!snapshot.exists()) {
      ultimosNodos = null;
      onEstado(false, 0);
      return;
    }

    ultimosNodos = snapshot.val() as Record<string, NodoTanqueFirebase>;
    emitir();
  });

  return suscribirConRevision(emitir, cancelarValor);
}
