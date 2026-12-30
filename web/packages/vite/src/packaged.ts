// The classes of packet an installed package has (a voice chat's, from npm): compiled already, they're given their names and
// fields as the page's bundle takes the package in, by `vite build`'s transform, and here for the dev server, which bundles
// packages ahead of the page with a bundler of its own.

import { readFile } from "node:fs/promises";
import MagicString from "magic-string";
import { bindPacket, packagedPackets } from "./lower/index.js";

const CODE = /\.(m|c)?[jt]sx?$/;

/** The code of a file with its packets bound, or null for one with none. */
export function boundPackage(code: string, id: string, root: string): { code: string; map: ReturnType<MagicString["generateMap"]> } | null {
    const file = id.split("?")[0]!;
    const packets = CODE.test(file) ? packagedPackets(code, file, root) : null;
    if (!packets) return null;
    const s = new MagicString(code), lines: string[] = [];
    bindPacket(s, packets, line => lines.push(line));
    s.append(`\n${lines.join("\n")}\n`);
    return { code: s.toString(), map: s.generateMap({ hires: true, source: file, includeContent: true }) };
}

/** Vite's options for the packages its dev server bundles ahead: with Rolldown from Vite 8 on, with esbuild before it. */
export function packagesAhead(root: string, rolldown: boolean): object {
    const name = "@purrnet/vite:packets";
    if (rolldown) return { rolldownOptions: { plugins: [{ name, transform: (code: string, id: string) => boundPackage(code, id, root) }] } };
    interface Build { onLoad(options: { filter: RegExp }, load: (args: { path: string }) => Promise<{ contents: string } | undefined>): void }
    const setup = (build: Build): void => build.onLoad({ filter: CODE }, async ({ path }) => {
        const bound = boundPackage(await readFile(path, "utf8"), path, root);
        return bound ? { contents: bound.code } : undefined;
    });
    return { esbuildOptions: { plugins: [{ name, setup }] } };
}
