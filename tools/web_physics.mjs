#!/usr/bin/env node
// The web's physics written from the packages: what a component, an event, a joint and the world
// of packages/box3d/box3d.purr and packages/box2d/box2d.purr hold, by type and default, as the TypeScript front end's
// tables (web/packages/vite/src/lower/physics_tables.ts) and as the classes and options a developer has
// (web/packages/cheetah/src/physics3d.ts, physics2d.ts), whose comments and methods are written there and kept.
//
//   node tools/web_physics.mjs            writes them
//   node tools/web_physics.mjs --check    says which of them isn't the packages'
//   node tools/web_physics.mjs --lacks    what the packages have and the web doesn't
//
// A name a developer types is the owner's: what a package gains is an error here until SHOWN says what the
// web calls it or LACKS that it's without.

import { readFileSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";

const root = resolve(dirname(fileURLToPath(import.meta.url)), "..");
const TABLES = "web/packages/vite/src/lower/physics_tables.ts";
const PACKAGES = { 3: "packages/box3d/box3d.purr", 2: "packages/box2d/box2d.purr" };
const TYPES = { 3: "web/packages/cheetah/src/physics3d.ts", 2: "web/packages/cheetah/src/physics2d.ts" };

// Purr's word for a field, and the web's
const NAMED = { sensor: "trigger", category: "layer" };

// What the web has of each package. A component: `of`, its Purr one, and `with`, the ones its other fields are, `lacks`
// what it's without; `apart`, why its members aren't the component's but for those it `holds`. `set`: written by code alone,
// with no option; `read`: only read
const SHOWN = {
    3: {
        components: {
            Body: {
                of: "Body", with: { filter: "CollisionFilter", settings: "BodySettings" },
                set: ["impulse", "angularImpulse", "force", "torque"],
                lacks: ["automaticCenterOfMass", "centerOfMass", "safetyFactor", "fastRotation", "contactRecycling", "unheard"],
            },
            BoxCollider: { of: "Box" },
            SphereCollider: { of: "Sphere" },
            CapsuleCollider: { of: "Capsule" },
            HullCollider: { of: "HullCollider", lacks: ["baked", "moveScale", "moveRotation", "moveOffset"] },
            MeshCollider: { of: "MeshCollider", lacks: ["baked", "moveScale"] },
            WheelCollider: { of: "Wheel", apart: "its members are wheels.ts's: several aren't a field of the package's Wheel as it is" },
            Car: { of: "Car", purr: "Box3D.Car", read: ["speed"], own: ["steered", "meter", "rightHanded"] },
            CharacterController: {
                of: "CharacterController", with: { capsule: "Capsule" }, only: { capsule: ["radius", "height", "offset"] },
                read: ["velocity", "collisionFlags"], own: ["scale", "fallSpeed", "walkSpeed", "apart", "kept"],
            },
        },
        joints: {
            distanceJoint: "DistanceJoint", hingeJoint: "RevoluteJoint", sliderJoint: "PrismaticJoint", ballJoint: "SphericalJoint",
            fixedJoint: "WeldJoint", wheelJoint: "WheelJoint", ignoreCollision: "FilterJoint",
        },
        breaks: { of: "Measured", fields: ["breakForce", "breakTorque"] },
        events: ["Touched", "Parted", "Hit", "JointBroke"],
        world: { lacks: ["contactStiffness", "contactDamping", "contactSpeed", "dampOnce", "dampFirst", "touchesPerBody", "frictionMix", "bounceMix"] },
        lacks: ["Belt", "HeightFieldCollider", "Mixing", "MotorJoint", "ParallelJoint", "JointDrive", "Target", "Off", "PartOff"],
        own: ["Part", "MadeAt", "FollowsScale", "SizedAbove", "FiltersAsBody", "ColliderOnly", "WheelOff", "ShapesKept"],
    },
    2: {
        components: {
            Body: { of: "Body", with: { filter: "CollisionFilter" }, set: ["impulse", "turn"], own: ["off", "layered"] },
            BoxCollider: { of: "Box" },
            CircleCollider: { of: "Circle" },
            CapsuleCollider: { of: "Capsule" },
            PolygonCollider: { of: "Polygon" },
            SegmentCollider: { of: "Segment" },
            ChainCollider: { of: "Chain" },
            TilemapCollider: {
                of: "Box", purr: "PurrTiles", collider: true, holds: ["off"],
                apart: "its tiles are merged boxes, the first of them on the entity. One the code names is a part of it, whose component is the game's own (TILES)",
            },
        },
        joints: {
            distanceJoint: "DistanceJoint", hingeJoint: "RevoluteJoint", sliderJoint: "PrismaticJoint", fixedJoint: "WeldJoint",
            wheelJoint: "WheelJoint", motorJoint: "MotorJoint", ignoreCollision: "FilterJoint",
        },
        events: ["Touched", "Parted", "Hit"],
        world: { lacks: ["contactStiffness", "contactDamping", "contactSpeed", "dampFirst", "keepsSpeed", "touchesPerBody", "frictionMix", "bounceMix"] },
        lacks: ["Belt", "Breakable", "CharacterController", "Mixing", "MoverJoint", "PogoJoint", "OneWay", "Weight", "Target", "Off", "PartOff"],
        own: ["Part", "MadeAt", "FollowsScale", "BoxMade", "CircleMade", "ColliderOnly", "OwnBody", "FiltersAsBody", "PieceOf", "ShapesKept", "Pieces"],
    },
};

/** Every component, event and singleton of a package: `{ kind, fields: [{ name, type, value, own }] }` by name. */
export function declared(text) {
    const out = {};
    for (const [, kind, name, body] of text.replace(/\r\n/g, "\n").matchAll(/^(?:\[[^\n]*\] )?(component|event|singleton) (\w+)\s*\n?\{(.*?)\}$/gms)) {
        const fields = [];
        for (const line of body.split("\n")) {
            const [, marks, type, field, value, said] = /^ {4}((?:\[\w+\]\s*)*)([\w<>]+) (\w+)(?: = (.*?))?;\s*(?:\/\/(.*))?$/.exec(line) ?? [];
            if (!field) continue;
            const own = /\[(Native|Together)\]/.test(marks) || /^\s*The package's own/.test(said ?? "") || name === "Body" && /^step[A-Z]/.test(field);
            fields.push({ name: field, type, value: value ?? null, own });
        }
        out[name] = { kind, fields };
    }
    return out;
}

const PTYPE = {
    float: "FLOAT", int: "INT", long: "INT", bool: "BOOL", float2: "VEC2", float3: "VEC3", quaternion: "QUAT", BodyType: "BODY_TYPE", CarDrive: "CAR_DRIVE",
    Entity: "ANY_ENTITY", "List<float2>": "VEC2_LIST", "List<float3>": "VEC3_LIST", "List<int>": "INT_LIST",
};
const TYPE = {
    float: "f32", int: "i32", long: "i32", bool: "boolean", float2: "Vec2", float3: "Vec3", quaternion: "Quat", BodyType: "BodyType", CarDrive: "CarDrive",
    Entity: "Simulated | null", "List<float2>": "Vec2[]", "List<float3>": "Vec3[]", "List<int>": "i32[]",
};

// What an enum is where the package gives it no default
const FIRST = { BodyType: "BodyType.Static", CarDrive: "CarDrive.Rear" };

function value(f) {
    if (f.not) return "true";
    const v = f.value;
    const vector = /^float([23])\((.*)\)$/.exec(v ?? "");
    if (/^float[23]$/.test(f.type)) {
        const n = f.type[5];
        if (!vector || /^0(, 0)*$/.test(vector[2])) return `Vec${n}.zero`;
        return /^1(, 1)*$/.test(vector[2]) ? `Vec${n}.one` : `new Vec${n}(${vector[2]})`;
    }
    if (f.type === "quaternion") return "Quat.identity";
    if (f.type === "bool") return v ?? "false";
    if (f.type === "BodyType" || f.type === "CarDrive") return `"${(v ?? FIRST[f.type]).split(".")[1].toLowerCase()}"`;
    return v ?? "0";
}

/** What the web has of each package, its fields as the packages declare them; `wrong`: what SHOWN and LACKS don't say. */
export function shown(texts, wrong = []) {
    const out = {};
    for (const dim of [3, 2]) {
        const all = declared(texts[dim]), space = `Box${dim}D`, said = SHOWN[dim];
        const used = new Set([...said.lacks, ...said.own]);
        const of = (name, spec, target = "self") => {
            const found = all[name];
            if (!found) {
                wrong.push(`${PACKAGES[dim]} has no ${name}`);
                return [];
            }
            used.add(name);
            const only = spec.only?.[target];
            return found.fields.filter(f => {
                if (f.own || only && !only.includes(f.name) || spec.own?.includes(f.name) || spec.lacks?.includes(f.name)) return false;
                if (PTYPE[f.type]) return true;
                wrong.push(`${space}.${name}.${f.name} is a ${f.type}, which the web has no type for`);
                return false;
            }).map(f => {
                const off = f.name === "off" && f.type === "bool";
                return { ...f, purr: f.name, name: off ? "enabled" : NAMED[f.name] ?? f.name, not: off, target };
            });
        };
        const components = {};
        for (const [name, spec] of Object.entries(said.components)) {
            used.add(spec.of);
            const more = Object.entries(spec.with ?? {});
            const others = more.flatMap(([target, from]) => of(from, spec, target));
            const fields = spec.apart ? spec.holds ? of(spec.of, spec).filter(f => spec.holds.includes(f.purr)) : [] : spec.with?.capsule ? [...others, ...of(spec.of, spec)] : [...of(spec.of, spec), ...others];
            const known = [spec.of, ...more.map(([, from]) => from)].flatMap(n => all[n]?.fields.map(f => f.name) ?? []);
            for (const n of [...spec.lacks ?? [], ...spec.set ?? [], ...spec.read ?? [], ...spec.own ?? []]) {
                if (!known.includes(n)) wrong.push(`SHOWN has ${name} without ${n}, which ${space}'s hasn't either`);
            }
            for (const f of fields) {
                f.set = spec.set?.includes(f.purr) ?? false;
                f.read = spec.read?.includes(f.purr) ?? false;
                if (fields.some(g => g !== f && g.name === f.name)) wrong.push(`two fields of ${name} are ${f.name}`);
            }
            components[name] = { ...spec, purr: spec.purr ?? spec.of, schema: `${space}.${spec.of}`, fields,
                collider: spec.collider ?? all[spec.of]?.fields.some(f => f.name === "friction") };
        }
        if (said.breaks) used.add(said.breaks.of);
        out[dim] = {
            components,
            common: of("Joint", { own: ["force", "torque"] }),
            breaks: said.breaks ? of(said.breaks.of, { only: { self: said.breaks.fields } }) : [],
            joints: Object.fromEntries(Object.entries(said.joints).map(([name, from]) =>
                [name, { purr: from, fields: from === "FilterJoint" ? (used.add(from), []) : of(from, {}) }])),
            events: Object.fromEntries(said.events.map(name => [name, of(name, {})])),
            world: of("Physics", said.world),
        };
        for (const name of Object.keys(all)) {
            if (!used.has(name)) wrong.push(`${space}.${name} is new: say in SHOWN what the web calls it, or in LACKS that it's without`);
        }
        for (const name of [...said.lacks, ...said.own]) if (!all[name]) wrong.push(`${PACKAGES[dim]} has no ${name}, which SHOWN names`);
    }
    return out;
}

/** The front end's tables. */
export function tables(web) {
    const lines = [
        "// Written by tools/web_physics.mjs from packages/box3d/box3d.purr and packages/box2d/box2d.purr: change it there.",
        "",
        'import { BODY_TYPE, BOOL, CAR_DRIVE, FLOAT, INT, QUAT, VEC2, VEC3, type PType } from "./model.js";',
        'import type { JointSpec, PhysicsCompSpec, PhysicsDim, PhysicsEventField, PhysicsFieldSpec } from "./physics.js";',
        "",
        'const VEC3_LIST: PType = { k: "list", of: VEC3 };',
        'const VEC2_LIST: PType = { k: "list", of: VEC2 };',
        'const INT_LIST: PType = { k: "list", of: INT };',
        'const ANY_ENTITY: PType = { k: "entity", of: null };',
        "",
    ];
    const types = fields => `{ ${fields.map(f => `${f.name}: ${PTYPE[f.type]}`).join(", ")} }`.replace("{  }", "{}");
    const spec = f => `{ purr: "${f.purr}", type: ${PTYPE[f.type]}, target: "${f.target}"${f.type === "long" ? ", asLong: true" : ""}${f.not ? ", not: true" : ""}${f.read ? ", read: true" : ""} }`;
    for (const dim of [3, 2]) {
        lines.push(`export const PHYSICS${dim}D_COMPONENTS: Readonly<Record<string, PhysicsCompSpec>> = {`);
        for (const [name, c] of Object.entries(web[dim].components)) {
            if (c.apart) lines.push(`    // ${c.apart[0].toUpperCase()}${c.apart.slice(1)}`);
            lines.push(`    ${name}: {`, `        dim: ${dim}, tsName: "${name}", purr: "${c.purr}", schemaName: "${c.schema}", isCollider: ${c.collider && !(c.apart && !SHOWN[dim].components[name].collider)},`);
            if (!c.fields.length) lines.push("        fields: {},");
            else lines.push("        fields: {", ...c.fields.map(f => `            ${f.name}: ${spec(f)},`), "        } satisfies Record<string, PhysicsFieldSpec>,");
            lines.push("    },");
        }
        lines.push("};", "");
        lines.push(`export const PHYSICS${dim}D_EVENTS: Readonly<Record<string, Readonly<Record<string, PhysicsEventField>>>> = {`);
        for (const [name, fields] of Object.entries(web[dim].events)) {
            lines.push(`    ${name}: { ${fields.map(f => `${f.name}: { purr: "${f.purr}", type: ${PTYPE[f.type]} }`).join(", ")} },`);
        }
        lines.push("};", "");
        lines.push(`export const PHYSICS${dim}D_JOINTS: Readonly<Record<string, JointSpec>> = {`);
        for (const [name, joint] of Object.entries(web[dim].joints)) lines.push(`    ${name}: { purr: "${joint.purr}", fields: ${types(joint.fields)} },`);
        lines.push("};", "");
    }
    lines.push("/** What every joint takes. */", "export const JOINT_COMMON: Readonly<Record<PhysicsDim, Readonly<Record<string, PType>>>> = {",
        ...[3, 2].map(dim => `    ${dim}: ${types(web[dim].common)},`), "};", "");
    lines.push("/** The world's settings. */", "export const PHYSICS_WORLD_SETTINGS: Readonly<Record<PhysicsDim, Readonly<Record<string, PType>>>> = {",
        ...[3, 2].map(dim => `    ${dim}: ${types(web[dim].world)},`), "};", "");
    return lines.join("\n");
}

// The members between a block's braces, with the comment over each: `at` is after its opening line
function members(lines, at, pattern) {
    const docs = {};
    let end = at, doc = [];
    for (; end < lines.length; end++) {
        const line = lines[end];
        if (/^ {4}\}|^ {8}constructor|^$/.test(line)) break;
        if (/^ {8}(\/\*\*| \*)/.test(line)) doc.push(line);
        else {
            const name = pattern.exec(line)?.[1];
            if (name) docs[name] = doc;
            doc = [];
        }
    }
    return { docs, end };
}

