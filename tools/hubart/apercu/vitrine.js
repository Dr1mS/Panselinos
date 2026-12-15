// Pansélinos, lot E0-21 : vitrine des maillages du hub (art/hub/meshes), même lumière que l'aperçu.
import * as THREE from 'three';
import { GLTFLoader } from './node_modules/three/examples/jsm/loaders/GLTFLoader.js';
const W = innerWidth, H = innerHeight;
const r = new THREE.WebGLRenderer({ antialias: true, preserveDrawingBuffer: true }); r.setPixelRatio(devicePixelRatio); r.setSize(W, H);
r.outputColorSpace = THREE.SRGBColorSpace; r.toneMapping = THREE.ACESFilmicToneMapping; r.shadowMap.enabled = true; r.shadowMap.type = THREE.PCFSoftShadowMap; document.body.appendChild(r.domElement);
THREE.Object3D.DEFAULT_UP.set(0, 0, 1);
const scene = new THREE.Scene(); scene.background = new THREE.Color(0);
const cam = new THREE.PerspectiveCamera(30, W / H, 0.5, 5000); cam.up.set(0, 0, 1);
const sun = new THREE.DirectionalLight(0xfff6ea, 5.0); sun.position.set(60, -80, 40); sun.castShadow = true;
Object.assign(sun.shadow.camera, { left: -40, right: 40, top: 40, bottom: -40, near: 1, far: 300 }); sun.shadow.mapSize.set(4096, 4096); sun.shadow.bias = -0.0004; scene.add(sun);
scene.add(new THREE.HemisphereLight(0x8899aa, 0x6a655c, 0.35));
const g = document.createElement('canvas'); g.width = g.height = 1024; const c = g.getContext('2d'); c.fillStyle = '#b9b6ae'; c.fillRect(0, 0, 1024, 1024);
for (let i = 0; i < 9000; i++) { const v = 150 + Math.random() * 60 | 0; c.fillStyle = `rgba(${v},${v - 3},${v - 8},0.25)`; c.fillRect(Math.random() * 1024, Math.random() * 1024, 2, 2); }
const tex = new THREE.CanvasTexture(g); tex.wrapS = tex.wrapT = THREE.RepeatWrapping; tex.repeat.set(8, 8); tex.colorSpace = THREE.SRGBColorSpace;
const ground = new THREE.Mesh(new THREE.PlaneGeometry(400, 400), new THREE.MeshStandardMaterial({ map: tex, roughness: 0.97 })); ground.receiveShadow = true; scene.add(ground);
const L = new GLTFLoader();
async function put(n, x, y, cap = 0) { const gl = await L.loadAsync(`art/hub/meshes/${n}.glb`); const o = gl.scene; o.rotation.x = Math.PI / 2; const root = new THREE.Group(); root.add(o);
  root.traverse((m) => { if (m.isMesh) { m.castShadow = m.receiveShadow = true; m.material.vertexColors = true; } }); root.position.set(x, y, 0); root.rotation.z = cap; scene.add(root); return root; }
const items = [['SM_Fusee_Colis', -15, 'Colis', '4,5 m'], ['SM_Fusee_NavetteCargo', -9, 'Navette-cargo', '7,5 m'], ['SM_Fusee_Cargo', -1.5, 'Cargo', '11,5 m'], ['SM_Fusee_GrosPorteur', 8.5, 'Gros-porteur', '15,5 m']];
for (const [n, x] of items) await put(n, x, 0);
await put('SM_Capsule_Station', 19, 1.5, 0.4);
cam.position.set(4, -62, 9); cam.lookAt(2.5, 0, 6.2);
r.render(scene, cam);
const ui = document.getElementById('ui');
ui.innerHTML = '<div class="t">Fusées du hub et capsule de la station (lot E0-21, Proposition)</div><div class="mark">Maillages art/hub/meshes/*.glb écrits par tools/hubart/make_meshes.py · rendu three.js, pas une capture d’Unreal · coques blanches, ambre, isolant en feuille dorée, pas d’ailerons (vide)</div>';
const v = new THREE.Vector3();
for (const [, x, name, h] of [...items, [, 19, 'Capsule de la station', '']]) { v.set(x, 0, 0).project(cam); const d = document.createElement('div'); d.className = 'l'; d.style.left = ((v.x + 1) / 2 * W) + 'px'; d.innerHTML = `<b>${name}</b>${h ? '<br>' + h : ''}`; ui.appendChild(d); }
window.__ready = true;
