import { useEffect, useState } from "react";
import { Link, useLocation } from "react-router-dom";
import { MENU_DOCUMENTACION } from "../../constants/manuales";
import "./MenuDocumentacion.css";

type Props = {
  onNavigate?: () => void;
};

export default function MenuDocumentacion({ onNavigate }: Props) {
  const location = useLocation();
  const enManual = location.pathname.startsWith("/manual/");
  const [abierto, setAbierto] = useState(enManual);

  useEffect(() => {
    if (enManual) setAbierto(true);
  }, [enManual]);

  return (
    <div
      className={`sidebar-grupo-doc${abierto ? " sidebar-grupo-doc--abierto" : ""}`}
    >
      <button
        type="button"
        className="sidebar-grupo-doc__titulo menuConfigurar"
        aria-expanded={abierto}
        aria-controls="menu-documentacion-sub"
        onClick={() => setAbierto((prev) => !prev)}
      >
        <span>📚 Documentación técnica</span>
        <span className="sidebar-grupo-doc__flecha" aria-hidden>
          {abierto ? "▾" : "▸"}
        </span>
      </button>

      {abierto && (
        <nav
          id="menu-documentacion-sub"
          className="sidebar-grupo-doc__sub"
          aria-label="Secciones de documentación"
        >
          {MENU_DOCUMENTACION.map((item) => (
            <Link
              key={item.id}
              to={`/manual/${item.id}`}
              className={`menuConfigurar menuConfigurar--sub${
                location.pathname.startsWith(`/manual/${item.id}`)
                  ? " menuConfigurar--sub-activo"
                  : ""
              }`}
              onClick={onNavigate}
            >
              {item.icono} {item.titulo}
            </Link>
          ))}
        </nav>
      )}
    </div>
  );
}
