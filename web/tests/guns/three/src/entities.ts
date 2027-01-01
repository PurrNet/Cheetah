import { defineEntity, Physics3D } from "@purrnet/cheetah";
import { Bullet, Smoke, Target } from "./gun.js";

export const Shot = defineEntity({
    bullet: Bullet,
    smoke: Smoke,
    body: new Physics3D.Body({ type: "dynamic", gravityScale: 0 }),
    ball: new Physics3D.SphereCollider({ radius: 0.2 }),
});

export const Board = defineEntity({
    target: Target,
    body: new Physics3D.Body({ type: "static" }),
    box: new Physics3D.BoxCollider(),
});
