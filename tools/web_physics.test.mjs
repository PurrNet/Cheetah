// The web's physics written from the packages (web_physics.mjs): it's what's checked in, a field a package gains is an
// error until the web has a name for it or is said to be without it, and what a package changes is changed in the web's
// files with their comments kept.
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { readFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { test } from "node:test";
import { fileURLToPath } from "node:url";

import { declared, shown, tables, types } from "./web_physics.mjs";

const root = resolve(dirname(fileURLToPath(import.meta.url)), "..");
const read = file => readFileSync(join(root, file), "utf8").replace(/\r\n/g, "\n");
const texts = { 3: read("packages/box3d/box3d.purr"), 2: read("packages/box2d/box2d.purr") };
const changed = (dim, from, to) => {
    assert.equal(texts[dim].split(from).length, 2, `${from} is once in the package`);
    return { ...texts, [dim]: texts[dim].replace(from, to) };
};

test("the web's files are what the packages say", () => {
    const run = spawnSync(process.execPath, [join(root, "tools/web_physics.mjs"), "--check"], { encoding: "utf8" });
    assert.equal(run.stderr, "");
    assert.equal(run.status, 0);
});

test("a field's type, its default and whose it is are read from the package", () => {
    const { Body, Capsule } = declared(texts[3]);
    assert.deepEqual(Capsule.fields.find(f => f.name === "height"), { name: "height", type: "float", value: "2", own: false });
    for (const own of ["id", "stepPosition", "weighed"]) assert.ok(Body.fields.find(f => f.name === own).own, own);
    assert.ok(!declared(texts[3]).CharacterController.fields.find(f => f.name === "stepOffset").own);
});

test("a field a package gains is an error until it's said what the web calls it", () => {
    const wrong = [], more = changed(3, "component Sphere\n{\n", "component Sphere\n{\n    Resident held;\n");
    shown(more, wrong);
    assert.deepEqual(wrong, ["Box3D.Sphere.held is a Resident, which the web has no type for"]);
});

test("a component a package gains is an error until it's said", () => {
    const wrong = [];
    shown({ ...texts, 2: `${texts[2]}\ncomponent Spring\n{\n    float pull = 1;\n}\n` }, wrong);
    assert.deepEqual(wrong, ["Box2D.Spring is new: say in SHOWN what the web calls it, or in LACKS that it's without"]);
});

test("a default the package changes is changed in both of the web's files, whose comments stay", () => {
    const wrong = [], web = shown(changed(3, "float stepOffset = 0.3;", "float stepOffset = 0.4;"), wrong);
    const now = types(read("web/packages/cheetah/src/physics3d.ts"), 3, web, wrong);
    assert.deepEqual(wrong, []);
    assert.match(now, /this\.stepOffset = options\.stepOffset \?\? 0\.4;/);
    assert.match(now, /Maximum step height climbed automatically/);
    assert.match(now, /get isGrounded\(\): boolean/);
    assert.match(tables(web), /stepOffset: \{ purr: "stepOffset", type: FLOAT, target: "self" \}/);
});
