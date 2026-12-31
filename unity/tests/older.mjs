// A test project's copy (batch.mjs's copyProject) as an editor before Unity 6 reads it. The projects are Unity 6's as
// Unity 6 saves and names things, and a copy for 2022.3 is written with the names Unity had for them then: the
// Rigidbodies' speed and drag, Collider2D's Overlap and composite, and what their scenes and settings call those.
// Cheetah's own components have both names in code and one in a file, so theirs in a scene are left as they are.

import { existsSync, readdirSync, readFileSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";

export const isOlder = version => parseInt(version, 10) < 6000;

const RENAMED = [
    [/\.linearVelocity\b/g, ".velocity"],
    [/\.linearDamping\b/g, ".drag"],
    [/\.angularDamping\b/g, ".angularDrag"],
    [/\bPhysics2D\.bounceThreshold\b/g, "Physics2D.velocityThreshold"],
    [/\.compositeOperation = Collider2D\.CompositeOperation\.Merge\b/g, ".usedByComposite = true"],
    [/\.Overlap\((\w+)\)/g, ".OverlapCollider(new ContactFilter2D().NoFilter(), $1)"], // (one that filters nothing)
    [/\.Overlap\(/g, ".OverlapCollider("],
    [/\.Cast\(ignoreSiblingColliders: false, results: (\w+), direction: ([\w.]+)\)/g, ".Cast($2, new ContactFilter2D().NoFilter(), $1, Mathf.Infinity, false)"],
];

export const olderCode = text => RENAMED.reduce((code, [from, to]) => code.replace(from, to), text);

// Unity's own objects in a scene or a prefab: 54 is a Rigidbody, 50 a Rigidbody2D, and 114 a script's, which is as it is.
// A collider that's merged in a composite says how in Unity 6, and only that it is before
export const olderAsset = text => text.split(/(?=^--- !u!)/m).map(object => {
    const kind = /^--- !u!(50|54) /.exec(object)?.[1];
    if (kind) return object.replace("m_AngularDamping: ", "m_AngularDrag: ").replace("m_LinearDamping: ", kind === "50" ? "m_LinearDrag: " : "m_Drag: ");
    return object.startsWith("--- !u!114 ") ? object : object.replace(/^  m_CompositeOperation: (\d+)$/m, (_, how) => `  m_UsedByComposite: ${+how ? 1 : 0}`);
}).join("");

// Unity 6 saves the Fixed Timestep as a count of ticks and their rate, where 2022.3 reads seconds and takes 0.02 for that
export const olderTime = text => text.replace(/Fixed Timestep:\s+m_Count: (\d+)\s+m_Rate:\s+m_Denominator: (\d+)\s+m_Numerator: (\d+)/,
    (_, count, under, over) => `Fixed Timestep: ${count * under / over}`);

export function writeOlder(copy) {
    const change = (file, as) => {
        const text = readFileSync(file, "utf8"), older = as(text);
        if (older !== text) writeFileSync(file, older);
    };
    const time = join(copy, "ProjectSettings", "TimeManager.asset");
    if (existsSync(time)) change(time, olderTime);
    for (const name of readdirSync(join(copy, "Assets"), { recursive: true })) {
        const file = join(copy, "Assets", name);
        if (name.endsWith(".cs")) change(file, olderCode);
        else if (/\.(unity|prefab)$/.test(name)) change(file, olderAsset);
        // A script's [On<T>] compiles from a project's first compile only where this is there already (docs/pages/getting-started.md)
        else if (name.endsWith(".asmdef") && readFileSync(file, "utf8").includes("PurrNet.Cheetah.Api") && !existsSync(join(dirname(file), "csc.rsp")))
            writeFileSync(join(dirname(file), "csc.rsp"), "-langversion:preview\n");
    }
}