/** A file of the classes and options a developer has, with what the packages say of each in place of what it said. */
export function types(text, dim, web, wrong = []) {
    const crlf = text.includes("\r\n");
    const lines = text.replace(/\r\n/g, "\n").split("\n");
    const put = (opening, pattern, write) => {
        const at = lines.findIndex(l => l.startsWith(opening));
        if (at < 0) return void wrong.push(`${TYPES[dim]} has no \`${opening.trim()}\``);
        const { docs, end } = members(lines, at + 1, pattern);
        lines.splice(at + 1, end - at - 1, ...write(docs));
    };
    const option = /^ {8}(?:declare )?(?:readonly )?(\w+)\??:/;
    const options = (name, fields) => put(`    export interface ${name}Options`, option, docs => fields.flatMap(f =>
        [...docs[f.name] ?? [], `        readonly ${f.name}?: ${/^List/.test(f.type) ? "readonly " : ""}${TYPE[f.type]};`]));
    for (const [name, c] of Object.entries(web[dim].components)) {
        if (c.apart) continue;
        const given = c.fields.filter(f => !f.set && !f.read);
        options(name, given);
        put(`    export class ${name} `, option, docs => [
            `        readonly [PHYSICS_COMPONENT] = "${c.schema}";`,
            `        declare readonly __override?: ${name}Options;`,
            ...c.fields.flatMap(f => [...docs[f.name] ?? [], `        ${f.read ? "readonly " : ""}${f.name}: ${TYPE[f.type]};`]),
        ]);
        const at = lines.findIndex(l => l === `        constructor(options: ${name}Options = {}) {`);
        if (at < 0) wrong.push(`${TYPES[dim]}'s ${name} has no constructor of its options`);
        else {
            const end = lines.indexOf("        }", at);
            lines.splice(at + 1, end - at - 1, ...c.fields.map(f => `            this.${f.name} = ${
                f.set || f.read ? value(f) : /^List/.test(f.type) ? `[...(options.${f.name} ?? [])]` : `options.${f.name} ?? ${value(f)}`};`));
        }
    }
    options("Joint", [...web[dim].common, ...web[dim].breaks]);
    for (const [name, joint] of Object.entries(web[dim].joints)) {
        if (joint.fields.length) options(name[0].toUpperCase() + name.slice(1), joint.fields);
    }
    for (const [name, fields] of Object.entries(web[dim].events)) {
        put(`    export class ${name} {`, option, docs => fields.flatMap(f => [...docs[f.name] ?? [], `        declare readonly ${f.name}: ${TYPE[f.type]};`]));
    }
    for (const f of web[dim].world) {
        const at = lines.findIndex(l => l.startsWith(`    export let ${f.name}`));
        if (at < 0) wrong.push(`${TYPES[dim]} has no \`export let ${f.name}\``);
        else lines[at] = `    export let ${f.name}${f.type === "bool" ? "" : `: ${TYPE[f.type]}`} = ${value(f)};`;
    }
    return lines.join(crlf ? "\r\n" : "\n");
}

