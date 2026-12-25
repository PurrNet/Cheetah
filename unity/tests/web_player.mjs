// A Unity WebGL player's folder, served beside its page by the repository's runner of served web tests
// (cmake/run_web_served_test.mjs --routes): the page itself is index.html, which the runner serves cross-origin
// isolated, as Purr's threads need; this answers for the files the page asks for (Unity's loader, framework, data
// and program, and purr-game.js, which the package's build put there), and takes the match's record the player
// posts as it ends (Assets/Record/MatchRecord.cs), which players.mjs compares with the editor's.
//
//   PURR_WEB_PLAYER    the player's folder
//   PURR_MATCH_RECORD  where the record goes

import { createReadStream, existsSync, statSync, writeFileSync } from "node:fs";
import { extname, join, resolve, sep } from "node:path";

const folder = resolve(process.env.PURR_WEB_PLAYER ?? ".");
const record = process.env.PURR_MATCH_RECORD;
const types = {
    ".js": "text/javascript", ".wasm": "application/wasm", ".data": "application/octet-stream", ".css": "text/css",
    ".png": "image/png", ".ico": "image/x-icon", ".json": "application/json", ".html": "text/html; charset=utf-8",
    ".svg": "image/svg+xml",
};

export default function routes(request, response) {
    const path = decodeURIComponent(request.url.split("?")[0]);
    if (path === "/record" && request.method === "POST") {
        let text = "";
        request.on("data", (chunk) => { text += chunk; });
        request.on("end", () => {
            if (record) writeFileSync(record, text);
            response.end();
        });
        return true;
    }
    if (request.method !== "GET") return false;
    const file = resolve(join(folder, path));
    if (!file.startsWith(folder + sep) || !existsSync(file) || !statSync(file).isFile()) return false;
    response.writeHead(200, {
        "content-type": types[extname(file).toLowerCase()] ?? "application/octet-stream",
        "content-length": statSync(file).size,
        // The page is cross-origin isolated: what it loads says it may be embedded by it
        "cross-origin-resource-policy": "same-origin",
        "cache-control": "no-store",
    });
    createReadStream(file).pipe(response);
    return true;
}
