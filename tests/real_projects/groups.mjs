// Which kind each refusal is of, by rules.

export const GROUPS = {
    outside: { short: "that aren't the match's (UI, sound, files, network)" },
    refused: { short: "refused though they should work" },
    message: { short: "with a message that doesn't help" },
    bug: { short: "of a front end's own" },
};

export function groupOf(problem) {
    if (["crash", "hang", "front end", "purr"].includes(problem.stage)) return "bug";
    return "refused";
}

export function shapeOf(problem) {
    const code = problem.code || problem.stage;
    const named = /`([^`]{1,60})`/.exec(problem.message)?.[1];
    return named ? `${code} ${named}` : code;
}
