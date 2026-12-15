// Pansélinos, lot E0-21 : rend l'aperçu image par image (Chromium sans écran).
//   node tourner.cjs <dossier images> [première] [dernière] [pas] [largeur] [hauteur]
const { chromium } = require('playwright');
const fs = require('fs');
(async () => {
  const [, , out, first = '0', last = '-1', step = '1', w = '1280', h = '720'] = process.argv;
  fs.mkdirSync(out, { recursive: true });
  const b = await chromium.launch({ args: ['--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist'] });
  const p = await b.newPage({ viewport: { width: +w, height: +h }, deviceScaleFactor: 1 });
  p.on('pageerror', (e) => console.log('pageerror:', e.message));
  p.on('console', (m) => { if (m.type() === 'error') console.log('console:', m.text()); });
  await p.goto('http://localhost:8124/index.html');
  await p.waitForFunction(() => window.__ready === true, null, { timeout: 600000 });
  const n = await p.evaluate(() => window.__nImages);
  const end = +last < 0 ? n - 1 : Math.min(+last, n - 1);
  const t0 = Date.now();
  for (let k = +first; k <= end; k += +step) {
    await p.evaluate((i) => window.renderFrame(i), k);
    await p.screenshot({ path: `${out}/f_${String(k).padStart(5, '0')}.png` });
    if (k % 60 === 0) console.log('image', k, ((Date.now() - t0) / 1000).toFixed(0) + ' s');
  }
  await b.close();
})();
