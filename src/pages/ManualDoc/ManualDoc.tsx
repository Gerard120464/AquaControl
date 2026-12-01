import { Link, useParams } from "react-router-dom";
import { useMemo } from "react";
import {
  MANUALES,
  buscarNodo,
  urlPdfPublico,
  type NodoManual,
} from "../../constants/manuales";
import "./ManualDoc.css";

function ItemArbol({
  nodo,
  activoId,
  basePath,
  nivel = 0,
}: {
  nodo: NodoManual;
  activoId: string;
  basePath: string;
  nivel?: number;
}) {
  return (
    <li style={{ paddingLeft: nivel * 12 }}>
      <Link
        to={`${basePath}/${nodo.id}`}
        className={`manual-doc__nodo ${activoId === nodo.id ? "manual-doc__nodo--activo" : ""}`}
      >
        {nodo.titulo}
      </Link>
      {nodo.hijos && nodo.hijos.length > 0 && (
        <ul className="manual-doc__lista">
          {nodo.hijos.map((hijo) => (
            <ItemArbol
              key={hijo.id}
              nodo={hijo}
              activoId={activoId}
              basePath={basePath}
              nivel={nivel + 1}
            />
          ))}
        </ul>
      )}
    </li>
  );
}

export default function ManualDoc() {
  const { seccionId = "calidad-agua", temaId } = useParams<{
    seccionId: string;
    temaId?: string;
  }>();

  const seccion = MANUALES[seccionId];
  const activoId = temaId ?? "raiz";
  const basePath = `/manual/${seccionId}`;

  const seleccionado = useMemo(
    () => (seccion ? buscarNodo(seccion, temaId) : null),
    [seccion, temaId],
  );

  const pdfUrl = urlPdfPublico(seleccionado?.pdf);

  if (!seccion) {
    return (
      <div className="manual-doc">
        <header className="manual-doc__header">
          <Link to="/" className="manual-doc__volver">
            ← Dashboard
          </Link>
          <h1>Manual no encontrado</h1>
        </header>
      </div>
    );
  }

  return (
    <div className="manual-doc">
      <header className="manual-doc__header">
        <Link to="/" className="manual-doc__volver">
          ← Dashboard
        </Link>
        <div>
          <h1>{seccion.icono ? `${seccion.icono} ` : ""}{seccion.titulo}</h1>
          <p className="manual-doc__subtitulo">{seccion.descripcion}</p>
        </div>
      </header>

      <div className="manual-doc__cuerpo">
        <nav className="manual-doc__arbol" aria-label="Contenido del manual">
          <h2>Contenido</h2>
          <ul className="manual-doc__lista">
            <li>
              <Link
                to={basePath}
                className={`manual-doc__nodo ${activoId === "raiz" ? "manual-doc__nodo--activo" : ""}`}
              >
                {seccion.titulo} (inicio)
              </Link>
            </li>
            {seccion.arbol.map((nodo) => (
              <ItemArbol
                key={nodo.id}
                nodo={nodo}
                activoId={activoId}
                basePath={basePath}
              />
            ))}
          </ul>
        </nav>

        <section className="manual-doc__visor" aria-label={seleccionado?.titulo}>
          <h2 className="manual-doc__visor-titulo">{seleccionado?.titulo}</h2>

          {pdfUrl ? (
            <iframe
              key={pdfUrl}
              className="manual-doc__iframe"
              title={seleccionado?.titulo ?? "PDF"}
              src={pdfUrl}
            />
          ) : (
            <div className="manual-doc__pendiente" role="status">
              <p>
                <strong>PDF pendiente</strong> para «{seleccionado?.titulo}».
              </p>
              <p>Cuando me pases el archivo, lo colocamos en:</p>
              <code>
                public/{seleccionado?.pdf ?? `manuales/${seccionId}/...pdf`}
              </code>
            </div>
          )}
        </section>
      </div>
    </div>
  );
}
