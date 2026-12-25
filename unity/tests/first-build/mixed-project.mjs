// Repeatable, scalable, bounded end-to-end cold and edit/rebuild benchmark for `purr unity`
// modeling a large existing Unity project (ordinary + simulated scripts with C# exports,
// distinct prefabs with variants & nesting, colliders, ScriptableObject data, and numerous scenes).
// No Unity launch.
//
// Usage:
//   node unity/tests/first-build/mixed-project.mjs --purr <installed-purr> --work <scratch>
//     [--scale small|medium|large|xl] [--scenes N] [--prefabs N] [--objects-per-scene N]
//     [--instances-per-scene N] [--ordinary-scripts N] [--simulated-scripts N]
//     [--unrelated-assets N] [--data-rows N] [--jobs N] [--timeout SEC]
//     [--profile] [--keep] [--warnings N] [--only cold,noop,edit-code,...]
import { start } from "../../../tools/test_program.mjs";
import { createHash } from "node:crypto";
import { existsSync, mkdirSync, mkdtempSync, readdirSync, readFileSync, rmSync, statSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { performance } from "node:perf_hooks";

const PURR_RIGIDBODY_GUID = "f8e2000234d74842ac12187a75f5c70d";

const SCALES = {
    small: {
        scenes: 6, prefabs: 80, objectsPerScene: 120, instancesPerScene: 30,
        ordinaryScripts: 200, simulatedScripts: 8, unrelatedAssets: 800, dataRows: 20,
    },
    medium: {
        scenes: 16, prefabs: 250, objectsPerScene: 200, instancesPerScene: 60,
        ordinaryScripts: 600, simulatedScripts: 12, unrelatedAssets: 3000, dataRows: 60,
    },
    large: {
        scenes: 30, prefabs: 600, objectsPerScene: 300, instancesPerScene: 100,
        ordinaryScripts: 1200, simulatedScripts: 16, unrelatedAssets: 8000, dataRows: 120,
    },
    xl: {
        scenes: 50, prefabs: 1200, objectsPerScene: 400, instancesPerScene: 150,
        ordinaryScripts: 2000, simulatedScripts: 24, unrelatedAssets: 15000, dataRows: 200,
    },
};

function parseArgs(argv) {
    const opts = {
        purr: "", work: "", scale: "medium",
        jobs: 0, timeout: 180, warnings: 0, profile: false, keep: false, only: null,
    };
    const overrides = {};
    for (let i = 2; i < argv.length; i++) {
        const a = argv[i];
        const next = () => {
            if (i + 1 >= argv.length) throw Error(`Missing value after ${a}`);
            return argv[++i];
        };
        if (a === "--purr") opts.purr = next();
        else if (a === "--work") opts.work = next();
        else if (a === "--scale") opts.scale = next();
        else if (a === "--scenes") overrides.scenes = +next();
        else if (a === "--prefabs") overrides.prefabs = +next();
        else if (a === "--objects-per-scene") overrides.objectsPerScene = +next();
        else if (a === "--instances-per-scene") overrides.instancesPerScene = +next();
        else if (a === "--ordinary-scripts") overrides.ordinaryScripts = +next();
        else if (a === "--simulated-scripts") overrides.simulatedScripts = +next();
        else if (a === "--unrelated-assets") overrides.unrelatedAssets = +next();
        else if (a === "--data-rows") overrides.dataRows = +next();
        else if (a === "--warnings") opts.warnings = +next();
        else if (a === "--jobs") opts.jobs = +next();
        else if (a === "--timeout") opts.timeout = +next();
        else if (a === "--only") opts.only = new Set(next().split(",").filter(Boolean));
        else if (a === "--profile") opts.profile = true;
        else if (a === "--keep") opts.keep = true;
        else throw Error(`Unknown option: ${a}`);
    }
    if (!opts.purr || !opts.work) {
        throw Error("Usage: node unity/tests/first-build/mixed-project.mjs --purr <purr> --work <scratch> [--scale small|medium|large|xl] [--profile] [--keep]");
    }
    if (!Object.hasOwn(SCALES, opts.scale)) throw Error(`Unknown scale '${opts.scale}'. Expected small, medium, large or xl.`);
    const cfg = { ...SCALES[opts.scale], ...overrides };
    for (const [k, v] of Object.entries(cfg)) {
        if (!Number.isSafeInteger(v) || v < 0) throw Error(`Invalid integer for ${k}: ${v}`);
    }
    if (cfg.scenes < 1 || cfg.simulatedScripts < 2 || cfg.prefabs < cfg.simulatedScripts + 4) {
        throw Error("Expected at least 1 scene, 2 simulated scripts, and 4 more prefabs than simulated scripts.");
    }
    if (!Number.isSafeInteger(opts.warnings) || opts.warnings < 0) throw Error("Invalid warning count.");
    if (cfg.unrelatedAssets < 1 || !Number.isSafeInteger(opts.timeout) || opts.timeout < 1 ||
        !Number.isSafeInteger(opts.jobs) || opts.jobs < 0) throw Error("Invalid asset count, timeout or job count.");
    if (opts.only) {
        const cases = ["cold", "second", "noop", "edit-code", "edit-prefab", "edit-scene", "edit-schema"];
        if (!opts.only.size || [...opts.only].some(name => !cases.includes(name))) throw Error("Unknown benchmark case.");
        opts.only.add("cold");
        if (opts.only.size > 1) opts.only.add("second"); // Settle components.json before measuring edits.
    }
    return { opts, cfg };
}

function makeGuid(kind, index) {
    return `${kind.toString(16).padStart(8, "0")}000040008000${index.toString(16).padStart(12, "0")}`;
}

function writeMeta(assetPath, guid, kind = "default") {
    if (kind === "large-model") {
        let s = `fileFormatVersion: 2\nguid: ${guid}\nModelImporter:\n  internalIDToNameTable:\n`;
        for (let i = 0; i < 400; i++) {
            s += `  - first:\n      43: ${4300000 + i}\n    second: MeshPart_LOD0_${i}\n`;
        }
        writeFileSync(assetPath + ".meta", s);
        return;
    }
    const importer = kind === "script" ? "MonoImporter:\n  externalObjects: {}\n  serializedVersion: 2\n  defaultReferences: []\n  executionOrder: 0\n"
        : kind === "prefab" ? "PrefabImporter:\n  externalObjects: {}\n  userData: \n"
        : "DefaultImporter:\n  externalObjects: {}\n  userData: \n";
    writeFileSync(assetPath + ".meta", `fileFormatVersion: 2\nguid: ${guid}\n${importer}`);
}

function writeProjectSettings(project, sceneEntries) {
    const ps = join(project, "ProjectSettings");
    mkdirSync(ps, { recursive: true });
    writeFileSync(join(ps, "ProjectVersion.txt"), "m_EditorVersion: 6000.6.12f1\n");
    writeFileSync(join(ps, "TimeManager.asset"),
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!5 &1\nTimeManager:\n  Fixed Timestep: 0.02\n  Maximum Allowed Timestep: 0.33333334\n  m_TimeScale: 1\n");
    writeFileSync(join(ps, "DynamicsManager.asset"),
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!55 &1\nPhysicsManager:\n  m_ObjectHideFlags: 0\n  serializedVersion: 23\n" +
        "  m_Gravity: {x: 0, y: -9.81, z: 0}\n  m_DefaultMaterial: {fileID: 0}\n  m_BounceThreshold: 2\n  m_QueriesHitTriggers: 1\n" +
        "  m_LayerCollisionMatrix: " + "f".repeat(256) + "\n");
    writeFileSync(join(ps, "TagManager.asset"),
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!78 &1\nTagManager:\n  serializedVersion: 2\n" +
        "  tags:\n  - Hazard\n  - Pickup\n  - Destructible\n" +
        "  layers:\n  - Default\n  - TransparentFX\n  - Ignore Raycast\n  - \n  - Water\n  - UI\n  - Environment\n  - Actors\n  - Projectiles\n");
    let ebs = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!1045 &1\nEditorBuildSettings:\n  m_ObjectHideFlags: 0\n  serializedVersion: 2\n  m_Scenes:\n";
    for (const sc of sceneEntries) {
        ebs += `  - enabled: 1\n    path: ${sc.local}\n    guid: ${sc.guid}\n`;
    }
    ebs += "  m_configObjects: {}\n";
    writeFileSync(join(ps, "EditorBuildSettings.asset"), ebs);
}

function generateSimulatedScripts(project, cfg) {
    const assets = join(project, "Assets");
    const gameDir = join(assets, "Game");
    const dataScriptDir = join(assets, "Game/Data");
    const csharpDir = join(project, "Library/Purr/csharp");
    mkdirSync(gameDir, { recursive: true });
    mkdirSync(dataScriptDir, { recursive: true });
    mkdirSync(csharpDir, { recursive: true });

    // ScriptableObject data class
    const dataGuid = makeGuid(0x61000000, 1);
    const dataCs = join(dataScriptDir, "ItemConfig.cs");
    writeFileSync(dataCs,
        "using UnityEngine;\nnamespace Mixed\n{\n    public class ItemConfig : ScriptableObject\n    {\n        public int power = 10;\n        public float weight = 1.5f;\n    }\n}\n");
    writeMeta(dataCs, dataGuid, "script");

    const simScripts = [];
    for (let i = 0; i < cfg.simulatedScripts; i++) {
        const name = `SimActor${String(i).padStart(2, "0")}`;
        const guid = makeGuid(0x60000000, i + 1);
        const csPath = join(gameDir, `${name}.cs`);
        const localCs = `Assets/Game/${name}.cs`;
        const usesBody = i % 3 === 0;
        const usesTouches = i % 4 === 1;
        writeFileSync(csPath,
            `using PurrNet.Cheetah;\nusing UnityEngine;\nnamespace Mixed\n{\n    public class ${name} : SimulatedIdentity\n    {\n        public float speed = ${(2 + (i % 7)).toFixed(1)}f;\n        public int health = ${50 + i * 10};\n        public ItemConfig config;\n        [Simulate] void Step() { health += 1; }\n    }\n}\n`);
        writeMeta(csPath, guid, "script");
        simScripts.push({ index: i, name, guid, localCs, usesBody, usesTouches });
    }

    function writeCSharpExports(codeVersion, extraField) {
        let purr = "settings\n{\n    title = \"MixedProject\";\n    maxPlayers = 8;\n}\n\nnamespace Mixed\n{\n";
        purr += "    data ItemConfig\n    {\n        string name;\n        int power = 10;\n        float weight = 1.5;\n    }\n\n";
        purr += "    event DamageDealt\n    {\n        Entity target;\n        int amount;\n    }\n\n";
        for (const s of simScripts) {
            const extra = extraField && s.index === 0 ? `        int ${extraField};\n` : "";
            purr += `    component ${s.name}\n    {\n        float speed = ${(2 + (s.index % 7)).toFixed(1)};\n        int health = ${50 + s.index * 10};\n        int ticks;\n        ItemConfig config;\n${extra}    }\n\n`;
            purr += `    command(float delta) ${s.name}_Boost(mut ${s.name} actor, PlayerID sender)\n    {\n        actor.speed += delta;\n    }\n\n`;
            if (s.usesBody) {
                const sendEvent = s.index === 0 ? "        if (actor.ticks == 10) this.Send(DamageDealt { target = this, amount = 1 });\n" : "";
                purr += `    [Before(Box3D.PhysicsStages.Step)]\n    system ${s.name}_Step(mut ${s.name} actor, mut Box3D.Body body, Time time)\n    {\n        actor.ticks += ${codeVersion};\n${sendEvent}        body.velocity += float3(actor.speed * time.dt * 0.01, 0.0, 0.0);\n    }\n\n`;
            } else {
                purr += `    [Before(Box3D.PhysicsStages.Step)]\n    system ${s.name}_Step(Transform transform, mut ${s.name} actor, Box3D.Physics physics)\n    {\n        actor.ticks += ${codeVersion};\n        if ((actor.ticks & 31) == 0)\n        {\n            if (physics.Raycast(transform.position, transform.position + float3(0, -4, 0), out _)) actor.health += 1;\n        }\n    }\n\n`;
            }
            if (s.usesTouches) {
                purr += `    event(Box3D.Touched touched) ${s.name}_Touched(mut ${s.name} actor)\n    {\n        actor.health += 1;\n    }\n\n`;
            }
        }
        purr += "    event(DamageDealt dealt) ApplyDamage(mut SimActor00 actor)\n    {\n        actor.health -= dealt.amount;\n    }\n";
        purr += "}\n";

        const identities = simScripts.map(s => {
            const fields = [
                { name: "speed", key: "speed", kind: "state", serialized: true, shape: 0, default: (2 + (s.index % 7)).toFixed(1) },
                { name: "health", key: "health", kind: "state", serialized: true, shape: 1, default: String(50 + s.index * 10) },
                { name: "ticks", key: "ticks", kind: "state", serialized: false, shape: 1 },
                { name: "config", key: "config", kind: "state", serialized: true, shape: 2 },
            ];
            if (extraField && s.index === 0) fields.push({ name: extraField, key: extraField, kind: "state", serialized: true, shape: 1 });
            const entry = {
                name: `Mixed.${s.name}`,
                class: `Mixed.${s.name}`,
                file: s.localCs,
                line: 5,
                transform: true,
                fields,
                requires: s.usesBody ? ["Box3D.Body"] : [],
                methods: [{ purr: `Mixed.${s.name}_Step`, method: "Step", kind: "simulate", line: 9 }],
                commands: [{ purr: `Mixed.${s.name}_Boost`, method: "Boost", payload: [0], line: 8 }],
            };
            if (s.usesTouches) entry.touches = ["Box3D.Touched"];
            return entry;
        });

        const identitiesJson = {
            version: 1,
            assembly: "Mixed.Game",
            identities,
            data: [{
                name: "Mixed.ItemConfig",
                class: "Mixed.ItemConfig",
                file: "Assets/Game/Data/ItemConfig.cs",
                fields: [
                    { name: "power", key: "power", kind: "state", serialized: true, shape: 1, default: "10" },
                    { name: "weight", key: "weight", kind: "state", serialized: true, shape: 0, default: "1.5" },
                ],
            }],
            shapes: [
                { form: "number", type: "float" },
                { form: "number", type: "int" },
                { form: "data", type: "Mixed.ItemConfig" },
                { form: "prefab", type: "Prefab" },
            ],
            enums: [],
            tags: [
                { tag: "Hazard", component: "UnityEngine.Tags.Hazard", name: "Hazard" },
                { tag: "Pickup", component: "UnityEngine.Tags.Pickup", name: "Pickup" },
            ],
            layers: [
                { layer: "Default", name: "Default" },
                { layer: "Environment", name: "Environment" },
                { layer: "Actors", name: "Actors" },
            ],
            objectLayers: false,
            layerMatrix: true,
        };

        writeFileSync(join(csharpDir, "Mixed.Game.purr"), purr);
        writeFileSync(join(csharpDir, "Mixed.Game.identities.json"), JSON.stringify(identitiesJson, null, 2) + "\n");
        const lineCount = purr.split("\n").length;
        let map = "";
        for (let ln = 1; ln <= lineCount; ln++) map += `${ln}\tAssets/Game/SimActor00.cs\t${(ln % 12) + 1}\t1\n`;
        writeFileSync(join(csharpDir, "Mixed.Game.purr.map"), map);
    }

    writeCSharpExports(1, null);
    return { simScripts, dataGuid, writeCSharpExports };
}

function generateOrdinaryScriptsAndArt(project, cfg) {
    const assets = join(project, "Assets");
    const scriptFolders = Math.max(1, Math.min(40, Math.ceil(cfg.ordinaryScripts / 20)));
    for (let f = 0; f < scriptFolders; f++) mkdirSync(join(assets, "Scripts", `Module_${String(f).padStart(2, "0")}`), { recursive: true });
    for (let i = 0; i < cfg.ordinaryScripts; i++) {
        const dir = join(assets, "Scripts", `Module_${String(i % scriptFolders).padStart(2, "0")}`);
        const name = `OrdinaryBehaviour${String(i).padStart(4, "0")}`;
        const p = join(dir, `${name}.cs`);
        writeFileSync(p, `using UnityEngine;\nnamespace Ordinary.Mod${i % scriptFolders}\n{\n    public class ${name} : MonoBehaviour\n    {\n        public int id = ${i};\n        void Update() { id = (id + 1) & 1023; }\n    }\n}\n`);
        writeMeta(p, makeGuid(0x11000000, i + 1), "script");
    }

    const artFolders = Math.max(1, Math.min(60, Math.ceil(cfg.unrelatedAssets / 60)));
    for (let f = 0; f < artFolders; f++) mkdirSync(join(assets, "Art", `Pack_${String(f).padStart(2, "0")}`), { recursive: true });
    const physMatGuid = makeGuid(0x13000000, 1);
    const physMatPath = join(assets, "Art", "Pack_00", "StandardSurface.physicMaterial");
    writeFileSync(physMatPath,
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!134 &13400000\nPhysicMaterial:\n" +
        "  m_ObjectHideFlags: 0\n  m_Name: StandardSurface\n  dynamicFriction: 0.6\n  staticFriction: 0.6\n" +
        "  bounciness: 0.1\n  frictionCombine: 0\n  bounceCombine: 0\n" +
        "  m_DynamicFriction: 0.6\n  m_StaticFriction: 0.6\n  m_Bounciness: 0.1\n  m_FrictionCombine: 0\n  m_BounceCombine: 0\n");
    writeMeta(physMatPath, physMatGuid, "default");

    const matGuids = [];
    const ordinaryScriptGuids = [];
    for (let i = 0; i < cfg.ordinaryScripts; i++) ordinaryScriptGuids.push(makeGuid(0x11000000, i + 1));
    for (let i = 0; i < cfg.unrelatedAssets; i++) {
        const dir = join(assets, "Art", `Pack_${String(i % artFolders).padStart(2, "0")}`);
        const isMat = i < 120;
        const ext = isMat ? ".mat" : (i % 5 === 0 ? ".fbx" : (i % 3 === 0 ? ".wav" : ".png"));
        const p = join(dir, `Asset_${String(i).padStart(5, "0")}${ext}`);
        const guid = makeGuid(0x12000000, i + 1);
        if (isMat) {
            matGuids.push(guid);
            writeFileSync(p, "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!21 &2100000\nMaterial:\n  m_Name: Mat_" + i + "\n");
        } else {
            writeFileSync(p, "");
        }
        writeMeta(p, guid, ext === ".fbx" && (i % 25 === 0) ? "large-model" : "default");
    }
    return { matGuids, physMatGuid, ordinaryScriptGuids };
}

function generateDataAssets(project, cfg, dataGuid) {
    const dir = join(project, "Assets/Data");
    mkdirSync(dir, { recursive: true });
    const rows = [];
    for (let i = 0; i < cfg.dataRows; i++) {
        const guid = makeGuid(0x41000000, i + 1);
        const p = join(dir, `Item_${String(i).padStart(4, "0")}.asset`);
        const yaml =
            "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!114 &11400000\nMonoBehaviour:\n" +
            `  m_ObjectHideFlags: 0\n  m_Name: Item_${String(i).padStart(4, "0")}\n  m_EditorClassIdentifier: \n` +
            `  m_Script: {fileID: 11500000, guid: ${dataGuid}, type: 3}\n` +
            `  power: ${10 + (i % 50)}\n  weight: ${(0.5 + (i % 20) * 0.25).toFixed(2)}\n`;
        writeFileSync(p, yaml);
        writeMeta(p, guid, "default");
        rows.push({ guid, fileId: 11400000 });
    }
    return rows;
}

function colliderYaml(colId, goId, kind, idx, physMatGuid = null) {
    const sx = (1 + (idx % 5) * 0.5).toFixed(2);
    const sy = (1 + ((idx + 2) % 4) * 0.5).toFixed(2);
    const sz = (1 + ((idx + 1) % 6) * 0.5).toFixed(2);
    const matLine = physMatGuid && (idx % 11 === 0) ? `  m_Material: {fileID: 13400000, guid: ${physMatGuid}, type: 2}\n` : "";
    if (kind === 0) {
        return `--- !u!65 &${colId}\nBoxCollider:\n  m_GameObject: {fileID: ${goId}}\n  m_Enabled: 1\n  m_IsTrigger: 0\n${matLine}  m_Size: {x: ${sx}, y: ${sy}, z: ${sz}}\n  m_Center: {x: 0, y: 0.5, z: 0}\n`;
    }
    if (kind === 1) {
        return `--- !u!135 &${colId}\nSphereCollider:\n  m_GameObject: {fileID: ${goId}}\n  m_Enabled: 1\n  m_IsTrigger: ${idx % 7 === 0 ? 1 : 0}\n${matLine}  m_Radius: ${(0.5 + (idx % 5) * 0.25).toFixed(2)}\n  m_Center: {x: 0, y: 0.5, z: 0}\n`;
    }
    return `--- !u!136 &${colId}\nCapsuleCollider:\n  m_GameObject: {fileID: ${goId}}\n  m_Enabled: 1\n  m_IsTrigger: 0\n${matLine}  m_Radius: ${(0.4 + (idx % 4) * 0.15).toFixed(2)}\n  m_Height: ${(1.6 + (idx % 4) * 0.4).toFixed(2)}\n  m_Direction: 1\n  m_Center: {x: 0, y: 0.8, z: 0}\n`;
}

function realisticMeshRendererYaml(mrId, goId, matGuid) {
    return `--- !u!23 &${mrId}\nMeshRenderer:\n  m_ObjectHideFlags: 0\n  m_CorrespondingSourceObject: {fileID: 0}\n` +
        `  m_PrefabInstance: {fileID: 0}\n  m_PrefabAsset: {fileID: 0}\n  m_GameObject: {fileID: ${goId}}\n` +
        `  m_Enabled: 1\n  m_CastShadows: 1\n  m_ReceiveShadows: 1\n  m_DynamicOccludee: 1\n` +
        `  m_StaticShadowCaster: 0\n  m_MotionVectors: 1\n  m_LightProbeUsage: 1\n  m_ReflectionProbeUsage: 1\n` +
        `  m_RayTracingMode: 2\n  m_RayTraceProcedural: 0\n  m_RenderingLayerMask: 1\n  m_RendererPriority: 0\n` +
        `  m_Materials:\n  - {fileID: 2100000, guid: ${matGuid}, type: 2}\n` +
        `  m_StaticBatchInfo:\n    firstSubMesh: 0\n    subMeshCount: 0\n  m_StaticBatchRoot: {fileID: 0}\n` +
        `  m_ProbeAnchor: {fileID: 0}\n  m_LightProbeVolumeOverride: {fileID: 0}\n  m_ScaleInLightmap: 1\n` +
        `  m_ReceiveGI: 1\n  m_PreserveUVs: 0\n  m_IgnoreNormalsForChartDetection: 0\n  m_ImportantGI: 0\n` +
        `  m_StitchLightmapSeams: 1\n  m_SelectedEditorRenderState: 3\n  m_MinimumChartSize: 4\n  m_AutoUVMaxDistance: 0.5\n` +
        `  m_AutoUVMaxAngle: 89\n  m_LightmapParameters: {fileID: 0}\n  m_SortingLayerID: 0\n  m_SortingLayer: 0\n  m_SortingOrder: 0\n`;
}

function ordinaryMonoBehaviourYaml(mbId, goId, scriptGuid, idx) {
    return `--- !u!114 &${mbId}\nMonoBehaviour:\n  m_ObjectHideFlags: 0\n  m_CorrespondingSourceObject: {fileID: 0}\n` +
        `  m_PrefabInstance: {fileID: 0}\n  m_PrefabAsset: {fileID: 0}\n  m_GameObject: {fileID: ${goId}}\n` +
        `  m_Enabled: 1\n  m_EditorHideFlags: 0\n  m_Script: {fileID: 11500000, guid: ${scriptGuid}, type: 3}\n` +
        `  m_Name: \n  m_EditorClassIdentifier: \n  id: ${idx}\n  label: PropBehaviour_${idx}\n` +
        `  weights:\n  - 0.25\n  - 0.5\n  - 0.75\n  - 1.0\n` +
        `  tint: {r: 1, g: 0.95, b: 0.9, a: 1}\n  boundsCenter: {x: 0, y: 1, z: 0}\n  boundsSize: {x: 2, y: 2, z: 2}\n`;
}

function writeBasePrefab(path, guid, idx, colliderKind, matGuid, simScript, dataRow, extraVisualChildren, sizeBonus = 0, physMatGuid = null, ordinaryScriptGuid = null) {
    const comps = [1001];
    const hasCollider = colliderKind >= 0;
    if (hasCollider) comps.push(1002);
    if (simScript) comps.push(1003);
    if (simScript && simScript.usesBody) comps.push(1004);
    if (ordinaryScriptGuid) comps.push(1005);
    const layer = simScript ? 7 : (hasCollider ? (idx % 2 === 0 ? 6 : 0) : 0);
    const tag = simScript ? (idx % 2 === 0 ? "Hazard" : "Pickup") : "Untagged";
    let s = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
    s += `--- !u!1 &1000\nGameObject:\n  m_Component:\n`;
    for (const c of comps) s += `  - component: {fileID: ${c}}\n`;
    s += `  m_Layer: ${layer}\n  m_Name: Prefab_${String(idx).padStart(4, "0")}\n  m_TagString: ${tag}\n  m_IsActive: 1\n`;
    s += `--- !u!4 &1001\nTransform:\n  m_GameObject: {fileID: 1000}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n` +
        `  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:\n`;
    for (let c = 0; c < extraVisualChildren; c++) s += `  - {fileID: ${2000 + c * 10 + 1}}\n`;
    s += "  m_Father: {fileID: 0}\n";
    if (hasCollider) s += colliderYaml(1002, 1000, colliderKind, idx + sizeBonus, physMatGuid);
    if (simScript) {
        s += `--- !u!114 &1003\nMonoBehaviour:\n  m_GameObject: {fileID: 1000}\n  m_Enabled: 1\n` +
            `  m_Script: {fileID: 11500000, guid: ${simScript.guid}, type: 3}\n` +
            `  speed: ${(2.5 + (idx % 5) + sizeBonus).toFixed(2)}\n  health: ${80 + (idx % 40)}\n`;
        if (dataRow) s += `  config: {fileID: ${dataRow.fileId}, guid: ${dataRow.guid}, type: 2}\n`;
    }
    if (simScript && simScript.usesBody) {
        s += `--- !u!114 &1004\nMonoBehaviour:\n  m_GameObject: {fileID: 1000}\n  m_Enabled: 1\n` +
            `  m_Script: {fileID: 11500000, guid: ${PURR_RIGIDBODY_GUID}, type: 3}\n` +
            `  m_Mass: ${(1 + (idx % 4)).toFixed(1)}\n  m_Drag: 0.1\n  m_AngularDrag: 0.05\n  m_UseGravity: 1\n  m_IsKinematic: 0\n`;
    }
    if (ordinaryScriptGuid) s += ordinaryMonoBehaviourYaml(1005, 1000, ordinaryScriptGuid, idx);
    for (let c = 0; c < extraVisualChildren; c++) {
        const go = 2000 + c * 10, tr = go + 1, mr = go + 2, mf = go + 3;
        s += `--- !u!1 &${go}\nGameObject:\n  m_Component:\n  - component: {fileID: ${tr}}\n  - component: {fileID: ${mr}}\n  - component: {fileID: ${mf}}\n` +
            `  m_Layer: ${layer}\n  m_Name: Visual_${c}\n  m_TagString: Untagged\n  m_IsActive: 1\n` +
            `--- !u!4 &${tr}\nTransform:\n  m_GameObject: {fileID: ${go}}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n` +
            `  m_LocalPosition: {x: ${(c * 0.5).toFixed(2)}, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 1001}\n` +
            realisticMeshRendererYaml(mr, go, matGuid) +
            `--- !u!33 &${mf}\nMeshFilter:\n  m_GameObject: {fileID: ${go}}\n  m_Mesh: {fileID: 10202, guid: 0000000000000000e000000000000000, type: 0}\n`;
    }
    writeFileSync(path, s);
    writeMeta(path, guid, "prefab");
}

function writeVariantPrefab(path, guid, idx, baseGuid, baseIsSim, extraChildCollider) {
    let s = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
    s += `--- !u!1001 &100100000\nPrefabInstance:\n  m_ObjectHideFlags: 0\n  serializedVersion: 2\n  m_Modification:\n` +
        `    m_TransformParent: {fileID: 0}\n    m_Modifications:\n` +
        `    - target: {fileID: 1000, guid: ${baseGuid}, type: 3}\n      propertyPath: m_Name\n      value: Variant_${String(idx).padStart(4, "0")}\n      objectReference: {fileID: 0}\n` +
        `    - target: {fileID: 1001, guid: ${baseGuid}, type: 3}\n      propertyPath: m_LocalScale.x\n      value: ${(1 + (idx % 3) * 0.25).toFixed(2)}\n      objectReference: {fileID: 0}\n` +
        `    - target: {fileID: 1001, guid: ${baseGuid}, type: 3}\n      propertyPath: m_LocalScale.y\n      value: ${(1 + ((idx + 1) % 3) * 0.25).toFixed(2)}\n      objectReference: {fileID: 0}\n`;
    if (baseIsSim) {
        s += `    - target: {fileID: 1003, guid: ${baseGuid}, type: 3}\n      propertyPath: health\n      value: ${120 + idx}\n      objectReference: {fileID: 0}\n`;
    }
    s += `    m_RemovedComponents: []\n    m_RemovedGameObjects: []\n` +
        `    m_AddedGameObjects:\n`;
    if (extraChildCollider) {
        s += `    - targetCorrespondingSourceObject: {fileID: 1001, guid: ${baseGuid}, type: 3}\n      insertIndex: -1\n      addedObject: {fileID: 3001}\n`;
    }
    s += `    m_AddedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: ${baseGuid}, type: 3}\n`;
    if (extraChildCollider) {
        s += `--- !u!1 &3000\nGameObject:\n  m_Component:\n  - component: {fileID: 3001}\n  - component: {fileID: 3002}\n` +
            `  m_Layer: 6\n  m_Name: ExtraHitbox\n  m_TagString: Untagged\n  m_IsActive: 1\n` +
            `--- !u!4 &3001\nTransform:\n  m_GameObject: {fileID: 3000}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n` +
            `  m_LocalPosition: {x: 0, y: 1.5, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 1001}\n` +
            colliderYaml(3002, 3000, idx % 3, idx);
    }
    writeFileSync(path, s);
    writeMeta(path, guid, "prefab");
}

function writeNestedPrefab(path, guid, idx, childGuids, hasOwnCollider) {
    let s = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
    s += `--- !u!1 &1000\nGameObject:\n  m_Component:\n  - component: {fileID: 1001}\n` +
        (hasOwnCollider ? "  - component: {fileID: 1002}\n" : "") +
        `  m_Layer: 6\n  m_Name: Composite_${String(idx).padStart(4, "0")}\n  m_TagString: Untagged\n  m_IsActive: 1\n` +
        `--- !u!4 &1001\nTransform:\n  m_GameObject: {fileID: 1000}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n` +
        `  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n`;
    if (hasOwnCollider) s += colliderYaml(1002, 1000, idx % 3, idx);
    for (let c = 0; c < childGuids.length; c++) {
        const pid = 80000 + c;
        const cg = childGuids[c];
        s += `--- !u!1001 &${pid}\nPrefabInstance:\n  m_ObjectHideFlags: 0\n  serializedVersion: 2\n  m_Modification:\n` +
            `    m_TransformParent: {fileID: 1001}\n    m_Modifications:\n` +
            `    - target: {fileID: 1001, guid: ${cg}, type: 3}\n      propertyPath: m_LocalPosition.x\n      value: ${(c * 2.5).toFixed(2)}\n      objectReference: {fileID: 0}\n` +
            `    - target: {fileID: 1001, guid: ${cg}, type: 3}\n      propertyPath: m_LocalPosition.z\n      value: ${((c % 2) * 1.5).toFixed(2)}\n      objectReference: {fileID: 0}\n` +
            `    - target: {fileID: 1000, guid: ${cg}, type: 3}\n      propertyPath: m_Name\n      value: Part_${c}\n      objectReference: {fileID: 0}\n` +
            `    m_RemovedComponents: []\n    m_RemovedGameObjects: []\n` +
            `  m_SourcePrefab: {fileID: 100100000, guid: ${cg}, type: 3}\n`;
    }
    writeFileSync(path, s);
    writeMeta(path, guid, "prefab");
}

function generatePrefabs(project, cfg, simScripts, matGuids, physMatGuid, ordinaryScriptGuids, dataRows) {
    const assets = join(project, "Assets");
    const groups = ["Base", "Variants", "Nested", "Sim", "Decor"];
    for (const g of groups) {
        for (let sub = 0; sub < 5; sub++) mkdirSync(join(assets, "Prefabs", g, `Set_${sub}`), { recursive: true });
    }
    const nTotal = cfg.prefabs;
    // A small --prefabs override must still leave one instance of each kind.
    const nSim = Math.max(simScripts.length, Math.round(nTotal * 0.08));
    const nDecor = Math.min(nTotal - nSim - 3, Math.max(1, Math.round(nTotal * 0.22)));
    const nBase = Math.min(nTotal - nSim - nDecor - 2, Math.max(2, Math.round(nTotal * 0.30)));
    const nVariant = Math.min(nTotal - nSim - nDecor - nBase - 1, Math.max(1, Math.round(nTotal * 0.20)));
    const nNested = nTotal - nSim - nDecor - nBase - nVariant;

    const basePool = [];
    const variantPool = [];
    const nestedPool = [];
    const simPool = [];
    const decorPool = [];

    let idx = 0;
    for (let i = 0; i < nBase; i++, idx++) {
        const guid = makeGuid(0x20000000, idx + 1);
        const path = join(assets, "Prefabs", "Base", `Set_${i % 5}`, `Prop_${String(i).padStart(4, "0")}.prefab`);
        const mat = matGuids[idx % matGuids.length];
        const ord = ordinaryScriptGuids.length ? ordinaryScriptGuids[idx % ordinaryScriptGuids.length] : null;
        writeBasePrefab(path, guid, idx, i % 3, mat, null, null, 2 + (i % 3), 0, physMatGuid, ord);
        basePool.push({ guid, path, idx, isSim: false, kind: "base", ord });
    }
    for (let i = 0; i < nSim; i++, idx++) {
        const guid = makeGuid(0x20000000, idx + 1);
        const path = join(assets, "Prefabs", "Sim", `Set_${i % 5}`, `Unit_${String(i).padStart(4, "0")}.prefab`);
        const mat = matGuids[idx % matGuids.length];
        const ord = ordinaryScriptGuids.length ? ordinaryScriptGuids[idx % ordinaryScriptGuids.length] : null;
        const script = simScripts[i % simScripts.length];
        const row = dataRows.length ? dataRows[i % dataRows.length] : null;
        writeBasePrefab(path, guid, idx, i % 3, mat, script, row, 2, 0, physMatGuid, ord);
        simPool.push({ guid, path, idx, isSim: true, kind: "sim", script, row, mat, ord });
    }
    for (let i = 0; i < nDecor; i++, idx++) {
        const guid = makeGuid(0x20000000, idx + 1);
        const path = join(assets, "Prefabs", "Decor", `Set_${i % 5}`, `Decor_${String(i).padStart(4, "0")}.prefab`);
        const mat = matGuids[idx % matGuids.length];
        const ord = ordinaryScriptGuids.length ? ordinaryScriptGuids[idx % ordinaryScriptGuids.length] : null;
        if (i >= Math.max(2, Math.floor(nDecor / 3))) {
            const kids = [decorPool[i % Math.max(1, Math.floor(nDecor / 3))].guid, decorPool[(i * 3) % Math.max(1, Math.floor(nDecor / 3))].guid];
            writeNestedPrefab(path, guid, idx, kids, false);
        } else {
            writeBasePrefab(path, guid, idx, -1, mat, null, null, 3, 0, null, ord);
        }
        decorPool.push({ guid, path, idx, isSim: false, kind: "decor" });
    }
    for (let i = 0; i < nVariant; i++, idx++) {
        const guid = makeGuid(0x20000000, idx + 1);
        const path = join(assets, "Prefabs", "Variants", `Set_${i % 5}`, `Var_${String(i).padStart(4, "0")}.prefab`);
        const base = (i % 4 === 0) ? simPool[i % simPool.length] : basePool[i % basePool.length];
        writeVariantPrefab(path, guid, idx, base.guid, base.isSim, i % 3 === 0);
        variantPool.push({ guid, path, idx, isSim: base.isSim, kind: "variant" });
    }
    for (let i = 0; i < nNested; i++, idx++) {
        const guid = makeGuid(0x20000000, idx + 1);
        const path = join(assets, "Prefabs", "Nested", `Set_${i % 5}`, `Comp_${String(i).padStart(4, "0")}.prefab`);
        const kids = [
            basePool[i % basePool.length].guid,
            variantPool[i % variantPool.length].guid,
            (i % 2 === 0 && i >= 12) ? nestedPool[i % 12].guid : decorPool[i % decorPool.length].guid,
        ];
        if (i % 5 === 0) kids.push(simPool[i % simPool.length].guid);
        writeNestedPrefab(path, guid, idx, kids, i % 2 === 0);
        nestedPool.push({ guid, path, idx, isSim: i % 5 === 0, kind: "nested" });
    }

    return { basePool, variantPool, nestedPool, simPool, decorPool };
}

function writeSceneFile(path, guid, sceneIdx, cfg, pools, matGuids, physMatGuid, ordinaryScriptGuids, editVersion = 0) {
    const isMenuOnly = sceneIdx >= Math.max(1, cfg.scenes - 2) && cfg.scenes >= 5;
    const isColliderOnly = !isMenuOnly && (sceneIdx % 3 === 2);
    let s = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
    const roots = [];
    const objCount = isMenuOnly ? Math.min(40, cfg.objectsPerScene) : cfg.objectsPerScene;
    for (let i = 0; i < objCount; i++) {
        const go = 10000 + i * 10, tr = go + 1, col = go + 2, mr = go + 3, mb = go + 4;
        const hasCol = !isMenuOnly && (i % 3 !== 0);
        const hasOrd = ordinaryScriptGuids.length > 0 && (i % 2 === 0);
        s += `--- !u!1 &${go}\nGameObject:\n  m_Component:\n  - component: {fileID: ${tr}}\n`;
        if (hasCol) s += `  - component: {fileID: ${col}}\n`;
        s += `  - component: {fileID: ${mr}}\n`;
        if (hasOrd) s += `  - component: {fileID: ${mb}}\n`;
        s += `  m_Layer: ${hasCol ? (i % 2 === 0 ? 6 : 0) : 0}\n  m_Name: Env_${sceneIdx}_${i}\n  m_TagString: Untagged\n  m_IsActive: 1\n`;
        const px = ((i % 25) * 4 + (i === 0 ? editVersion : 0)).toFixed(2);
        const pz = (Math.floor(i / 25) * 4).toFixed(2);
        const sy = (1 + (i % 4) * 0.25).toFixed(2);
        s += `--- !u!4 &${tr}\nTransform:\n  m_GameObject: {fileID: ${go}}\n  m_LocalRotation: {x: 0, y: ${(i % 4 === 0 ? 0 : 0.3826834).toFixed(7)}, z: 0, w: ${(i % 4 === 0 ? 1 : 0.9238795).toFixed(7)}}\n` +
            `  m_LocalPosition: {x: ${px}, y: 0, z: ${pz}}\n  m_LocalScale: {x: 1, y: ${sy}, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n`;
        if (hasCol) s += colliderYaml(col, go, (i + sceneIdx) % 3, i + sceneIdx * 17, physMatGuid);
        s += realisticMeshRendererYaml(mr, go, matGuids[(i + sceneIdx) % matGuids.length]);
        if (hasOrd) s += ordinaryMonoBehaviourYaml(mb, go, ordinaryScriptGuids[(i + sceneIdx * 7) % ordinaryScriptGuids.length], i);
        roots.push(tr);
    }

    const instCount = isMenuOnly ? Math.min(10, cfg.instancesPerScene) : cfg.instancesPerScene;
    const allPools = isMenuOnly
        ? [pools.decorPool]
        : isColliderOnly
            ? [pools.basePool, pools.variantPool, pools.nestedPool, pools.decorPool]
            : [pools.basePool, pools.variantPool, pools.nestedPool, pools.simPool, pools.decorPool];

    for (let i = 0; i < instCount; i++) {
        const pool = allPools[(i + sceneIdx) % allPools.length];
        const targetPrefab = pool[(i * 7 + sceneIdx * 13) % pool.length];
        const pid = 500000 + i;
        s += `--- !u!1001 &${pid}\nPrefabInstance:\n  m_ObjectHideFlags: 0\n  serializedVersion: 2\n  m_Modification:\n` +
            `    m_TransformParent: {fileID: 0}\n    m_Modifications:\n` +
            `    - target: {fileID: 1001, guid: ${targetPrefab.guid}, type: 3}\n      propertyPath: m_LocalPosition.x\n      value: ${(i * 3.5 + editVersion).toFixed(2)}\n      objectReference: {fileID: 0}\n` +
            `    - target: {fileID: 1001, guid: ${targetPrefab.guid}, type: 3}\n      propertyPath: m_LocalPosition.y\n      value: ${((i % 5) * 0.5).toFixed(2)}\n      objectReference: {fileID: 0}\n` +
            `    - target: {fileID: 1001, guid: ${targetPrefab.guid}, type: 3}\n      propertyPath: m_LocalPosition.z\n      value: ${(Math.floor(i / 10) * 5.0).toFixed(2)}\n      objectReference: {fileID: 0}\n` +
            `    - target: {fileID: 1000, guid: ${targetPrefab.guid}, type: 3}\n      propertyPath: m_Name\n      value: Inst_${sceneIdx}_${i}\n      objectReference: {fileID: 0}\n` +
            `    m_RemovedComponents: []\n    m_RemovedGameObjects: []\n` +
            `  m_SourcePrefab: {fileID: 100100000, guid: ${targetPrefab.guid}, type: 3}\n`;
        roots.push(pid);
    }

    s += "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_ObjectHideFlags: 0\n  m_Roots:\n";
    for (const r of roots) s += `  - {fileID: ${r}}\n`;
    writeFileSync(path, s);
    writeMeta(path, guid, "default");
}

function dirStats(dir) {
    if (!existsSync(dir)) return { files: 0, bytes: 0 };
    let files = 0, bytes = 0;
    const stack = [dir];
    while (stack.length) {
        const cur = stack.pop();
        for (const ent of readdirSync(cur, { withFileTypes: true })) {
            const p = join(cur, ent.name);
            if (ent.isDirectory()) stack.push(p);
            else {
                files++;
                bytes += statSync(p).size;
            }
        }
    }
    return { files, bytes };
}

function sha256File(path) {
    if (!existsSync(path)) return "missing";
    return createHash("sha256").update(readFileSync(path)).digest("hex").slice(0, 16);
}

async function runPurr(purrPath, project, label, opts, expectNoop = false) {
    const began = performance.now();
    const env = {};
    if (opts.jobs > 0) env.PURR_JOBS = String(opts.jobs);
    if (opts.profile) {
        env.PURRC_TIMES = "1";
        env.PURRC_MEMORY = "1";
    }
    const args = ["unity", "Assets", "-o", "Library/Purr", "--assets", "Assets", "--dev", "--batch"];
    const redirected = label.startsWith("warnings-");
    if (redirected) env.PURR_BUILD_LOG = join(project, label + ".log");
    const program = start(resolve(purrPath), args, { what: label, seconds: opts.timeout, cwd: project, env });
    let rest = "";
    const stages = [];
    const purrcLines = [];
    let compiledCount = 0;
    let warningCount = 0;

    function onChunk(s) {
        const lines = (rest + s).split(/\r?\n/);
        rest = lines.pop();
        const now = performance.now() - began;
        for (const line of lines) {
            if (/^purr: (preparing build|resolving packages|compiling Purr code and assets|Purr code and assets are up to date|compiling \d+ C\/C\+\+ files|C\/C\+\+ objects are up to date|linking|linked output is up to date|nothing changed|built the game)/.test(line)) {
                stages.push({ ms: now, label: line.slice(6) });
            } else if (line.startsWith("purr: compiled [")) {
                compiledCount++;
            } else if (line.startsWith("purrc:") || line.startsWith("purrc memory:") || line.startsWith("purr time:")) {
                purrcLines.push(line);
            } else if (line.includes(": warning:")) {
                warningCount++;
            }
        }
    }
    program.child.stdout.on("data", onChunk);
    program.child.stderr.on("data", onChunk);
    const { why, out: text } = await program.ended;
    const totalMs = performance.now() - began;
    if (why) throw Error(`${why}\n${text.slice(-3000)}`);
    if (redirected) {
        const log = readFileSync(env.PURR_BUILD_LOG, "utf8");
        const lines = log.split(/\r?\n/).filter(line => line.includes(": warning:") || line.startsWith("  = note:"));
        if (lines.filter(line => line.includes(": warning:")).length < opts.warnings) throw Error("Missing editor warnings");
        const result = log.includes("nothing changed") ? "reused" : "rebuilt";
        console.log(label + "  " + totalMs.toFixed(1) + " ms  " + result + "  " + opts.warnings + " injected warnings");
        return lines.join("\n");
    }
    // Custom scales can leave unused actors. The terminal CLI rebuilds to report those warnings.
    if (expectNoop && warningCount) label = "unchanged with warnings";
    if (expectNoop && !warningCount && !text.includes("nothing changed")) throw Error(`${label}: expected 'nothing changed'\n${text.slice(-1200)}`);

    console.log(`\n=== ${label}: ${totalMs.toFixed(0)} ms (compiled ${compiledCount} files, warnings ${warningCount}) ===`);
    for (let i = 0; i < stages.length; i++) {
        const nextMs = i + 1 < stages.length ? stages[i + 1].ms : totalMs;
        const delta = nextMs - stages[i].ms;
        console.log(`  @${stages[i].ms.toFixed(0).padStart(7)} ms  (+${delta.toFixed(0).padStart(6)} ms)  ${stages[i].label}`);
    }
    if (opts.profile && purrcLines.length) {
        console.log("  -- purrc profile --");
        for (const l of purrcLines) console.log("  " + l);
    }
}

async function main() {
    const { opts, cfg } = parseArgs(process.argv);
    mkdirSync(opts.work, { recursive: true });
    const project = mkdtempSync(join(resolve(opts.work), `mixed-${opts.scale}-`));
    const genStart = performance.now();
    try {
        mkdirSync(join(project, "Assets/Scenes"), { recursive: true });
        mkdirSync(join(project, "Packages"), { recursive: true });

        const { simScripts, dataGuid, writeCSharpExports } = generateSimulatedScripts(project, cfg);
        const { matGuids, physMatGuid, ordinaryScriptGuids } = generateOrdinaryScriptsAndArt(project, cfg);
        const dataRows = generateDataAssets(project, cfg, dataGuid);
        const pools = generatePrefabs(project, cfg, simScripts, matGuids, physMatGuid, ordinaryScriptGuids, dataRows);

        const sceneEntries = [];
        for (let i = 0; i < cfg.scenes; i++) {
            const guid = makeGuid(0x30000000, i + 1);
            const name = `Level_${String(i).padStart(2, "0")}.unity`;
            const local = `Assets/Scenes/${name}`;
            const full = join(project, local);
            writeSceneFile(full, guid, i, cfg, pools, matGuids, physMatGuid, ordinaryScriptGuids, 0);
            sceneEntries.push({ guid, local, full, idx: i });
        }
        writeProjectSettings(project, sceneEntries);

        const genMs = Math.round(performance.now() - genStart);
        console.log(`Generated ${opts.scale} mixed Unity project in ${genMs} ms at ${project}`);
        console.log(`  scenes=${cfg.scenes} prefabs=${cfg.prefabs} (base=${pools.basePool.length} var=${pools.variantPool.length} nested=${pools.nestedPool.length} sim=${pools.simPool.length} decor=${pools.decorPool.length})`);
        console.log(`  objects/scene=${cfg.objectsPerScene} instances/scene=${cfg.instancesPerScene} ordinaryScripts=${cfg.ordinaryScripts} simScripts=${cfg.simulatedScripts} unrelatedAssets=${cfg.unrelatedAssets} dataRows=${cfg.dataRows}`);

        const want = name => !opts.only || opts.only.has(name);

        if (want("cold")) await runPurr(opts.purr, project, "cold", opts);
        if (want("second")) await runPurr(opts.purr, project, "second", opts);
        if (want("noop")) await runPurr(opts.purr, project, "noop", opts, true);

        if (want("edit-code")) {
            writeCSharpExports(2, null);
            await runPurr(opts.purr, project, "edit-code", opts);
        }
        if (want("edit-prefab")) {
            const p = pools.basePool[0];
            writeBasePrefab(p.path, p.guid, p.idx, 0, matGuids[0], null, null, 2, 1, physMatGuid, p.ord);
            await runPurr(opts.purr, project, "edit-prefab", opts);
        }
        if (want("edit-scene")) {
            const sc = sceneEntries[0];
            writeSceneFile(sc.full, sc.guid, sc.idx, cfg, pools, matGuids, physMatGuid, ordinaryScriptGuids, 1);
            await runPurr(opts.purr, project, "edit-scene", opts);
        }
        if (want("edit-schema")) {
            writeCSharpExports(3, "extraShield");
            await runPurr(opts.purr, project, "edit-schema", opts);
        }

        if (opts.warnings) {
            // One warning with a note per C file beside a game source. Check the same
            // diagnostics reach the editor on three unchanged requests after the edit.
            const folder = join(project, "Assets/BenchWarnings");
            mkdirSync(folder);
            writeFileSync(join(folder, "extra.purr"), "// fixtures\n");
            for (let i = 0; i < opts.warnings; i++) writeFileSync(join(folder, "warning" + i + ".c"), "// unused\n");
            const first = await runPurr(opts.purr, project, "warnings-added", opts);
            for (let i = 1; i <= 3; i++) {
                const again = await runPurr(opts.purr, project, "warnings-repeat-" + i, opts);
                if (first !== again) throw Error("Repeated editor warnings or notes changed");
            }
        }

        const libPurr = join(project, "Library/Purr");
        const prefabsStats = dirStats(join(libPurr, "prefabs"));
        const genStats = dirStats(join(libPurr, "gen"));
        const csharpGenStats = dirStats(join(project, "Packages/dev.purrnet.cheetah.generated"));
        const dlls = existsSync(libPurr) ? readdirSync(libPurr).filter(f => /^game-\d+\.(dll|so|dylib|pdb)$/.test(f)) : [];
        console.log("\n=== Output sizes & determinism hashes ===");
        console.log(`  Library/Purr/prefabs: ${prefabsStats.files} files, ${(prefabsStats.bytes / 1048576).toFixed(2)} MiB`);
        console.log(`  Library/Purr/gen:     ${genStats.files} files, ${(genStats.bytes / 1048576).toFixed(2)} MiB`);
        console.log(`  generated C# pkg:     ${csharpGenStats.files} files, ${(csharpGenStats.bytes / 1048576).toFixed(2)} MiB`);
        for (const f of dlls) console.log(`  ${f}: ${(statSync(join(libPurr, f)).size / 1048576).toFixed(2)} MiB`);
        for (const f of ["game-hash", "schema.json", "unity.json", "schedule.json", "objects.json", "gen/game_identity.c"]) {
            console.log(`  sha256(${f}) = ${sha256File(join(libPurr, f))}`);
        }
    } finally {
        if (!opts.keep) rmSync(project, { recursive: true, force: true });
    }
}

main().catch(err => {
    console.error(err.message || err);
    process.exit(1);
});
