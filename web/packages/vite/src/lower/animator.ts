// `AnimatorController.define({ ... })` and the GLB clips it plays, read into what purr bakes: the rows, the checks of
// the names the game's code uses and the events its clips send are purr's, the same for every engine

import { dirname, resolve } from "node:path";
import ts from "@typescript/typescript6";
import { loadGlbRig, sampleGlbClip, type GlbRig } from "./glb_anim.js";
import { problemAt, type Problem, type SimClass, type SimEntity } from "./model.js";
import { originOf } from "./out.js";

/** A part of a controller as purr reads it: its fields are named as packages/animator's, and one left out is its default. */
type Row = Record<string, unknown>;

/** A clip's row, and its samples where the controller has a rig. */
interface BakedClip {
    readonly row: Row & { readonly name: string };
    readonly bytes: Uint8Array | null;
}

export interface SimAnimatorController {
    readonly name: string;
    readonly purrName: string;
    readonly node: ts.VariableDeclaration;
    readonly sources: readonly string[];
    readonly row: Row;
    readonly clips: readonly BakedClip[];
    /** The game's events its clips name. */
    readonly events: readonly SimClass[];
}

/** A name the game's code uses of an animator, which purr checks against the controllers its class plays. */
export interface AnimatorUse {
    /** The class whose method uses its own entity's animator, "" for an animator only the running game knows. */
    readonly class: string;
    readonly kind: "parameter" | "state" | "layer";
    readonly name: string;
    readonly type: "" | "Float" | "Int" | "Bool" | "Trigger";
    readonly layer: number;
    readonly node: ts.Node;
}

export function sanitizeIdent(raw: string): string {
    const cleaned = raw.replace(/[^A-Za-z0-9_]/g, "_");
    return /^[0-9]/.test(cleaned) ? `_${cleaned}` : (cleaned || "Item");
}

function unwrap(e: ts.Expression): ts.Expression {
    while (ts.isParenthesizedExpression(e) || ts.isAsExpression(e) || ts.isSatisfiesExpression(e)) {
        e = e.expression;
    }
    return e;
}

function propKey(name: ts.PropertyName): string | null {
    if (ts.isIdentifier(name) || ts.isStringLiteral(name) || ts.isNoSubstitutionTemplateLiteral(name)) {
        return name.text;
    }
    return null;
}

function readString(e: ts.Expression): string | null {
    const u = unwrap(e);
    if (ts.isStringLiteral(u) || ts.isNoSubstitutionTemplateLiteral(u)) return u.text;
    return null;
}

function readBool(e: ts.Expression): boolean | null {
    const u = unwrap(e);
    if (u.kind === ts.SyntaxKind.TrueKeyword) return true;
    if (u.kind === ts.SyntaxKind.FalseKeyword) return false;
    return null;
}

function readNumber(e: ts.Expression): number | null {
    const u = unwrap(e);
    if (ts.isNumericLiteral(u)) return Number(u.text);
    if (ts.isPrefixUnaryExpression(u) && u.operator === ts.SyntaxKind.MinusToken) {
        const inner = readNumber(u.operand);
        return inner !== null ? -inner : null;
    }
    if (ts.isPrefixUnaryExpression(u) && u.operator === ts.SyntaxKind.PlusToken) {
        return readNumber(u.operand);
    }
    return null;
}

function objProps(obj: ts.ObjectLiteralExpression, problems: Problem[], context: string): Map<string, ts.Expression> {
    const map = new Map<string, ts.Expression>();
    for (const p of obj.properties) {
        if (!ts.isPropertyAssignment(p) && !ts.isShorthandPropertyAssignment(p)) {
            problems.push(problemAt("PTS0002", p, `${context} needs plain named properties`));
            continue;
        }
        const key = propKey(p.name);
        if (key === null) {
            problems.push(problemAt("PTS0002", p.name, `${context} property name must be an identifier or string literal`));
            continue;
        }
        map.set(key, ts.isPropertyAssignment(p) ? p.initializer : p.name);
    }
    return map;
}

