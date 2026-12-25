// Zero-dependency glTF 2.0 / .glb skeleton & animation track sampler -> PURRCLIP binary bytes.

import { existsSync, readFileSync } from "node:fs";
import { dirname, resolve } from "node:path";

export interface GlbBone {
    readonly parent: number;
    readonly name: string;
    readonly pos: readonly [number, number, number];
    readonly rot: readonly [number, number, number, number];
    readonly scale: readonly [number, number, number];
}

interface ChannelData {
    readonly times: Float32Array;
    readonly values: Float32Array;
    readonly stride: number; // 3 for translation/scale, 4 for rotation
    readonly interpolation: "LINEAR" | "STEP" | "CUBICSPLINE";
}

interface GlbClipData {
    readonly name: string;
    readonly length: number;
    readonly pos: Map<number, ChannelData>;
    readonly rot: Map<number, ChannelData>;
    readonly scale: Map<number, ChannelData>;
}

type Vec3 = readonly [number, number, number];
type Quat = readonly [number, number, number, number];

export interface GlbRig {
    readonly sources: readonly string[];
    /** Where what's above its first bone puts it in the model: the bone's parents aren't bones. */
    readonly above: { readonly pos: Vec3; readonly rot: Quat; readonly scale: Vec3 };
    readonly bones: readonly GlbBone[];
    readonly clips: ReadonlyMap<string, GlbClipData>;
}

/** A clip's samples, the first at its start and the last at its end. */
export interface SampledClip {
    readonly length: number;
    readonly frames: number;
    readonly tracks: number;
    readonly trackOf: readonly number[];
    /** Whether how far the object goes follows the poses: its root motion. */
    readonly rooted: boolean;
    readonly bytes: Uint8Array;
}

interface GltfAccessor {
    bufferView?: number;
    byteOffset?: number;
    componentType: number;
    count: number;
    type: string;
}

interface GltfBufferView {
    buffer: number;
    byteOffset?: number;
    byteLength: number;
    byteStride?: number;
}

interface GltfNode {
    name?: string;
    children?: number[];
    translation?: number[];
    rotation?: number[];
    scale?: number[];
    matrix?: number[];
}

interface GltfAnimChannel {
    sampler: number;
    target: { node?: number; path: string };
}

interface GltfAnimSampler {
    input: number;
    output: number;
    interpolation?: string;
}

interface GltfAnimation {
    name?: string;
    channels?: GltfAnimChannel[];
    samplers?: GltfAnimSampler[];
}

interface GltfJson {
    buffers?: { uri?: string; byteLength: number }[];
    bufferViews?: GltfBufferView[];
    accessors?: GltfAccessor[];
    nodes?: GltfNode[];
    skins?: { joints: number[] }[];
    animations?: GltfAnimation[];
}

const COMP_TYPE_FLOAT = 5126;

function componentCount(type: string): number {
    switch (type) {
    case "SCALAR": return 1;
    case "VEC2": return 2;
    case "VEC3": return 3;
    case "VEC4": return 4;
    case "MAT4": return 16;
    default: return 0;
    }
}

function normalizeQuat(x: number, y: number, z: number, w: number): [number, number, number, number] {
    const len = Math.hypot(x, y, z, w);
    if (len > 1e-12) return [x / len, y / len, z / len, w / len];
    return [0, 0, 0, 1];
}

function mul(a: Quat, b: Quat): Quat {
    return [a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
        a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]];
}

function inverse(q: Quat): Quat {
    return [-q[0], -q[1], -q[2], q[3]];
}

function rotate(q: Quat, v: Vec3): Vec3 {
    const [x, y, z] = mul(mul(q, [v[0], v[1], v[2], 0]), inverse(q));
    return [x, y, z];
}

