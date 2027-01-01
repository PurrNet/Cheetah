// One machine of web/tests/camera.mjs: its own camera and its pointer at a pixel of its own, in a room of the relay the
// test started (`npx purr-relay`). It says what it sees of every player's Shooter, and what Three.js says the camera it
// aims with answers for its pointer, to the test, which holds each player's Shooter on both machines to that player's.
//
// `?page=three`: @purrnet/three's Simulation. The host's camera is heard as its scene is drawn; the guest names one
// (`{ scene, camera }`) and draws with another, which isn't the one asked.
// `?page=own`: a renderer of its own with @purrnet/cheetah's Simulation. The host names its camera as it loads
// (`{ canvas, camera }`); the guest names its after (`sim.camera(camera)`) and, when the test answers "sky", switches to
// a camera that looks up, so its pointer's ray never reaches the ground.
import * as THREE from "three";
import { Session, Simulation as Core } from "@purrnet/cheetah";
import { Simulation as Three } from "@purrnet/three";
import { game } from "./game/game.js";
import { Hunter, Lamp, Shooter } from "./twinstick.js";

const query = new URLSearchParams(location.search);
const host = query.get("machine") === "host";
const own = query.get("page") === "own";
const report = (body: unknown) => fetch("/result", { method: "POST", body: JSON.stringify(body) }).then(r => r.text());
addEventListener("error", e => void report({ error: String(e.error?.stack ?? e.message) }));
addEventListener("unhandledrejection", e => void report({ error: String(e.reason?.stack ?? e.reason) }));
const said = console.error.bind(console);
console.error = (...words: unknown[]) => { void report({ error: "console.error: " + words.join(" ") }); said(...words); };
const warned = console.warn.bind(console);
console.warn = (...words: unknown[]) => { void report({ error: "console.warn: " + words.join(" ") }); warned(...words); };

// The canvas is 640 by 480, 30 in and 20 down the page
const [left, top, width, height] = [30, 20, 640, 480];
const canvas = document.createElement("canvas");
canvas.style.cssText = `position:absolute;left:${left}px;top:${top}px;width:${width}px;height:${height}px`;
document.body.append(canvas);
const renderer = new THREE.WebGLRenderer({ canvas });
renderer.setSize(width, height, false);
const scene = new THREE.Scene();
const cameraAt = (fov: number, [x, y, z]: number[], [lx, ly, lz]: number[]) => {
    const camera = new THREE.PerspectiveCamera(fov, width / height, 0.5, 300);
    camera.position.set(x!, y!, z!);
    camera.lookAt(lx!, ly!, lz!);
    camera.updateMatrixWorld();
    return camera;
};
const sky = cameraAt(40, [0, 2, 10], [0, 8, 0]);
/** The camera the machine aims with, and the one it draws with. */
let camera = host ? cameraAt(60, [0, 18, 12], [0, 0, 0]) : cameraAt(40, [-9, 11, -14], [2, 0, 1]);
// The guest's leans (a roll), so every one of the three angles PlayerCamera.of reads back is tested
if (!host) camera.rotateZ(0.3), camera.updateMatrixWorld();
let drawn = camera;

const relay = query.get("relay")!;
// A browser's handshake warning bypasses console.warn. Observe the actual relay calls, including
// an automatic invite during load, without counting Vite's own socket.
const sockets: WebSocket[] = [];
let earlyCloses = 0;
window.WebSocket = class extends WebSocket {
    constructor(...args: ConstructorParameters<typeof WebSocket>) {
        super(...args);
        if (this.url === new URL(relay).href) sockets.push(this);
    }
    override close(code?: number, reason?: string) {
        if (sockets.includes(this) && this.readyState === WebSocket.CONNECTING) earlyCloses++;
        super.close(code, reason);
    }
};
const hosting = "player-hosted";
let sim: Core;
if (!own) {
    const three = await Three.load(game, host ? { scene, canvas, relay, hosting } : { scene, canvas, relay, hosting, camera });
    three.models(Shooter, () => new THREE.Mesh(new THREE.BoxGeometry(1, 1, 1), new THREE.MeshBasicMaterial()));
    if (!host) drawn = cameraAt(70, [5, 30, 5], [0, 0, 0]);
    sim = three;
} else if (host) {
    sim = await Core.load(game, { canvas, relay, hosting, camera });
} else {
    sim = await Core.load(game, { canvas, relay, hosting });
    sim.camera(camera);
}
const room = query.get("invite") ?? query.get("join");
if (room) Session.join(room);
else Session.open();
let departure = "", leaving = false, cancelled = false;
Session.onDisconnected(({ reason, message }) => {
    if (reason === "server-left") departure = message || "The host left.";
});

