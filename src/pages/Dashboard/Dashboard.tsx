import "./Dashboard.css";
import { useEffect, useState } from "react";
import { Link } from "react-router-dom";
import EquiposPanel from "../../components/EquiposPanel/EquiposPanel";
import GraficasPanel from "../../components/GraficasPanel/GraficasPanel";
import IndicadoresSensores from "../../components/IndicadoresSensores/IndicadoresSensores";
import MenuDocumentacion from "../../components/MenuDocumentacion/MenuDocumentacion";
import TankView from "../../components/TankView/TankView";
import { useEstadoEsp32 } from "../../hooks/useEstadoEsp32";
import { useTanques } from "../../hooks/useTanques";
import { APP_VERSION } from "../../constants/appVersion";
import { etiquetaEspecie } from "../../constants/especiesCultivo";

export default function Dashboard() {
  const { tanques, cargando, sesion } = useTanques();
  const { online: esp32Online, tanquesOnline } = useEstadoEsp32();
  const [tanqueActivoId, setTanqueActivoId] = useState<string | null>(null);
  const [menuAbierto, setMenuAbierto] = useState(false);

  useEffect(() => {
    if (tanques.length === 0) {
      setTanqueActivoId(null);
      return;
    }

    const sigueExistiendo = tanques.some((t) => t.id === tanqueActivoId);
    if (!tanqueActivoId || !sigueExistiendo) {
      const primeroActivo = tanques.find((t) => t.enUso) ?? tanques[0];
      setTanqueActivoId(primeroActivo.id);
    }
  }, [tanques, tanqueActivoId]);

  const tanque = tanques.find((t) => t.id === tanqueActivoId);

  if (cargando) {
    return (
      <div className="dashboard dashboard-cargando">
        <Link to="/configuracion" className="topbar-config">
          ⚙ Configuración
        </Link>
        <p>Cargando tanques...</p>
      </div>
    );
  }

  if (!tanque) {
    return (
      <div className="dashboard dashboard-vacio">
        <aside className="sidebar">
          <h2>AquaControl</h2>
          <button className="menuActivo">🏠 Dashboard</button>
          <Link to="/configuracion" className="menuConfigurar menuConfigurar--destacado">
            ⚙ Configuración
          </Link>
          <Link to="/configurar-esp32" className="menuConfigurar menuConfigurar--destacado">
            📡 ESP32 / WiFi
          </Link>
          <MenuDocumentacion />
        </aside>
        <main className="contenido">
          <Link to="/configuracion" className="topbar-config topbar-config--flotante">
            ⚙ Configuración
          </Link>
          <div className="mensaje-vacio">
            <h1>Sin tanques</h1>
            <p>
              Inicia sesión y crea los tanques en Configuración (la app los
              registra en Firebase).
            </p>
            <Link to="/configuracion" className="link-configurar">
              Ir a Configuración inicial
            </Link>
          </div>
        </main>
      </div>
    );
  }

  const variablesUsuario = {
    nitritos: tanque.sensores.nitritos,
    nitratos: tanque.sensores.nitratos,
    amoniaco: tanque.sensores.amoniaco,
    alimentacion: tanque.sensores.alimentacion,
  };

  return (
    <div className="dashboard">
      <button
        type="button"
        className="menu-toggle"
        aria-label="Abrir menú"
        onClick={() => setMenuAbierto((abierto) => !abierto)}
      >
        ☰
      </button>

      {menuAbierto && (
        <button
          type="button"
          className="menu-overlay"
          aria-label="Cerrar menú"
          onClick={() => setMenuAbierto(false)}
        />
      )}

      <aside className={`sidebar ${menuAbierto ? "sidebar--abierto" : ""}`}>
        <h2>AquaControl</h2>
        <button className="menuActivo" onClick={() => setMenuAbierto(false)}>
          🏠 Dashboard
        </button>
        <Link
          to="/configuracion"
          className="menuConfigurar menuConfigurar--destacado"
          onClick={() => setMenuAbierto(false)}
        >
          ⚙ Configuración
        </Link>
        <Link
          to="/configurar-esp32"
          className="menuConfigurar menuConfigurar--destacado"
          onClick={() => setMenuAbierto(false)}
        >
          📡 ESP32 / WiFi
        </Link>
        <button onClick={() => setMenuAbierto(false)}>🐟 Producción</button>
        <MenuDocumentacion onNavigate={() => setMenuAbierto(false)} />
        <button onClick={() => setMenuAbierto(false)}>🚨 Alarmas</button>
        <button onClick={() => setMenuAbierto(false)}>📈 Reportes</button>
      </aside>

      <main className="contenido">
        <header className="topbar">
          <div className="topbar-titulo">
            <h1>AquaControl</h1>
            <span className="topbar-tanque">
              {tanque.nombre}
              {tanque.estado === "alarma" && (
                <span className="badge-alarma"> ALARMA</span>
              )}
            </span>
            <span className="topbar-meta topbar-especie">
              Especie: {etiquetaEspecie(tanque.especie) ?? "—"}
            </span>
            <span className="topbar-meta topbar-semana">
              Semana: {tanque.produccion.semanas > 0 ? tanque.produccion.semanas : "—"}
            </span>
          </div>
          <div className="topbar-acciones">
            <Link to="/configuracion" className="topbar-config">
              ⚙ Config
            </Link>
            <div className={`estadoSistema ${esp32Online ? "online" : "offline"}`}>
              {esp32Online ? "🟢 ONLINE" : "🔴 OFFLINE"}
            </div>
          </div>
        </header>

        {/* 1. Variables: una sola rejilla, 8 por fila (5+3), cajón un poco más ancho */}
        <section className="bloqueVariables" aria-label="Variables del tanque">
          <IndicadoresSensores
            sensores={tanque.sensores}
            control={tanque.control}
            variablesUsuario={variablesUsuario}
            produccion={tanque.produccion}
            especie={tanque.especie}
            enUso={tanque.enUso}
            compacto
            seccion="todas"
            usuario={sesion?.usuario ?? null}
            clave={sesion?.clave ?? null}
            tanqueId={tanque.id}
          />
        </section>

        {!sesion && (
          <p className="dashboard-sin-sesion" role="status">
            Para editar setpoints y equipos, inicia sesión en{" "}
            <Link to="/configuracion">Configuración</Link>.
          </p>
        )}

        {/* 2. Tanques + gráficas */}
        <div className="panelTanques">
          <TankView
            tanques={tanques}
            tanqueActivoId={tanqueActivoId}
            onSeleccionarTanque={setTanqueActivoId}
          />
        </div>

        <GraficasPanel
          key={tanque.id}
          tanque={tanque}
          usuario={sesion?.usuario ?? null}
        />

        {/* 3. Equipos (encender / apagar) + alarmas */}
        <section className="panelesInferiores">
          {sesion && (
            <EquiposPanel
              tanqueId={tanque.id}
              tanqueNombre={tanque.nombre}
              equipos={tanque.equipos}
              enUso={tanque.enUso}
              usuario={sesion.usuario}
              clave={sesion.clave}
            />
          )}

          <div className="panel">
            <h3>Alarmas — {tanque.nombre}</h3>
            {tanque.alarmas.map((alarma, indice) => (
              <div
                key={`${tanque.id}-alarma-${indice}`}
                className={`alarma ${alarma.tipo === "ok" ? "ok" : ""} ${alarma.tipo === "alerta" ? "alerta" : ""}`}
              >
                {alarma.tipo === "ok" && "✔ "}
                {alarma.tipo === "alerta" && "⚠ "}
                {alarma.mensaje}
              </div>
            ))}
          </div>
        </section>

        <footer className="footer">
          <div>
            Firebase :{" "}
            <span className={sesion ? "on" : "off"}>
              {sesion ? `/${sesion.usuario}/` : "Sin sesión"}
            </span>
          </div>
          <div>
            ESP32 :{" "}
            <span className={esp32Online ? "on" : "off"}>
              {esp32Online
                ? `${tanquesOnline} tarjeta(s) en línea`
                : "SIN SEÑAL"}
            </span>
          </div>
          <div>
            Tanques activos : <b>{tanques.filter((t) => t.enUso).length}</b> /{" "}
            {tanques.length}
          </div>
          <div>
            Última actualización : {new Date().toLocaleTimeString()}
          </div>
          <div className="footer-version">
            App v{APP_VERSION} · Firebase · Sensores = ESP32
          </div>
        </footer>
      </main>
    </div>
  );
}
