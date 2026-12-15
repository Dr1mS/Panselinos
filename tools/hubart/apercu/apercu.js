// Pansélinos, lot E0-21 : aperçu du hub et du décollage, image par image.
// Lit data/scene.json et data/sprites.bin écrits par hubart_dump (le vrai cœur
// C++ du lot) et les maillages art/hub/meshes/*.glb. Proposition visuelle :
// un aperçu three.js, pas une capture du jeu (le rendu final est celui d'Unreal).
import * as THREE from 'three';
import { GLTFLoader } from './node_modules/three/examples/jsm/loaders/GLTFLoader.js';

const W = innerWidth, H = innerHeight;
const renderer = new THREE.WebGLRenderer({ antialias: true, preserveDrawingBuffer: true, logarithmicDepthBuffer: true });
renderer.setPixelRatio(1);
renderer.setSize(W, H);
renderer.outputColorSpace = THREE.SRGBColorSpace;
renderer.toneMapping = THREE.ACESFilmicToneMapping;
renderer.toneMappingExposure = 1.0;
renderer.shadowMap.enabled = true;
renderer.shadowMap.type = THREE.PCFSoftShadowMap;
document.body.appendChild(renderer.domElement);
THREE.Object3D.DEFAULT_UP.set(0, 0, 1);

const scene = new THREE.Scene();
scene.background = new THREE.Color(0x000000);
const camera = new THREE.PerspectiveCamera(50, W / H, 0.3, 40000);
camera.up.set(0, 0, 1);

const S = await (await fetch('data/scene.json')).json();
const BIN = new Float32Array(await (await fetch('data/sprites.bin')).arrayBuffer());
// index des images dans sprites.bin
const OFF = []; { let o = 0; for (let k = 0; k < S.images.length; k++) { OFF.push(o); o += 1 + BIN[o] * 10; } }
const V = (a) => new THREE.Vector3(a[0], a[1], a[2]);

// --- hasard reproductible ---
function rng(seed) { let s = seed >>> 0; return () => { s = (s + 0x6D2B79F5) >>> 0; let t = s; t = Math.imul(t ^ (t >>> 15), t | 1); t ^= t + Math.imul(t ^ (t >>> 7), t | 61); return ((t ^ (t >>> 14)) >>> 0) / 4294967296; }; }

// --- lumière : Soleil bas (Apollo 11), léger débouchage (GDD §6) ---
const SUN = V(S.soleil).normalize();
const night = S.nuit;
const sun = new THREE.DirectionalLight(0xfff6ea, night ? 0.0 : 5.5);
sun.position.copy(V(S.pas_de_tir).add(SUN.clone().multiplyScalar(300)));
sun.target.position.copy(V(S.pas_de_tir));
sun.castShadow = true;
sun.shadow.mapSize.set(4096, 4096);
Object.assign(sun.shadow.camera, { left: -90, right: 90, top: 90, bottom: -90, near: 1, far: 900 });
sun.shadow.bias = -0.0004;
scene.add(sun, sun.target);
scene.add(new THREE.HemisphereLight(0x8090a0, 0x6a6864, night ? 0.05 : 0.22));
// clair de Terre la nuit
if (night) { const e = new THREE.DirectionalLight(0x9fb4ff, 0.10); e.position.copy(V(S.terre).multiplyScalar(300)); scene.add(e); }

