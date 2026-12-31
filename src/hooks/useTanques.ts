import { useEffect, useState } from "react";
import { firebaseDisponible } from "../config/firebase";
import { suscribirTanques } from "../services/tanquesFirebase";
import type { Tanque } from "../types/tanque";
import { aplicarOverridesLista } from "../utils/controlOverrides";
import { useSesion } from "./useSesion";

/**
 * Tanques en vivo desde /{USUARIO}/TANQUES/.
 * Solo lectura: sensores y heartbeat los escribe la ESP32.
 * La app escribe en Firebase únicamente cuando el usuario guarda
 * (setpoints, equipos, nitritos, producción, etc.).
 */
export function useTanques() {
  const { sesion } = useSesion();
  const [tanques, setTanques] = useState<Tanque[]>([]);
  const [cargando, setCargando] = useState(false);

  useEffect(() => {
    if (!sesion?.usuario || !firebaseDisponible()) {
      setTanques([]);
      setCargando(false);
      return;
    }

    setCargando(true);

    const cancelar = suscribirTanques(
      sesion.usuario,
      (lista) => {
        setTanques(aplicarOverridesLista(lista));
        setCargando(false);
      },
      () => {
        setCargando(false);
      },
    );

    return () => {
      cancelar?.();
    };
  }, [sesion?.usuario, sesion?.clave]);

  return { tanques, setTanques, cargando, sesion };
}
