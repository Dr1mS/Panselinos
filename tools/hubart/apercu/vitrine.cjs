// node vitrine.cjs <sortie.png> : photo des maillages (Chromium sans écran, échelle 2)
const { chromium } = require('playwright');
(async () => { const b = await chromium.launch({ args: ['--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist'] });
  const p = await b.newPage({ viewport: { width: 1280, height: 720 }, deviceScaleFactor: 2 }); p.on('pageerror', (e) => console.log('pageerror:', e.message));
  await p.goto('http://localhost:8124/vitrine.html'); await p.waitForFunction(() => window.__ready === true, null, { timeout: 300000 });
  await p.screenshot({ path: process.argv[2] }); await b.close(); })();