// --- sol : régolithe, zone propre blanc-gris autour du QG, bandes vers le front ---
function groundTexture(size, res, seed, cleanFn) {
  const R = rng(seed);
  const c = document.createElement('canvas'); c.width = c.height = res;
  const g = c.getContext('2d');
  g.fillStyle = '#6d6c6a'; g.fillRect(0, 0, res, res);
  const px = res / size;
  for (let i = 0; i < 1400; i++) { const x = R() * res, y = R() * res, r = (3 + R() * 40) * px; const gr = g.createRadialGradient(x, y, 0, x, y, r); gr.addColorStop(0, R() < 0.5 ? 'rgba(140,138,134,0.16)' : 'rgba(80,79,77,0.16)'); gr.addColorStop(1, 'rgba(0,0,0,0)'); g.fillStyle = gr; g.beginPath(); g.arc(x, y, r, 0, 7); g.fill(); }
  for (let i = 0; i < 900; i++) { const x = R() * res, y = R() * res, r = Math.max(1.2, Math.pow(R(), 3) * 9 * px); const gr = g.createRadialGradient(x, y, 0, x, y, r * 1.3); gr.addColorStop(0, 'rgba(30,30,30,0.35)'); gr.addColorStop(0.7, 'rgba(40,40,40,0.12)'); gr.addColorStop(0.85, 'rgba(170,168,164,0.18)'); gr.addColorStop(1, 'rgba(0,0,0,0)'); g.fillStyle = gr; g.beginPath(); g.arc(x, y, r * 1.3, 0, 7); g.fill(); }
  for (let i = 0; i < 30000; i++) { const x = R() * res, y = R() * res; g.fillStyle = R() < 0.5 ? 'rgba(45,45,45,0.5)' : 'rgba(160,158,154,0.45)'; g.fillRect(x, y, 1.2, 1.2); }
  if (cleanFn) cleanFn(g, (m) => (m / size + 0.5) * res, px);
  const t = new THREE.CanvasTexture(c); t.colorSpace = THREE.SRGBColorSpace; t.anisotropy = 8; return t;
}
const CLEAN = 'rgb(176,175,171)';
function paintClean(g, P, px) {
  // aire du QG nettoyée (blanc-gris, lisse) et bandes d'outils vers le front
  g.fillStyle = CLEAN;
  g.beginPath(); g.ellipse(P(-2), P(-(4)), 44 * px, 38 * px, 0, 0, 7); g.fill();
  const R = rng(5);
  g.lineCap = 'butt';
  for (let k = 0; k < 26; k++) {
    const a = -0.6 + R() * 1.6, l = 40 + R() * 120, w = (0.6 + R() * 1.0) * px;
    const x0 = -2 + Math.cos(a) * 36, y0 = -4 + Math.sin(a) * 30;
    g.strokeStyle = k % 3 ? CLEAN : 'rgb(168,167,163)'; g.lineWidth = w * 1.6;
    g.beginPath(); g.moveTo(P(x0), P(-y0)); g.lineTo(P(x0 + Math.cos(a) * l), P(-(y0 + Math.sin(a) * l))); g.stroke();
  }
  // le pas de tir n'est qu'à moitié nettoyé autour (l'auréole fait le reste)
  g.fillStyle = 'rgba(109,108,106,0.85)';
  g.beginPath(); g.ellipse(P(2), P(-24), 16 * px, 13 * px, 0.3, 0, 7); g.fill();
}
const near = new THREE.Mesh(new THREE.PlaneGeometry(240, 240), new THREE.MeshStandardMaterial({ map: groundTexture(240, 4096, 3, paintClean), roughness: 0.97 }));
near.receiveShadow = true; scene.add(near);
const far = new THREE.Mesh(new THREE.PlaneGeometry(12000, 12000), new THREE.MeshStandardMaterial({ map: groundTexture(12000, 2048, 9, null), roughness: 1 }));
far.position.z = -0.05; far.receiveShadow = false; scene.add(far);
// relief lointain : quelques bourrelets de cratères à l'horizon
{ const R = rng(77); for (let i = 0; i < 40; i++) { const a = R() * 6.283, d = 1500 + R() * 4000, r = 80 + R() * 500; const m = new THREE.Mesh(new THREE.TorusGeometry(r, r * 0.12, 6, 40), new THREE.MeshStandardMaterial({ color: 0x6a6967, roughness: 1 })); m.scale.z = 0.25; m.position.set(Math.cos(a) * d, Math.sin(a) * d, 0); scene.add(m); } }

// auréole de souffle (décal clair, T_Aureole_Souffle.png)
const haloTex = new THREE.TextureLoader().load('art/hub/textures/T_Aureole_Souffle.png');
const halo = new THREE.Mesh(new THREE.PlaneGeometry(2, 2), new THREE.MeshStandardMaterial({ color: 0xc4c3bf, alphaMap: haloTex, transparent: true, opacity: 0, roughness: 0.95, depthWrite: false }));
halo.position.z = 0.02; halo.receiveShadow = true; scene.add(halo);

