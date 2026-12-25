// Edits in every dev server's page of a match, the dev server's side of it. `purr edits` does the
// work, one for every page, and this carries the lines between them: the page (edits-page.js) has the match, and
// everything that goes between machines goes over the match's own connection.

import { spawn, type ChildProcessWithoutNullStreams } from "node:child_process";
import { existsSync, readFileSync } from "node:fs";
import { join } from "node:path";
import type { ViteDevServer, WebSocketClient } from "vite";
import { wrongIn } from "./output.js";

const CHANNEL = "purr:edits";
const FILES = "/@purrnet/play/";

/** What purr web makes a build of and with. */
export interface Building {
    readonly command: string;
    readonly source: string;
    readonly out: string;
    readonly packageArgs: readonly string[];
}

/** A page plays (and nothing more), has a line for the tool, or left the room its project's build waited for. */
type Told = { line?: string; newest?: boolean };

export class Edits {
    /** The simulations this dev server built. */
    private readonly made = new Set<string>();
    private readonly pages = new Map<string, WebSocketClient>();
    private readonly names = new WeakMap<WebSocketClient, string>();
    /** Where the builds are that a page was told to load, by their simulation. */
    private readonly folders = new Map<string, string>();
    private count = 0;
    private tool: ChildProcessWithoutNullStreams | null = null;
    private command = "";
    /** The line that says where the last build is. */
    private last = "";
    private reload: (client: WebSocketClient) => void = () => {};

    constructor(private readonly purrFolder: string, private readonly warn: (text: string) => void) {}

    /** The project was built, by this process or by its last one, and its pages hear of it next. */
    built({ command, source, out, packageArgs }: Building): void {
        const simulation = simulationOf(readFileSync(join(out, "game.js"), "utf8"));
        if (simulation) this.made.add(simulation);
        this.command = command;
        this.last = ["", "built", source, out, ...packageArgs].join("\t");
        if (this.tool) this.tell(this.last);
        else if (this.pages.size) this.start();
    }

    /** Whether this dev server made a build of this simulation. */
    knows(simulation: string): boolean {
        return this.made.has(simulation);
    }

    serve(server: ViteDevServer, reload: (client: WebSocketClient) => void): void {
        this.reload = reload;
        server.middlewares.use(FILES, (req, res) => {
            const [, simulation = "", name = ""] = /^\/([0-9a-f]{64})\/(game\.js|purr-[0-9a-f]+\.js|game-[0-9a-f]+\.(?:wasm|pack))(?:\?.*)?$/.exec(req.url ?? "") ?? [];
            const file = join(this.folders.get(simulation) ?? "", name);
            if (!this.folders.has(simulation) || !existsSync(file)) {
                res.writeHead(404).end();
                return;
            }
            res.setHeader("Cache-Control", "no-store");
            res.setHeader("Content-Type", file.endsWith(".js") ? "text/javascript"
                : file.endsWith(".wasm") ? "application/wasm" : "application/octet-stream");
            res.end(readFileSync(file));
        });
        server.ws.on(CHANNEL, ({ line, newest }: Told, client) => {
            const name = this.nameOf(client);
            if (newest) reload(client);
            this.start();
            if (typeof line === "string" && !line.includes("\n")) this.tell(`${name}\t${line}`);
        });
    }

    /** Ends the tool and the build it is at. It has let go of the project's folder once this is done. */
    close(): Promise<void> {
        const tool = this.tool;
        this.tool = null;
        if (!tool) return Promise.resolve();
        tool.ref();
        return new Promise(done => {
            const late = setTimeout(() => { tool.kill(); done(); }, 5000);
            tool.once("close", () => { clearTimeout(late); done(); });
            tool.stdin.end();
        });
    }

    /** What the tool calls a page's match. */
    private nameOf(client: WebSocketClient): string {
        let name = this.names.get(client);
        if (name === undefined) {
            name = `page${++this.count}`;
            this.names.set(client, name);
            this.pages.set(name, client);
            client.socket.once("close", () => {
                this.pages.delete(name!);
                this.tell(`${name}\tover`);
            });
        }
        return name;
    }

    private tell(line: string): void {
        this.tool?.stdin.write(line + "\n");
    }

    private start(): void {
        if (this.tool || !this.command) return;
        const tool = this.tool = spawn(this.command, ["edits", join(this.purrFolder, "play"), "--web", "--always", join(this.purrFolder, "take-host-edits"),
            "--messages", "json"],
            { stdio: "pipe", windowsHide: true });
        // The dev server ends whether this is done or not, and it ends as its input does
        tool.unref();
        for (const stream of [tool.stdin, tool.stdout, tool.stderr]) (stream as { unref?(): void }).unref?.();
        let rest = "", why = "";
        tool.stdout.setEncoding("utf8").on("data", (some: string) => {
            const lines = (rest + some).split("\n");
            rest = lines.pop()!;
            for (const line of lines) this.heard(line);
        });
        tool.stderr.setEncoding("utf8").on("data", (some: string) => { why = (why + some).slice(-20000); });
        tool.stdin.on("error", () => {}); // It ended, which `close` says
        tool.on("error", error => { why ||= error.message; });
        tool.on("close", () => {
            if (this.tool !== tool) return;
            this.tool = null;
            why = wrongIn(why).replace(/\.$/, "");
            this.warn(`the edits of this match's players aren't shared any more, as \`purr edits\` ended${why && `: ${why}`}. Reload the page and start the match again.`);
        });
        this.tell(this.last);
    }

    private heard(line: string): void {
        const at = line.indexOf("\t"), client = this.pages.get(line.slice(0, at));
        const said = line.slice(at + 1), [what, first = "", second = ""] = said.split("\t", 3);
        if (what === "warn") this.warn(first.replaceAll("\v", "\n"));
        if (!client) return;
        if (what === "from") {
            this.reload(client); // The match let go of the page: the project's newest build
        } else if (what === "load") {
            this.folders.set(first, second);
            client.send(CHANNEL, { line: `load\t${first}\t${FILES}${first}/game.js` });
        } else {
            client.send(CHANNEL, { line: said });
        }
    }
}

/** The simulation of a build, which its game.js says: "" where it doesn't. */
export function simulationOf(js: string): string {
    return /^ {4}simulation: "([0-9a-f]{64})",$/m.exec(js)?.[1] ?? "";
}
