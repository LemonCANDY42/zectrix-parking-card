import { build } from "vite";
import { readFile, writeFile, mkdir } from "node:fs/promises";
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
await writeFile("firmware/main/web.html.gz", gzipSync(html, { level: 9 }));
console.log(
  `Shared editor: ${Buffer.byteLength(html)} bytes; gzip ${gzipSync(html).length} bytes`,
);
