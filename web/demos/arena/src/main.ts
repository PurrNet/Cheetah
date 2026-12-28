// Three.js presentation layer for the 3D Arena demo: scene, lighting, camera, models, hit sparks, and room HUD.
import * as THREE from "three";
import { Session, Simulation as ThreeSimulation } from "@purrnet/three";
// Generated on first `npm run dev` or `npm run build` by @purrnet/vite from src/arena.ts.
import { game } from "./game/game.js";
import { Bullet, Floor, onArenaHit, Player, PlayerState, Target } from "./arena.js";

const canvas = document.querySelector<HTMLCanvasElement>("#game")!;
const scoreEl = document.querySelector<HTMLElement>("#score")!;
const totalScoreEl = document.querySelector<HTMLElement>("#total-score")!;
const playersEl = document.querySelector<HTMLElement>("#players")!;
const roomEl = document.querySelector<HTMLElement>("#room")!;
const statusEl = document.querySelector<HTMLElement>("#status")!;
const feedbackEl = document.querySelector<HTMLElement>("#feedback")!;
const openBtn = document.querySelector<HTMLButtonElement>("#btn-open")!;
const joinBtn = document.querySelector<HTMLButtonElement>("#btn-join")!;
const leaveBtn = document.querySelector<HTMLButtonElement>("#btn-leave")!;
const resetBtn = document.querySelector<HTMLButtonElement>("#btn-reset")!;
const joinCodeInput = document.querySelector<HTMLInputElement>("#join-code")!;

// --- Three.js scene, lighting, and camera ---
const renderer = new THREE.WebGLRenderer({ canvas, antialias: true });
renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2));
renderer.shadowMap.enabled = true;
renderer.shadowMap.type = THREE.PCFSoftShadowMap;

const scene = new THREE.Scene();
scene.background = new THREE.Color("#141e2e");
scene.fog = new THREE.Fog("#141e2e", 28, 70);

const camera = new THREE.PerspectiveCamera(55, 1, 0.1, 200);
camera.position.set(0, 12, 18);
camera.lookAt(0, 1, -2);

scene.add(new THREE.HemisphereLight("#c8e0ff", "#263244", 1.8));
const sun = new THREE.DirectionalLight("#fff6e5", 2.2);
sun.position.set(10, 18, 12);
sun.castShadow = true;
sun.shadow.mapSize.set(1024, 1024);
sun.shadow.camera.near = 1;
sun.shadow.camera.far = 60;
const d = 20;
sun.shadow.camera.left = -d;
sun.shadow.camera.right = d;
sun.shadow.camera.top = d;
sun.shadow.camera.bottom = -d;
scene.add(sun);

// Subtle grid overlay resting just above the floor surface (y = 0.01) for spatial reference.
const grid = new THREE.GridHelper(30, 30, "#3b506b", "#223042");
grid.position.y = 0.01;
scene.add(grid);

// --- Load deterministic PurrNet simulation ---
const sim = await ThreeSimulation.load(game, { scene, canvas: renderer.domElement, start: true });

// --- Entity model factories ---
const floorGeo = new THREE.BoxGeometry(30, 1, 30);
const floorMat = new THREE.MeshStandardMaterial({ color: "#253243", roughness: 0.85, metalness: 0.1 });
sim.models(Floor, () => {
    const mesh = new THREE.Mesh(floorGeo, floorMat);
    mesh.receiveShadow = true;
    return mesh;
});

const capsuleGeo = new THREE.CapsuleGeometry(0.45, 0.9, 6, 14);
const visorGeo = new THREE.BoxGeometry(0.48, 0.18, 0.25);
const visorMat = new THREE.MeshStandardMaterial({ color: "#111824", roughness: 0.2, metalness: 0.6 });

sim.models(Player, (player) => {
    const group = new THREE.Group();
    const color = player.isOwner ? "#f6b73c" : "#4da3ff";
    const body = new THREE.Mesh(
        capsuleGeo,
        new THREE.MeshStandardMaterial({ color, roughness: 0.4, metalness: 0.15 }),
    );
    body.castShadow = true;
    body.receiveShadow = true;
    const visor = new THREE.Mesh(visorGeo, visorMat);
    visor.position.set(0, 0.36, 0.34);
    body.add(visor);
    group.add(body);
    return group;
});

const bulletGeo = new THREE.SphereGeometry(0.15, 10, 10);
const bulletMat = new THREE.MeshStandardMaterial({
    color: "#ffe066",
    emissive: "#ff9f1c",
    emissiveIntensity: 1.2,
    roughness: 0.2,
});
sim.models(Bullet, () => {
    const mesh = new THREE.Mesh(bulletGeo, bulletMat);
    mesh.castShadow = true;
    return mesh;
});

