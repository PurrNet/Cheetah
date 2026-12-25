// Where the match's time goes, as a page of the dev server beside the schedule's: what the
// engine says of it (purr_embed_profile_window), asked of the pages that play the game over the dev
// server's own connection to each, so a phone's is seen as this machine's is. profiler-page.js draws it, and profiled.js,
// in the game's page, answers.

import { shown } from "./output.js";
import { head, type Schedule } from "./schedule.js";

/** The page of the dev server that shows it. */
export const PROFILER = "/@purrnet/vite/profiler";
/** ...where each system is now, as JSON: `null` while the game doesn't build. */
export const PROFILER_PLACES = `${PROFILER}/places`;
/** The page's script, and the one the game's page has for it: each with Vite's connection. */
export const PROFILER_PAGE = "/@purrnet/vite/profiler-page.js";
export const PROFILED = "/@purrnet/vite/profiled.js";

const STYLE = `
header { display: flex; flex-wrap: wrap; gap: .5rem; align-items: center; margin-bottom: 1rem; }
button, select { font: inherit; }
button[aria-pressed="true"] { background: Highlight; color: HighlightText; }
#state { margin-left: auto; opacity: .75; }
#summary { font-weight: bold; }
p { margin: 0 0 .25rem; max-width: 110ch; }
#bars { position: relative; height: 72px; margin: 1rem 0; display: flex; justify-content: flex-end; align-items: flex-end;
    background: color-mix(in srgb, CanvasText 8%, transparent); }
#bars i { width: calc(100% / 64); box-sizing: border-box; border: 0 solid transparent; border-width: 0 1px; background: #4a8fdd; background-clip: padding-box; }
#highest { position: absolute; left: .4rem; top: .1rem; font-size: 11px; }
table { width: 100%; border-collapse: collapse; margin-bottom: 1.5rem; }
caption { text-align: left; font-weight: bold; }
th { font-weight: normal; opacity: .75; }
th, td { text-align: right; padding: 0 .5rem; white-space: nowrap; font-variant-numeric: tabular-nums; }
:is(th, td):first-child { text-align: left; width: 100%; white-space: normal; overflow-wrap: anywhere; }
tbody tr { background: linear-gradient(to right, #4a8fdd3a var(--share, 0%), transparent 0); }
tbody tr:hover { outline: 1px solid color-mix(in srgb, CanvasText 30%, transparent); }
.at { opacity: .6; margin-left: 1ch; }
.note { opacity: .75; }
`;

const table = (id: string, title: string, per: string) => `<table id="${id}"><caption>${title}</caption>
<thead><tr><th scope="col">name</th><th scope="col" title="Average time in ${per}">ms ${per}</th><th scope="col" title="Share of all ${id}' time">%</th><th scope="col" title="Average time of one run">ms a run</th><th scope="col" title="Time of the last run">last ms</th><th scope="col" title="Average runs in ${per}">runs ${per}</th></tr></thead>
<tbody></tbody></table>
<p class="note" id="no-${id}" hidden></p>`;

// The page's script is beside it: by an address of its own, so a dev server with a `base` has it too
const PAGE = `${head("Profiler", STYLE)}<header>
<button id="record" type="button" aria-pressed="true" title="Time each system and view of the match. Turn it off to hold the numbers still while the game goes on">Record</button>
<button id="clear" type="button" title="Restart &quot;Since cleared&quot;">Clear</button>
<select id="span" aria-label="The time shown"><option value="0">Last second</option><option value="1">Last 5 seconds</option><option value="2">Since cleared</option></select>
<select id="which" aria-label="The page that plays" hidden></select>
<span id="state"></span>
</header>
<p id="says"></p>
<main hidden>
<p id="summary"></p>
<p id="cost" title="This machine guesses the other players' inputs. Where a guess was wrong, it goes back to that tick and runs it and the ones after it again. The time includes restoring the world"></p>
<div id="bars" role="img"><span id="highest"></span></div>
${table("systems", "Systems", "a tick")}
${table("views", "Views", "a frame")}
<p class="note">Systems that run at the same time on several threads can add up to more than the tick took.</p>
</main>
<script type="module" src="./profiler-page.js"></script>
`;

/** The page, for a dev server that builds in `mode`: the other modes' programs measure nothing. */
export function profilerPage(mode: "debug" | "release" | "distribution"): string {
    return mode === "debug" ? PAGE : `${head("Profiler")}<p>The dev server builds this game with purr({ mode: "${mode}" }), and only a ` +
        `"debug" build measures its systems and views. Remove mode from purr({ ... }) in vite.config and open this page again.</p>`;
}

/** Where each system is by what `purr schedule --json` printed: by its name, what the editor opens and what's shown. */
export function profilerPlaces(json: string, root: string): string {
    const { systems } = JSON.parse(json) as Schedule;
    return JSON.stringify(Object.fromEntries(systems.filter(one => one.file).map(({ name, file, line, column }) =>
        [name, { at: `${file}:${line}:${column}`, shown: `${shown(file!, root)}:${line}` }])));
}
