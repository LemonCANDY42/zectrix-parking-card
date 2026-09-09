import { build } from "vite";
import { readFile, writeFile, mkdir } from "node:fs/promises";
import { createHash } from "node:crypto";
import { gzipSync } from "node:zlib";
await build({
  root: "web",
  build: {
    outDir: "../.tmp/web",
    emptyOutDir: true,
    cssCodeSplit: false,
    assetsInlineLimit: Infinity,
    rollupOptions: {
      output: {
        inlineDynamicImports: true,
        entryFileNames: "app.js",
        assetFileNames: "[name].[ext]",
      },
    },
  },
});
const js = await readFile(".tmp/web/app.js", "utf8");
const css = await readFile(".tmp/web/style.css", "utf8");
const notices = await Promise.all(
  [
    "firmware/components/LICENSE.zectrix",
    "firmware/components/licenses/TRMNL_FONT_LICENSE.txt",
    "licenses/NOTE4_UI_FONT_LICENSE.txt",
    "licenses/NOTE4_ARTWORK_LICENSE.txt",
    "licenses/UNIFONT_LICENSE.txt",
    "licenses/FUSION_PIXEL_FONT_LICENSE.txt",
    "node_modules/qrcode/license",
    "node_modules/dijkstrajs/LICENSE.md",
  ].map((path) => readFile(path, "utf8")),
);
const licenseComment = notices.join("\n\n").replaceAll("--", "—");
const html = `<!doctype html><html lang="zh-CN"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>NOTE4</title><link rel="icon" href="data:,"><style>${css}</style></head><body><div id="app"></div><script type="module">${js.replaceAll("</script", "<\\/script")}</script></body><!-- Third-party licenses\n${licenseComment}\n--></html>`;
await mkdir("ios/NOTE4/Resources", { recursive: true });
await writeFile("ios/NOTE4/Resources/editor.html", html);
// Keep the native editor self-contained; device-hosted fonts are cacheable assets.
let deviceHtml = html.replace("</style>", ":root,h1,h2,.brand{font-family:system-ui,-apple-system,sans-serif}</style>");
const assets = [];
for (const name of ["body", "heading"]) {
  const bytes = await readFile(`web/src/fonts/note4-${name}.woff2`);
  const hash = createHash("sha256").update(bytes).digest("hex").slice(0, 16);
  const uri = `/fonts/${name}-${hash}.woff2`;
  const encoded = bytes.toString("base64");
  if (!deviceHtml.includes(encoded)) throw Error(`Missing embedded ${name} font`);
  deviceHtml = deviceHtml.replaceAll(`data:font/woff2;base64,${encoded}`, uri);
  if (deviceHtml.includes(encoded)) throw Error(`Font data URL format changed: ${name}`);
  assets.push({ name, uri });
  await writeFile(`firmware/main/font-${name}.woff2`, bytes);
}
await writeFile("firmware/main/web-font-assets.h", assets.map(({name, uri}) => `#define NOTE4_FONT_${name.toUpperCase()}_URI "${uri}"`).join("\n") + "\n");
await writeFile("firmware/main/web.html.gz", gzipSync(deviceHtml, { level: 9 }));
console.log(`Device HTML gzip: ${gzipSync(deviceHtml, {level: 9}).length} bytes`);
console.log(
  `Shared editor: ${Buffer.byteLength(html)} bytes; gzip ${gzipSync(html).length} bytes`,
);