// --- ciel : Terre (sphère éclairée par le même Soleil : bonne phase), pas d'étoiles de jour ---
const earthDir = V(S.terre).normalize();
const EARTH_D = 20000, EARTH_R = EARTH_D * Math.tan(0.95 * Math.PI / 180);
function earthTex() {
  // Terre procédurale (pas une carte réelle) : océans, continents par bruit fractal, nuages en bandes, calottes
  const W = 1024, Hh = 512, c = document.createElement('canvas'); c.width = W; c.height = Hh; const g = c.getContext('2d');
  const R = rng(42), P = new Float32Array(512); for (let i = 0; i < 512; i++) P[i] = R();
  const h = (x, y) => P[((x * 73856093) ^ (y * 19349663)) >>> 0 & 511];
  const vn = (x, y) => { const xi = Math.floor(x), yi = Math.floor(y), fx = x - xi, fy = y - yi, sx = fx * fx * (3 - 2 * fx), sy = fy * fy * (3 - 2 * fy);
    const a = h(xi, yi), b = h(xi + 1, yi), cc = h(xi, yi + 1), d = h(xi + 1, yi + 1); return a + (b - a) * sx + (cc - a) * sy + (a - b - cc + d) * sx * sy; };
  const fbm = (x, y, o) => { let v = 0, A = 0.5, f = 1; for (let i = 0; i < o; i++) { v += A * vn(x * f, y * f); A *= 0.5; f *= 2.03; } return v; };
  const img = g.createImageData(W, Hh), D = img.data;
  for (let y = 0; y < Hh; y++) { const lat = (y / Hh - 0.5) * Math.PI; for (let x = 0; x < W; x++) {
    const u = x / W * 8, v = y / Hh * 4; const land = fbm(u + 3, v + 7, 6); const cl = fbm(u * 1.5 + 11 + 0.6 * Math.sin(v * 3), v * 3.2 + 2, 5);
    let r = 22, gg = 52, bb = 110; // océan
    if (land > 0.53) { const t = Math.min(1, (land - 0.53) * 6), dry = fbm(u * 2 + 40, v * 2, 4); r = 70 + 90 * dry * t; gg = 92 + 40 * dry; bb = 52 + 20 * dry; }
    const ice = Math.abs(lat) > 1.22 ? 1 : 0; const cloud = Math.max(0, Math.min(1, (cl - 0.5) * 3.2)) * 0.9;
    const w = Math.max(ice, cloud); const i = (y * W + x) * 4; D[i] = r + (245 - r) * w; D[i + 1] = gg + (248 - gg) * w; D[i + 2] = bb + (252 - bb) * w; D[i + 3] = 255; } }
  g.putImageData(img, 0, 0);
  const t = new THREE.CanvasTexture(c); t.colorSpace = THREE.SRGBColorSpace; return t;
}
const earth = new THREE.Mesh(new THREE.SphereGeometry(EARTH_R, 64, 32), new THREE.MeshStandardMaterial({ map: earthTex(), roughness: 0.7, emissive: 0x0a1020, emissiveIntensity: 0.0 }));
earth.castShadow = false; earth.receiveShadow = false;
scene.add(earth);
if (night) { const R = rng(4); const p = []; for (let i = 0; i < 2500; i++) { const z = R() * 1.2 - 0.2, a = R() * 6.283, r = Math.sqrt(Math.max(0, 1 - z * z)); p.push(Math.cos(a) * r * 30000, Math.sin(a) * r * 30000, z * 30000); } const g = new THREE.BufferGeometry(); g.setAttribute('position', new THREE.Float32BufferAttribute(p, 3)); scene.add(new THREE.Points(g, new THREE.PointsMaterial({ color: 0xffffff, size: 1.3, sizeAttenuation: false }))); }