function main(args) {
    const read = file => readFileSync(join(root, file), "utf8");
    if (args.includes("--lacks")) {
        for (const dim of [3, 2]) {
            console.log(`Physics${dim}D`);
            for (const [name, c] of Object.entries(SHOWN[dim].components)) if (c.lacks) console.log(`    ${name}: ${c.lacks.join(", ")}`);
            console.log(`    world: ${SHOWN[dim].world.lacks.join(", ")}`, `\n    whole: ${SHOWN[dim].lacks.join(", ")}`);
        }
        return 0;
    }
    const wrong = [];
    const web = shown({ 3: read(PACKAGES[3]), 2: read(PACKAGES[2]) }, wrong);
    const files = { [TABLES]: tables(web), [TYPES[3]]: types(read(TYPES[3]), 3, web, wrong), [TYPES[2]]: types(read(TYPES[2]), 2, web, wrong) };
    if (wrong.length) {
        console.error(wrong.map(w => `web_physics: ${w}`).join("\n"));
        return 1;
    }
    let stale = 0;
    for (const [file, text] of Object.entries(files)) {
        let was = null;
        try { was = read(file); } catch { /* Not there yet */ }
        if (was !== null && was.replace(/\r\n/g, "\n") === text.replace(/\r\n/g, "\n")) continue;
        if (args.includes("--check")) {
            console.error(`web_physics: ${file} isn't what the packages say. Run \`node tools/web_physics.mjs\` and commit what it writes.`);
            stale = 1;
        } else {
            writeFileSync(join(root, file), text);
            console.log(`wrote ${file}`);
        }
    }
    return stale;
}

if (process.argv[1] && import.meta.url === pathToFileURL(resolve(process.argv[1])).href) process.exitCode = main(process.argv.slice(2));
