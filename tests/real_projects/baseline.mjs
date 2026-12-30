// What a run found, said as a page, and held to what an earlier one found (baseline.json).

const short = (words, most = 160) => (words.length > most ? `${words.slice(0, most - 1)}…` : words);
const every = (result) => [...result.whole.problems, ...Object.values(result.alone).flatMap((one) => one.problems)];

/** Each refusal of a project once, wherever it was said: whole or alone. */
export function refusals(result) {
    const found = new Map();
    for (const problem of every(result)) if (!found.has(problem.key)) found.set(problem.key, problem);
    return found;
}

const percent = (some, all) => (all ? `${Math.round((some / all) * 100)}%` : "none");

export function summary(name, results, groups) {
    const scripts = results.reduce((sum, one) => sum + one.gameplay.length, 0);
    const alone = results.reduce((sum, one) => sum + one.gameplay.filter((path) => one.alone[path].ok).length, 0);
    const whole = results.filter((one) => one.whole.ok).length;
    // A refusal by its shape (what is said, whatever the names in it) and by the engine's name it is about, counted by the
    // projects it hits, then by its lines
    const shapes = new Map(), names = new Map(), kinds = new Map(), counts = Object.fromEntries(Object.keys(groups).map((group) => [group, 0])), wrong = new Map();
    const count = (into, key, problem, project) => {
        if (!into.has(key)) into.set(key, { key, projects: new Set(), lines: 0, group: new Map(), members: new Set(), written: problem.example, example: null });
        const one = into.get(key);
        if (problem.member) one.members.add(problem.member);
        one.projects.add(project);
        one.lines++;
        one.group.set(problem.group, (one.group.get(problem.group) ?? 0) + 1);
        // The shortest line shows it best
        if (problem.text && (!one.example || problem.text.length < one.example.text.length)) one.example = { ...problem, project };
        one.example ??= { ...problem, project };
    };
    for (const result of results) {
        for (const problem of refusals(result).values()) {
            counts[problem.group]++;
            if (problem.wrong) wrong.set(problem.wrong, (wrong.get(problem.wrong) ?? 0) + 1);
            count(kinds, `${problem.group}: ${problem.what}`, problem, result.id);
            count(shapes, problem.shape, problem, result.id);
            if (problem.name) count(names, problem.name, problem, result.id);
        }
    }
    const ranked = (of) => [...of.values()].sort((a, b) => b.projects.size - a.projects.size || b.lines - a.lines);
    const mostly = (one) => [...one.group].sort((a, b) => b[1] - a[1]).map(([group, n]) => (one.group.size > 1 ? `${group} ${n}` : group)).join(", ");
    const said = [
        `${name}: ${alone} of ${scripts} scripts build untouched (${percent(alone, scripts)}), and ${whole} of ${results.length} projects whole.`,
        `Refused lines: ${Object.entries(counts).map(([group, n]) => `${n} ${groups[group].short}`).join(", ")}. Of all of them, ${[...wrong.values()].reduce((sum, n) => sum + n, 0)} have a message that is wrong or of no use.`,
    ].join("\n");
    const cell = (words) => words.replaceAll("|", "\\|").replaceAll("\n", " ");
    // What a front end could take, first: the kinds of a group, each with the example its rule has for it
    const kindsOf = (group, more = () => "") => ranked(kinds).filter((one) => one.key.startsWith(`${group}: `)).map((one) =>
        `| ${one.projects.size} | ${one.lines} | ${cell(one.key.slice(group.length + 2))}${one.members.size ? cell(` (${[...one.members].sort().join(", ")})`) : ""} |${more(one)}`);
    const written = (one) => ` ${one.written ? `\`${cell(one.written)}\`` : ""} |`;
    const page = [
        `# ${name}`, "", said, "",
        "| Project | Scripts made simulated | Build alone | Whole | Refused lines | Left plain | The engine doesn't take |", "|---|---|---|---|---|---|---|",
        ...results.map((one) => `| ${one.id} | ${one.gameplay.length} of ${one.scripts} | ${one.gameplay.filter((path) => one.alone[path].ok).length} | ${one.whole.ok ? "builds" : one.gameplay.length ? "refused" : "none made simulated"} | ${refusals(one).size} | ${one.whole.plain.length} | ${one.broken.length} |`),
        ...[["language", "Plain code of the language"], ["engine", "Of the engine, and a match could have it"]].flatMap(([group, title]) =>
            ["", `## ${title}`, "", "| Projects | Lines | What is refused | Such as |", "|---|---|---|---|", ...kindsOf(group, written)]),
        "", "## By what is said", "", "| Projects | Lines | Group | What is said | A line |", "|---|---|---|---|---|",
        ...ranked(shapes).map((one) => `| ${one.projects.size} | ${one.lines} | ${mostly(one)} | ${cell(one.key)} | \`${cell(short(one.example.text, 110))}\` (${one.example.project}, ${one.example.file}:${one.example.line}) |`),
        "", "## By the name it is about, where more than one project has it", "", "| Projects | Lines | Group | Name | A line |", "|---|---|---|---|---|",
        ...ranked(names).filter((one) => one.projects.size > 1).map((one) => `| ${one.projects.size} | ${one.lines} | ${mostly(one)} | ${cell(one.key)} | \`${cell(short(one.example.text, 110))}\` |`),
        "", "## The other groups", "", "| Projects | Lines | What it is |", "|---|---|---|", ...Object.keys(groups).filter((group) => !["language", "engine"].includes(group)).flatMap((group) => kindsOf(group).map((row) => row.replace(/^((?:\| \d+ ){2}\| )/, `$1${group}: `))),
        "", "## Messages that are wrong or of no use", "", "| Lines | What is wrong with them |", "|---|---|", ...[...wrong].sort((a, b) => b[1] - a[1]).map(([what, lines]) => `| ${lines} | ${what} |`),
        "", "## Left plain by the port tool", "", ...results.flatMap((one) => one.whole.plain.map(({ path, why }) => `- ${one.id} ${path}: ${short((why ?? "").replaceAll("\n", " "), 200)}`)),
        "", "## Not taken by the engine or its language as they came, and left out", "", ...results.flatMap((one) => one.broken.map(({ path, why }) => `- ${one.id} ${path}${why ? `: ${short(why, 200)}` : ""}`)),
        "", "## Every refusal", "",
        ...results.flatMap((one) => [`### ${one.id}`, "", ...[...refusals(one).values()].map((problem) =>
            `- ${problem.code || problem.stage} (${problem.group}: ${problem.what}${problem.wrong ? `; ${problem.wrong}` : ""}) ${problem.file}:${problem.line} \`${short(problem.text, 200)}\`\n  ${problem.message.replaceAll("\n", "\n  ")}`), ""]),
    ].join("\n");
    return { said, page };
}