function decomposeMat4(m: readonly number[]): {
    pos: [number, number, number];
    rot: [number, number, number, number];
    scale: [number, number, number];
} {
    const tx = m[12] ?? 0, ty = m[13] ?? 0, tz = m[14] ?? 0;
    let sx = Math.hypot(m[0] ?? 1, m[1] ?? 0, m[2] ?? 0);
    let sy = Math.hypot(m[4] ?? 0, m[5] ?? 1, m[6] ?? 0);
    let sz = Math.hypot(m[8] ?? 0, m[9] ?? 0, m[10] ?? 1);
    const det =
        (m[0] ?? 1) * ((m[5] ?? 1) * (m[10] ?? 1) - (m[6] ?? 0) * (m[9] ?? 0)) -
        (m[4] ?? 0) * ((m[1] ?? 0) * (m[10] ?? 1) - (m[2] ?? 0) * (m[9] ?? 0)) +
        (m[8] ?? 0) * ((m[1] ?? 0) * (m[6] ?? 0) - (m[2] ?? 0) * (m[5] ?? 1));
    if (det < 0) sx = -sx;
    const invX = sx !== 0 ? 1 / sx : 0;
    const invY = sy !== 0 ? 1 / sy : 0;
    const invZ = sz !== 0 ? 1 / sz : 0;
    const r00 = (m[0] ?? 1) * invX, r10 = (m[1] ?? 0) * invX, r20 = (m[2] ?? 0) * invX;
    const r01 = (m[4] ?? 0) * invY, r11 = (m[5] ?? 1) * invY, r21 = (m[6] ?? 0) * invY;
    const r02 = (m[8] ?? 0) * invZ, r12 = (m[9] ?? 0) * invZ, r22 = (m[10] ?? 1) * invZ;
    const trace = r00 + r11 + r22;
    let qx = 0, qy = 0, qz = 0, qw = 1;
    if (trace > 0) {
        const s = 0.5 / Math.sqrt(trace + 1);
        qw = 0.25 / s; qx = (r21 - r12) * s; qy = (r02 - r20) * s; qz = (r10 - r01) * s;
    } else if (r00 > r11 && r00 > r22) {
        const s = 2 * Math.sqrt(1 + r00 - r11 - r22);
        qw = (r21 - r12) / s; qx = 0.25 * s; qy = (r01 + r10) / s; qz = (r02 + r20) / s;
    } else if (r11 > r22) {
        const s = 2 * Math.sqrt(1 + r11 - r00 - r22);
        qw = (r02 - r20) / s; qx = (r01 + r10) / s; qy = 0.25 * s; qz = (r12 + r21) / s;
    } else {
        const s = 2 * Math.sqrt(1 + r22 - r00 - r11);
        qw = (r10 - r01) / s; qx = (r02 + r20) / s; qy = (r12 + r21) / s; qz = 0.25 * s;
    }
    return { pos: [tx, ty, tz], rot: normalizeQuat(qx, qy, qz, qw), scale: [sx, sy, sz] };
}

function readAccessorFloats(
    gltf: GltfJson,
    buffers: readonly Uint8Array[],
    accessorIndex: number,
): Float32Array | null {
    const acc = gltf.accessors?.[accessorIndex];
    if (!acc || acc.bufferView === undefined || acc.componentType !== COMP_TYPE_FLOAT) return null;
    const bv = gltf.bufferViews?.[acc.bufferView];
    if (!bv) return null;
    const buf = buffers[bv.buffer];
    if (!buf) return null;
    const comps = componentCount(acc.type);
    if (comps <= 0) return null;
    const stride = bv.byteStride ?? comps * 4;
    if (!Number.isSafeInteger(acc.count) || acc.count < 1 || !Number.isSafeInteger(stride) || stride < comps * 4
        || !Number.isSafeInteger(bv.byteLength) || bv.byteLength < 0 || (acc.byteOffset ?? 0) < 0
        || (acc.byteOffset ?? 0) + (acc.count - 1) * stride + comps * 4 > bv.byteLength) return null;
    const base = (bv.byteOffset ?? 0) + (acc.byteOffset ?? 0);
    if (base < 0 || base + (acc.count - 1) * stride + comps * 4 > buf.byteLength) return null;
    const dv = new DataView(buf.buffer, buf.byteOffset, buf.byteLength);
    const out = new Float32Array(acc.count * comps);
    for (let i = 0; i < acc.count; i++) {
        const off = base + i * stride;
        for (let c = 0; c < comps; c++) {
            out[i * comps + c] = dv.getFloat32(off + c * 4, true);
        }
    }
    return out;
}