// The pointer, in pixels from the canvas's top left
const [px, py] = host ? [160, 120] : [500, 410];
const pointAt = () => dispatchEvent(new MouseEvent("mousemove", { clientX: left + px, clientY: top + py }));

// What Three.js says of the camera it aims with: the ray from the near plane through the pointer, where it meets the
// ground and the height of 100 ahead of it ((0, -1, 0) where it doesn't), and the middle of the screen 10 along its view
const xyz = (v: { x: number; y: number; z: number }) => [v.x, v.y, v.z];
function expected() {
    const near = new THREE.Vector3(px / width * 2 - 1, -(py / height * 2 - 1), -1).unproject(camera);
    const far = new THREE.Vector3(px / width * 2 - 1, -(py / height * 2 - 1), 1).unproject(camera);
    const direction = far.clone().sub(near).normalize();
    const at = (y: number) => {
        const along = (y - near.y) / direction.y;
        return direction.y !== 0 && along >= 0 ? xyz(near.clone().addScaledVector(direction, along)) : [0, -1, 0];
    };
    const ahead = camera.position.clone().addScaledVector(camera.getWorldDirection(new THREE.Vector3()), 10);
    const turn = camera.getWorldQuaternion(new THREE.Quaternion());
    return { origin: xyz(near), direction: xyz(direction), aim: at(0), hits: direction.y < 0, above: at(100), ahead: xyz(ahead),
             eye: xyz(camera.getWorldPosition(new THREE.Vector3())), turn: [turn.x, turn.y, turn.z, turn.w],
             fov: camera.fov, aspect: camera.aspect, near: camera.near, far: camera.far,
             look: xyz(camera.getWorldDirection(new THREE.Vector3())) };
}

let frames = 0, switched = false;
setInterval(async () => {
    pointAt();
    sim.frame();
    renderer.render(scene, drawn);
    if (++frames % 10) return;
    const shooters = sim.entities(Shooter).map(s => ({
        who: s.who, aim: xyz(s.aim), hits: s.hits, above: xyz(s.above), origin: xyz(s.origin), direction: xyz(s.direction),
        ahead: xyz(s.ahead), width: s.width, height: s.height, facing: xyz(s.facing), position: xyz(s.position),
        eye: xyz(s.eye), turn: [s.turn.x, s.turn.y, s.turn.z, s.turn.w], fov: s.fov, aspect: s.aspect, near: s.near, far: s.far,
        flat: s.flat, seenEye: xyz(s.seenEye), seenTurn: [s.seenTurn.x, s.seenTurn.y, s.seenTurn.z, s.seenTurn.w], seenFov: s.seenFov,
        seenLook: xyz(s.seenLook),
    }));
    const hunters = sim.entities(Hunter).map(({ hunts, tick }) => ({ hunts, tick })), lamps = sim.entities(Lamp).map(({ height, tick }) => ({ height, tick }));
    const answer = await report({ page: own ? "own" : "three", machine: host ? "host" : "guest", state: sim.status.state, room: sim.status.room, hunters, lamps,
                                  player: sim.status.player, frames, switched, shooters, expected: expected(),
                                  owned: sim.entities(Shooter).filter(s => s.isOwner).map(s => s.who),
                                  sockets: sockets.length, earlyCloses, departure,
                                  cancelled: cancelled && sockets[1]?.readyState === WebSocket.CLOSED });
    if (answer === "leave" && !leaving) {
        leaving = true;
        Session.leave();
    }
    if (answer === "cancel" && room && !cancelled) {
        cancelled = true;
        Session.join(room);
        Session.leave(); // same task, before the relay can answer
    }
    if (answer === "sky" && !switched) {
        camera = drawn = sky;
        sim.camera(sky);
        switched = true;
    }
}, 16);