/** The refusals of one build as the baseline has them: "code@file#hash of the line". */
const kept = (problems) => [...new Set(problems.map(({ key }) => {
    const [code, file, hash] = key.split("|");
    return `${code}@${file.replaceAll(" ", "%20")}#${hash}`;
}))].sort();

/** A project as baseline.json has it: each refusal once, in `refused`, and each build as their places there ("0-12 15"). */
export function packed({ whole, alone }) {
    const places = new Map(), place = (key) => places.get(key) ?? places.set(key, places.size).get(key);
    const pack = (build) => {
        if (build === "builds") return build;
        const runs = [];
        for (const at of build.split(" ").filter(Boolean).map(place).sort((a, b) => a - b)) {
            if (runs.at(-1)?.[1] === at - 1) runs.at(-1)[1] = at;
            else runs.push([at, at]);
        }
        return runs.map(([from, to]) => (from === to ? from : `${from}-${to}`)).join(" ");
    };
    const builds = { whole: pack(whole), alone: Object.fromEntries(Object.entries(alone).map(([path, build]) => [path, pack(build)])) };
    return { refused: [...places.keys()], ...builds };
}

export function unpacked({ refused, whole, alone }) {
    const unpack = (build) => (build === "builds" ? build : build.split(" ").filter(Boolean).flatMap((run) => {
        const [from, to = from] = run.split("-").map(Number);
        return refused.slice(from, to + 1);
    }).join(" "));
    return { whole: unpack(whole), alone: Object.fromEntries(Object.entries(alone).map(([path, build]) => [path, unpack(build)])) };
}

/**
 * This run held to the baseline. Worse: a project or a script that built and doesn't, a script the port no longer takes, and
 * a line refused that wasn't, each build (the whole, and each script alone) held to its own. A build stops at its first kind
 * of problem, so where refusals of one went, others may only show now, as where more scripts are made simulated than were: those
 * are said, and aren't worse. A crash or a hang is: it hides all the others.
 */
export function compare(baseline, results) {
    const now = {}, worse = new Set(), better = [], shown = new Set();
    for (const result of results) {
        const { id, whole, alone, gameplay } = result, before = baseline[id];
        now[id] = { whole: whole.ok ? "builds" : kept(whole.problems).join(" "), alone: Object.fromEntries(gameplay.map((path) => [path, alone[path].ok ? "builds" : kept(alone[path].problems).join(" ")])) };
        if (!before) {
            shown.add(`${id}: not in the baseline yet`);
            continue;
        }
        const held = (was, build, name, more) => {
            if (build.ok) {
                if (was !== "builds") better.push(`${id}: ${name} builds now`);
                return;
            }
            if (was === "builds") return void worse.add(`${id}: ${name} built, and is refused${build.problems.length ? `: ${short(build.problems[0].message)}` : ""}`);
            const had = was.split(" ").filter(Boolean), has = kept(build.problems), gone = had.filter((key) => !has.includes(key)).length;
            for (const problem of build.problems) {
                if (had.includes(kept([problem])[0])) continue;
                const line = `${id}: ${problem.file}:${problem.line}: ${problem.code || problem.stage}: ${short(problem.message.split("\n")[0])}${problem.text ? `\n    ${short(problem.text)}` : ""}`;
                if ((gone || more) && !["crash", "hang"].includes(problem.stage)) shown.add(`shown now that ${gone ? "others are gone" : "more scripts are simulated"}: ${line}`);
                else worse.add(line);
            }
            if (gone) better.push(`${id}: ${gone} refusals of ${name} are gone`);
        };
        held(before.whole, whole, "the whole project", gameplay.some((path) => before.alone[path] === undefined));
        for (const path of new Set([...Object.keys(before.alone), ...gameplay])) {
            if (!alone[path]) worse.add(`${id}: ${path} is no longer made simulated`);
            else if (before.alone[path] !== undefined) held(before.alone[path], alone[path], path);
            else shown.add(`${id}: ${path} is made simulated now`);
        }
    }
    return { now, worse: [...worse], better, shown: [...shown] };
}