export function parseAnimatorController(
    file: ts.SourceFile,
    decl: ts.VariableDeclaration,
    name: string,
    id: string,
    call: ts.CallExpression,
    resolveEventClass: (expr: ts.Expression) => SimClass | undefined,
    problems: Problem[],
    /** Whether a PurrAnimator that plays it applies its root motion: its clips' first bone moves the object. */
    moves: boolean,
): SimAnimatorController | null {
    if (call.arguments.length !== 1) {
        problems.push(problemAt("PTS0002", call, "AnimatorController.define({ ... }) takes one definition object"));
        return null;
    }
    const defArg = unwrap(call.arguments[0]!);
    if (!ts.isObjectLiteralExpression(defArg)) {
        problems.push(problemAt("PTS0002", defArg, "AnimatorController.define({ ... }) takes a literal object definition"));
        return null;
    }
    const root = objProps(defArg, problems, "AnimatorController.define");

    // 0. Optional GLB/glTF clip source (`clips: "./assets/guard.glb"`)
    let glbRig: GlbRig | null = null;
    const clipsExpr = root.get("clips");
    if (clipsExpr) {
        const clipsPath = readString(clipsExpr);
        if (!clipsPath) {
            problems.push(problemAt("PTS0002", clipsExpr, "AnimatorController `clips` must be a constant path to a .glb or .gltf file"));
        } else {
            const fullPath = resolve(dirname(file.fileName), clipsPath);
            const loaded = loadGlbRig(fullPath);
            if ("error" in loaded) {
                problems.push(problemAt("PTS0002", clipsExpr, `Can't load AnimatorController \`clips\`: ${loaded.error}`));
            } else {
                glbRig = loaded;
            }
        }
    }

    // 1. Parameters
    const parameters: Row[] = [];
    const paramKinds = new Map<string, string>();
    const paramsExpr = root.get("params");
    if (paramsExpr) {
        const paramsObj = unwrap(paramsExpr);
        if (!ts.isObjectLiteralExpression(paramsObj)) {
            problems.push(problemAt("PTS0002", paramsObj, "AnimatorController `params` must be an object literal"));
            return null;
        }
        for (const [pname, pexpr] of objProps(paramsObj, problems, "AnimatorController params")) {
            let kindStr: string | null = readString(pexpr);
            let defaultVal = 0;
            if (kindStr === null) {
                const pu = unwrap(pexpr);
                if (!ts.isObjectLiteralExpression(pu)) {
                    problems.push(problemAt("PTS0002", pexpr, `parameter "${pname}" must be "float" | "int" | "bool" | "trigger" or { type, default }`));
                    continue;
                }
                const pmap = objProps(pu, problems, `parameter "${pname}"`);
                const texpr = pmap.get("type");
                kindStr = texpr ? readString(texpr) : null;
                const dexpr = pmap.get("default");
                if (dexpr) {
                    const b = readBool(dexpr);
                    const n = readNumber(dexpr);
                    if (b !== null) defaultVal = b ? 1 : 0;
                    else if (n !== null) defaultVal = n;
                    else problems.push(problemAt("PTS0002", dexpr, `parameter "${pname}" default must be a constant number or boolean`));
                }
            }
            const kindMap: Record<string, string> = {
                float: "Float",
                int: "Int",
                bool: "Bool",
                trigger: "Trigger",
            };
            const kind = kindStr ? kindMap[kindStr] : undefined;
            if (!kind) {
                problems.push(problemAt("PTS0002", pexpr, `parameter "${pname}" has an unknown type. Use "float", "int", "bool" or "trigger"`));
                continue;
            }
            paramKinds.set(pname, kind);
            parameters.push({ name: pname, kind, value: defaultVal });
        }
    }

    // 2. Layers
    const layersExpr = root.get("layers");
    if (!layersExpr) {
        problems.push(problemAt("PTS0002", defArg, "AnimatorController.define requires a `layers` array with at least one layer"));
        return null;
    }
    const layersArr = unwrap(layersExpr);
    if (!ts.isArrayLiteralExpression(layersArr) || layersArr.elements.length === 0) {
        problems.push(problemAt("PTS0002", layersArr, "AnimatorController `layers` must be a non-empty array literal"));
        return null;
    }

    const clips: BakedClip[] = [];
    const motions: Row[] = [];
    const layers: Row[] = [];
    const machines: Row[] = [];
    const states: Row[] = [];
    const eventClasses = new Set<SimClass>();

    const parseClipEvents = (eventsExpr: ts.Expression | undefined, label: string): Row[] => {
        const clipEvents: Row[] = [];
        if (!eventsExpr) return clipEvents;
        const eu = unwrap(eventsExpr);
        if (!ts.isArrayLiteralExpression(eu)) {
            problems.push(problemAt("PTS0002", eventsExpr, `${label} events must be an array literal`));
            return clipEvents;
        }
        for (const evEl of eu.elements) {
            const evObj = unwrap(evEl);
            if (!ts.isObjectLiteralExpression(evObj)) {
                problems.push(problemAt("PTS0002", evEl, `clip event in ${label} must be an object literal`));
                continue;
            }
            const evMap = objProps(evObj, problems, `clip event in ${label}`);
            const tExpr = evMap.get("time");
            const eExpr = evMap.get("event");
            const tVal = tExpr ? readNumber(tExpr) : null;
            if (tVal === null) {
                problems.push(problemAt("PTS0002", tExpr ?? evObj, `clip event in ${label} needs a constant numeric \`time\``));
                continue;
            }
            const evCls = eExpr ? resolveEventClass(unwrap(eExpr)) : undefined;
            if (!evCls || evCls.kind !== "event") {
                problems.push(problemAt("PTS0002", eExpr ?? evObj, `clip event in ${label} needs \`event\` naming a MatchEvent class`));
                continue;
            }
            const fVal = evMap.has("float") ? (readNumber(evMap.get("float")!) ?? 0) : 0;
            const iVal = evMap.has("int") ? Math.trunc(readNumber(evMap.get("int")!) ?? 0) : 0;
            const sVal = evMap.has("string") ? (readString(evMap.get("string")!) ?? "") : "";
            eventClasses.add(evCls);
            clipEvents.push({ time: tVal, function: evCls.name, float: fVal, int: iVal, string: sVal });
        }
        return clipEvents;
    };

    /** The motion that plays the clip `props` say, of the state at `node` or of a blend's child. */
    const bakeClipMotion = (
        li: number,
        label: string,
        idHint: string,
        props: Map<string, ts.Expression>,
        node: ts.Node,
        child: boolean,
    ): number => {
        const given = props.has("duration") ? (readNumber(props.get("duration")!) ?? 1) : null;
        const loop = props.has("loop") ? (readBool(props.get("loop")!) ?? child) : child;
        const called = props.has("clip") ? (readString(props.get("clip")!) ?? idHint) : idHint;
        const name = `C_${id}_${li}_${sanitizeIdent(idHint)}_${clips.length}`;
        const length = (duration: number) => duration > 0 ? duration : 0.001;
        const row = { name, called, length: length(given ?? 1), loop, events: parseClipEvents(props.get("events"), label) };
        const sampled = glbRig ? sampleGlbClip(glbRig, called, 60, given === null ? undefined : length(given), moves) : null;
        if (sampled) {
            const bytes = sampled.bytes.byteLength ? sampled.bytes : null;
            clips.push({
                row: { ...row, length: length(sampled.length), frames: sampled.frames, tracks: sampled.tracks, trackOf: sampled.trackOf,
                       ...(sampled.rooted ? { rooted: true } : {}),
                       ...(bytes ? { file: `clips/${name}.clip` } : {}) },
                bytes,
            });
        } else {
            if (glbRig && props.has("clip")) {
                problems.push(problemAt("PTS0002", props.get("clip")!, `clip "${called}" was not found in the controller's GLB/glTF animations`));
            } else if (glbRig && given === null) {
                const has = [...glbRig.clips.keys()].map(k => `"${k}"`);
                problems.push(problemAt("PTS0098", node, `${label} plays nothing: ` +
                    (child ? "it names no clip" : `the controller's \`clips\` file has no animation called "${called}"`) +
                    `. ${has.length ? `Name one with \`clip\` (${has.join(", ")})` : "Add the animation to the file"}, or give it a \`duration\` to only keep time`));
            }
            clips.push({ row, bytes: null });
        }
        motions.push({ clip: name });
        return motions.length - 1;
    };

    for (let li = 0; li < layersArr.elements.length; li++) {
        const layerEl = unwrap(layersArr.elements[li]!);
        if (!ts.isObjectLiteralExpression(layerEl)) {
            problems.push(problemAt("PTS0002", layerEl, "each AnimatorController layer must be an object literal"));
            continue;
        }
        const lmap = objProps(layerEl, problems, `layer ${li}`);
        const layerName = lmap.has("name") ? (readString(lmap.get("name")!) ?? (li === 0 ? "Base" : `Layer${li}`)) : (li === 0 ? "Base" : `Layer${li}`);
        const weight = lmap.has("weight") ? (readNumber(lmap.get("weight")!) ?? 1) : 1;
        let blending: "Override" | "Additive" = "Override";
        if (lmap.has("blending")) {
            const bstr = readString(lmap.get("blending")!);
            if (bstr === "additive") blending = "Additive";
            else if (bstr !== "override") {
                problems.push(problemAt("PTS0002", lmap.get("blending")!, `layer "${layerName}" blending must be "override" or "additive"`));
            }
        }

        const statesExpr = lmap.get("states");
        if (!statesExpr || !ts.isObjectLiteralExpression(unwrap(statesExpr))) {
            problems.push(problemAt("PTS0002", layerEl, `layer "${layerName}" requires a \`states\` object literal`));
            continue;
        }
        const smap = objProps(unwrap(statesExpr) as ts.ObjectLiteralExpression, problems, `layer "${layerName}" states`);
        if (smap.size === 0) {
            problems.push(problemAt("PTS0002", statesExpr, `layer "${layerName}" must declare at least one state`));
            continue;
        }

        const machineIdx = machines.length;
        const layerStateIndices = new Map<string, number>();
        const layerStates: (Row & { readonly transitions: Row[] })[] = [];

        for (const [sname, sexpr] of smap) {
            const su = unwrap(sexpr);
            if (!ts.isObjectLiteralExpression(su)) {
                problems.push(problemAt("PTS0002", sexpr, `state "${sname}" must be an object literal`));
                continue;
            }
            const props = objProps(su, problems, `state "${sname}"`);
            const speed = props.has("speed") ? (readNumber(props.get("speed")!) ?? 1) : 1;
            const tag = props.has("tag") ? (readString(props.get("tag")!) ?? "") : "";

            let stateMotionIdx: number;
            const blend1DExpr = props.get("blend1D");
            if (blend1DExpr) {
                if (props.has("clip")) {
                    problems.push(problemAt("PTS0002", props.get("clip")!, `state "${sname}" cannot set both \`clip\` and \`blend1D\``));
                }
                const bu = unwrap(blend1DExpr);
                if (!ts.isObjectLiteralExpression(bu)) {
                    problems.push(problemAt("PTS0002", blend1DExpr, `state "${sname}" \`blend1D\` must be an object literal { parameter, children }`));
                    continue;
                }
                const bmap = objProps(bu, problems, `state "${sname}" blend1D`);
                const pExpr = bmap.get("parameter");
                const pName = pExpr ? readString(pExpr) : null;
                const kind = pName !== null ? paramKinds.get(pName) : undefined;
                if (kind === undefined) {
                    problems.push(problemAt("PTS0002", pExpr ?? bu, `state "${sname}" blend1D names unknown parameter "${pName ?? ""}"`));
                    continue;
                }
                if (kind !== "Float") {
                    problems.push(problemAt("PTS0002", pExpr ?? bu, `state "${sname}" blend1D parameter "${pName}" must be a "float" parameter`));
                    continue;
                }
                const chExpr = bmap.get("children");
                const chu = chExpr ? unwrap(chExpr) : null;
                if (!chu || !ts.isArrayLiteralExpression(chu) || chu.elements.length === 0) {
                    problems.push(problemAt("PTS0002", chExpr ?? bu, `state "${sname}" blend1D requires a non-empty \`children\` array`));
                    continue;
                }
                const children: Row[] = [];
                for (let ci = 0; ci < chu.elements.length; ci++) {
                    const cel = unwrap(chu.elements[ci]!);
                    if (!ts.isObjectLiteralExpression(cel)) {
                        problems.push(problemAt("PTS0002", cel, `blend1D child ${ci} in state "${sname}" must be an object literal`));
                        continue;
                    }
                    const cmap = objProps(cel, problems, `blend1D child ${ci} in "${sname}"`);
                    const thrExpr = cmap.get("threshold");
                    const thr = thrExpr ? readNumber(thrExpr) : null;
                    if (thr === null) {
                        problems.push(problemAt("PTS0002", thrExpr ?? cel, `blend1D child ${ci} in state "${sname}" requires a constant numeric \`threshold\``));
                        continue;
                    }
                    const childSpeed = cmap.has("speed") ? (readNumber(cmap.get("speed")!) ?? 1) : 1;
                    const motion = bakeClipMotion(li, `blend1D child ${ci} of "${sname}"`, `${sname}_${ci}`, cmap, cel, true);
                    children.push({ motion, position: [thr, 0], timeScale: childSpeed });
                }
                if (children.length === 0) continue;
                stateMotionIdx = motions.length;
                motions.push({ kind: "Blend1D", parameterX: pName, children });
            } else {
                stateMotionIdx = bakeClipMotion(li, `state "${sname}"`, sname, props, su, false);
            }

            layerStateIndices.set(sname, states.length + layerStates.length);
            layerStates.push({ name: sname, tag, machine: machineIdx, motion: stateMotionIdx, speed, transitions: [] });
        }

        if (layerStates.length === 0) continue;

        let defaultState = states.length;
        if (lmap.has("initial")) {
            const initExpr = lmap.get("initial")!;
            const initName = readString(initExpr);
            if (!initName || !layerStateIndices.has(initName)) {
                problems.push(problemAt("PTS0002", initExpr, `layer "${layerName}" initial state "${initName ?? ""}" is not in \`states\``));
            } else {
                defaultState = layerStateIndices.get(initName)!;
            }
        }
        machines.push({ defaultState });

        const anys: Row[] = [];
        const trExpr = lmap.get("transitions");
        if (trExpr) {
            const trArr = unwrap(trExpr);
            if (!ts.isArrayLiteralExpression(trArr)) {
                problems.push(problemAt("PTS0002", trExpr, `layer "${layerName}" transitions must be an array literal`));
            } else {
                for (const trEl of trArr.elements) {
                    const trObj = unwrap(trEl);
                    if (!ts.isObjectLiteralExpression(trObj)) {
                        problems.push(problemAt("PTS0002", trEl, "each transition must be an object literal"));
                        continue;
                    }
                    const tmap = objProps(trObj, problems, `transition in layer "${layerName}"`);
                    const fromExpr = tmap.get("from");
                    const toExpr = tmap.get("to");
                    const fromName = fromExpr ? readString(fromExpr) : null;
                    const toName = toExpr ? readString(toExpr) : null;
                    if (!fromName) {
                        problems.push(problemAt("PTS0002", fromExpr ?? trObj, "transition requires a string `from` state name or \"*\""));
                        continue;
                    }
                    if (!toName) {
                        problems.push(problemAt("PTS0002", toExpr ?? trObj, "transition requires a string `to` state name or \"Exit\""));
                        continue;
                    }
                    const isAny = fromName === "*";
                    const fromIdx = isAny ? -1 : layerStateIndices.get(fromName);
                    if (!isAny && fromIdx === undefined) {
                        problems.push(problemAt("PTS0002", fromExpr!, `transition \`from\` state "${fromName}" does not exist in layer "${layerName}"`));
                        continue;
                    }
                    let destIdx = layerStateIndices.get(toName) ?? -1;
                    let isExit = false;
                    if (destIdx < 0) {
                        if (toName === "Exit") isExit = true;
                        else {
                            problems.push(problemAt("PTS0002", toExpr!, `transition \`to\` state "${toName}" does not exist in layer "${layerName}"`));
                            continue;
                        }
                    }

                    const conditions: Row[] = [];
                    const whenExpr = tmap.get("when");
                    if (whenExpr) {
                        const wu = unwrap(whenExpr);
                        if (!ts.isArrayLiteralExpression(wu)) {
                            problems.push(problemAt("PTS0002", whenExpr, "transition `when` must be an array of conditions"));
                        } else {
                            for (const cEl of wu.elements) {
                                const cu = unwrap(cEl);
                                const strCond = readString(cu);
                                if (strCond !== null) {
                                    const neg = strCond.startsWith("!");
                                    const pname = neg ? strCond.slice(1).trim() : strCond.trim();
                                    if (!paramKinds.has(pname)) {
                                        problems.push(problemAt("PTS0002", cEl, `transition condition names unknown parameter "${pname}"`));
                                        continue;
                                    }
                                    conditions.push({ mode: neg ? "IfNot" : "If", parameter: pname });
                                } else if (ts.isArrayLiteralExpression(cu) && cu.elements.length === 3) {
                                    const pname = readString(cu.elements[0]!);
                                    const op = readString(cu.elements[1]!);
                                    const bVal = readBool(cu.elements[2]!);
                                    const nVal = readNumber(cu.elements[2]!);
                                    if (pname === null || !paramKinds.has(pname)) {
                                        problems.push(problemAt("PTS0002", cu.elements[0]!, `transition condition names unknown parameter "${pname ?? ""}"`));
                                        continue;
                                    }
                                    if (bVal !== null && (op === "==" || op === "!=")) {
                                        const truthy = op === "==" ? bVal : !bVal;
                                        conditions.push({ mode: truthy ? "If" : "IfNot", parameter: pname });
                                        continue;
                                    }
                                    const thr = bVal !== null ? (bVal ? 1 : 0) : nVal;
                                    if (thr === null) {
                                        problems.push(problemAt("PTS0002", cu.elements[2]!, "transition condition threshold must be a constant number or boolean"));
                                        continue;
                                    }
                                    const opMap: Record<string, string> = {
                                        ">": "Greater",
                                        ">=": "GreaterOrEqual",
                                        "<": "Less",
                                        "<=": "LessOrEqual",
                                        "==": "Equals",
                                        "!=": "NotEqual",
                                    };
                                    const mode = op ? opMap[op] : undefined;
                                    if (!mode) {
                                        problems.push(problemAt("PTS0002", cu.elements[1]!, `unknown condition operator "${op ?? ""}". Use >, >=, <, <=, == or !=`));
                                        continue;
                                    }
                                    conditions.push({ mode, parameter: pname, threshold: thr });
                                } else {
                                    problems.push(problemAt("PTS0002", cEl, `transition condition must be "param", "!param", or ["param", op, value]`));
                                }
                            }
                        }
                    }

                    const hasExitTime = tmap.has("exitTime");
                    const exitTime = hasExitTime ? (readNumber(tmap.get("exitTime")!) ?? 1) : 0;
                    const duration = tmap.has("duration") ? (readNumber(tmap.get("duration")!) ?? 0) : 0;
                    const fixedDuration = tmap.has("fixedDuration") ? (readBool(tmap.get("fixedDuration")!) ?? true) : true;
                    const offset = tmap.has("offset") ? (readNumber(tmap.get("offset")!) ?? 0) : 0;
                    const canToSelf = tmap.has("canTransitionToSelf")
                        ? (readBool(tmap.get("canTransitionToSelf")!) ?? !isAny)
                        : !isAny;
                    const trName = tmap.has("name") ? (readString(tmap.get("name")!) ?? "") : "";

                    const tr: Row = {
                        ...(isExit ? { exit: true } : { destination: destIdx }), conditions, hasExitTime, exitTime, fixedDuration, duration, offset,
                        canTransitionToSelf: canToSelf, name: trName,
                    };
                    (isAny ? anys : layerStates[fromIdx! - states.length]!.transitions).push(tr);
                }
            }
        }

        states.push(...layerStates);
        layers.push({ name: layerName, weight, blending, machine: machineIdx, anys });
    }

    if (layers.length === 0) return null;
    if (moves && !clips.some(c => c.row["rooted"])) {
        problems.push(problemAt("PTS0098", decl.name, `${name} is played with \`applyRootMotion\`, and ` + (glbRig
            ? `none of its clips moves its first bone, "${glbRig.bones[0]?.name ?? ""}", so nothing would move. Play clips that walk by that bone, or leave \`applyRootMotion\` false`
            : "has no `clips` file to take the motion from, so nothing would move. Give it one, or leave `applyRootMotion` false")));
    }

    const purrName = `K_${id}`;
    return {
        name,
        purrName,
        node: decl,
        sources: glbRig?.sources ?? [],
        row: {
            name: purrName, called: name, parameters, layers, machines, states, motions,
            bones: (glbRig?.bones ?? []).map(b => ({ name: b.name, parent: b.parent, position: b.pos, rotation: b.rot, scale: b.scale })),
        },
        clips,
        events: [...eventClasses],
    };
}