// --- maillages du hub ---
const loader = new GLTFLoader();
async function glb(name) {
  const g = await loader.loadAsync(`art/hub/meshes/${name}.glb`);
  const root = new THREE.Group(); const inner = g.scene; inner.rotation.x = Math.PI / 2; root.add(inner);
  root.traverse((o) => { if (o.isMesh) { o.castShadow = true; o.receiveShadow = true; if (o.material) { o.material.vertexColors = true; } } });
  return root;
}
const PAD = V(S.pas_de_tir);
async function place(name, x, y, capDeg, z = 0) { const m = await glb(name); m.position.set(x, y, z); m.rotation.z = -capDeg * Math.PI / 180; scene.add(m); return m; }
// plan du QG d'E0-18 (cap 0 = nord ; nos maillages regardent le sud, d'où le +180)
await place('SM_PasDeTir', PAD.x, PAD.y, 0);
await place('SM_Tremie', 0, 0, 0);
await place('SM_Silo', S.silo[0], S.silo[1], 0);
await place('SM_Module_Capsule', -8, 6, 135 + 180);
await place('SM_Module_Hall', -15, -5, 0);
await place('SM_Module_Capsule', -15, -17, 90 + 180);
await place('SM_Module_Capsule', 12, -12, 315 + 180);
await place('SM_Module_Garage', 24, -4, 270 + 180);
await place('SM_Module_Capsule', -27, -6, 90 + 180);
await place('SM_Tunnel', -13.2, -11.5, 270);
// pylône ambré (déjà codé dans le jeu ; ici une colonne de lumière)
{ const base = new THREE.Mesh(new THREE.BoxGeometry(1.4, 1.4, 1.2), new THREE.MeshStandardMaterial({ color: 0x222326, metalness: 0.6, roughness: 0.5 })); base.position.set(3, 0, 0.6); base.castShadow = true; scene.add(base);
  const col = new THREE.Mesh(new THREE.CylinderGeometry(0.12, 0.12, 30, 12), new THREE.MeshBasicMaterial({ color: 0xffa62b, transparent: true, opacity: 0.45 })); col.rotation.x = Math.PI / 2; col.position.set(3, 0, 16.2); scene.add(col); }
// convoyeurs : tronçons de 2 m alignés sur les tapis, pieds tous les 4 m
async function belt(a, b) {
  const seg = await glb('SM_Convoyeur_Troncon'); const foot = await glb('SM_Convoyeur_Pied');
  const d = b.clone().sub(a), L = d.length(); const n = Math.ceil(L / 2);
  const yaw = Math.atan2(d.x, d.y), pitch = Math.atan2(d.z, Math.hypot(d.x, d.y));
  for (let i = 0; i < n; i++) { const s = seg.clone(); const p = a.clone().add(d.clone().multiplyScalar(i / n)); s.position.copy(p); s.rotation.set(0, 0, 0); s.rotateZ(-yaw); s.rotateX(pitch); s.scale.y = (L / n) / 2; scene.add(s);
    if (i % 2 === 0 && p.z > 1.2) { const f = foot.clone(); f.position.set(p.x, p.y, 0); f.scale.z = (p.z - 0.1) / 4.0; f.rotation.z = -yaw; scene.add(f); } }
}
await belt(V(S.tapis[0]), V(S.tapis[1]));
await belt(V(S.tapis[2]), V(S.tapis[3]));

// astronaute sur la plateforme de la trémie (repère d'échelle, aperçu seulement)
{ const g = new THREE.Group(); const wm = new THREE.MeshStandardMaterial({ color: 0xe8e8e4, roughness: 0.7 });
  const add = (geo, mat, x, y, z) => { const m = new THREE.Mesh(geo, mat); m.position.set(x, y, z); m.castShadow = true; g.add(m); return m; };
  add(new THREE.CapsuleGeometry(0.24, 0.55, 6, 12), wm, 0, 0, 1.15).rotation.x = Math.PI / 2;
  add(new THREE.SphereGeometry(0.2, 16, 12), wm, 0, 0, 1.75);
  add(new THREE.SphereGeometry(0.15, 16, 12), new THREE.MeshStandardMaterial({ color: 0xc9a043, metalness: 1, roughness: 0.15 }), -0.09, 0, 1.76);
  add(new THREE.BoxGeometry(0.22, 0.42, 0.55), wm, 0.24, 0, 1.25);
  for (const y of [-0.12, 0.12]) add(new THREE.CapsuleGeometry(0.09, 0.5, 4, 8), wm, 0, y, 0.45).rotation.x = Math.PI / 2;
  g.position.set(2.15, -0.25, 0.94); scene.add(g); }

