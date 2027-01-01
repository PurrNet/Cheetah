// How large a game's pictures are, as its files have them: what `this.load.image("hero", "hero.png")` loads, and a frame of a sheet
// or of an atlas. An Arcade body is as large as its picture, where no line says otherwise.

import { existsSync, readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import ts from "@typescript/typescript6";
import type { Calls } from "./calls.js";
import type { Constants } from "./constants.js";
import { bare } from "./draws.js";

export type Size = readonly [wide: number, high: number];

/** Where a project keeps what its page loads, from its folder on. */
const FOLDERS = ["public", "", "static", "src", "assets", "dist"];

/** What a line of a loader, or a part of a pack, loads. */
interface Load {
    readonly type: string;
    readonly url?: string;
    readonly atlas?: string;
    readonly frame?: Size;
    /** What goes before its paths: `this.load.setPath("assets")`. */
    readonly before: readonly string[];
    /** The folder of the script, for what it imports: `import hero from "./hero.png"`. */
    readonly from?: string;
}

export class Pictures {
    private loads: Map<string, Load> | undefined;
    private readonly sizes = new Map<string, Size | null>();

    constructor(private readonly checker: ts.TypeChecker, private readonly calls: Calls, private readonly constants: Constants, private readonly root: string) {}

    /** The size of the picture `key`, or of its `frame`. */
    size(key: string, frame: string | number | null): Size | null {
        const name = `${key}|${frame}`, had = this.sizes.get(name);
        if (had !== undefined) return had;
        const load = (this.loads ??= this.all()).get(key), size = load ? load.frame ?? (load.atlas ? this.framed(load, frame) : load.url ? this.measured(load, load.url) : null) : null;
        this.sizes.set(name, size);
        return size;
    }

    private all(): Map<string, Load> {
        const all = new Map<string, Load>(), text = (e: ts.Expression | undefined) => {
            const is = e && this.constants.of(e);
            return typeof is === "string" ? is : undefined;
        };
        for (const type of ["image", "spritesheet", "atlas", "pack"]) for (const at of this.calls.named(type)) {
            const on = at.parent, call = on.parent;
            if (!ts.isPropertyAccessExpression(on) || on.name !== at || !ts.isCallExpression(call) || call.expression !== on) continue;
            const from = bare(on.expression);
            if (!ts.isPropertyAccessExpression(from) || from.name.text !== "load") continue;
            const file = at.getSourceFile(), before = this.calls.named("setPath").filter(n => n.getSourceFile() === file && ts.isCallExpression(n.parent.parent)).flatMap(n => text((n.parent.parent as ts.CallExpression).arguments[0]) ?? []);
            const [first] = call.arguments, config = first && ts.isObjectLiteralExpression(bare(first)) ? bare(first) as ts.ObjectLiteralExpression : null;
            const of = (name: string, i: number): ts.Expression | undefined => config ? config.properties.filter(ts.isPropertyAssignment).find(p => p.name.getText() === name)?.initializer : call.arguments[i];
            const key = text(of("key", 0)), url = of(type === "atlas" ? "textureURL" : "url", 1), path = text(url) ?? (url && this.imported(url));
            if (!key || !path) continue;
            const load: Load = { type, url: path, before, from: dirname(file.fileName) };
            if (type === "pack") this.packed(load, all);
            else if (type === "atlas") all.set(key, { ...load, atlas: text(of("atlasURL", 2)) ?? "" });
            else if (type === "image") all.set(key, load);
            else {
                const sheet = of("frameConfig", 2), side = (name: string) => {
                    const is = sheet && ts.isObjectLiteralExpression(bare(sheet)) ? (bare(sheet) as ts.ObjectLiteralExpression).properties.filter(ts.isPropertyAssignment).find(p => p.name.getText() === name) : undefined, n = is && this.constants.of(is.initializer);
                    return typeof n === "number" ? n : undefined;
                }, wide = side("frameWidth");
                if (wide) all.set(key, { ...load, frame: [wide, side("frameHeight") ?? wide] });
            }
        }
        return all;
    }

    /** `import hero from "./hero.png"`, and `new URL("./hero.png", import.meta.url).href`. */
    private imported(e: ts.Expression): string | undefined {
        const made = ts.isIdentifier(bare(e)) ? this.checker.getSymbolAtLocation(bare(e))?.declarations?.[0] : undefined, line = made && ts.findAncestor(made, ts.isImportDeclaration);
        if (line && ts.isStringLiteral(line.moduleSpecifier)) return line.moduleSpecifier.text;
        const url = /^new URL\(\s*(["'`])([^"'`]+)\1\s*,\s*import\.meta\.url\s*\)(?:\.href|\.toString\(\))?$/.exec(bare(e).getText());
        return url?.[2];
    }

    private packed(load: Load, all: Map<string, Load>): void {
        const pack = this.json(load, load.url!) as Record<string, { readonly files?: readonly Record<string, unknown>[]; readonly path?: string } | undefined> | null;
        for (const part of Object.values(pack ?? {})) for (const f of Array.isArray(part?.files) ? part.files as Record<string, never>[] : []) {
            const { type, key, url, textureURL, atlasURL, frameConfig } = f as { readonly [name: string]: string } & { readonly frameConfig?: { readonly frameWidth: number; readonly frameHeight?: number } }, before = part?.path ? [part.path] : [];
            if (type === "spritesheet" && frameConfig?.frameWidth) all.set(key!, { type, before, frame: [frameConfig.frameWidth, frameConfig.frameHeight ?? frameConfig.frameWidth] });
            else if (type === "image" && typeof (url ?? `${key}.png`) === "string") all.set(key!, { type, before, url: url ?? `${key}.png` });
            else if (type === "atlas" && atlasURL) all.set(key!, { type, before, url: textureURL!, atlas: atlasURL });
        }
    }

    private file(load: Load, path: string): string | null {
        const is = path.replace(/[?#].*$/, ""), own = load.from && /^\.\.?\//.test(is) ? [join(load.from, is)] : [], way = is.replace(/^(?:\.?\/)+/, "");
        return [...own, ...FOLDERS.flatMap(folder => [...load.before.map(b => join(this.root, folder, b.replace(/^(?:\.?\/)+/, ""), way)), join(this.root, folder, way)])].find(f => existsSync(f)) ?? null;
    }

    private json(load: Load, path: string): unknown {
        const file = this.file(load, path);
        try {
            return file ? JSON.parse(readFileSync(file, "utf8")) : null;
        } catch {
            return null;
        }
    }

    /** A PNG says how large it is in its first bytes. */
    private measured(load: Load, path: string): Size | null {
        const file = this.file(load, path), bytes = file && /\.png$/i.test(file) ? readFileSync(file) : null;
        return bytes && bytes.length > 24 && bytes.toString("latin1", 12, 16) === "IHDR" ? [bytes.readUInt32BE(16), bytes.readUInt32BE(20)] : null;
    }

    /** `frame` of an atlas, and its first where none is asked for, as Phaser has it. */
    private framed(load: Load, frame: string | number | null): Size | null {
        interface Framed { readonly filename?: string; readonly frame?: { readonly w: number; readonly h: number }; readonly sourceSize?: { readonly w: number; readonly h: number } }
        const atlas = this.json(load, load.atlas!) as { readonly frames?: readonly Framed[] | Record<string, Framed>; readonly textures?: readonly { readonly frames?: readonly Framed[] }[] } | null, frames = atlas?.frames ?? atlas?.textures?.[0]?.frames;
        const all: readonly (readonly [string, Framed])[] = Array.isArray(frames) ? (frames as readonly Framed[]).map(f => [f.filename ?? "", f] as const) : Object.entries(frames ?? {}), is = (frame === null ? all[0] : all.find(([name]) => name === String(frame)))?.[1], size = is?.sourceSize ?? is?.frame;
        return size ? [size.w, size.h] : null;
    }
}
