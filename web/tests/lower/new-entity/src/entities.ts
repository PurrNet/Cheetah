// The definitions, in a file that the guns don't import
import { defineEntity, Physics3D, Vec3 } from "@purrnet/cheetah";
import { Bullet, Flare, Glow, Marker, Mine, Shell, Smoke } from "./bullets.js";

export const BulletEntity = defineEntity({
    bullet: Bullet,
    body: new Physics3D.Body({ type: "dynamic", gravityScale: 0, velocity: new Vec3(0, 1, 0), layer: 2 }),
    ball: new Physics3D.SphereCollider({ radius: 0.2 }),
});

// Two classes with a constructor: Glow's runs first, though it's second here
export const ShellEntity = defineEntity({
    shell: Shell,
    glow: Glow,
    body: new Physics3D.Body({ type: "dynamic", position: new Vec3(0, 9, 0) }),
    near: new Physics3D.SphereCollider({ radius: 0.2 }),
    far: new Physics3D.SphereCollider({ radius: 2, trigger: true }),
});

// No constructor of its own, and one beside it has
const MineEntity = defineEntity({ mine: Mine, glow: Glow, body: new Physics3D.Body({ type: "static" }), box: new Physics3D.BoxCollider() });

export const SmokeEntity = defineEntity({ body: new Physics3D.Body({ type: "kinematic" }), smoke: Smoke });

// No body at all, and no constructor
export const MarkerEntity = defineEntity({ marker: Marker });
// A class under one that is in an entity isn't that entity: new Flare() is a Flare alone
export type Under = Flare;
