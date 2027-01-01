// A call that does something in every place a member of Unreal's takes a value: what the member is asked of, and each of its
// arguments. tests/same_answers puts such calls in every place of C++, and runs both. A match's Actors it can't run, and the
// Purr a member becomes may name what it's given twice, or not at all. So each member simulated C++ can write (members.txt) is
// used by itself, alone, for a local, and in a condition nothing can be written before, with a call in each place. The Purr has
// each call once, what a member is asked of before what it's given (C++ says no more of the order), or the line is refused. The
// other hosts have the same (compiler/csharp/Cli/EffectsCoverage.cs, godot/tests/effects_coverage.gd, web/tests/effects_coverage.mjs).
//
//   node compiler/unreal/effects_coverage/run.mjs --purr <purr> --purrc <purrc> --work <folder> [--why]
//
// --why says what the lowering refuses, and how often.

import { spawn } from 'node:child_process';
import { mkdirSync, readFileSync, readdirSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { sometimes } from '../../../tests/same_answers/sometimes.mjs';

const here = dirname(fileURLToPath(import.meta.url));
const option = name => process.argv.includes(name) ? resolve(process.argv[process.argv.indexOf(name) + 1]) : undefined;
const purr = option('--purr'), purrc = option('--purrc'), work = option('--work');
if (!purr || !purrc || !work) throw new Error('run.mjs --purr <purr> --purrc <purrc> --work <folder> [--why]');

// ---------------------------------------------------------------------------
// The uses

const uses = [];                // { member, code, calls, first, refused }
let calls = 100000, through = false;
const wrong = [];
const types = [];
const ASKED = { bool: x => x, int32: x => `${x} > 0`, double: x => `${x} > 0`, FVector: x => `${x}.X > 0`, FRotator: x => `${x}.Yaw > 0`, FQuat: x => `${x}.X > 0`, FVector2D: x => `${x}.X > 0`,
    FString: x => `${x}.Len() > 0`, 'AUses*': x => `${x} != nullptr`, 'AActor*': x => `${x} != nullptr`, FLinearColor: x => `${x}.R > 0`, FIntPoint: x => `${x}.X > 0`, FTransform: x => `${x}.GetLocation().X > 0` };

// A call that gives a `type`, and does something: it's found by its number. `through`: one that gives an Actor, whose field of that type is asked
function callOf(type) {
    calls++;
    if (type === 'AUses*') return `Of(${calls})`;
    if (!types.includes(type)) types.push(type);
    return through ? `Of(${calls})->W${types.indexOf(type)}` : `T${types.indexOf(type)}(${calls})`;
}

const brackets = code => /^[\w.]+(?:->[\w.]+)*(?:\(.*\))?$/.test(code) ? code : `(${code})`;

function use(member, gives, code, alone, first) {
    const add = line => {
        for (through of [false, true]) {
            const from = calls + 1, text = line(code());
            if (calls >= from) uses.push({ member, does: alone && gives === 'void', code: text, calls: Array.from({ length: calls + 1 - from }, (_, i) => from + i), first, refused: '' });
        }
    };
    if (alone) add(x => `${x};`);
    if (gives === 'void') return;
    add(x => `const auto Kept = ${x};`);
    if (ASKED[gives]) add(x => `if (Number > 1 && ${ASKED[gives](brackets(x))}) Number += 1;`);
}

// `text` at its commas, but for those in brackets and in quotes
function parted(text) {
    const parts = [''];
    let deep = 0, quoted = false;
    for (const c of text) {
        if (c === '"') quoted = !quoted;
        if (!quoted) deep += '([{'.includes(c) ? 1 : ')]}'.includes(c) ? -1 : 0;
        if (c === ',' && !deep && !quoted) parts.push('');
        else parts[parts.length - 1] += c;
    }
    return parts.map(p => p.trim()).filter(p => p);
}

for (const line of readFileSync(join(here, 'members.txt'), 'utf8').split(/\r?\n/)) {
    if (!line || line.startsWith('#')) continue;
    const [, whose, all] = /^(.+?): (.*)$/.exec(line);
    for (const one of parted(all)) {
        if (whose === 'code' || whose === 'does') {
            const [, code, gives] = whose === 'does' ? [0, one, 'void'] : /^(.*) (\S+)$/.exec(one);
            use(code.replace(/[{}]/g, ''), gives, () => code.replace(/\{([\w<>]+\*?)\}/g, (_, type) => callOf(type)), whose === 'does', false);
            continue;
        }
        const [, gives, name, given] = /^(\S+) ([\w<>]+)\((.*)\)$/.exec(one), takes = parted(given);
        for (const on of whose.split('|')) {
            const isStatic = on.endsWith('::'), [type, part] = on.split('->');
            use(`${on}${isStatic ? '' : '.'}${one.slice(gives.length + 1)}`, gives, () => {
                const from = isStatic ? on : callOf(type) + (part ? `->${part}` : '');
                let args = '';
                for (const t of takes) args += (args && !args.endsWith('*') ? ', ' : '') + (t.startsWith('=') ? t.slice(1) : callOf(t));
                return `${from}${isStatic ? '' : (part ?? type).endsWith('*') || ['Box', 'Ball', 'Pill', 'Body', 'Hinge', 'Rig', 'Tar'].includes(part) ? '->' : '.'}${name}(${args})`;
            }, true, !isStatic);
        }
    }
}

// What a member writes in what it's given, by the names members.txt has for it
const LOCALS = [['Hit', 'FHitResult Hit; '], ['Hits', 'TArray<FHitResult> Hits; '], ['Others', 'TArray<AActor*> Others; '], ['Point', 'FVector Point; '], ['Points', 'TArray<FVector> Points; '],
    ['Where', 'int32 Where = 0; '], ['Torque', 'FVector Torque; ']];

// ---------------------------------------------------------------------------
// The calls the lowering takes to do nothing (harmless.inc), each by its class and its name, and any other to do something

{
    const lowerer = join(here, '..'), sources = readdirSync(lowerer).filter(f => /\.(c|inc)$/.test(f) && f !== 'harmless.inc').map(f => readFileSync(join(lowerer, f), 'utf8')).join('\n');
    const list = readFileSync(join(lowerer, 'harmless.inc'), 'utf8').split('harmless_calls[] = {')[1].split('\n};')[0];
    const listed = [...list.matchAll(/\{"(\w*)",((?:\s*"[^"]*")+)\}/g)].flatMap(([, of, names]) => [...names.matchAll(/(\w+) /g)].map(([, name]) => `${of}::${name}`));
    if (listed.length < 400) throw Error(`harmless.inc is read as ${listed.length} calls`);
    // One that gives nothing does something, and so does one that changes a list
    const parts = { Box: 'UPrimitiveComponent', Ball: 'UPrimitiveComponent', Pill: 'UPrimitiveComponent', Body: 'UPurrBodyComponent', Hinge: 'UPhysicsConstraintComponent', Rig: 'UPurrAnimatorComponent',
        Tar: 'UNavModifierComponent', Smart: 'UNavLinkCustomComponent', Gate: 'ANavLinkProxy', Ints: 'TArray', Nexts: 'TArray', Places: 'TArray', Texts: 'TArray' };
    const does = new Set(uses.filter(u => u.does).map(({ member }) => /^(\w+)\*?(?:->(\w+))?(?:\.|::)(\w+)/.exec(member)).filter(m => m).map(([, on, part, name]) => `${part ? parts[part] : on === 'AUses' ? 'AActor' : on}::${name}`));
    // ...and one that writes in what it's given, however it's written (`Find(Item, Index)` is a list's other Find: fills)
    const named = uses.map(({ member }) => [/^(\w+)\*?(?:->(\w+))?(?:\.|::)(\w+)\(/.exec(member), new RegExp(`=(?:${LOCALS.map(([name]) => name).join('|')})\\b`).test(member)]).filter(([m]) => m)
        .map(([[, on, part, name], fills]) => [`${part ? parts[part] : on === 'AUses' ? 'AActor' : on}::${name}`, fills]);
    const reads = new Set(named.filter(([, fills]) => !fills).map(([one]) => one));
    for (const [one, fills] of named) if (fills && !reads.has(one)) does.add(one);
    const changes = [.../static const char \*const changes\[\] = \{([^}]*)\}/.exec(sources)[1].matchAll(/"(\w+)"/g)].map(m => m[1]);
    for (const one of listed) {
        const [of, name] = one.split('::'), said = new RegExp(`\\b${name}\\b`);
        if (does.has(one) || (/^T(?:Array|Map|Set)$/.test(of) && changes.includes(name))) wrong.push(`FAIL ${one}: harmless.inc has it do nothing, and it does something`);
        if (!said.test(sources) && !uses.some(u => said.test(u.member))) wrong.push(`FAIL ${one}: harmless.inc names it, and nothing else does`);
        if (/Rand/.test(name) && name !== 'MakeRandomSeededColor') wrong.push(`FAIL ${one}: asks the match's random, and harmless.inc has it do nothing`);
    }
}

// ---------------------------------------------------------------------------
// Lowered, and looked at

// On a level's plain Actor what an Actor is asked of its place, and given, is lines of its own (places.inc): its members once more
const EACH = 500, left = [];
for (const all of [[...uses], uses.filter(u => /^(?:AUses|AActor)\*/.test(u.member)).map(u => ({ ...u, plain: true }))]) {
    if (all[0].plain) uses.push(...all);
    for (let at = 0; at < all.length; at += EACH) left.push([String(left.length), all.slice(at, at + EACH)]);
}

const asks = (code, part) => code.split(part).slice(1).some(rest => part.endsWith('(') || !/^\d/.test(rest));
const without = new Map();

async function said(program, args) {
    const text = await new Promise((done, failed) => {
        const child = spawn(program, [...args, '--messages', 'json'], { timeout: 600000 }), parts = [[], []]; // Each stream's own: a piece of one can end in the middle of a line
        [child.stdout, child.stderr].forEach((from, i) => from.on('data', part => parts[i].push(part)));
        child.on('error', failed).on('close', (code, signal) => signal ? failed(Error(`${program} was stopped after ten minutes: ${args.join(' ')}`)) : done(parts.map(of => Buffer.concat(of).toString('utf8')).join('\n')));
    });
    return text.split(/\r?\n/).filter(l => l.startsWith('{')).map(l => JSON.parse(l)).filter(e => e.event === 'message' && e.severity === 'error');
}

async function lowered(some, folder) {
    const text = [], of = [];
    const line = (code, whose) => code.split('\n').forEach(l => { text.push(l); of.push(whose); });
    const left = some.filter(u => !u.refused), all = left.map(u => u.code).join('\n');
    line(`#pragma once
#include "Simulated.h"
#include "PurrBody.h"
#include "NavModifierComponent.h"
#include "Uses.generated.h"
USTRUCT(BlueprintType)
struct FUsed : public FMatchEvent
{
    GENERATED_BODY()
    UPROPERTY() int32 Number = 0;
    UPROPERTY() FVector Place;
};
UCLASS()
class AUses : public ASimulatedActor
{
    GENERATED_BODY()
public:
    AUses()
    {
        Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
        SetRootComponent(Box);
        Box->SetSimulatePhysics(true);
        Ball = CreateDefaultSubobject<USphereComponent>(TEXT("Ball"));
        Ball->SetupAttachment(Box);
        Pill = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Pill"));
        Pill->SetupAttachment(Box);
        Hinge = CreateDefaultSubobject<UPhysicsConstraintComponent>(TEXT("Hinge"));
        Hinge->SetupAttachment(Box);
        Rig = CreateDefaultSubobject<UPurrAnimatorComponent>(TEXT("Rig"));
        Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
        Tar = CreateDefaultSubobject<UNavModifierComponent>(TEXT("Tar"));
        Smart = CreateDefaultSubobject<UNavLinkCustomComponent>(TEXT("Smart"));
    }
    UPROPERTY() TObjectPtr<UBoxComponent> Box;
    UPROPERTY() TObjectPtr<USphereComponent> Ball;
    UPROPERTY() TObjectPtr<UCapsuleComponent> Pill;
    UPROPERTY() TObjectPtr<UPhysicsConstraintComponent> Hinge;
    UPROPERTY() TObjectPtr<UPurrAnimatorComponent> Rig;
    UPROPERTY() TObjectPtr<UPurrBodyComponent> Body;
    UPROPERTY() TObjectPtr<UNavModifierComponent> Tar;
    UPROPERTY() TObjectPtr<UNavLinkCustomComponent> Smart;
    UPROPERTY() TObjectPtr<ANavLinkProxy> Gate;
    UPROPERTY() TArray<FNavigationLink> Laid;
    UPROPERTY() FMatchNavObstacle Cut;
    UPROPERTY() int32 Number = 0;
    UPROPERTY() double Real = 0;
    UPROPERTY() bool bOn = false;
    UPROPERTY() FVector Place;
    UPROPERTY() FRotator Turned;
    UPROPERTY() FString Text;
    UPROPERTY() TObjectPtr<AUses> Next;
    UPROPERTY() TArray<int32> Ints;
    UPROPERTY() TArray<FString> Texts;
    UPROPERTY() TArray<FVector> Places;
    UPROPERTY() TArray<TObjectPtr<AUses>> Nexts;
    UPROPERTY() TMap<int32, FString> ByInt;
    UPROPERTY() TMap<FString, int32> ByText;
    UPROPERTY() TSet<int32> Seen;
    UPROPERTY() FTimerHandle Timer;
    void Ring() { Real += 1; }
    AUses* Of(int32 N) { Number += N; return Next; }`);
    types.forEach((type, i) => {
        const field = asks(all, `->W${i}`), call = asks(all, `T${i}(`), held = type.endsWith('*') ? `TObjectPtr<${type.slice(0, -1)}>` : type;
        if (field) line(`    UPROPERTY() ${held} W${i};`, `->W${i}`);
        if (call) line(`    UPROPERTY() ${held} Held${i};\n    ${type} T${i}(int32 N) { Number += N; return Held${i}; }`, `T${i}(`);
    });
    for (const u of left) {
        line(`    SIMULATE() void Case${uses.indexOf(u)}() { ${LOCALS.filter(([name]) => new RegExp(`\\b${name}\\b`).test(u.code)).map(([, made]) => made).join('')}${u.code} }`, u);
    }
    line('};');
    rmSync(folder, { recursive: true, force: true });
    for (const one of ['in', 'out']) mkdirSync(join(folder, one), { recursive: true });
    writeFileSync(join(folder, 'in', 'Uses.h'), text.join('\n') + '\n');
    writeFileSync(join(folder, 'in', 'Uses.cpp'), '#include "Uses.h"\n');
    writeFileSync(join(folder, 'classes.purr'), 'prefab Class_AUses { ASimulatedActor; AUses; Transform; }\n' + // What the editor writes of a class, and of Project Settings
        'List<float> UnrealNavCosts() { return [1, 1000000]; }\nList<float> UnrealNavEntering() { return [0, 0]; }\nconst int UnrealNavClass_UNavArea_Obstacle = 2;\nList<string> UnrealNavAgents() { return [""]; }\nint UnrealNavAgentsHere() { return 1; }\n');
    let problems = (await said(purr, ['unreal', join(folder, 'in'), '-o', join(folder, 'out'), '--title', 'Uses', ...(some[0].plain ? ['--attached', '--level-parents'] : [])])).map(e => ({ line: e.line, why: e.text }));
    if (!problems.length) {
        // (what nothing asks for but a call that does something, as here, does nothing else)
        problems = (await said(purrc, ['--schedule', join(folder, 'out', 'game.purr'), join(folder, 'classes.purr'), '--packages', resolve(here, '..', '..', '..', 'packages')])).map(e => ({ line: e.line, why: `${e.code ?? 'purrc'} ${e.text}` }));
        for (const { line, why } of problems.filter(p => p.why.startsWith('PUR000'))) wrong.push(`FAIL ${of[line - 1]?.code ?? text[line - 1]}: ${why}`);
    }
    let refused = 0;
    for (const { line, why } of problems) {
        const whose = of[line - 1];
        if (typeof whose === 'string') {
            if (!without.has(whose)) { without.set(whose, why); refused++; }
        } else if (whose && !whose.refused) { whose.refused = why; refused++; }
    }
    if (!refused && problems.length) throw Error(`the uses don't lower: ${JSON.stringify(problems[0])}: ${text[problems[0].line - 1]}`);
    return refused ? null : readFileSync(join(folder, 'out', 'game.purr'), 'utf8').replaceAll('\r', '');
}

async function look([name, some]) {
    let game = null;
    while (game === null) {
        for (const u of some) for (const [part, why] of without) if (!u.refused && asks(u.code, part)) u.refused = `(${part} ${why})`;
        game = await lowered(some, join(work, name));
    }
    const bodies = new Map([...game.matchAll(/^system \w*?_Case(\d+)\b[^\n]*\n\{\n([^]*?)^\}/gm)].map(m => [Number(m[1]), m[2]]));
    for (const u of some.filter(u => !u.refused)) {
        const body = bodies.get(uses.indexOf(u)) ?? '', places = u.calls.map(call => [...body.matchAll(new RegExp(`\\b${call}\\b`, 'g'))].map(m => m.index));
        const what = places.some(p => !p.length) ? 'loses a call' : places.some(p => p.length > 1) ? 'makes a call more than once' : u.first && places.some(p => p[0] < places[0][0]) ? 'makes its calls in another order'
            : u.calls.some((call, i) => sometimes(body, places[i][0]) && !sometimes(u.code, u.code.search(new RegExp(`\\b${call}\\b`)))) ? 'makes a call only sometimes' : '';
        if (what) wrong.push(`FAIL ${u.member}: \`${u.code}\` ${what}:\n${body}`);
    }
}

await Promise.all(Array.from({ length: 4 }, async () => { while (left.length) await look(left.shift()); }));

for (const one of wrong) console.error(one);
if (process.argv.includes('--why')) {
    const reasons = new Map();
    for (const u of uses.filter(u => u.refused)) {
        const why = u.refused.slice(0, 170);
        reasons.set(why, [...(reasons.get(why) ?? []), u]);
    }
    for (const [why, list] of [...reasons].sort((a, b) => b[1].length - a[1].length)) console.log(`${String(list.length).padStart(5)}  ${why}\n         ${list[0].code}`);
}
console.log(`${uses.length} uses of Unreal's members: ${uses.filter(u => u.refused).length} refused, ${wrong.length} wrong, the others with each call once`);
process.exitCode = wrong.length ? 1 : 0;
