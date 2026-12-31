// Whether what is at `at` in `code` (a function's lines, in Purr or in the language) is only done for some values of what
// is beside it, or more than once: after a `?`, `&&`, `||` or `??` of the expression it's in, or under an `if` or a loop.
// The same is in compiler/csharp/Cli/EffectsCoverage.cs and godot/tests/effects_coverage.gd.
export function sometimes(code, at) {
    let deep = 0, beside = false; // Brackets that end before it, and whether what is here is another argument or line
    for (let i = at - 1; i >= 0; i--) {
        const c = code[i];
        if (")]".includes(c) || c === "}" && deep) deep++;
        else if ("([{".includes(c)) {
            const head = code.slice(0, i).trimEnd(), word = /\b(if|while|for|foreach)$/.exec(head)?.[1];
            if (deep) {
                // (`if (a) this();`, but not `if (a) b(); this();`)
                if (!--deep && !beside && c === "(" && word) return true;
                continue;
            }
            if (c === "(" && (word === "while" || word === "for") || c === "{" && /\belse$/.test(head)) return true;
            beside = false;
        } else if (deep) continue;
        else if (",;}".includes(c)) {
            beside = true;
            if (c === "}") deep++;
        } else if (!beside && (/^(?:&&|\|\||\?\?) /.test(code.slice(i, i + 3)) || code.slice(i - 1, i + 2) === " ? " || /^\belse\b/.test(code.slice(i, i + 5)))) return true;
    }
    return false;
}