// fusée, érecteur
const rocket = await glb(S.fusee.maillage);
scene.add(rocket);
const erect = await glb('SM_Erecteur');
const erectPivot = new THREE.Group(); erectPivot.position.set(PAD.x - S.fusee.diametre / 2 - 1.6, PAD.y, 0.2); erectPivot.rotation.z = -Math.PI / 2; erectPivot.add(erect); scene.add(erectPivot);
// matériaux à piloter : jauge (remplissage), tuyère (rougeoiement), feux
const gaugeU = { value: 0 }; const lightsMats = []; let nozzleMats = [];
rocket.traverse((o) => { if (!o.isMesh) return; const n = o.material.name;
  if (n === 'M_Albedo_Jauge') { o.material.onBeforeCompile = (sh) => { sh.uniforms.uGauge = gaugeU; sh.fragmentShader = 'uniform float uGauge;\n' + sh.fragmentShader.replace('#include <emissivemap_fragment>', '#include <emissivemap_fragment>\n if (vUv.y > uGauge) totalEmissiveRadiance *= 0.04;'); }; o.material.defines = { USE_UV: '' }; o.material.emissiveIntensity = 2.5; }
  if (n === 'M_Albedo_Tuyere') { o.material = o.material.clone(); nozzleMats.push(o.material); o.material.emissive = new THREE.Color(1.0, 0.35, 0.08); } });
scene.traverse((o) => { if (o.isMesh && o.material && o.material.name === 'M_Albedo_Feux') { lightsMats.push(o.material); } });

// flamme : cœur bleu pâle (méthalox), panache éclairé très ouvert
const additive = (color, opacity) => new THREE.MeshBasicMaterial({ color, transparent: true, opacity, blending: THREE.AdditiveBlending, depthWrite: false, side: THREE.DoubleSide });
// cœur de flamme : large à la tuyère, effilé au bout, fondu le long et sur les bords (pas un cône plein)
const coreGeo = new THREE.ConeGeometry(1, 1, 32, 6, true); coreGeo.translate(0, 0.5, 0); coreGeo.rotateX(-Math.PI / 2); // base (tuyère) en z = 0, pointe en z = -1
function coreMat(hex, k) {
  return new THREE.ShaderMaterial({ transparent: true, depthWrite: false, blending: THREE.AdditiveBlending, side: THREE.DoubleSide,
    uniforms: { uCol: { value: new THREE.Color(hex) }, uK: { value: k } },
    vertexShader: 'varying float vT; varying vec3 vN; varying vec3 vV; void main(){ vT = -position.z; vec4 mv = modelViewMatrix*vec4(position,1.); vN = normalize(normalMatrix*normal); vV = normalize(-mv.xyz); gl_Position = projectionMatrix*mv; }',
    fragmentShader: 'uniform vec3 uCol; uniform float uK; varying float vT; varying vec3 vN; varying vec3 vV; void main(){ float edge = pow(abs(dot(vN,vV)), 2.0); float a = uK*pow(1.-vT, 1.5)*edge; gl_FragColor = vec4(uCol*a, a); }' });
}
const core = new THREE.Mesh(coreGeo, coreMat(0xd6e4ff, 1.0)); scene.add(core);
const core2 = new THREE.Mesh(coreGeo, coreMat(0xffd9a0, 0.6)); scene.add(core2);
function plumeMat() {
  return new THREE.ShaderMaterial({ transparent: true, depthWrite: false, blending: THREE.AdditiveBlending, side: THREE.DoubleSide,
    uniforms: { uA: { value: 0 }, uCol: { value: new THREE.Color(0xdfe6f0) } },
    vertexShader: 'varying float vT; varying vec3 vN; varying vec3 vV; void main(){ vT = -position.z; vec4 mv = modelViewMatrix*vec4(position,1.); vN = normalize(normalMatrix*normal); vV = normalize(-mv.xyz); gl_Position = projectionMatrix*mv; }',
    fragmentShader: 'uniform float uA; uniform vec3 uCol; varying float vT; varying vec3 vN; varying vec3 vV; void main(){ float edge = pow(abs(dot(vN,vV)), 3.0); float a = 0.2*uA*pow(1.-vT, 4.0)*edge; gl_FragColor = vec4(uCol*a, a); }' });
}
const plumeGeo = new THREE.ConeGeometry(1, 1, 48, 8, true); plumeGeo.translate(0, -0.5, 0); plumeGeo.rotateX(Math.PI / 2);
// ConeGeometry : pointe en +Y ; après translate(-0.5) puis rotateX(+90°) la pointe est en z=0 et la base en z=-1
const plume = new THREE.Mesh(plumeGeo, plumeMat()); scene.add(plume);
const engineLight = new THREE.PointLight(0xffd2a0, 0, 400, 1.6); scene.add(engineLight);

