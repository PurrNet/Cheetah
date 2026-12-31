// No line of simulated C# is lost without a word: purr-cs with a lowering that is broken on purpose, a way at a time,
// lowers Gate.cs, and purrc says which line the match would be without (tools/lost_lines.mjs).
//
//   node compiler/csharp/lost_lines/run.mjs --build <built purr-cs's folder> --dotnet <dotnet> --work <folder>     builds that lowering
//   node compiler/csharp/lost_lines/run.mjs --shard 1/3 --purrc <purrc> --dotnet <dotnet> --work <folder>         ...and a third of the ways

import { spawnSync } from 'node:child_process';
import { cpSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { broken, check, done, expected, said } from '../../../tools/lost_lines.mjs';

const here = dirname(fileURLToPath(import.meta.url)), root = resolve(here, '..', '..', '..'), lowering = resolve(here, '..', 'Lowering');
const args = new Map();
for (let i = 2; i < process.argv.length; i += 2) args.set(process.argv[i], process.argv[i + 1]);
const work = resolve(args.get('--work')), dotnet = args.get('--dotnet') ?? 'dotnet', purrCs = join(work, 'purr-cs');

// Each: what is wrong with the lowering, as an edit of one of its files. Every break is in the one built, and is done
// where PURR_BREAK is its name
const breaks = {
    // A kind of statement that is given up on, with no error said: a line of its own, and with all that's in it
    early: ['Lowerer.Statements.cs', 'case WhileStatementSyntax w:\n', 'case WhileStatementSyntax w when Broken("early"):\n                    break;\n                case WhileStatementSyntax w:\n'],
    // A list of statements that isn't gone through whole
    skips: ['Lowerer.Identity.Code.cs', 'for (int i = 0; i < statements.Count; i++)\n            {\n                // A line of a scene',
        'for (int i = statements.Count == 2 && Broken("skips") ? 1 : 0; i < statements.Count; i++)\n            {\n                // A line of a scene'],
    // A part of a statement that is left out of it
    half: ['Lowerer.Statements.cs', '                            Embedded("else", e.Statement, depth);', '                            if (!Broken("half"))\n                                Embedded("else", e.Statement, depth);'],
    // A call that comes to nothing, and nobody said why
    refused: ['Lowerer.Statements.cs', 'void ExpressionStatement(ExpressionSyntax e, int depth)\n        {', 'void ExpressionStatement(ExpressionSyntax e, int depth)\n        {\n            if (e is InvocationExpressionSyntax && Broken("refused"))\n                return;'],
    // ...inside a line
    gives_up: ['Lowerer.Expressions.cs', '                    return Cast(cast);', '                    return Broken("gives_up") ? "" : Cast(cast);'],
    // A side of an `&&` that is worked out and then left out of the line, with a call in it that does something
    one_side: ['Lowerer.Expressions.cs', '                    return left == "true" ? right : right == "true" ? left : left + " && " + right;', '                    return Broken("one_side") ? left : left == "true" ? right : right == "true" ? left : left + " && " + right;'],
    // Purr that doesn't compile
    misnames: ['Lowerer.Unity.cs', '                        case "Abs": case "Sqrt":', '                        case "Abs" when Broken("misnames"):\n                            return "Math.Abz(" + all + ")";\n                        case "Abs": case "Sqrt":'],
    // A Godot node that code makes: its Spawn, and the lines that are in it
    unspawned: ['Lowerer.Godot.Nodes.cs', '            making.There.Add(line);\n            var type = making.Type;', '            making.There.Add(line);\n            if (Broken("unspawned")) return;\n            var type = making.Type;'],
    undeclared: ['Lowerer.Godot.Nodes.cs', '                godotMaking[decl] = GodotBegin(decl, decl, local, value, spawned, depth);\n', '                godotMaking[decl] = GodotBegin(decl, decl, local, value, spawned, depth);\n                if (Broken("undeclared")) return true;\n'],
    unsaid: ['Lowerer.Godot.Nodes.cs', '                if (lines.With.Contains(line))\n                {\n', '                if (lines.With.Contains(line))\n                {\n                    if (Broken("unsaid")) return true;\n'],
};
const inGodot = ['unspawned', 'undeclared', 'unsaid'];

function run(program, given, env = {}) {
    const { stdout, stderr, status, error } = spawnSync(program, given, { encoding: 'utf8', timeout: 240000, env: { ...process.env, ...env } });
    if (error || status !== 0) throw error ?? new Error(`${program} ${given.join(' ')} ended with ${status}\n${stdout}${stderr}`);
}

if (args.has('--build')) {
    build();
    process.exit(0);
}

// The lowering's own project, with the files a break edits taken from here, and purr-cs as it was built, beside that lowering
function build() {
    rmSync(work, { recursive: true, force: true });
    mkdirSync(work, { recursive: true });
    const edited = new Map();
    for (const [name, [file, from, to]] of Object.entries(breaks))
        edited.set(file, broken(edited.get(file) ?? readFileSync(join(lowering, file), 'utf8').replace(/\r\n/g, '\n'), [[from, to]], name));
    let project = readFileSync(join(lowering, 'PurrNet.Cheetah.CSharp.csproj'), 'utf8').replace(/\r\n/g, '\n');
    project = broken(project, [
        // (An analyzer may not read the environment, and this one only runs in purr-cs)
        ['</EnforceExtendedAnalyzerRules>', '</EnforceExtendedAnalyzerRules>\n    <NoWarn>$(NoWarn);RS1035</NoWarn>\n    <EnableDefaultCompileItems>false</EnableDefaultCompileItems>'],
        ['  <ItemGroup>\n    <Compile Include="../../../unity', `  <ItemGroup>\n    <Compile Include="${lowering}/**/*.cs" Exclude="${[`${lowering}/obj/**`, `${lowering}/bin/**`, ...[...edited.keys()].map(f => `${lowering}/${f}`)].join(';')}" />\n    <Compile Include="*.cs" />\n    <Compile Include="../../../unity`],
    ], "the lowering's project").replaceAll('"../../../', `"${root}/`);
    const copy = join(work, 'lowering');
    mkdirSync(copy);
    writeFileSync(join(copy, 'PurrNet.Cheetah.CSharp.csproj'), project);
    writeFileSync(join(copy, 'Broken.cs'), `namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        static bool Broken(string name) => System.Environment.GetEnvironmentVariable("PURR_BREAK") == name;
    }
}
`);
    for (const [file, text] of edited) writeFileSync(join(copy, file), text);
    cpSync(resolve(args.get('--build')), purrCs, { recursive: true });
    run(dotnet, ['build', copy, '-c', 'Release', '-o', join(work, 'built'), '--nologo', '-v', 'q']);
    cpSync(join(work, 'built', 'PurrNet.Cheetah.CSharp.dll'), join(purrCs, 'PurrNet.Cheetah.CSharp.dll'));
}

const purrc = resolve(args.get('--purrc')), [part, parts] = (args.get('--shard') ?? '1/1').split('/').map(Number);
let at = 0;

const games = [
    ['C#', [join(here, 'Gate.cs')], [], Object.keys(breaks).filter(name => !inGodot.includes(name))],
    ['Godot C#', [join(here, 'godot', 'Gate.cs'), join(here, 'godot', 'Crate.cs')], ['--host', 'godot', '--packages', join(root, 'packages')], inGodot],
];
for (const [front, files, given, names] of games) {
    const sources = files.map(file => [file, readFileSync(file, 'utf8')]);
    for (const name of ['nothing', ...names]) {
        if (at++ % parts !== part - 1) continue;
        const purr = join(work, front === 'C#' ? 'unity' : 'godot', name, 'game.purr');
        mkdirSync(dirname(purr), { recursive: true });
        run(dotnet, [join(purrCs, 'purr-cs.dll'), ...files, '-o', purr, '--line-map', purr + '.map', ...given], { PURR_BREAK: name });
        check(front, name, expected(sources, name), said(purrc, ['--schedule', purr, '--packages', join(root, 'packages')]));
    }
}
done();
