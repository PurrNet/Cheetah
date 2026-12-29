// The Invite button. A press opens this match to others and copies a link that joins it. It works with any renderer, so
// keep it when you replace the starter's game. Call addInvite(sim) once the game has loaded.
import { Session, type Simulation } from "@purrnet/cheetah";

const STYLE = `
#invite { position: fixed; top: 12px; right: 12px; display: grid; justify-items: end; gap: 6px; max-width: min(320px, 60vw); font: 14px system-ui, sans-serif; }
#invite button { font: inherit; font-weight: 600; padding: 8px 14px; border: 0; border-radius: 8px; background: #f2a33a; color: #101418; cursor: pointer; }
#invite button:disabled { opacity: .6; cursor: default; }
#invite output { color: #e8edf2; text-align: right; overflow-wrap: anywhere; user-select: text; text-shadow: 0 1px 2px #000; }`;

/** The room's code, once the match is open. */
async function opened(): Promise<string> {
    if (Session.room) return Session.room;
    const result = await Session.open();
    if (!result.ok) throw new Error(result.message || "The room could not be opened.");
    return result.room;
}

/** This page's address with the room in it: whoever opens it joins, with no code of the page's for it. */
const linkTo = (room: string) => `${location.origin}${location.pathname.replace(/\/index\.html$/, "/")}?join=${encodeURIComponent(room)}`;

/** Adds the button to the page. Returns a function that removes it. */
export function addInvite(sim: Pick<Simulation, "status">): () => void {
    const box = document.createElement("div"), button = document.createElement("button"), said = document.createElement("output");
    const style = document.createElement("style");
    style.textContent = STYLE;
    box.id = "invite";
    button.type = "button";
    button.textContent = "Invite";
    box.append(style, button, said);
    document.body.append(box);

    button.addEventListener("click", async () => {
        button.blur(); // The game's keys (Space, Enter) are not to press it again
        button.disabled = true;
        said.textContent = "Opening a room...";
        const link = opened().then(linkTo);
        // Given to the clipboard as a promise: a browser lets a page copy only as part of the click, not seconds after it
        const copied = navigator.clipboard?.write([new ClipboardItem({ "text/plain": link })]).then(() => true, () => false) ?? Promise.resolve(false);
        try {
            const address = await link;
            const here = /^(localhost|127\.|\[::1\])/.test(location.hostname) ? " It works on this computer only: npm run share makes one for everybody." : "";
            said.textContent = `${await copied ? "Link copied" : "Send this link"}: ${address}${here}`;
        } catch (error) {
            said.textContent = error instanceof Error ? error.message : String(error);
        }
        button.disabled = false;
    });

    // The room of an old invite is gone, or this player left: the reason is shown, and one with no match left gets their own
    const heard = Session.onDisconnected(({ reason, message }) => {
        if (reason === "ended") return; // The match finished, so its result stays on screen until the next one
        said.textContent = `${message || "You left the room."} You're now playing alone.`;
        if (sim.status.state === "offline") Session.start();
    });
    return () => { heard(); box.remove(); };
}
