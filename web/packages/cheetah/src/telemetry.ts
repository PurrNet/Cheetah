// Anonymous usage counts, as the other engines' packages send them (docs/pages/telemetry.md says what, and how to turn it
// off): this one as the page opens a room or is in a match with others. The dev server sends the other, as it starts
// (@purrnet/vite's telemetry.ts).

/** @internal What the page may send, and where: @purrnet/vite's `__PURR_TELEMETRY__`. */
export interface Counts {
    /** Cheetah's version. */
    readonly version: string;
    readonly to: string;
    /** The dev server's ID, whose page this is. "" for a built page, which has its browser's. */
    readonly installation: string;
}

const INSTALLATION = "purrnet_installation";

/** @internal Whether a browser may send at all, whatever the project says: one with no window or run by a program doesn't. */
export function mayCount(browser: { readonly userAgent: string; readonly webdriver?: boolean }): boolean {
    return !browser.webdriver && !/headless/i.test(browser.userAgent);
}

/** @internal What carries a match, or "" for one with no room and nobody else in it, which isn't counted. */
export function transportOf(consensus: number, server: boolean, players: number, room: string): string {
    if (players < 1) return ""; // One just left, whose room is told as gone
    if (consensus === 2) return "Consensus";
    if (server && players < 2 && !room) return "";
    // A dedicated server's match has its address and number for a code ("play.example.com:5001/1")
    return room && !room.includes("/") ? "PurrLay" : "Direct";
}

/** @internal Tells of a match. `counts` is null where it's turned off. The game never hears of it failing. */
export async function countMatch(counts: Counts | null, transport: string, players: number, browser: Parameters<typeof mayCount>[0] = navigator): Promise<void> {
    if (!counts || !mayCount(browser)) return;
    try {
        await fetch(counts.to, {
            method: "POST", headers: { "Content-Type": "application/json" }, credentials: "omit", referrerPolicy: "no-referrer", keepalive: true,
            body: JSON.stringify({
                installation_id: counts.installation || installation(), event_type: "cheetah_connection", source: counts.installation ? "editor" : "build",
                metadata: { cheetah_version: counts.version, transport, player_count: players },
            }),
        });
    } catch {
        // Offline, or the page's own rules refuse it
    }
}

function installation(): string {
    let id = "";
    try {
        id = localStorage.getItem(INSTALLATION) ?? "";
        if (!id) localStorage.setItem(INSTALLATION, id = crypto.randomUUID());
    } catch {
        // A browser that keeps nothing for this page
    }
    return id || crypto.randomUUID();
}