export function loadGlbRig(filePath: string): GlbRig | { error: string } {
    if (!existsSync(filePath)) return { error: `clip file not found: ${filePath}` };
    const raw = readFileSync(filePath);
    let gltf: GltfJson;
    const buffers: Uint8Array[] = [];
    const sources = [filePath];
    const baseDir = dirname(filePath);

    if (raw.byteLength >= 12 && raw.readUInt32LE(0) === 0x46546C67) {
        // Binary .glb container
        const version = raw.readUInt32LE(4);
        if (version !== 2) return { error: `unsupported GLB version ${version} in ${filePath}` };
        let offset = 12;
        let jsonText: string | null = null;
        let binChunk: Uint8Array | null = null;
        while (offset + 8 <= raw.byteLength) {
            const chunkLen = raw.readUInt32LE(offset);
            const chunkType = raw.readUInt32LE(offset + 4);
            offset += 8;
            if (offset + chunkLen > raw.byteLength) break;
            if (chunkType === 0x4E4F534A && jsonText === null) {
                jsonText = new TextDecoder().decode(raw.subarray(offset, offset + chunkLen));
            } else if (chunkType === 0x004E4942 && binChunk === null) {
                binChunk = new Uint8Array(raw.buffer, raw.byteOffset + offset, chunkLen);
            }
            offset += chunkLen;
        }
        if (!jsonText) return { error: `GLB missing JSON chunk: ${filePath}` };
        try {
            gltf = JSON.parse(jsonText) as GltfJson;
        } catch (e) {
            return { error: `invalid GLB JSON in ${filePath}: ${String(e)}` };
        }
        if (binChunk) buffers.push(binChunk);
    } else {
        // Plain .gltf JSON file
        try {
            gltf = JSON.parse(raw.toString("utf8")) as GltfJson;
        } catch (e) {
            return { error: `invalid glTF JSON in ${filePath}: ${String(e)}` };
        }
        for (const b of gltf.buffers ?? []) {
            if (!b.uri) {
                buffers.push(new Uint8Array(0));
            } else if (b.uri.startsWith("data:")) {
                const comma = b.uri.indexOf(",");
                buffers.push(comma >= 0 ? Buffer.from(b.uri.slice(comma + 1), "base64") : new Uint8Array(0));
            } else {
                const binPath = resolve(baseDir, b.uri);
                sources.push(binPath);
                if (!existsSync(binPath)) return { error: `glTF buffer not found: ${binPath}` };
                buffers.push(readFileSync(binPath));
            }
        }
    }

    const nodes = gltf.nodes ?? [];
    const parentOf = new Map<number, number>();
    for (let i = 0; i < nodes.length; i++) {
        for (const ch of nodes[i]?.children ?? []) {
            parentOf.set(ch, i);
        }
    }

    // Collect bone node indices: prefer skin joints, otherwise all animated nodes + their ancestors.
    const boneSet = new Set<number>();
    if (gltf.skins && gltf.skins.length > 0 && gltf.skins[0]!.joints.length > 0) {
        for (const j of gltf.skins[0]!.joints) boneSet.add(j);
    } else {
        for (const anim of gltf.animations ?? []) {
            for (const ch of anim.channels ?? []) {
                if (ch.target.node === undefined) continue;
                let cur: number | undefined = ch.target.node;
                while (cur !== undefined && !boneSet.has(cur)) {
                    boneSet.add(cur);
                    cur = parentOf.get(cur);
                }
            }
        }
    }

    const placeOf = (nd: GltfNode): { pos: Vec3; rot: Quat; scale: Vec3 } => {
        if (nd.matrix?.length === 16) return decomposeMat4(nd.matrix);
        const { translation: t, rotation: r, scale: s } = nd;
        return {
            pos: t && t.length >= 3 ? [t[0]!, t[1]!, t[2]!] : [0, 0, 0],
            rot: r && r.length >= 4 ? normalizeQuat(r[0]!, r[1]!, r[2]!, r[3]!) : [0, 0, 0, 1],
            scale: s && s.length >= 3 ? [s[0]!, s[1]!, s[2]!] : [1, 1, 1],
        };
    };

    // Order bones parent-first (required by packages/animator)
    const nodeToBone = new Map<number, number>();
    const bones: GlbBone[] = [];
    let remaining = [...boneSet];
    let guard = remaining.length + 1;
    while (remaining.length > 0 && guard-- > 0) {
        const next: number[] = [];
        for (const ni of remaining) {
            const p = parentOf.get(ni);
            const pInRig = p !== undefined && boneSet.has(p);
            if (!pInRig || nodeToBone.has(p!)) {
                const nd = nodes[ni] ?? {};
                nodeToBone.set(ni, bones.length);
                bones.push({
                    parent: pInRig ? nodeToBone.get(p!)! : -1,
                    name: nd.name && nd.name.length > 0 ? nd.name : `Bone_${ni}`,
                    ...placeOf(nd),
                });
            } else {
                next.push(ni);
            }
        }
        if (next.length === remaining.length) return { error: `cyclic bone hierarchy in ${filePath}` };
        remaining = next;
    }

    // What the first bone's parents that aren't bones do to where it is
    let above: GlbRig["above"] = { pos: [0, 0, 0], rot: [0, 0, 0, 1], scale: [1, 1, 1] };
    const first = [...nodeToBone].find(([, bone]) => bone === 0)?.[0];
    for (let up = first === undefined ? undefined : parentOf.get(first), left = nodes.length; up !== undefined && left > 0; up = parentOf.get(up), left--) {
        const { pos, rot, scale } = placeOf(nodes[up] ?? {});
        const turned = rotate(rot, [scale[0] * above.pos[0], scale[1] * above.pos[1], scale[2] * above.pos[2]]);
        above = {
            pos: [pos[0] + turned[0], pos[1] + turned[1], pos[2] + turned[2]],
            rot: mul(rot, above.rot),
            scale: [scale[0] * above.scale[0], scale[1] * above.scale[1], scale[2] * above.scale[2]],
        };
    }

    // Parse animation clips
    const clips = new Map<string, GlbClipData>();
    const animList = gltf.animations ?? [];
    for (let ai = 0; ai < animList.length; ai++) {
        const anim = animList[ai]!;
        const name = anim.name && anim.name.length > 0 ? anim.name : `Clip_${ai}`;
        const pos = new Map<number, ChannelData>();
        const rot = new Map<number, ChannelData>();
        const scale = new Map<number, ChannelData>();
        let maxTime = 0;
        for (const ch of anim.channels ?? []) {
            if (ch.target.node === undefined) continue;
            const bi = nodeToBone.get(ch.target.node);
            if (bi === undefined) continue;
            if (!["translation", "rotation", "scale"].includes(ch.target.path)) continue;
            const smp = anim.samplers?.[ch.sampler];
            if (!smp) return { error: `animation "${name}" has no sampler ${ch.sampler}` };
            const times = readAccessorFloats(gltf, buffers, smp.input);
            const values = readAccessorFloats(gltf, buffers, smp.output);
            const stride = ch.target.path === "rotation" ? 4 : 3;
            if (!times || !values || gltf.accessors?.[smp.input]?.type !== "SCALAR"
                || gltf.accessors?.[smp.output]?.type !== `VEC${stride}`
                || values.length !== times.length * stride * (smp.interpolation === "CUBICSPLINE" ? 3 : 1)
                || !times.every((t, i) => Number.isFinite(t) && t >= 0 && (!i || t > times[i - 1]!))
                || !values.every(Number.isFinite)) {
                return { error: `animation "${name}" needs increasing float times and matching float VEC${stride} ${ch.target.path} keys` };
            }
            const lastT = times[times.length - 1] ?? 0;
            if (lastT > maxTime) maxTime = lastT;
            const interp = smp.interpolation === "STEP" || smp.interpolation === "CUBICSPLINE"
                ? smp.interpolation : "LINEAR";
            if (ch.target.path === "translation") {
                pos.set(bi, { times, values, stride: 3, interpolation: interp });
            } else if (ch.target.path === "rotation") {
                rot.set(bi, { times, values, stride: 4, interpolation: interp });
            } else if (ch.target.path === "scale") {
                scale.set(bi, { times, values, stride: 3, interpolation: interp });
            }
        }
        clips.set(name, { name, length: maxTime > 0 ? maxTime : 0.001, pos, rot, scale });
    }

    return { bones, clips, sources, above };
}