// sprites (grains, traînée, dégazage, paquets)
const MAXS = 60000;
const spGeo = new THREE.BufferGeometry();
const aPos = new Float32Array(MAXS * 3), aSize = new Float32Array(MAXS), aCol = new Float32Array(MAXS * 4);
spGeo.setAttribute('position', new THREE.BufferAttribute(aPos, 3)); spGeo.setAttribute('size', new THREE.BufferAttribute(aSize, 1)); spGeo.setAttribute('col', new THREE.BufferAttribute(aCol, 4));
const spMat = new THREE.ShaderMaterial({ transparent: true, depthWrite: false,
  uniforms: { uScale: { value: H / (2 * Math.tan(25 * Math.PI / 180)) } },
  vertexShader: 'attribute float size; attribute vec4 col; varying vec4 vC; uniform float uScale; void main(){ vec4 mv = modelViewMatrix*vec4(position,1.); gl_Position = projectionMatrix*mv; gl_PointSize = clamp(size*uScale/max(-mv.z,0.1), 1.0, 160.0); vC = col; vC.a *= clamp(size*uScale/max(-mv.z,0.1), 0.2, 1.0); }',
  fragmentShader: 'varying vec4 vC; void main(){ vec2 d = gl_PointCoord-0.5; float r = length(d)*2.; if (r>1.) discard; float a = vC.a*exp(-4.*r*r); gl_FragColor = vec4(vC.rgb, a); }' });
const sprites = new THREE.Points(spGeo, spMat); sprites.frustumCulled = false; scene.add(sprites);
// traînée en mélange additif, à part
const trGeo = new THREE.BufferGeometry();
const tPos = new Float32Array(MAXS * 3), tSize = new Float32Array(MAXS), tCol = new Float32Array(MAXS * 4);
trGeo.setAttribute('position', new THREE.BufferAttribute(tPos, 3)); trGeo.setAttribute('size', new THREE.BufferAttribute(tSize, 1)); trGeo.setAttribute('col', new THREE.BufferAttribute(tCol, 4));
const trMat = spMat.clone(); trMat.blending = THREE.AdditiveBlending; trMat.uniforms = { uScale: spMat.uniforms.uScale };
trMat.fragmentShader = 'varying vec4 vC; void main(){ vec2 d = gl_PointCoord-0.5; float r = length(d)*2.; if (r>1.) discard; float a = vC.a*exp(-3.*r*r); gl_FragColor = vec4(vC.rgb*a, a); }';
const trail = new THREE.Points(trGeo, trMat); trail.frustumCulled = false; scene.add(trail);

// point lumineux lointain, éclat sur la Terre
const glowTex = (() => { const c = document.createElement('canvas'); c.width = c.height = 128; const g = c.getContext('2d'); const gr = g.createRadialGradient(64, 64, 0, 64, 64, 64); gr.addColorStop(0, 'rgba(255,255,255,1)'); gr.addColorStop(0.15, 'rgba(255,235,200,0.8)'); gr.addColorStop(0.5, 'rgba(255,180,90,0.15)'); gr.addColorStop(1, 'rgba(0,0,0,0)'); g.fillStyle = gr; g.fillRect(0, 0, 128, 128); return new THREE.CanvasTexture(c); })();
const ringTex = (() => { const c = document.createElement('canvas'); c.width = c.height = 256; const g = c.getContext('2d'); g.strokeStyle = 'rgba(255,220,160,1)'; g.lineWidth = 6; g.beginPath(); g.arc(128, 128, 118, 0, 7); g.stroke(); return new THREE.CanvasTexture(c); })();
const point = new THREE.Sprite(new THREE.SpriteMaterial({ map: glowTex, blending: THREE.AdditiveBlending, depthWrite: false, transparent: true })); scene.add(point);
const flash = new THREE.Sprite(new THREE.SpriteMaterial({ map: glowTex, blending: THREE.AdditiveBlending, depthWrite: false, depthTest: false, transparent: true })); scene.add(flash);
const ring = new THREE.Sprite(new THREE.SpriteMaterial({ map: ringTex, blending: THREE.AdditiveBlending, depthWrite: false, depthTest: false, transparent: true })); scene.add(ring);

