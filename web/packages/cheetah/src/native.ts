import { PurrError } from "./errors.js";
import type { NativeSlot } from "./page.js";
import { nativeProgram } from "./simulation.js";
import type { Game } from "./types.js";

interface Entry { method: string; name: string; args: string[]; result: string }
type Value = number | boolean | Float32Array | Int32Array;

function idOf(name: string): number {
    let h = 2166136261;
    for (const byte of new TextEncoder().encode(name)) h = Math.imul(h ^ byte, 16777619);
    return h;
}

function shape(type: string): number {
    return type === "bool" ? 1 : type === "int" || type === "List<int>" ? 3 : 5;
}

/** Installed once per class before any page code calls it. See purr/native.h for the shared layout. */
export async function bindNative(target: Function, game: Game, entries: Entry[]): Promise<void> {
    const host = await nativeProgram(game);
    for (const { method, name, args, result } of entries) {
        const id = idOf(name);
        const types = [result, ...args];
        // The result's number and each argument's, in one place that every call uses again: a compiled method calls none of the page's
        const numbers = new DataView(new ArrayBuffer(types.length * 4));
        const slots = types.map((type, i): NativeSlot => type === "void" ? { data: null, count: 0, stride: 0, shape: 0 } : {
            data: type.startsWith("List<") ? null : new Uint8Array(numbers.buffer, i * 4, type === "bool" ? 1 : 4),
            count: -1, stride: type === "bool" ? 1 : 4, shape: shape(type),
        });
        const fail = () => new PurrError("PWB0020", `@native ${name} is missing or has different arguments. Check the call and rebuild the game.`);
        Object.defineProperty(target, method, { configurable: true, writable: true, value(...values: Value[]) {
            if (values.length !== args.length) throw fail();
            for (let i = 0; i < args.length; i++) {
                const v = values[i]!, type = args[i]!;
                if (type === "List<float>" ? !(v instanceof Float32Array) :
                    type === "List<int>" ? !(v instanceof Int32Array) :
                    type === "bool" ? typeof v !== "boolean" : typeof v !== "number" ||
                    type === "int" && (v | 0) !== v) throw fail();
                if (typeof v === "object") {
                    slots[i + 1]!.data = new Uint8Array(v.buffer, v.byteOffset, v.byteLength);
                    slots[i + 1]!.count = v.length;
                } else if (type === "float") numbers.setFloat32(i * 4 + 4, Number(v), true);
                else numbers.setInt32(i * 4 + 4, Number(v), true);
            }
            const ran = host.native(id, slots);
            for (let i = 0; i < args.length; i++) if (typeof values[i] === "object") slots[i + 1]!.data = null; // Not kept alive by this
            if (ran === -2) throw new PurrError("PWB0020", `@native ${name} was passed more than 64 MiB. Pass smaller buffers, a call each.`);
            if (ran === -3) throw new PurrError("PWB0005", `@native ${name} can't run: ${host.failure()!.message}`);
            if (ran !== 1) throw fail();
            if (result === "bool") return !!numbers.getUint8(0);
            if (result === "int") return numbers.getInt32(0, true);
            if (result === "float") return numbers.getFloat32(0, true);
        } });
    }
}
