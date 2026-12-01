import { APP_VERSION } from "./appVersion";

export type NodoManual = {
  id: string;
  titulo: string;
  /** Ruta relativa a public/ (ej. manuales/calidad-agua/nitritos.pdf). Vacío = pendiente. */
  pdf?: string;
  hijos?: NodoManual[];
};

export type ManualSeccion = {
  id: string;
  titulo: string;
  descripcion: string;
  icono?: string;
  /** PDF principal del tema (página raíz). */
  pdf?: string;
  arbol: NodoManual[];
};

/** 💧 Calidad del Agua — subpáginas relacionadas (PDF pendientes de entrega). */
export const MANUAL_CALIDAD_AGUA: ManualSeccion = {
  id: "calidad-agua",
  titulo: "Calidad del Agua",
  icono: "💧",
  descripcion:
    "Qué significa cada variable de calidad y cómo interpretarla en el tanque.",
  pdf: "manuales/calidad-agua/calidad-agua.pdf",
  arbol: [
    {
      id: "introduccion",
      titulo: "Introducción",
      pdf: "manuales/calidad-agua/introduccion.pdf",
    },
    {
      id: "ciclo-nitrogeno",
      titulo: "Ciclo del nitrógeno",
      pdf: "manuales/calidad-agua/nitrogeno.pdf",
    },
    {
      id: "ph",
      titulo: "pH",
      pdf: "manuales/calidad-agua/ph.pdf",
    },
    {
      id: "orp",
      titulo: "ORP — Conceptos",
      pdf: "manuales/calidad-agua/orp.pdf",
    },
    {
      id: "oxigeno",
      titulo: "Oxígeno disuelto",
      pdf: "manuales/calidad-agua/oxigeno.pdf",
    },
    {
      id: "dst",
      titulo: "DST / TDS",
      pdf: "manuales/calidad-agua/dst.pdf",
    },
    {
      id: "rangos",
      titulo: "Rangos óptimos",
      pdf: "manuales/calidad-agua/rangos-optimos.pdf",
    },
  ],
};

/** 🐟 Biología de los peces — más PDFs se añaden al árbol al entregarlos. */
export const MANUAL_BIOLOGIA_PECES: ManualSeccion = {
  id: "biologia-peces",
  titulo: "Biología de los peces",
  icono: "🐟",
  descripcion:
    "Biología y ecología de los peces en cultivos y acuicultura.",
  pdf: "manuales/biologia-peces/biologia-ecologia-peces.pdf",
  arbol: [
    {
      id: "biologia-ecologia",
      titulo: "Biología y ecología de peces",
      pdf: "manuales/biologia-peces/biologia-ecologia-peces.pdf",
    },
  ],
};

/** 🫧 Nanoburbujas — PDFs pendientes de entrega. */
export const MANUAL_NANOBURBUJAS: ManualSeccion = {
  id: "nanoburbujas",
  titulo: "Nanoburbujas",
  icono: "🫧",
  descripcion: "Uso y manejo de nanoburbujas en el cultivo.",
  arbol: [],
};

/** 🍽 Alimentación — PDFs pendientes de entrega. */
export const MANUAL_ALIMENTACION: ManualSeccion = {
  id: "alimentacion",
  titulo: "Alimentación",
  icono: "🍽",
  descripcion: "Planes de alimentación y manejo de raciones.",
  arbol: [],
};

/** ⚙ Equipos — PDFs pendientes de entrega. */
export const MANUAL_EQUIPOS: ManualSeccion = {
  id: "equipos",
  titulo: "Equipos",
  icono: "⚙",
  descripcion: "Equipos del sistema y su operación.",
  arbol: [],
};

/** Entradas del submenú Documentación técnica (sidebar). */
export const MENU_DOCUMENTACION = [
  { id: "calidad-agua", titulo: "Calidad del Agua", icono: "💧" },
  { id: "biologia-peces", titulo: "Biología de los peces", icono: "🐟" },
  { id: "nanoburbujas", titulo: "Nanoburbujas", icono: "🫧" },
  { id: "alimentacion", titulo: "Alimentación", icono: "🍽" },
  { id: "equipos", titulo: "Equipos", icono: "⚙" },
] as const;

export const MANUALES: Record<string, ManualSeccion> = {
  "calidad-agua": MANUAL_CALIDAD_AGUA,
  "biologia-peces": MANUAL_BIOLOGIA_PECES,
  nanoburbujas: MANUAL_NANOBURBUJAS,
  alimentacion: MANUAL_ALIMENTACION,
  equipos: MANUAL_EQUIPOS,
};

export function urlPdfPublico(rutaRelativa: string | undefined): string | null {
  if (!rutaRelativa?.trim()) return null;
  const base = import.meta.env.BASE_URL || "/";
  const limpia = rutaRelativa.replace(/^\//, "");
  return `${base}${limpia}?v=${APP_VERSION}`;
}

export function buscarNodo(
  seccion: ManualSeccion,
  nodoId: string | undefined,
): { titulo: string; pdf?: string } {
  if (!nodoId || nodoId === "raiz") {
    return { titulo: seccion.titulo, pdf: seccion.pdf };
  }

  const cola = [...seccion.arbol];
  while (cola.length) {
    const n = cola.shift()!;
    if (n.id === nodoId) return { titulo: n.titulo, pdf: n.pdf };
    if (n.hijos?.length) cola.push(...n.hijos);
  }

  return { titulo: seccion.titulo, pdf: seccion.pdf };
}