const targetGeo = new THREE.BoxGeometry(1.2, 1.2, 1.2);
const targetColors = ["#e85d75", "#ff7f50", "#9b5de5", "#00bbf9"];
let targetPaletteIndex = 0;
sim.models(Target, () => {
    const color = targetColors[targetPaletteIndex++ % targetColors.length]!;
    const mesh = new THREE.Mesh(
        targetGeo,
        new THREE.MeshStandardMaterial({ color, roughness: 0.35, metalness: 0.1 }),
    );
    mesh.castShadow = true;
    mesh.receiveShadow = true;
    return mesh;
});

// --- Hit feedback burst (driven by View(() => emitHitFeedback(...)) in src/arena.ts) ---
interface FlashBurst {
    readonly mesh: THREE.Mesh;
    life: number;
}
const bursts: FlashBurst[] = [];
const burstGeo = new THREE.SphereGeometry(0.42, 12, 12);
let feedbackHideTimer: ReturnType<typeof setTimeout> | null = null;

onArenaHit((hit) => {
    const mat = new THREE.MeshBasicMaterial({ color: "#ffe066", transparent: true, opacity: 0.9 });
    const mesh = new THREE.Mesh(burstGeo, mat);
    mesh.position.set(hit.at.x, hit.at.y, hit.at.z);
    scene.add(mesh);
    bursts.push({ mesh, life: 1 });

    feedbackEl.textContent = hit.targetHp > 0
        ? `HIT! Score ${hit.score} (Target HP ${hit.targetHp})`
        : `TARGET DOWN! Score ${hit.score}`;
    feedbackEl.classList.add("visible");
    if (feedbackHideTimer !== null) clearTimeout(feedbackHideTimer);
    feedbackHideTimer = setTimeout(() => {
        feedbackEl.classList.remove("visible");
        feedbackHideTimer = null;
    }, 900);
});

// --- Room & arena HUD controls ---
let said = ""; // Why the last match ended, or why there is none
Session.onDisconnected(({ message }) => { said = message; });

openBtn.addEventListener("click", async () => {
    canvas.focus();
    said = (await Session.open()).message;
});

joinBtn.addEventListener("click", async () => {
    canvas.focus();
    said = (await Session.join(joinCodeInput.value)).message;
});

leaveBtn.addEventListener("click", () => {
    Session.leave();
    canvas.focus();
});

resetBtn.addEventListener("click", () => {
    const me = sim.entities(Player).find((p) => p.isOwner);
    me?.state.resetArena();
    canvas.focus();
});

// --- Responsive resize ---
function resize(): void {
    const width = canvas.clientWidth;
    const height = canvas.clientHeight;
    if (width <= 0 || height <= 0) return;
    const ratio = renderer.getPixelRatio();
    if (canvas.width !== Math.floor(width * ratio) || canvas.height !== Math.floor(height * ratio)) {
        renderer.setSize(width, height, false);
        camera.aspect = width / height;
        camera.updateProjectionMatrix();
    }
}

// --- Main render & simulation loop ---
const follow = new THREE.Vector3(0, 1.5, 4);

renderer.setAnimationLoop(() => {
    resize();
    sim.frame();

    // Update transient hit flashes.
    for (let i = bursts.length - 1; i >= 0; i--) {
        const b = bursts[i]!;
        b.life -= 0.06;
        if (b.life <= 0) {
            scene.remove(b.mesh);
            (b.mesh.material as THREE.Material).dispose();
            bursts.splice(i, 1);
            continue;
        }
        const scale = 1 + (1 - b.life) * 1.8;
        b.mesh.scale.setScalar(scale);
        (b.mesh.material as THREE.MeshBasicMaterial).opacity = b.life;
    }

    // Smooth third-person camera following the local player.
    const players = sim.entities(Player);
    const me = players.find((p) => p.isOwner);
    const model = me ? sim.modelOf(me) : undefined;
    if (model) {
        follow.lerp(model.position, 0.12);
    }
    camera.position.set(follow.x, follow.y + 8.5, follow.z + 12);
    camera.lookAt(follow.x, follow.y + 0.8, follow.z - 5);

    // Refresh HUD readouts.
    const status = sim.status;
    scoreEl.textContent = String(me?.state.score ?? 0);
    totalScoreEl.textContent = String(PlayerState.totalScore ?? 0);
    playersEl.textContent = String(players.length);
    roomEl.textContent = status.room || "Solo";
    statusEl.textContent = status.room
        ? `${status.state} · room ${status.room}${status.server ? " (host)" : ""} · ${Math.round(status.ping)}ms`
        : `${status.state}${said ? ` · ${said}` : " · Local match"}`;

    renderer.render(scene, camera);
});
