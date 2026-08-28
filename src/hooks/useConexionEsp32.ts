import { useCallback, useState } from "react";
import {
  agregarTanque,
  listarIdsTanques,
  numeroDesdeIdTanque,
} from "../services/tanquesAdminService";
import {
  enviarConfiguracionTarjetaBluetooth,
  esperarTarjetaEnLinea,
} from "../services/esp32Bluetooth";
import {
  asegurarTanqueParaTarjeta,
  resumenIdentidadTarjeta,
  verificarAccesoTarjeta,
} from "../services/tarjetaConfigService";
import type { EstadoConexion } from "../types/conexion";

export type PasoConfigTarjeta = 1 | 2 | 3;

/**
 * Flujo tarjeta nueva:
 * 1) USUARIO + clave → verificar Firebase
 * 2) Elegir tanque existente o agregar uno
 * 3) RED + clave WiFi → enviar al ESP32
 */
export function useConexionEsp32() {
  const [paso, setPaso] = useState<PasoConfigTarjeta>(1);
  const [accesoVerificado, setAccesoVerificado] = useState(false);
  const [tanqueListo, setTanqueListo] = useState(false);

  const [tanquesDisponibles, setTanquesDisponibles] = useState<string[]>([]);
  const [tanqueSeleccionado, setTanqueSeleccionado] = useState("");
  const [usuario, setUsuario] = useState("");
  const [claveApp, setClaveApp] = useState("");
  const [red, setRed] = useState("");
  const [claveWifi, setClaveWifi] = useState("");
  const [estado, setEstado] = useState<EstadoConexion>("inicial");
  const [mensaje, setMensaje] = useState("");
  const [cargando, setCargando] = useState(false);

  const usuarioNorm = usuario.trim().toUpperCase();

  const recargarTanques = useCallback(async (u: string, clave: string) => {
    const verif = await verificarAccesoTarjeta(u, clave);
    if (!verif.ok) return verif;

    const ids = await listarIdsTanques(u);
    setTanquesDisponibles(ids);
    return { ok: true as const, ids, mensaje: verif.mensaje };
  }, []);

  const verificarUsuarioClave = useCallback(async () => {
    setCargando(true);
    setMensaje("");
    setEstado("verificando");

    const resultado = await recargarTanques(usuarioNorm, claveApp);
    setCargando(false);

    if (!resultado.ok) {
      setEstado("error");
      setMensaje(resultado.error);
      setAccesoVerificado(false);
      setPaso(1);
      return false;
    }

    setAccesoVerificado(true);
    setEstado("inicial");

    if (resultado.ids.length > 0) {
      const id = resultado.ids[0];
      setTanquesDisponibles(resultado.ids);
      setTanqueSeleccionado(id);
      setTanqueListo(true);
      setPaso(2);
      setMensaje(
        `${resultado.mensaje} Ingresa RED y clave WiFi (paso 2) y envía a la tarjeta.`,
      );
    } else {
      setTanqueSeleccionado("");
      setTanqueListo(false);
      setPaso(3);
      setMensaje(
        `${resultado.mensaje} Agrega un tanque (paso 3) y luego RED/clave WiFi.`,
      );
    }

    return true;
  }, [usuarioNorm, claveApp, recargarTanques]);

  const confirmarTanque = useCallback((id: string) => {
    setTanqueSeleccionado(id);
    setTanqueListo(true);
    setPaso(2);
    setMensaje(`Tanque ${id} listo. Completa RED y clave WiFi (paso 2) y envía a la tarjeta.`);
  }, []);

  const agregarNuevoTanque = useCallback(async () => {
    if (!accesoVerificado) return false;

    setCargando(true);
    setMensaje("Creando tanque en Firebase...");
    try {
      const nuevoId = await agregarTanque(usuarioNorm, claveApp.trim());
      const ids = await listarIdsTanques(usuarioNorm);
      setTanquesDisponibles(ids);
      confirmarTanque(nuevoId);
      setEstado("inicial");
      setMensaje(`Tanque ${nuevoId} creado. Ingresa RED y clave WiFi.`);
      return true;
    } catch (e) {
      setEstado("error");
      setMensaje(e instanceof Error ? e.message : "Error al crear tanque.");
      return false;
    } finally {
      setCargando(false);
    }
  }, [accesoVerificado, usuarioNorm, claveApp, confirmarTanque]);

  const enviarConfiguracion = useCallback(async () => {
    if (!accesoVerificado || !tanqueListo || !tanqueSeleccionado) {
      setMensaje("Completa los pasos 1 y 2 antes de enviar.");
      return false;
    }
    if (!red.trim() || !claveWifi.trim()) {
      setMensaje("Ingresa RED y clave WiFi.");
      return false;
    }

    const numeroTanque = numeroDesdeIdTanque(tanqueSeleccionado);
    if (numeroTanque < 1) {
      setMensaje("Tanque inválido.");
      return false;
    }

    setEstado("verificando");
    setMensaje("Verificando y asegurando tanque en Firebase...");

    const validacion = await asegurarTanqueParaTarjeta(
      usuarioNorm,
      claveApp.trim(),
      numeroTanque,
    );

    if (!validacion.ok) {
      setEstado("error");
      setMensaje(validacion.error);
      return false;
    }

    const config = {
      usuario: usuarioNorm,
      claveApp: claveApp.trim(),
      red: red.trim(),
      claveWifi: claveWifi.trim(),
      numeroTanque,
    };

    setEstado("enviando_bluetooth");
    setMensaje(
      `Enviando a la tarjeta… el PC cambia a AquaControl-Setup solo, envía y vuelve a tu WiFi.`,
    );

    const resultado = await enviarConfiguracionTarjetaBluetooth(config);

    if (!resultado.ok) {
      setEstado("error");
      setMensaje(resultado.error);
      return false;
    }

    setEstado("esperando_esp32");
    setMensaje(
      `${resultado.mensaje} Identidad: ${resumenIdentidadTarjeta(config)}. ` +
        `Espera a que la tarjeta se una al WiFi del campo y reporte en Firebase.`,
    );

    // El puente ya restauró el WiFi del PC; Firebase debe ser alcanzable.
    const online = await esperarTarjetaEnLinea(usuarioNorm, numeroTanque);
    if (!online) {
      setEstado("esperando_esp32");
      setMensaje(
        `${resultado.mensaje} Aún no hay reporte en Firebase. Revisa que la RED/clave ` +
          `sean correctas (2.4 GHz) y el diagnóstico abajo.`,
      );
      return true;
    }

    setEstado("conectado");
    setMensaje(`Tarjeta configurada por WiFi: ${resumenIdentidadTarjeta(config)}`);
    return true;
  }, [
    accesoVerificado,
    tanqueListo,
    tanqueSeleccionado,
    red,
    claveWifi,
    usuarioNorm,
    claveApp,
  ]);

  const reiniciarFlujo = useCallback(() => {
    setPaso(1);
    setAccesoVerificado(false);
    setTanqueListo(false);
    setTanquesDisponibles([]);
    setTanqueSeleccionado("");
    setRed("");
    setClaveWifi("");
    setEstado("inicial");
    setMensaje("");
  }, []);

  const numeroSeleccionado = numeroDesdeIdTanque(tanqueSeleccionado);
  const wifiHabilitado = accesoVerificado && tanqueListo;

  return {
    paso,
    accesoVerificado,
    tanqueListo,
    wifiHabilitado,
    tanquesDisponibles,
    tanqueSeleccionado,
    setTanqueSeleccionado,
    numeroSeleccionado,
    usuario,
    setUsuario,
    claveApp,
    setClaveApp,
    red,
    setRed,
    claveWifi,
    setClaveWifi,
    estado,
    mensaje,
    cargando,
    verificarUsuarioClave,
    confirmarTanque,
    agregarNuevoTanque,
    enviarConfiguracion,
    reiniciarFlujo,
  };
}