function sampleChannel(ch: ChannelData, t: number, out: number[]): void {
    const { times, values, stride, interpolation } = ch;
    const n = times.length;
    const valOffset = (idx: number): number =>
        interpolation === "CUBICSPLINE" ? (idx * 3 + 1) * stride : idx * stride;

    if (n === 1 || t <= times[0]!) {
        const o = valOffset(0);
        for (let c = 0; c < stride; c++) out[c] = values[o + c] ?? 0;
        return;
    }
    if (t >= times[n - 1]!) {
        const o = valOffset(n - 1);
        for (let c = 0; c < stride; c++) out[c] = values[o + c] ?? 0;
        return;
    }
    let lo = 0, hi = n - 1;
    while (lo + 1 < hi) {
        const mid = (lo + hi) >> 1;
        if (times[mid]! <= t) lo = mid;
        else hi = mid;
    }
    const t0 = times[lo]!, t1 = times[hi]!;
    if (interpolation === "STEP" || t1 <= t0) {
        const o = valOffset(lo);
        for (let c = 0; c < stride; c++) out[c] = values[o + c] ?? 0;
        return;
    }
    const u = (t - t0) / (t1 - t0);
    if (interpolation === "CUBICSPLINE") {
        const dt = t1 - t0;
        const u2 = u * u, u3 = u2 * u;
        const h00 = 2 * u3 - 3 * u2 + 1;
        const h10 = u3 - 2 * u2 + u;
        const h01 = -2 * u3 + 3 * u2;
        const h11 = u3 - u2;
        const p0 = (lo * 3 + 1) * stride;
        const b0 = (lo * 3 + 2) * stride;
        const a1 = (hi * 3 + 0) * stride;
        const p1 = (hi * 3 + 1) * stride;
        for (let c = 0; c < stride; c++) {
            out[c] = h00 * values[p0 + c]! + h10 * dt * values[b0 + c]! + h01 * values[p1 + c]! + h11 * dt * values[a1 + c]!;
        }
        return;
    }
    const o0 = lo * stride, o1 = hi * stride;
    if (stride === 4) {
        // Shortest-arc quaternion slerp
        const ax = values[o0]!, ay = values[o0 + 1]!, az = values[o0 + 2]!, aw = values[o0 + 3]!;
        let bx = values[o1]!, by = values[o1 + 1]!, bz = values[o1 + 2]!, bw = values[o1 + 3]!;
        let dot = ax * bx + ay * by + az * bz + aw * bw;
        if (dot < 0) { dot = -dot; bx = -bx; by = -by; bz = -bz; bw = -bw; }
        let s0 = 1 - u, s1 = u;
        if (dot < 0.9995) {
            const theta = Math.acos(Math.min(1, dot));
            const sinT = Math.sin(theta);
            s0 = Math.sin((1 - u) * theta) / sinT;
            s1 = Math.sin(u * theta) / sinT;
        }
        const q = normalizeQuat(ax * s0 + bx * s1, ay * s0 + by * s1, az * s0 + bz * s1, aw * s0 + bw * s1);
        out[0] = q[0]; out[1] = q[1]; out[2] = q[2]; out[3] = q[3];
        return;
    }
    for (let c = 0; c < stride; c++) {
        out[c] = values[o0 + c]! * (1 - u) + values[o1 + c]! * u;
    }
}

