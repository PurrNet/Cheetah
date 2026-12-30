// These close the console as well. Any other key may be one it types or edits with, so it only opens it, and Esc closes it.
const CLOSES = /^(Backquote|F\d+|Insert|PageUp|PageDown)$/;

// Modes shared with purr_console_mode in purr/embed.h. The page owns focus, rendering and local storage. `opener` is the
// KeyboardEvent.code of the key that opens it, "" for none. A program that takes the last one's place is told with `begin`.
export function attachConsole(game: string, opener: string, run: (line: string, mode: number) => string,
                              capture: (open: boolean) => void): { begin(): void; detach(): void } {
    let box: HTMLDivElement | undefined, field: HTMLInputElement, output: HTMLDivElement, hints: HTMLPreElement;
    let previous: HTMLElement | null = null, notice: HTMLDivElement | undefined, timer = 0;
    const storage = "cheetah.console.v1:" + location.pathname + ":" + game;
    const bound = new Set<string>();
    let shortcuts = "", opening = false;
    function index(lines: string) {
        bound.clear();
        for (const line of lines.split("\n")) if (line) bound.add(line.split(" ", 1)[0]!);
    }
    try {
        shortcuts = localStorage.getItem(storage) ?? "";
    } catch { /* Storage can be disabled. Report it when the player tries to save. */ }
    function begin() {
        run(opener, 14);
        if (shortcuts) run(shortcuts, 10);
        index(shortcuts ? run("", 9) : "");
    }
    begin();

    function log(command: string, response: string, error = false) {
        const row = document.createElement("div");
        const label = document.createElement("div");
        label.textContent = "> " + command;
        label.style.color = "#92adc6";
        row.append(label, document.createTextNode(response));
        if (error) row.style.color = "#ffb89a";
        output.append(row);
        while (output.childElementCount > 64 || (output.childElementCount > 1 && output.textContent.length > 32768))
            output.firstChild!.remove();
        output.scrollTop = output.scrollHeight;
    }
    function submit() {
        const line = field.value.trim();
        if (!line) return;
        const reply = run(line, 6);
        const error = !reply || reply[0] === "!";
        let body = reply.slice(1) || "The game is not ready.";
        if (reply[0] === "=") {
            shortcuts = run("", 9);
            index(shortcuts);
            try {
                if (shortcuts) localStorage.setItem(storage, shortcuts);
                else localStorage.removeItem(storage);
            } catch { body += "\nStorage unavailable. This change only lasts until you leave the page."; }
        }
        log(line, body, error);
        if (!error) field.value = "";
        field.focus();
    }
    function close() {
        if (!box || box.hidden) return;
        box.hidden = true;
        capture(false);
        previous?.focus({ preventScroll: true });
    }
    function suggest() {
        const prefix = field.value.slice(0, field.selectionStart ?? field.value.length);
        hints.textContent = prefix ? run(prefix, 1) : "Type help for commands or calc to evaluate an expression.";
    }
    function open() {
        previous = document.activeElement instanceof HTMLElement ? document.activeElement : null;
        if (!box) {
            box = document.createElement("div");
            box.style.cssText = "position:fixed;inset:12px 12px auto;max-width:780px;z-index:2147483647";
            const panel = document.createElement("section");
            panel.setAttribute("aria-label", "Cheetah development console");
            const style = document.createElement("style");
            style.textContent = `
                section { color-scheme:dark; font:14px/1.5 ui-monospace,Consolas,monospace; color:#e7eef6;
                    background:#101822f7; border:1px solid #405265; border-radius:9px; box-shadow:0 12px 38px #0006;
                    overflow:hidden; display:flex; flex-direction:column; max-height:calc(100dvh - 24px) }
                header,footer { display:flex; align-items:center; gap:12px; padding:8px 14px; color:#abc0d5; font-size:12px }
                header { border-bottom:1px solid #314150; font-weight:bold; letter-spacing:1px }
                strong { color:#82ebcd }
                button { margin-left:auto; background:transparent; color:inherit; border:0; font-size:18px; cursor:pointer }
                button:hover { color:white }
                [role=log] { max-height:36vh; overflow:auto; padding:4px 14px; white-space:pre-wrap; overflow-wrap:anywhere }
                [role=log]>div { margin:6px 0 10px }
                label { display:flex; gap:8px; align-items:center; color:#82ebcd; margin:8px 12px 0; padding:8px 11px;
                    background:#1b2938; border:1px solid #586c80; border-radius:5px }
                label:focus-within { border-color:#82ebcd }
                input { background:none; border:none; padding:0; min-width:0; flex:1; color:white; font:inherit; outline:none }
                input::placeholder { color:#9cacbc }
                pre { margin:8px 15px; max-height:18vh; white-space:pre-wrap; overflow:auto; color:#c1d5e7; font:inherit }
                footer { flex-wrap:wrap; gap:3px 16px; border-top:1px solid #314150; background:#15202e }
                kbd { color:#e7eef6; font:inherit; font-weight:bold }
            `;
            panel.innerHTML = `<header><strong>CHEETAH</strong> DEV CONSOLE<button type="button" aria-label="Close console">×</button></header>
                <div role="log"></div>
                <label>&gt;<input aria-label="Cheetah dev command" aria-describedby="hint" placeholder="Enter a command" spellcheck="false" autocomplete="off"></label>
                <pre id="hint" aria-live="polite"></pre>
                <footer><span><kbd>Tab / Shift Tab</kbd> cycle</span><span><kbd>↑ ↓</kbd> history</span>
                <span><kbd>Ctrl L</kbd> clear</span><span><kbd>Esc</kbd> close</span></footer>`;
            field = panel.querySelector("input")!;
            output = panel.querySelector("div")!;
            hints = panel.querySelector("pre")!;
            panel.querySelector("button")!.addEventListener("click", close);
            field.addEventListener("input", suggest);
            field.addEventListener("click", suggest);
            box.attachShadow({ mode: "open" }).append(style, panel);
            document.body.append(box);
        }
        notice?.remove();
        run("", 7);
        capture(true);
        box.hidden = false;
        field.focus();
        suggest();
    }
    function complete(back: boolean) {
        const at = field.selectionStart ?? field.value.length;
        const candidate = run(field.value.slice(0, at), back ? 3 : 2);
        if (!candidate) return;
        const after = field.value.slice(field.selectionEnd ?? at).replace(/^\S*\s*/, "");
        field.value = candidate + after;
        field.setSelectionRange(candidate.length, candidate.length);
    }
    function key(event: KeyboardEvent) {
        const on = box && !box.hidden;
        if (event.isComposing) return;
        const plain = !event.ctrlKey && !event.altKey && !event.metaKey;
        if (!on && event.composedPath().some(node => node instanceof HTMLElement &&
            (node.isContentEditable || node.matches("input,textarea,select")))) return;
        const opens = event.code === opener && plain;
        if (opens && !event.repeat) opening = !on; // Till it's let go, its repeats aren't typed
        if (opens && (!on || CLOSES.test(opener) || (event.repeat && opening))) {
            if (!event.repeat) { if (on) close(); else open(); }
        } else if (!on) {
            if (!plain || event.shiftKey || !bound.has(event.code)) return;
            if (!event.repeat) {
                const answer = run(event.code, 8);
                notice ??= document.createElement("div");
                notice.style.cssText = "position:fixed;left:12px;top:12px;max-width:75vw;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;pointer-events:none;z-index:2147483647;color:#dcfff5;background:#101822ef;padding:9px 14px;border-radius:6px;font:14px monospace";
                notice.textContent = event.code + "   " + answer.split("\n", 1)[0];
                document.body.append(notice);
                window.clearTimeout(timer);
                timer = window.setTimeout(() => notice?.remove(), 2600);
                if (box) log(event.code, answer);
            }
        } else if (event.key === "Escape") close();
        else if (event.key === "Enter") { if (!event.repeat) submit(); }
        else if (event.key === "Tab") complete(event.shiftKey);
        else if (event.ctrlKey && event.code === "KeyL") output.replaceChildren();
        else if (event.key === "ArrowUp" || event.key === "ArrowDown") {
            field.value = run(field.value, event.key === "ArrowUp" ? 4 : 5);
            field.setSelectionRange(field.value.length, field.value.length);
        } else {
            if (event.composedPath()[0] !== field) { field.focus(); event.stopImmediatePropagation(); }
            if (["Home", "End", "ArrowLeft", "ArrowRight"].includes(event.key)) window.requestAnimationFrame(suggest);
            return;
        }
        event.preventDefault();
        event.stopImmediatePropagation();
        if (box && !box.hidden) suggest();
    }
    window.addEventListener("keydown", key, true);
    return {
        begin,
        detach() {
            window.removeEventListener("keydown", key, true);
            window.clearTimeout(timer);
            notice?.remove();
            close();
            box?.remove();
        },
    };
}