// --- légende ---
const ui = document.getElementById('ui');
const CAP = {
  tremie: 'On vide sa réserve dans la trémie : la poussière tombe en arc, sans nuage (vide). Le convoyeur la porte au silo, puis à la fusée.',
  compte_a_rebours: 'Fusée pleine : la jauge ambrée est au sommet. Compte à rebours de 3 s, feux du pas de tir, dégazage qui s’évapore aussitôt.',
  decollage: 'Décollage : la nappe d’éjectas file au ras du sol et retombe en paraboles. Le grondement arrive par les pieds, après la flamme (onde dans le sol, ~100 m/s).',
  large: 'Le panache n’est visible que là où le Soleil l’éclaire. La fusée bascule vers la Terre ; l’auréole claire autour du pas de tir grandit à chaque décollage.',
  terre: 'La traînée s’efface dans le vide ; la fusée file vers la Terre (vol de 90 s en jeu).',
  livraison: 'La Terre reçoit la livraison : petit éclat sur son disque, bip de livraison, les Crédits tombent pour toute l’équipe.',
};
ui.innerHTML = '<div id="cap" class="cap"></div><div id="tc" class="tc"></div><div class="mark">Aperçu du lot E0-21 (Proposition) · calculé par le cœur C++ du jeu · rendu three.js, pas une capture d’Unreal · vol raccourci à 24 s (90 s en jeu)</div><div id="pen" class="pen" style="display:none"></div>';
const PEN = { decollage: [7.4, 12.5, night ? 'Décollage de nuit. Regardez bien : la fusée s’allumera d’un coup en sortant de l’ombre de la Lune.' : 'Décollage confirmé. Votre poussière voyage désormais plus vite que votre carrière.'], livraison: [31.4, 36, 'Livraison reçue sur Terre. Le client a signé le bon de réception. Vos Crédits sont versés.'] };

