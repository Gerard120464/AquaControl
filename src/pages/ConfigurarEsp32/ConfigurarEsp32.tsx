import { useEffect } from "react";
import { Link } from "react-router-dom";
import { useConexionEsp32 } from "../../hooks/useConexionEsp32";
import { useDiagnosticoTarjeta } from "../../hooks/useDiagnosticoTarjeta";
import { useSesion } from "../../hooks/useSesion";
import {
  claseEstadoDiagnostico,
  etiquetaEstadoDiagnostico,
} from "../../services/diagnosticoFirebase";
import "../Configuracion/Configuracion.css";

export default function ConfigurarEsp32() {
  const { sesion } = useSesion();
  const {
    paso,
    accesoVerificado,
    tanqueListo,
    tanquesDisponibles,
    tanqueSeleccionado,
    numeroSeleccionado,
    usuario,
    setUsuario,
    claveApp,
    setClaveApp,
    red,
    setRed,
    claveWifi,
    setClaveWifi,
    mensaje,
    cargando,
    verificarUsuarioClave,
    confirmarTanque,
    agregarNuevoTanque,
    enviarConfiguracion,
    reiniciarFlujo,
  } = useConexionEsp32();

  useEffect(() => {
    if (!sesion) return;
    if (!usuario.trim()) setUsuario(sesion.usuario);
    if (!claveApp.trim()) setClaveApp(sesion.clave);
  }, [sesion, usuario, claveApp, setUsuario, setClaveApp]);

  const usuarioDiag = usuario.trim().toUpperCase();
  const { activo: diagnostico } = useDiagnosticoTarjeta(
    accesoVerificado ? usuarioDiag : null,
    tanqueSeleccionado,
  );
  const claseDiag = claseEstadoDiagnostico(diagnostico?.estado);

  const puedeEnviar =
    accesoVerificado &&
    tanqueListo &&
    red.trim().length > 0 &&
    claveWifi.trim().length > 0 &&
    numeroSeleccionado >= 1;

  return (
    <div className="config-pagina">
      <header className="config-pagina__header">
        <Link to="/" className="config-pagina__volver">
          ← Dashboard
        </Link>
        <h1>Configurar WiFi de la tarjeta ESP32</h1>
        <p className="config-pagina__subtitulo">
          Escribe RED, clave WiFi y tanque. Al pulsar Enviar, el{" "}
          <b>sistema</b> habla con la tarjeta (no cambias WiFi a mano).
        </p>
      </header>

      <section
        className={`config-pagina__paso${paso === 1 ? " config-pagina__paso--activo" : ""}`}
      >
        <h2>Paso 1 — USUARIO y clave de app</h2>
        <p style={{ color: "#9eb0cc", fontSize: "0.9rem" }}>
          No es la RED ni la contraseña del WiFi.
        </p>
        <div className="config-pagina__form">
          <label>
            USUARIO
            <input
              value={usuario}
              onChange={(e) => setUsuario(e.target.value.toUpperCase())}
              placeholder="GERARD"
              disabled={accesoVerificado && paso > 1}
            />
          </label>
          <label>
            Clave de app (Firebase)
            <input
              type="password"
              value={claveApp}
              onChange={(e) => setClaveApp(e.target.value)}
              placeholder="Clave en Firebase"
              disabled={accesoVerificado && paso > 1}
            />
          </label>
        </div>
        <div className="config-pagina__acciones">
          {!accesoVerificado ? (
            <button
              type="button"
              className="config-pagina__btn primario"
              disabled={!usuario.trim() || !claveApp.trim() || cargando}
              onClick={() => verificarUsuarioClave()}
            >
              {cargando ? "Verificando…" : "Verificar en Firebase"}
            </button>
          ) : (
            <button
              type="button"
              className="config-pagina__btn secundario"
              onClick={reiniciarFlujo}
            >
              Cambiar USUARIO
            </button>
          )}
        </div>
        {accesoVerificado && (
          <p className="config-pagina__mensaje config-pagina__mensaje--ok">
            USUARIO CONECTADO — {usuarioDiag}
          </p>
        )}
      </section>

      <section
        className={`config-pagina__paso${!accesoVerificado ? " config-pagina__paso--bloqueado" : ""}${paso >= 2 ? " config-pagina__paso--activo" : ""}`}
      >
        <h2>Paso 2 — RED y clave WiFi del campo</h2>
        {!accesoVerificado ? (
          <p style={{ color: "#9eb0cc" }}>Verifica el paso 1 primero.</p>
        ) : (
          <>
            <p style={{ color: "#86efac", fontSize: "0.92rem" }}>
              WiFi del router/campo (2.4 GHz). Distinto a USUARIO y clave de
              app.
            </p>
            <div className="config-pagina__form">
              <label>
                RED / SSID (nombre del WiFi)
                <input
                  value={red}
                  onChange={(e) => setRed(e.target.value)}
                  placeholder="Ej. TITO"
                  autoComplete="off"
                />
              </label>
              <label>
                Clave WiFi (contraseña del router)
                <input
                  type="password"
                  value={claveWifi}
                  onChange={(e) => setClaveWifi(e.target.value)}
                  placeholder="Contraseña del WiFi del campo"
                  autoComplete="new-password"
                />
              </label>
            </div>
            {tanqueListo && (
              <>
                <div className="config-pagina__acciones">
                  <button
                    type="button"
                    className="config-pagina__btn primario"
                    disabled={!puedeEnviar || cargando}
                    onClick={() => enviarConfiguracion()}
                  >
                    {cargando
                      ? "Enviando a la tarjeta…"
                      : "Enviar a la tarjeta"}
                  </button>
                </div>
                <p style={{ fontSize: "0.88rem", color: "#9eb0cc", marginTop: 12 }}>
                  Solo asegúrate de que la tarjeta esté encendida en modo
                  configuración. El PC cambia de red, envía y vuelve solo.
                </p>
              </>
            )}
            {!tanqueListo && (
              <p style={{ color: "#fbbf24", marginTop: 8 }}>
                Completa el paso 3 (tanque) para habilitar el envío.
              </p>
            )}
          </>
        )}
      </section>

      <section
        className={`config-pagina__paso${!accesoVerificado ? " config-pagina__paso--bloqueado" : ""}${paso === 2 || paso === 3 ? " config-pagina__paso--activo" : ""}`}
      >
        <h2>Paso 3 — Tanque (una tarjeta = un tanque)</h2>
        {!accesoVerificado ? (
          <p style={{ color: "#9eb0cc" }}>Verifica el paso 1 primero.</p>
        ) : (
          <>
            {tanquesDisponibles.length > 0 ? (
              <>
                <label style={{ display: "block", marginBottom: 8, color: "#b9c7de" }}>
                  Tanque
                </label>
                <select
                  value={tanqueSeleccionado}
                  onChange={(e) => confirmarTanque(e.target.value)}
                  style={{
                    width: "100%",
                    padding: 10,
                    borderRadius: 8,
                    border: "1px solid #2a3f5f",
                    background: "#0b1220",
                    color: "#e8eef8",
                    marginBottom: 12,
                  }}
                >
                  {tanquesDisponibles.map((id) => (
                    <option key={id} value={id}>
                      Tanque Nº {numeroDesdeId(id)} — {id}
                    </option>
                  ))}
                </select>
              </>
            ) : (
              <p style={{ color: "#b9c7de" }}>
                No hay tanques aún para <b>{usuarioDiag}</b>.
              </p>
            )}
            <button
              type="button"
              className="config-pagina__btn primario"
              disabled={cargando}
              onClick={() => agregarNuevoTanque()}
            >
              {cargando ? "Creando…" : "+ Agregar tanque nuevo"}
            </button>
            {tanqueListo && (
              <p style={{ marginTop: 12 }}>
                Tarjeta asignada a: <b>{tanqueSeleccionado}</b>
              </p>
            )}
          </>
        )}
      </section>

      <section className="config-pagina__paso config-pagina__aviso config-pagina__aviso--info">
        <h2>Qué hace el sistema al enviar</h2>
        <ol style={{ margin: 0, paddingLeft: 20, color: "#b9c7de", lineHeight: 1.6 }}>
          <li>Tú solo escribes RED, clave WiFi y tanque.</li>
          <li>
            Al pulsar <b>Enviar</b>, el PC se conecta solo a la tarjeta, le pasa
            los datos y vuelve a tu WiFi normal.
          </li>
          <li>
            La tarjeta usa esos datos para unirse a la red del campo (ej. TITO)
            y reportar en Firebase.
          </li>
        </ol>
        <p style={{ marginTop: 12, fontSize: "0.85rem", color: "#9eb0cc" }}>
          Requiere app en el PC con <code>npm run dev</code> (no GitHub Pages) y
          tarjeta encendida cerca. Monitor Serie no hace falta.
        </p>
      </section>

      <section
        className={`config-pagina__paso config-pagina__diagnostico config-pagina__diagnostico--${claseDiag}`}
      >
        <h2>Diagnóstico tarjeta</h2>
        {diagnostico ? (
          <>
            <p>
              <b>{etiquetaEstadoDiagnostico(diagnostico.estado)}</b>
            </p>
            <p className="config-pagina__diagnostico-msg">{diagnostico.mensaje}</p>
          </>
        ) : (
          <p style={{ color: "#b9c7de" }}>Sin mensajes de la tarjeta aún.</p>
        )}
        {mensaje && (
          <p className="config-pagina__diagnostico-msg" style={{ marginTop: 12 }}>
            {mensaje}
          </p>
        )}
      </section>
    </div>
  );
}

function numeroDesdeId(id: string): number {
  const match = id.match(/^T-(\d+)$/i);
  return match ? Number(match[1]) : 0;
}
