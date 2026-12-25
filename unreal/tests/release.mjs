// A release of purr on 127.0.0.1, as purrnet.dev has one: the installed purr's folder as an archive, what a released plugin's
// purr.json says of it, and a server that holds the second half back until a file says to go on. What a machine does that
// hasn't its purr yet.

import { existsSync, readFileSync, readdirSync } from "node:fs";
import { basename, join } from "node:path";

import { currentHost, makeZip, sha256 } from "../../tools/fetch_conformance.mjs";
import { serve } from "../../tools/test_program.mjs";

/**
 * Serves the folder of an installed purr. Its second half comes `after` ms from when the file `go` is there, and a few bytes
 * of it meanwhile, so the fetch doesn't take it for a dead server.
 */
export async function startRelease(folder, go, after = 3000) {
    const files = {};
    for (const entry of readdirSync(folder, { recursive: true, withFileTypes: true })) {
        if (!entry.isFile()) continue;
        const file = join(entry.parentPath, entry.name);
        files[file.slice(folder.length + 1).replaceAll("\\", "/")] = { data: readFileSync(file), method: "store", mode: basename(entry.parentPath) === "bin" ? 0o100755 : 0o100644 };
    }
    const zip = makeZip(files), half = zip.length >> 1;
    const stats = { asked: 0, held: 0 };
    const { url: base, close } = await serve((request, response) => {
        stats.asked++;
        const from = Number(/^bytes=(\d+)-$/.exec(request.headers.range ?? "")?.[1] ?? 0);
        response.writeHead(from ? 206 : 200, { "content-length": zip.length - from, ...(from ? { "content-range": `bytes ${from}-${zip.length - 1}/${zip.length}` } : {}) });
        let at = Math.max(from, half), told = 0;
        if (from < half) response.write(zip.subarray(from, half));
        const more = setInterval(() => {
            if (!told && existsSync(go)) told = Date.now();
            if (told && Date.now() - told >= after) {
                clearInterval(more);
                stats.held = Date.now() - told;
                response.end(zip.subarray(at));
            } else if (at < zip.length - 1) response.write(zip.subarray(at, ++at));
        }, 500);
        response.on("close", () => clearInterval(more));
    });
    return {
        base,
        stats,
        says: JSON.stringify({ source: `${base}/v{version}/{name}`, archives: [{ host: currentHost(), name: "purr.zip", bytes: zip.length, sha256: sha256(zip) }] }),
        close,
    };
}