/**
 * An animation's poses, `rate` a second or more: evenly from its start to its end, which the last is at however long it
 * is. `length` seconds of it where given: past its own end it stays in its last pose.
 *
 * With `moves`, how the first bone goes along the ground and turns about up is the object's root motion, and is taken out
 * of its pose: the bone stays over its object, which goes as the bone did. How it bobs and leans stays the pose's.
 */
export function sampleGlbClip(rig: GlbRig, clipName: string, rate = 60, length?: number, moves = false): SampledClip | null {
    const clip = rig.clips.get(clipName);
    if (!clip) return null;
    const seconds = length ?? clip.length;
    const trackOf: number[] = [];
    const movedBones: number[] = [];
    for (let bi = 0; bi < rig.bones.length; bi++) {
        if (clip.pos.has(bi) || clip.rot.has(bi) || clip.scale.has(bi)) {
            trackOf.push(movedBones.length);
            movedBones.push(bi);
        } else {
            trackOf.push(-1);
        }
    }
    if (movedBones.length === 0) {
        return { length: seconds, frames: 0, tracks: 0, trackOf: [], rooted: false, bytes: new Uint8Array(0) };
    }
    const rooted = moves && (clip.pos.has(0) || clip.rot.has(0));
    const frames = Math.max(2, Math.ceil(seconds * rate - 1e-6) + 1);
    const tracks = movedBones.length;
    const buf = new Uint8Array(24 + frames * (tracks * 10 + (rooted ? 7 : 0)) * 4);
    const dv = new DataView(buf.buffer);
    const magic = "PURRCLIP";
    for (let i = 0; i < 8; i++) buf[i] = magic.charCodeAt(i);
    dv.setUint32(8, 1, true);
    dv.setUint32(12, tracks, true);
    dv.setUint32(16, frames, true);
    dv.setUint32(20, rooted ? 1 : 0, true);

    // How far the object has gone at a frame, from the clip's start
    const { above } = rig;
    let gone = 24 + frames * tracks * 40;
    let from: { at: Vec3; back: Quat } | null = null;
    const goes = (pos: number[], rot: number[]): void => {
        const turn = rotate(above.rot, [above.scale[0] * pos[0]!, above.scale[1] * pos[1]!, above.scale[2] * pos[2]!]);
        const at: Vec3 = [above.pos[0] + turn[0], above.pos[1] + turn[1], above.pos[2] + turn[2]];
        const its = mul(above.rot, [rot[0]!, rot[1]!, rot[2]!, rot[3]!]);
        from ??= { at, back: inverse(its) };
        const turned = mul(its, from.back);
        const yaw = normalizeQuat(0, turned[1], 0, turned[3]);
        const start = rotate(yaw, from.at);
        const x = at[0] - start[0], z = at[2] - start[2];
        for (const v of [x, 0, z, ...yaw]) { dv.setFloat32(gone, v, true); gone += 4; }
        // The bone as it is over an object that went there: under its parents, which the object carries
        const over = rotate(inverse(yaw), [at[0] - x, at[1], at[2] - z]);
        const under = rotate(inverse(above.rot), [over[0] - above.pos[0], over[1] - above.pos[1], over[2] - above.pos[2]]);
        const left = mul(inverse(above.rot), mul(inverse(yaw), its));
        for (let c = 0; c < 3; c++) pos[c] = above.scale[c] ? under[c]! / above.scale[c]! : 0;
        for (let c = 0; c < 4; c++) rot[c] = left[c]!;
    };

    const pBuf = [0, 0, 0];
    const rBuf = [0, 0, 0, 1];
    const sBuf = [1, 1, 1];
    let off = 24;
    for (let f = 0; f < frames; f++) {
        const tm = Math.min(seconds * f / (frames - 1), clip.length);
        for (const bi of movedBones) {
            const rest = rig.bones[bi]!;
            const pc = clip.pos.get(bi);
            if (pc) sampleChannel(pc, tm, pBuf);
            else { pBuf[0] = rest.pos[0]; pBuf[1] = rest.pos[1]; pBuf[2] = rest.pos[2]; }

            const rc = clip.rot.get(bi);
            if (rc) {
                sampleChannel(rc, tm, rBuf);
                const q = normalizeQuat(rBuf[0]!, rBuf[1]!, rBuf[2]!, rBuf[3]!);
                rBuf[0] = q[0]; rBuf[1] = q[1]; rBuf[2] = q[2]; rBuf[3] = q[3];
            } else {
                rBuf[0] = rest.rot[0]; rBuf[1] = rest.rot[1]; rBuf[2] = rest.rot[2]; rBuf[3] = rest.rot[3];
            }

            const sc = clip.scale.get(bi);
            if (sc) sampleChannel(sc, tm, sBuf);
            else { sBuf[0] = rest.scale[0]; sBuf[1] = rest.scale[1]; sBuf[2] = rest.scale[2]; }

            if (rooted && bi === 0) goes(pBuf, rBuf);
            dv.setFloat32(off, pBuf[0]!, true); off += 4;
            dv.setFloat32(off, pBuf[1]!, true); off += 4;
            dv.setFloat32(off, pBuf[2]!, true); off += 4;
            dv.setFloat32(off, rBuf[0]!, true); off += 4;
            dv.setFloat32(off, rBuf[1]!, true); off += 4;
            dv.setFloat32(off, rBuf[2]!, true); off += 4;
            dv.setFloat32(off, rBuf[3]!, true); off += 4;
            dv.setFloat32(off, sBuf[0]!, true); off += 4;
            dv.setFloat32(off, sBuf[1]!, true); off += 4;
            dv.setFloat32(off, sBuf[2]!, true); off += 4;
        }
    }
    return { length: seconds, frames, tracks, trackOf, rooted, bytes: buf };
}
