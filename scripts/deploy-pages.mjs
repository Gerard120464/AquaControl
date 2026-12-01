/**
 * Publica dist/ en la rama gh-pages (GitHub Pages).
 * Uso: npm run deploy:pages
 */
import { execSync } from "node:child_process";
import { readFileSync, writeFileSync } from "node:fs";
import { join } from "node:path";

const env = {
  ...process.env,
  VITE_BASE_PATH: "/AquaControl/",
};

console.log("Compilando para GitHub Pages (base /AquaControl/)...");
execSync("npx tsc -b && npx vite build", { stdio: "inherit", env });

const dist = join(process.cwd(), "dist");
writeFileSync(join(dist, ".nojekyll"), "");

const version =
  readFileSync(join(process.cwd(), "src/constants/appVersion.ts"), "utf8").match(
    /APP_VERSION = "([^"]+)"/,
  )?.[1] ?? "0.0.0";
const indexPath = join(dist, "index.html");
const indexHtml = readFileSync(indexPath, "utf8");
writeFileSync(
  indexPath,
  indexHtml.replace(
    "</head>",
    `    <meta name="aquacontrol-version" content="${version}" />\n  </head>`,
  ),
);

console.log("Publicando en gh-pages...");
execSync(
  "npx --yes gh-pages@6 -d dist -b gh-pages -m \"Deploy AquaControl app\"",
  { stdio: "inherit" },
);

console.log("\nListo → https://gerard120464.github.io/AquaControl/");