const tmp = new THREE.Vector3();
window.renderFrame = (k) => {
  const im = S.images[Math.min(k, S.images.length - 1)];
  camera.position.copy(V(im.oeil)); camera.fov = im.fov; camera.updateProjectionMatrix(); camera.lookAt(V(im.vise));
  spMat.uniforms.uScale.value = H / (2 * Math.tan(im.fov * Math.PI / 360));
  // Terre et éclat
  earth.position.copy(camera.position).add(earthDir.clone().multiplyScalar(EARTH_D));
  earth.rotation.z = 1.1;
  const right = new THREE.Vector3().crossVectors(earthDir, new THREE.Vector3(0, 0, 1)).normalize(); const up = new THREE.Vector3().crossVectors(right, earthDir).normalize();
  if (im.eclats.length) { const e = im.eclats[0]; const c = earth.position.clone().add(right.clone().multiplyScalar(e.x * EARTH_R)).add(up.clone().multiplyScalar(e.y * EARTH_R)).add(earthDir.clone().multiplyScalar(-EARTH_R * 1.05));
    flash.position.copy(c); flash.scale.setScalar(EARTH_R * e.taille * 6); flash.material.opacity = Math.min(1, e.i * 1.4);
    ring.position.copy(c); ring.scale.setScalar(EARTH_R * e.anneau * 2); ring.material.opacity = e.anneau_a; flash.visible = ring.visible = true; } else { flash.visible = ring.visible = false; }
  // pas de tir
  gaugeU.value = im.pad.jauge;
  for (const m of lightsMats) { m.emissiveIntensity = 0.4 + 3.0 * im.pad.feux; }
  const onPad = im.fusees.length === 0;
  // érecteur : couché vers l'ouest (0°) -> dressé contre la fusée (90°)
  erect.rotation.x = -im.pad.erecteur * Math.PI / 180;
  let r = null;
  if (!onPad) r = im.fusees[0];
  const pos = r ? V(r.pos) : PAD.clone(); const axis = r ? V(r.axe).normalize() : new THREE.Vector3(0, 0, 1);
  rocket.position.copy(pos); rocket.quaternion.setFromUnitVectors(new THREE.Vector3(0, 0, 1), axis);
  rocket.visible = !r || r.alt < 4000;
  for (const m of nozzleMats) m.emissiveIntensity = r ? r.tuyere * 1.5 : 0;
  // flamme et panache
  const thr = r ? r.poussee : 0;
  core.visible = core2.visible = plume.visible = thr > 0;
  if (thr > 0) {
    core.position.copy(pos); core.quaternion.copy(rocket.quaternion); core.scale.set(r.coeur[1], r.coeur[1], r.coeur[0]);
    core2.position.copy(pos); core2.quaternion.copy(rocket.quaternion); core2.scale.set(r.coeur[1] * 1.6, r.coeur[1] * 1.6, r.coeur[0] * 0.45);
    const L = r.panache[0], ang = r.panache[1] * Math.PI / 180; plume.position.copy(pos); plume.quaternion.copy(rocket.quaternion); plume.scale.set(L * Math.tan(ang), L * Math.tan(ang), L); plume.material.uniforms.uA.value = r.panache[2];
  }
  engineLight.position.copy(pos).add(axis.clone().multiplyScalar(-2)); engineLight.intensity = thr * 9000;
  // point lumineux (de loin)
  const dist = r ? camera.position.distanceTo(pos) : 0;
  point.visible = !!r && r.point > 0.01;
  if (point.visible) { point.position.copy(pos); const px = 6 + 30 * r.point; point.scale.setScalar(px * dist * 2 * Math.tan(im.fov * Math.PI / 360) / H); point.material.opacity = Math.min(1, 0.3 + r.point); }
  // auréole
  if (im.aureole.length) { const a = im.aureole[0]; halo.position.set(a.c[0], a.c[1], 0.02); halo.scale.set(a.r, a.r, 1); halo.material.opacity = a.f; }
  // sprites
  const o = OFF[k], n = BIN[o]; let ns = 0, nt = 0;
  for (let i = 0; i < n; i++) {
    const b = o + 1 + i * 10; const kind = BIN[b + 5], lit = BIN[b + 6];
    if (kind === 1) { if (!lit) continue; tPos.set([BIN[b], BIN[b + 1], BIN[b + 2]], nt * 3); tSize[nt] = BIN[b + 3] * 2; tCol.set([0.9, 0.92, 1.0, BIN[b + 4] * 0.5], nt * 4); nt++; continue; }
    aPos.set([BIN[b], BIN[b + 1], BIN[b + 2]], ns * 3); aSize[ns] = Math.max(BIN[b + 3] * 2, 0.1);
    if (kind === 0) { const l = lit ? 0.78 : 0.12; aCol.set([l, l * 0.99, l * 0.96, 0.8 * BIN[b + 4]], ns * 4); }
    else if (kind === 2) aCol.set([0.95, 0.97, 1.0, BIN[b + 4]], ns * 4);
    else aCol.set([0.42, 0.41, 0.40, 1.0], ns * 4);
    ns++;
  }
  spGeo.setDrawRange(0, ns); spGeo.attributes.position.needsUpdate = spGeo.attributes.size.needsUpdate = spGeo.attributes.col.needsUpdate = true;
  trGeo.setDrawRange(0, nt); trGeo.attributes.position.needsUpdate = trGeo.attributes.size.needsUpdate = trGeo.attributes.col.needsUpdate = true;
  // légende
  document.getElementById('cap').textContent = CAP[im.plan] || '';
  document.getElementById('tc').textContent = (night ? 'Nuit · ' : '') + (im.t < 7 ? 'T−' + (7 - im.t).toFixed(1) : 'T+' + (im.t - 7).toFixed(1)) + ' s';
  const pe = PEN[im.plan]; const pen = document.getElementById('pen');
  if (pe && im.t >= pe[0] && im.t < pe[1]) { pen.style.display = 'block'; pen.innerHTML = '<div class="lab">P.É.N.É.L.O.P.E.</div>' + pe[2]; } else pen.style.display = 'none';
  renderer.render(scene, camera);
  return true;
};
window.__nImages = S.images.length;
window.__ready = true;
