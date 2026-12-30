// Anonymous usage counts (docs/pages/telemetry.md says what, and how to turn it off): the dev server sends one as it starts,
// as the other engines do as their editor opens a project, and gives the page what it sends of its match by
// (@purrnet/cheetah's telemetry.ts). `purr({ telemetry: false })` turns off both.

import { randomUUID } from "node:crypto";
import { mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { release, type } from "node:os";
import { join } from "node:path";
import { configFolder, site } from "./consensus.js";
import { packageVersion } from "./toolchain.js";

/** Whether a dev server may send at all, whatever the project says: one of a test, or on CI, doesn't. */
export function mayStart(env: NodeJS.ProcessEnv): boolean {
    return env.CI?.toLowerCase() !== "true" && !env.PURR_HIDDEN && !env.VITEST;
}

export class Telemetry {
    private readonly to = `${site()}/api/telemetry/event`;

    constructor(private readonly on: boolean) {}

    /** What the page has as `__PURR_TELEMETRY__`: null where it's off. A built page never has the developer's ID. */
    page(command: "build" | "serve"): { version: string; to: string; installation: string } | null {
        return this.on ? { version: packageVersion(), to: this.to, installation: command === "serve" ? installation().id : "" } : null;
    }

    /** Tells of the project's start. `say` hears what's sent, once on each machine. The server never hears of it failing. */
    async started(say: (text: string) => void): Promise<void> {
        if (!this.on || !mayStart(process.env)) return;
        const { id, told } = installation();
        if (!told) {
            say("PurrNet Cheetah sends anonymous usage data, such as its version and how many players a match has. "
                + "Turn it off with purr({ telemetry: false }) in vite.config.ts. What is sent: https://purrnet.dev/docs/cheetah/telemetry");
            keep(id, true);
        }
        try {
            const { version } = await import("vite");
            await fetch(this.to, {
                method: "POST", headers: { "Content-Type": "application/json" }, signal: AbortSignal.timeout(10_000),
                body: JSON.stringify({
                    installation_id: id, event_type: "cheetah_project_start", source: "editor",
                    metadata: { cheetah_version: packageVersion(), vite_version: version, os: `${type()} ${release()}` },
                }),
            });
        } catch {
            // Offline
        }
    }
}

const file = () => join(configFolder(), "web-telemetry.json");

/** This machine's random ID, and whether its user was told what is sent. */
function installation(): { id: string; told: boolean } {
    try {
        const kept = JSON.parse(readFileSync(file(), "utf8"));
        if (typeof kept.installation === "string" && kept.installation) return { id: kept.installation, told: kept.told === true };
    } catch {
        // None yet
    }
    const id = randomUUID();
    keep(id, false);
    return { id, told: false };
}

function keep(id: string, told: boolean): void {
    try {
        mkdirSync(configFolder(), { recursive: true });
        writeFileSync(file(), JSON.stringify({ installation: id, told }) + "\n");
    } catch {
        // A user with no folder of their own has another ID each time
    }
}
