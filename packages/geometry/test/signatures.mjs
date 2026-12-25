// What an editor shows of Geometry.Mesh's shapes in each engine names their parameters in the order the package takes
// them (geometry/geometry.purr): the lowerings pass the arguments by place, so a name out of order is a value the game
// gets in another's place. The names both have are compared, in their order; a name one side spells otherwise
// (TypeScript's cellsX and cellsZ for the package's cells) is left out.
//
//   node --test packages/geometry/test/signatures.mjs

import { test } from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

const root = join(dirname(fileURLToPath(import.meta.url)), "../../..");
const read = (path) => readFileSync(join(root, path), "utf8").replaceAll("\r\n", "\n");
const shapes = ["AddBox", "AddGrid", "AddSphere", "AddCylinder"];

// `center`, `_center`, `Center`: one name
const plain = (name) => name.replace(/^_+/, "").replace(/_/g, "").toLowerCase();

// The parameters' names of `method(...)` in `text`, each declaration of it (an overload is one more)
function declared(text, method, prefix) {
    const found = [];
    for (const m of text.matchAll(new RegExp(`${prefix}${method}\\(([^)]*)\\)`, "g"))) {
        if (m[1].includes("...")) continue; // an overloads' body, `addGrid(..._args)`
        found.push(m[1].split(",").map((p) => p.trim()).filter(Boolean)
            .map((p) => plain(p.replace(/\s*=.*$/, "").replace(/\?$/, "").split(/[\s:?]+/).filter((w) => w && !/^(int|float|bool|float2|float3|int2|List<float>|Vector[23]i?|Vector[23]|Array\[float\]|Vec[23]|f32|i32)$/.test(w)).pop() ?? "")));
    }
    return found;
}

const purr = read("packages/geometry/geometry.purr");
const engines = {
    "GDScript (godot/addons/purr/runtime/geometry.gd)": { text: read("godot/addons/purr/runtime/geometry.gd"), prefix: "func ", name: (m) => m.replace(/[A-Z]/g, (c, i) => (i ? "_" : "") + c.toLowerCase()) },
    "TypeScript (web/packages/cheetah/src/geometry.ts)": { text: read("web/packages/cheetah/src/geometry.ts"), prefix: "\\s", name: (m) => m[0].toLowerCase() + m.slice(1) },
    "Unity C# (PurrGeometry.cs)": { text: read("unity/dev.purrnet.cheetah/Runtime/Api/PurrGeometry.cs"), prefix: "bool ", name: (m) => m },
    "Godot C# (PurrGeometry.cs)": { text: read("godot/addons/purr/csharp/Api/PurrGeometry.cs"), prefix: "bool ", name: (m) => m },
};

for (const shape of shapes) {
    const [taken] = declared(purr, shape, "mut bool ");
    test(`${shape}: the package takes ${taken?.join(", ")}`, () => assert.ok(taken?.length >= 2, `geometry.purr has no ${shape}`));
    for (const [engine, { text, prefix, name }] of Object.entries(engines)) {
        test(`${shape} in ${engine} names its parameters in the package's order`, () => {
            const each = declared(text, name(shape), prefix);
            assert.ok(each.length > 0, `${engine} declares no ${name(shape)}`);
            for (const params of each) {
                const shared = params.filter((p) => taken.includes(p));
                const order = taken.filter((p) => shared.includes(p));
                assert.deepEqual(shared, order, `${name(shape)}(${params.join(", ")}) in ${engine}: the package takes ${taken.join(", ")}, ` +
                    `so the arguments are passed in that order. Name the parameters in it`);
            }
        });
    }
}