/** Its simulated classes, and those above them: an entity's animator is all of theirs. */
export function animatedClasses(ent: SimEntity): string[] {
    const names = new Set<string>();
    for (const slot of ent.slots) {
        for (let cls = slot.kind === "simulated" ? slot.cls : null; cls; cls = cls.base) names.add(cls.name);
    }
    return [...names];
}

const FILE = "animators.purrbake";

/**
 * The files purr bakes a game's animators from, by their paths beside its game.purr: animators.purrbake, where each
 * thing it names is (its map) and the clips' samples. None for a game with no controller.
 */
export function animatorAssets(controllers: readonly SimAnimatorController[],
                               players: ReadonlyMap<string, ReadonlySet<string>>, uses: readonly AnimatorUse[]): Map<string, Uint8Array> {
    const assets = new Map<string, Uint8Array>();
    if (!controllers.length) return assets;
    // Places are in the map alone: a line added above a controller isn't another game
    const places: string[] = [];
    const at = (node: ts.Node): number => {
        const from = originOf(node);
        return places.push(`${places.length + 1}\t${from.file}\t${from.line}\t${from.column}`);
    };
    for (const { row, bytes } of controllers.flatMap(c => c.clips)) if (bytes) assets.set(`clips/${row.name}.clip`, bytes);
    const spoken = { text: "string" } as Record<string, string>;
    const baked = {
        purrbake: 1,
        host: "web",
        animators: {
            controllers: controllers.map(c => ({ ...c.row, at: at(c.node) })),
            clips: controllers.flatMap(c => c.clips.map(clip => clip.row)),
            clipEvents: [...new Set(controllers.flatMap(c => c.events))].map(cls => ({
                function: cls.name, type: cls.name, fields: cls.fields.map(f => ({ name: f.purr, type: spoken[f.type.k] ?? f.type.k })),
            })),
            players: [...players].map(([controller, classes]) => ({ controller, classes: [...classes].sort() })),
            uses: uses.map(({ node, ...use }) => ({ ...use, at: at(node) })),
        },
    };
    const text = (is: string) => new TextEncoder().encode(is);
    assets.set(FILE, text(JSON.stringify(baked, null, 1) + "\n"));
    assets.set(`${FILE}.map`, text(places.join("\n") + "\n"));
    return assets;
}
