// The harness itself, with no project fetched: node --test tests/real_projects/real_projects.test.mjs

import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import test from "node:test";
import { compare, packed, unpacked } from "./baseline.mjs";
import { groupOf, nameOf, shapeOf } from "./groups.mjs";

const refusal = (hash, more = {}) => ({ key: `PCS0300|${more.file ?? "A.cs"}|${hash}`, code: "PCS0300", file: "A.cs", line: 3, message: "`uint` isn't supported.", text: "uint a;", group: "refused", ...more });
const result = (wholeProblems, alone) => ({
    id: "unity/one", gameplay: Object.keys(alone), broken: [], scripts: 2,
    whole: { ok: !wholeProblems.length, problems: wholeProblems, plain: [] },
    alone: Object.fromEntries(Object.entries(alone).map(([path, problems]) => [path, { ok: !problems.length, problems }])),
});
const baselineOf = (one) => compare({}, [one]).now;

test("every project is fetched at one commit and has its licence said", () => {
    const list = JSON.parse(readFileSync(new URL("projects.json", import.meta.url), "utf8")), ids = new Set(list.map((project) => project.id));
    assert.equal(ids.size, list.length);
    for (const project of list) {
        assert.match(project.commit, /^[0-9a-f]{40}$/, project.id);
        assert.ok(project.licence && project.kind && project.from, project.id);
        assert.ok(project.id.startsWith(`${project.frontend}/`), project.id);
    }
});

test("the same run again is no worse", () => {
    const one = result([refusal("a")], { "A.cs": [refusal("a")], "B.cs": [] });
    const found = compare(baselineOf(one), [one]);
    assert.deepEqual([found.worse, found.better, found.shown], [[], [], []]);
});

test("a script that built alone and is refused is worse", () => {
    const before = baselineOf(result([refusal("a")], { "A.cs": [refusal("a")], "B.cs": [] }));
    const found = compare(before, [result([refusal("a")], { "A.cs": [refusal("a")], "B.cs": [refusal("b", { file: "B.cs" })] })]);
    assert.equal(found.worse.length, 1);
    assert.match(found.worse[0], /B\.cs built, and is refused/);
});

test("a whole project that built and is refused is worse, and so is a script the port no longer takes", () => {
    const before = baselineOf(result([], { "A.cs": [], "B.cs": [] }));
    assert.match(compare(before, [result([refusal("a")], { "A.cs": [], "B.cs": [] })]).worse[0], /the whole project built/);
    assert.match(compare(before, [result([], { "A.cs": [] })]).worse[0], /B\.cs is no longer made simulated/);
});

test("a line refused that wasn't is worse, but where others went it may only show now", () => {
    const before = baselineOf(result([refusal("a")], { "A.cs": [refusal("a")] }));
    assert.equal(compare(before, [result([refusal("a"), refusal("b")], { "A.cs": [refusal("a")] })]).worse.length, 1);
    const behind = compare(before, [result([refusal("b")], { "A.cs": [refusal("b")] })]);
    assert.deepEqual([behind.worse.length, behind.shown.length, behind.better.length], [0, 1, 2]); // Better twice: the whole, and the script
});

test("what went of one script hides nothing new of another", () => {
    const more = { file: "B.cs" }, before = baselineOf(result([refusal("w")], { "A.cs": [refusal("a")], "B.cs": [refusal("b", more)] }));
    assert.equal(compare(before, [result([refusal("w")], { "A.cs": [], "B.cs": [refusal("b", more), refusal("c", more)] })]).worse.length, 1);
});

test("the baseline keeps each refusal once and gives back every build", () => {
    const other = refusal("c", { file: "a b/C.cs" }), now = baselineOf(result([refusal("a"), refusal("b"), other], { "A.cs": [refusal("a"), other], "B.cs": [] }))["unity/one"], small = packed(now);
    assert.deepEqual([small.refused.length, small.whole, small.alone["B.cs"]], [3, "0-2", "builds"]);
    assert.deepEqual(unpacked(JSON.parse(JSON.stringify(small))), now);
});

test("each refusal falls under one group", () => {
    const of = (code, message, text, more = {}) => groupOf({ code, message, text, stage: "lowering", ...more }, more.frontend ?? "unity").group;
    assert.equal(of("", "expected ';'", "", { stage: "purr" }), "bug");
    assert.equal(of("CS0104", "'Math' is an ambiguous reference", "Math.Abs(a)", { stage: "csharp" }), "bug");
    assert.equal(of("PGD0005", "`gun` needs a supported simulation type. Try `var gun: int = 0`.", "var gun: Gun"), "language");
    assert.equal(of("PCS9999", "A code no rule has.", "area.size.x"), "not sorted");
    assert.equal(of("PCS0200", "`Bounds.size` has no simulated version.", "area.size.x"), "engine");
    assert.equal(of("PCS0548", "`Hit` changes simulation state (`lives = 2`, Foe.cs line 9) and also uses Unity's objects (`body.mass`).", "body.mass = 2;"), "design");
    assert.equal(of("PCS0510", "`Foe` isn't a SimulatedIdentity, so simulated code can't use it.", "foe.lives--;"), "knock-on");
    assert.equal(of("PCS0510", "`Foe` isn't a SimulatedIdentity, so simulated code can't use it.", "foe.lives--;", { file: "Assets/MainMenu.cs" }), "outside");
    assert.equal(of("PCS0548", "Simulated code can't use Unity's objects (`hit.Play()`).", "hitSound.Play();"), "outside");
    assert.equal(of("PCS0300", "`uint` isn't supported in simulated code. Use `int`.", "uint mask = 1;"), "language");
    assert.equal(of("PCS0548", "Simulated code can't use Unity's objects (`body.mass`).", 'body.mass = 2; Log("sound");'), "design"); // A text's words are of no API
});

test("one refusal of two projects has one shape, and the engine's name it is about", () => {
    const one = { code: "PUE0002", message: "simulated code can't call GetWorld", text: "GetWorld()->SpawnActor();" }, other = { ...one, message: "simulated code can't call HasAuthority", text: "if (HasAuthority())" };
    assert.equal(shapeOf(one), shapeOf(other));
    assert.equal(nameOf(one), "PUE0002 GetWorld");
});
