// What web.mjs asks of a project's TypeScript, in a process of its own, which a hang or a crash ends alone:
//   node take.mjs <asked.json>   { do: "look" | "mark" | "lower", folder, vite, out, chosen, purr }
// look: its scripts with a class the match could have, and TypeScript's own errors. mark: web.mjs's marks written.
// lower: @purrnet/vite's lowering of it, with its Purr in the folder `purr`.

import { mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { createRequire } from "node:module";
import { join, relative, resolve } from "node:path";
import { pathToFileURL } from "node:url";

const asked = JSON.parse(readFileSync(process.argv[2], "utf8")), folder = resolve(asked.folder), at = (file) => relative(folder, file).replaceAll("\\", "/");
const ts = createRequire(join(asked.vite, "package.json"))("@typescript/typescript6");

function program() {
    const config = join(folder, "tsconfig.json"), read = ts.parseJsonConfigFileContent(ts.readConfigFile(config, ts.sys.readFile).config, ts.sys, folder, undefined, config);
    const all = ts.createProgram({ rootNames: read.fileNames, options: { ...read.options, noEmit: true } });
    return { all, files: all.getSourceFiles().filter((file) => !file.isDeclarationFile && !/[\\/]node_modules[\\/]/.test(file.fileName)) };
}

// ---- Which classes ----

const TICKS = ["update", "tick", "fixedUpdate"];
// What shows, asks for keys, makes sound or runs the page, by the names games give classes and folders: this machine's
const RUNS = /(scene|game|app|engine|manager|text|label|score|button|screen|overlay|control(s|ler)?|loader|sky|world)$/i;
const SHOWS = new Set("hud ui gui menu menus camera cameras audio sound sounds sfx music input keyboard gamepad pointer render renderer rendering debug particle particles fx vfx effects shader shaders postprocess postprocessing scenes atmosphere info loading".split(" "));
const shows = (name) => name.split(/[^A-Za-z]+|(?<=[a-z])(?=[A-Z])/).some((word) => SHOWS.has(word.toLowerCase()));
const isPlain = (name) => RUNS.test(name) || shows(name);
const isTime = (name) => /^(_?time|now|_?delta\w*|_?dt|_?elapsed\w*|time_?step|seconds|t)$/i.test(name);
const named = (node) => (node.heritageClauses ?? []).find((clause) => clause.token === ts.SyntaxKind.ExtendsKeyword)?.types[0];

/** Each class with its base in the project: a line of classes is taken as a whole, by its first one's own base */
function lines(files) {
    const all = new Map();
    for (const file of files) for (const node of file.statements) if (ts.isClassDeclaration(node) && node.name) all.set(node.name.text, { name: node.name.text, node, file });
    for (const one of all.values()) one.base = named(one.node)?.expression.getText(one.file) ?? "";
    for (const one of all.values()) for (one.top = one; all.has(one.top.base) && one.top.base !== one.top.name; one.top = all.get(one.top.base));
    const ticks = new Set([...all.values()].filter((one) => one.node.members.some((member) => ts.isMethodDeclaration(member) && member.body && TICKS.includes(member.name.getText(one.file)))).map((one) => one.top.name));
    return [...all.values()].map((one) => ({ ...one, ticks: ticks.has(one.top.name), plain: isPlain(one.top.name) || isPlain(one.name) || at(one.file.fileName).split("/").slice(0, -1).some(shows) || /(Scene|Game|Camera|Text|Container|Controls|Layer|Zone)$/.test(one.top.base) || !!one.node.typeParameters }));
}

// ---- The marks ----

/** The lines of classes whose tick another class of the match's calls itself: it stays that class's to call */
function driven(program, all) {
    const types = program.getTypeChecker(), found = new Set();
    for (const { node, top } of all.filter((one) => one.ticks && !one.plain)) { // Whichever are chosen: a class is marked alone as it is with the rest
        const look = (inner) => {
            if (ts.isCallExpression(inner) && ts.isPropertyAccessExpression(inner.expression) && TICKS.includes(inner.expression.name.text) && inner.expression.expression.kind !== ts.SyntaxKind.SuperKeyword) {
                const owner = types.getResolvedSignature(inner)?.declaration?.parent, name = owner?.name?.text;
                for (const one of all) if (one.name === name || ts.isInterfaceDeclaration(owner ?? inner) && (one.node.heritageClauses ?? []).some((clause) => clause.types.some((type) => type.expression.getText(one.file) === name))) if (one.top.name !== top.name) found.add(one.top.name);
            }
            ts.forEachChild(inner, look);
        };
        look(node);
    }
    return found;
}

function mark({ all: program, files }) {
    const all = lines(files), whole = asked.chosen.includes("."), tops = new Set(all.filter((one) => one.ticks && !one.plain && (whole || asked.chosen.includes(at(one.file.fileName)))).map((one) => one.top.name));
    const taken = all.filter((one) => tops.has(one.top.name) && one.ticks), calledByAnother = driven(program, all), edits = new Map(), ported = new Map();
    for (const { node, file, base, top, name } of taken) {
        const own = edits.get(file) ?? edits.set(file, []).get(file), uses = new Set(["Simulated"]), first = top.name === name;
        ported.set(at(file.fileName), whole || asked.chosen.includes(at(file.fileName)) ? "chosen" : `it is in one line of classes with ${top.name}`);
        if (first) {
            const heritage = named(node);
            if (heritage) own.push([heritage.getStart(file), heritage.end, "Simulated"]);
            else own.push([node.name.end, node.name.end, " extends Simulated"]);
        }
        for (const member of node.members) {
            const starts = member.getStart(file), called = member.name?.getText(file);
            if (ts.isConstructorDeclaration(member) && member.body && first && !base) own.push([member.body.getStart(file) + 1, member.body.getStart(file) + 1, " super();"]);
            else if (ts.isConstructorDeclaration(member) && member.body && first) {
                const look = (inner) => {
                    if (ts.isCallExpression(inner) && inner.expression.kind === ts.SyntaxKind.SuperKeyword) own.push([inner.getStart(file), inner.end, "super()"]);
                    else ts.forEachChild(inner, look);
                };
                look(member.body);
            } else if (ts.isMethodDeclaration(member) && member.body && TICKS.includes(called) && !calledByAnother.has(top.name) && member.parameters.every((one) => ts.isIdentifier(one.name) && isTime(one.name.text))) {
                // One that overrides a tick of the line is one by its base's mark
                const over = all.some((other) => other.top.name === top.name && other.name !== name && isUnder(all, name, other.name) && other.node.members.some((theirs) => theirs.name?.getText(other.file) === called));
                if (!over) own.push([starts, starts, "@simulate "]), uses.add("simulate");
                const ms = member.parameters.length > 1 ? " * 1000" : "", kinds = member.parameters.map((one) => (/time$|now|^t$/i.test(one.name.text) ? `Match.time${ms}` : `Match.deltaTime${ms}`));
                const look = (inner) => {
                    if (ts.isCallExpression(inner) && inner.arguments.length && inner.expression.getText(file) === `super.${called}`) own.push([inner.arguments.pos, inner.arguments.end, ""]);
                    ts.forEachChild(inner, look);
                };
                look(member.body);
                if (member.parameters.length) {
                    own.push([member.parameters.pos, member.parameters.end, ""], [member.body.getStart(file) + 1, member.body.getStart(file) + 1, ` const ${member.parameters.map((one, i) => `${one.name.text} = ${kinds[i]}`).join(", ")};`]);
                    uses.add("Match");
                }
            } else if (ts.isPropertyDeclaration(member) && ofThePage(member, file)) {
                own.push([starts, starts, "@local "]);
                uses.add("local");
            }
        }
        own.uses = new Set([...(own.uses ?? []), ...uses]);
    }
    for (const [file, own] of edits) {
        let text = file.text;
        for (const [from, to, by] of own.sort((a, b) => b[0] - a[0] || b[1] - a[1])) text = text.slice(0, from) + by + text.slice(to);
        writeFileSync(file.fileName, `import { ${[...own.uses].sort().join(", ")} } from "@purrnet/cheetah";\n${text}`);
    }
    const plain = all.filter((one) => one.ticks && one.plain).map((one) => ({ path: at(one.file.fileName), why: `${one.name} shows things or runs the page, by its name or its base` }));
    return { ported: [...ported].map(([path, why]) => ({ path, why })), plain: plain.filter((one) => !ported.has(one.path)), changed: [...ported.keys()] };
}

function isUnder(all, name, base) {
    for (let one = all.find((other) => other.name === name); one; one = all.find((other) => other.name === one.base && other.name !== one.name)) if (one.base === base) return true;
    return false;
}

// A field of one of the engine's or the browser's types, by its annotation or by the `new` it starts with
function ofThePage(member, file) {
    const type = member.type?.getText(file) ?? (member.initializer && ts.isNewExpression(member.initializer) ? member.initializer.expression.getText(file) : "");
    if (/\b(Phaser|THREE|CANNON|HTML\w*|Audio\w*|AnimationMixer|AnimationClip|KeyboardEvent)\b/.test(type) && !/^THREE\.(Vector[234]|Quaternion)$/.test(type)) return true;
    const engine = file.statements.filter((one) => ts.isImportDeclaration(one) && /^(phaser|three)(\/|$)/.test(one.moduleSpecifier.text)).flatMap((one) => one.importClause?.namedBindings?.elements?.map((name) => name.name.text) ?? []);
    return engine.some((name) => !/^(Vector[234]|Quaternion)$/.test(name) && new RegExp(`\\b${name}\\b`).test(type));
}

// ---- What is asked ----

let answer;
if (asked.do === "look") {
    const { all, files } = program(), found = lines(files);
    const errors = files.flatMap((file) => [...all.getSyntacticDiagnostics(file), ...all.getSemanticDiagnostics(file)]).filter((one) => one.category === ts.DiagnosticCategory.Error)
        .map((one) => ({ file: at(one.file.fileName), code: one.code, message: ts.flattenDiagnosticMessageText(one.messageText, "\n") }));
    answer = { scripts: [...new Set(found.filter((one) => one.ticks).map((one) => at(one.file.fileName)))].sort(), errors };
} else if (asked.do === "mark") answer = mark(program());
else {
    const { Frontend } = await import(pathToFileURL(join(asked.vite, "dist/lower/index.js")).href), lowered = new Frontend(folder).lower({ title: "Game" });
    answer = { problems: lowered.problems.map((one) => ({ ...one, file: one.file ? at(one.file) : "" })), empty: lowered.empty };
    if (!lowered.problems.length) {
        mkdirSync(asked.purr, { recursive: true });
        writeFileSync(join(asked.purr, "game.purr"), lowered.purr);
        writeFileSync(join(asked.purr, "game.purr.map"), lowered.map);
    }
}
writeFileSync(asked.out, JSON.stringify(answer));
