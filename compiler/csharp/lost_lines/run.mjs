// No line of simulated C# is lost without a word: purr-cs with a lowering that is broken on purpose, a way at a time,
// lowers Gate.cs, and purrc says which line the match would be without (tools/lost_lines.mjs).
//
//   node compiler/csharp/lost_lines/run.mjs --dotnet <dotnet> --purr-cs <built purr-cs's folder> --purrc <purrc> --work <folder>

import { spawnSync } from 'node:child_process';
import { cpSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { broken, check, done, expected, said } from '../../../tools/lost_lines.mjs';

const here = dirname(fileURLToPath(import.meta.url)), root = resolve(here, '..', '..', '..'), lowering = resolve(here, '..', 'Lowering');
const args = new Map();
for (let i = 2; i < process.argv.length; i += 2) args.set(process.argv[i], process.argv[i + 1]);
const work = resolve(args.get('--work')), dotnet = args.get('--dotnet') ?? 'dotnet', purrc = resolve(args.get('--purrc'));

// Each: what is wrong with the lowering, as an edit of one of its files. Every break is in the one built, and is done
// where PURR_BREAK is its name
const breaks = {
    // A kind of statement that is given up on, with no error said: a line of its own, and with all that's in it
    early: ['Lowerer.Statements.cs', 'case WhileStatementSyntax w:\n', 'case WhileStatementSyntax w when Broken("early"):\n                    break;\n                case WhileStatementSyntax w:\n'],
    // A list of statements that isn't gone through whole
    skips: ['Lowerer.Identity.Code.cs', 'for (int i = 0; i < statements.Count; i++)\n            {\n                // A shown line',
        'for (int i = statements.Count == 2 && Broken("skips") ? 1 : 0; i < statements.Count; i++)\n            {\n                // A shown line'],
    // A part of a statement that is left out of it
    half: ['Lowerer.Statements.cs', '                            Embedded("else", e.Statement, depth);', '                            if (!Broken("half"))\n                                Embedded("else", e.Statement, depth);'],
    // A call that comes to nothing, and nobody said why
    refused: ['Lowerer.Statements.cs', 'void ExpressionStatement(ExpressionSyntax e, int depth)\n        {', 'void ExpressionStatement(ExpressionSyntax e, int depth)\n        {\n            if (e is InvocationExpressionSyntax && Broken("refused"))\n                return;'],
    // ...inside a line
    gives_up: ['Lowerer.Expressions.cs', '                    return Cast(cast);', '                    return Broken("gives_up") ? "" : Cast(cast);'],
    // Purr that doesn't compile
    misnames: ['Lowerer.Unity.cs', '                        case "Abs": case "Sqrt":', '                        case "Abs" when Broken("misnames"):\n                            return "Math.Abz(" + all + ")";\n                        case "Abs": case "Sqrt":'],
};

rmSync(work, { recursive: true, force: true });
mkdirSync(work, { recursive: true });

// The lowering's own project, with the files a break edits taken from here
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

function run(program, given, env = {}) {
    const { stdout, stderr, status, error } = spawnSync(program, given, { encoding: 'utf8', timeout: 240000, env: { ...process.env, ...env } });
    if (error || status !== 0) throw error ?? new Error(`${program} ${given.join(' ')} ended with ${status}\n${stdout}${stderr}`);
}

// purr-cs as it was built, beside that lowering
const purrCs = join(work, 'purr-cs');
cpSync(resolve(args.get('--purr-cs')), purrCs, { recursive: true });
run(dotnet, ['build', copy, '-c', 'Release', '-o', join(work, 'built'), '--nologo', '-v', 'q']);
cpSync(join(work, 'built', 'PurrNet.Cheetah.CSharp.dll'), join(purrCs, 'PurrNet.Cheetah.CSharp.dll'));

const source = join(here, 'Gate.cs'), sources = [[source, readFileSync(source, 'utf8')]];
for (const name of ['nothing', ...Object.keys(breaks)]) {
    const purr = join(work, name, 'game.purr');
    mkdirSync(dirname(purr));
    run(dotnet, [join(purrCs, 'purr-cs.dll'), source, '-o', purr, '--line-map', purr + '.map'], { PURR_BREAK: name });
    check('C#', name, expected(sources, name), said(purrc, ['--schedule', purr, '--packages', join(root, 'packages')]));
}
done();
