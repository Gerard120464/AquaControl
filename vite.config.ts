import { defineConfig } from "vite";
import react from "@vitejs/plugin-react";
import { puenteEsp32WifiPlugin } from "./vite.puenteEsp32.ts";

// https://vite.dev/config/
export default defineConfig({
  plugins: [react(), puenteEsp32WifiPlugin()],
  base: process.env.VITE_BASE_PATH || "/",
  server: {
    port: 5173,
    host: true,
    open: true,
  },
});
