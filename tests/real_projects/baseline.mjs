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

export function summary(id, name, results, groups) {
    const scripts = results.reduce((sum, one) => sum + one.gameplay.length, 0);
    const alone = results.reduce((sum, one) => sum + one.gameplay.filter((path) => one.alone[path].ok).length, 0);
    const whole = results.filter((one) => one.whole.ok).length;
    // A refusal by its shape (what is said, whatever the names in it) and by the engine's name it is about, counted by the
    // projects it hits, then by its lines
    const shapes = new Map(), names = new Map(), counts = Object.fromEntries(Object.keys(groups).map((group) => [group, 0])), whys = new Map();
    const count = (into, key, problem, project) => {
        if (!into.has(key)) into.set(key, { key, projects: new Set(), lines: 0, group: new Map(), example: null });
        const one = into.get(key);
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
            if (problem.why) whys.set(`${problem.group}: ${problem.why}`, (whys.get(`${problem.group}: ${problem.why}`) ?? 0) + 1);
            count(shapes, problem.shape, problem, result.id);
            if (problem.name) count(names, problem.name, problem, result.id);
        }
    }
    const ranked = (of) => [...of.values()].sort((a, b) => b.projects.size - a.projects.size || b.lines - a.lines);
    const mostly = (one) => [...one.group].sort((a, b) => b[1] - a[1]).map(([group, n]) => (one.group.size > 1 ? `${group} ${n}` : group)).join(", ");
    const said = [
        `${name}: ${alone} of ${scripts} scripts build untouched (${percent(alone, scripts)}), and ${whole} of ${results.length} projects whole.`,
        `Refused lines: ${Object.entries(counts).map(([group, n]) => `${n} ${groups[group].short}`).join(", ")}.`,
    ].join("\n");
    const cell = (words) => words.replaceAll("|", "\\|").replaceAll("\n", " ");
    const page = [
        `# ${name}`, "", said, "",
        "| Project | Scripts made simulated | Build alone | Whole | Refused lines | Left plain | The engine doesn't take |", "|---|---|---|---|---|---|---|",
        ...results.map((one) => `| ${one.id} | ${one.gameplay.length} of ${one.scripts} | ${one.gameplay.filter((path) => one.alone[path].ok).length} | ${one.whole.ok ? "builds" : one.gameplay.length ? "refused" : "none made simulated"} | ${refusals(one).size} | ${one.whole.plain.length} | ${one.broken.length} |`),
        "", "## By what is said", "", "| Projects | Lines | Group | What is said | A line |", "|---|---|---|---|---|",
        ...ranked(shapes).map((one) => `| ${one.projects.size} | ${one.lines} | ${mostly(one)} | ${cell(one.key)} | \`${cell(short(one.example.text, 110))}\` (${one.example.project}, ${one.example.file}:${one.example.line}) |`),
        "", "## By the name it is about, where more than one project has it", "", "| Projects | Lines | Group | Name | A line |", "|---|---|---|---|---|",
        ...ranked(names).filter((one) => one.projects.size > 1).map((one) => `| ${one.projects.size} | ${one.lines} | ${mostly(one)} | ${cell(one.key)} | \`${cell(short(one.example.text, 110))}\` |`),
        "", "## By the rule that sorted it", "", "| Rule | Lines |", "|---|---|", ...[...whys].sort((a, b) => b[1] - a[1]).map(([why, lines]) => `| ${why} | ${lines} |`),
        "", "## Left plain by the port tool", "", ...results.flatMap((one) => one.whole.plain.map(({ path, why }) => `- ${one.id} ${path}: ${short((why ?? "").replaceAll("\n", " "), 200)}`)),
        "", "## Not taken by the engine or its language as they came, and left out", "", ...results.flatMap((one) => one.broken.map(({ path, why }) => `- ${one.id} ${path}${why ? `: ${short(why, 200)}` : ""}`)),
        "", "## Every refusal", "",
        ...results.flatMap((one) => [`### ${one.id}`, "", ...[...refusals(one).values()].map((problem) =>
            `- ${problem.code || problem.stage} (${problem.group}${problem.why ? `: ${problem.why}` : ""}) ${problem.file}:${problem.line} \`${short(problem.text, 200)}\`\n  ${problem.message.replaceAll("\n", "\n  ")}`), ""]),
    ].join("\n");
    return { said, page };
}

/**
 * This run held to the baseline. Worse: a project or a script that built and doesn't, a script the port no longer takes, and
 * a line refused that wasn't. A build stops at its first kind of problem, so where refusals of a project went, others may
 * only show now: those are said, and aren't worse.
 */
export function compare(baseline, results) {
    const now = {}, worse = [], better = [], shown = [];
    for (const result of results) {
        const found = refusals(result);
        now[result.id] = {
            whole: result.whole.ok,
            alone: result.gameplay.filter((path) => result.alone[path].ok),
            refused: Object.fromEntries(result.gameplay.filter((path) => !result.alone[path].ok).map((path) => [path, result.alone[path].problems.length])),
            lines: [...found.keys()].sort(),
        };
        const before = baseline[result.id];
        if (!before) {
            shown.push(`${result.id}: not in the baseline yet`);
            continue;
        }
        const is = now[result.id];
        if (before.whole && !is.whole) worse.push(`${result.id}: the whole project built, and is refused`);
        if (!before.whole && is.whole) better.push(`${result.id}: the whole project builds now`);
        for (const path of before.alone) {
            if (!result.gameplay.includes(path)) worse.push(`${result.id}: ${path} is no longer made simulated`);
            else if (!is.alone.includes(path)) worse.push(`${result.id}: ${path} built alone, and is refused: ${short(result.alone[path].problems[0]?.message ?? "")}`);
        }
        for (const path of is.alone) if (!before.alone.includes(path)) better.push(`${result.id}: ${path} builds alone now`);
        const gone = before.lines.filter((key) => !found.has(key)), fresh = [...found].filter(([key]) => !before.lines.includes(key));
        for (const [, problem] of fresh) {
            const line = `${result.id}: ${problem.file}:${problem.line}: ${problem.code || problem.stage}: ${short(problem.message.split("\n")[0])}${problem.text ? `\n    ${short(problem.text)}` : ""}`;
            if (gone.length) shown.push(`shown now that others are gone: ${line}`);
            else worse.push(line);
        }
        if (gone.length) better.push(`${result.id}: ${gone.length} refusals are gone`);
    }
    return { now, worse, better, shown };
}
