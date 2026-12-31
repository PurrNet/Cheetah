// Purr that a front end wrote and purrc doesn't take is PUR0002 at the program's line, in words for a game's developer. What
// is wrong with it, and the Purr, are its notes: here they are the error's own words, as whoever mends the front end needs them.
export function purrcSaid(said) {
    const lines = said.replace(/\r/g, "").split("\n"), out = [];
    for (let i = 0; i < lines.length; i++) {
        const error = /^(.*error: PUR0002: )/.exec(lines[i]);
        if (!error) {
            out.push(lines[i]);
            continue;
        }
        const notes = [];
        while (/^\s/.test(lines[i + 1] ?? "")) notes.push(/^\s*= note: (.*)$/.exec(lines[++i])?.[1]);
        out.push(error[1] + (notes.filter(Boolean).join(" | ") || lines[i].slice(error[1].length)));
    }
    return out.join("\n");
}
