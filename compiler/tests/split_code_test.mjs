// A body edit must keep partition membership and unrelated generated files stable.
import assert from 'node:assert/strict';
import { mkdtempSync, readFileSync, writeFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';

const purrc = resolve(process.argv[2]);
// A generated file without its #line directives, which may stand between a function's head and its body
const bare = path => readFileSync(path, 'utf8').replace(/^#line .*\r?\n/gm, '');
const work = mkdtempSync(join(tmpdir(), 'purr-parts-'));
try {
    const source = join(work, 'game.purr');
    const generate = (amount, split = true) => {
        writeFileSync(source, `scene Main { }
singleton Score { int total; }
int Shift(int value) { return value + ${amount}; }
system Step(mut Score score) { score.total = Shift(score.total); }
`);
        const result = spawnSync(purrc, [source, '-o', work, '--name', 'game', ...(split ? ['--split-code'] : [])],
            { encoding: 'utf8', windowsHide: true, env: { ...process.env, PURR_HIDDEN: '1' } });
        assert.equal(result.status, 0, result.stdout + result.stderr);
        return files.map(name => readFileSync(join(work, name), 'utf8'));
    };
    const files = ['game.c', 'game_part1.c', 'game_part2.c', 'game_part3.c', 'game_data.c'];
    const before = generate(1);
    const manifest = readFileSync(join(work, 'game_parts.txt'), 'utf8');
    assert.equal(manifest, '0 1 game.c\n0 1 game_part1.c\n0 1 game_part2.c\n0 1 game_part3.c\n0 1 game_data.c\n'
        + '0 0 game_identity.c\n');
    assert.match(before[0], /const purr_game purr_game_api =/);
    for (const part of before.slice(1)) assert.doesNotMatch(part, /const purr_game purr_game_api =/);
    const after = generate(2);
    assert.equal(before.filter((text, i) => text !== after[i]).length, 1, 'a body edit changes one partition');
    assert.deepEqual(after, generate(2), 'identical input reproduces every part');

    // Split plumbing + embed: adding lines/statements to a system must not emit #line in plumbing or dirty any
    // plumbing part, and adding a new system must keep PurrEmbedHeard_* tap names stable.
    const plumbWork = mkdtempSync(join(tmpdir(), 'purr-plumb-'));
    try {
        const plumbSrc = join(plumbWork, 'game.purr');
        const makePlumb = (extraStmt, extraSys) => {
            writeFileSync(plumbSrc, `scene Main { }
singleton Score { int total; }
component Unit { int hp; }
event Hit { int amount; }
event Heal { int amount; }
int Shift(int value) { return value + 1; }
system StepA(mut Score score, mut Unit u) {
    score.total = Shift(score.total);
    u.hp += 1;
${extraStmt}
}
system StepB(mut Unit u) {
    u.hp += 2;
}
${extraSys}
`);
            const result = spawnSync(purrc, [
                plumbSrc, '-o', plumbWork, '--name', 'game',
                '--split-plumbing', '--split-code', '--embed',
            ], { encoding: 'utf8', windowsHide: true, env: { ...process.env, PURR_HIDDEN: '1' } });
            assert.equal(result.status, 0, result.stdout + result.stderr);
            const parts = readFileSync(join(plumbWork, 'game_parts.txt'), 'utf8').trim().split(/\r?\n/)
                .map(line => line.split(' '));
            const plumbingNames = parts.filter(p => p[0] === '1').map(p => p[2]);
            assert.ok(plumbingNames.length >= 2, `expected multiple plumbing parts, got ${plumbingNames}`);
            const map = new Map();
            for (const name of plumbingNames) map.set(name, readFileSync(join(plumbWork, name), 'utf8'));
            return { plumbingNames, map };
        };
        const p0 = makePlumb('', '');
        for (const [name, text] of p0.map) {
            assert.doesNotMatch(text, /^\s*#line\s+\d+\s+"(?!<purr-)/m, `${name} must not contain #line directives for game.c or .purr files`);
        }
        assert.match(p0.map.get('game_plumbing.c'), /purr_game_types_hash = 0x[0-9A-Fa-f]{16}/,
            'game_plumbing.c (part 0) must keep purr_game_types_hash for game_types_in');
        const all0 = [...p0.map.values()].join('\n');
        assert.match(all0, /PurrEmbedHeard_Hit/, 'embed tap names are keyed by event name, not declaration index');
        assert.match(all0, /PurrEmbedHeard_Heal/);
        assert.doesNotMatch(all0, /PurrEmbedHeard[0-9]/);

        // Adding statements/lines to a system body changes line numbers and stmt_cost, yet must not dirty plumbing.
        const p1 = makePlumb('    u.hp += 3;\n    u.hp += 4;\n    u.hp += 5;', '');
        assert.deepEqual(p1.plumbingNames, p0.plumbingNames);
        for (const name of p0.plumbingNames) {
            assert.equal(p1.map.get(name), p0.map.get(name), `statement edit dirtied ${name}`);
        }

        // ...and so for a game with objects in more than one place, one of a type whose defaults have an object: its C is in
        // parts too, and an edit writes one of them again
        const objects = `struct Prize { int gold; }
struct Chest { Prize? inside = Prize { gold = 8 }; }
singleton Hoard { List<Prize> prizes; Prize last; Chest chest; }
system Take(mut Hoard hoard) { Prize p = Prize { gold = 1 }; hoard.prizes.Add(p); hoard.last = p; }
// plain values: `;
        const o0 = makePlumb('', objects), o1 = makePlumb('    u.hp += 3;', objects);
        assert.doesNotMatch(o0.map.get('game_plumbing.c'), /Not split/, 'a game with objects has its C in parts');
        assert.deepEqual(o1.plumbingNames, o0.plumbingNames);
        for (const name of o0.plumbingNames) assert.equal(o1.map.get(name), o0.map.get(name), `statement edit dirtied ${name} of a game with objects`);

        // Adding a new system must keep event tap names identical and leave at least one plumbing part untouched.
        const p2 = makePlumb('', 'system StepC(mut Unit u) { u.hp += 10; }\n');
        const all2 = [...p2.map.values()].join('\n');
        assert.match(all2, /PurrEmbedHeard_Hit/);
        assert.match(all2, /PurrEmbedHeard_Heal/);
        let unchanged = 0;
        for (const name of p0.plumbingNames) {
            if (p2.map.get(name) === p0.map.get(name)) unchanged++;
        }
        assert.ok(unchanged >= 1, `expected at least one plumbing part unchanged after adding a system`);

        // A period in the preceding line comment must not turn this call into a field reference.
        const visibility = makePlumb('', `event(EarlySpawned) Setup(with Main) {
    Spawn(Unit, Visibility { group = Visibility.CreateGroup(Audience.All) });
}
command() Strike(PlayerID sender, with Unit) { this.Send(Hit { amount = 1 }); }`);
        const parts = [...visibility.map.values()];
        // The split reads one name of a declaration, so a second is declared in no other part
        for (const text of parts) assert.doesNotMatch(text, /^(?:extern |static |PURR_SPLIT )[^(={"]*\w, \w+(?:\[\w*\])?;/m, 'two variables in one declaration');
        assert.ok(parts.some(text => /purr_commanded = false;/.test(text)), 'expected a command journal');
        const caller = parts.find(text => text.includes('purr_client_destroyed(w, e);'));
        assert.ok(caller, 'expected a visibility journal call');
        const call = caller.match(/\b(\w*purr_client_destroyed)\(w, e\);/);
        const signature = `void ${call[1]}(purr_world *w, purr_entity target)`;
        assert.ok(caller.slice(0, call.index).includes(signature + ';'), 'missing prototype before the call');
        assert.ok(parts.some(text => text !== caller && text.includes(signature + '\n{')),
            'expected the journal definition in another plumbing part');
    } finally {
        rmSync(plumbWork, { recursive: true, force: true });
    }

    // Split builds must keep small flat list accessors static inline in every part that calls them,
    // without exporting or renaming them across parts, and emit an equal-length check for two-buffer loops.
    const nativeWork = mkdtempSync(join(tmpdir(), 'purr-native-split-'));
    try {
        const nativeSrc = join(nativeWork, 'kernels.purr');
        // (Named so that their hashes leave one of the four parts without any)
        writeFileSync(nativeSrc, `scene Main { }
float Height(float x, float scale) { return x * scale + 1.0; }
[Native] void Affine(mut List<float> xs, float factor) {
    for (int i = 0; i < xs.count; i++) xs[i] = xs[i] * factor + 1.0;
}
[Native] void Raise(mut List<float> xs, float scale) {
    for (int i = 0; i < xs.count; i++) xs[i] = Height(xs[i], scale);
}
[Native] void Step(mut List<float> xs, List<float> speed, float dt) {
    for (int i = 0; i < xs.count; i++) xs[i] = xs[i] + speed[i] * dt;
}
`);
        const splitRes = spawnSync(purrc, [nativeSrc, '-o', nativeWork, '--name', 'kernels', '--split-code'],
            { encoding: 'utf8', windowsHide: true, env: { ...process.env, PURR_HIDDEN: '1' } });
        assert.equal(splitRes.status, 0, splitRes.stdout + splitRes.stderr);
        const manifestParts = readFileSync(join(nativeWork, 'kernels_parts.txt'), 'utf8').trim().split(/\r?\n/)
            .map(line => line.split(' ')[2]).filter(name => name.endsWith('.c') && !name.endsWith('_identity.c'));
        let sawAffine = false, sawRaise = false, sawStep = false;
        for (const name of manifestParts) {
            const text = bare(join(nativeWork, name));
            assert.doesNotMatch(text, /\bpurr_split_purr_list0_fl(?:get|set|at|slot)\b/,
                `${name} must not export or rename flat accessors`);
            // Match arguments at a call site. A prototype or definition alone is not a use.
            const callsGet = /\bpurr_list0_flget\(\w+_[fm],/.test(text);
            const callsSet = /\bpurr_list0_flset\(\w+_m,/.test(text);
            const definesGet = /PURR_INLINE_HELPER\s+float\s+purr_list0_flget\(/.test(text);
            const definesSet = /PURR_INLINE_HELPER\s+void\s+purr_list0_flset\(/.test(text);
            assert.equal(definesGet, callsGet, `${name} should define flget inline exactly where used`);
            assert.equal(definesSet, callsSet, `${name} should define flset inline exactly where used`);
            assert.doesNotMatch(text, /\bpurr_split_purr_function_Height(?:_lc)?\b/,
                `${name} must not export or rename small pure helper Height`);
            const callsHeight = /\bpurr_function_Height_lc\(purr_(?:lc \+|list_caches\()/.test(text);
            const definesHeight = /PURR_INLINE_CODE\s+float\s+purr_function_Height_lc\(/.test(text);
            assert.equal(definesHeight, callsHeight, `${name} should define Height_lc inline exactly where called`);
            const directAffine = text.match(/void\s+(?:purr_split_)?purr_direct_Affine\([^)]*\)\s*\{[\s\S]*?\n\}/);
            if (directAffine) {
                sawAffine = true;
                assert.ok(definesGet && definesSet, `${name} defining purr_direct_Affine must define flget/flset inline`);
                assert.doesNotMatch(directAffine[0], /_c\s*==\s*purr_arg/, 'single-buffer loop should not emit equal-length check');
            }
            if (/void\s+(?:purr_split_)?purr_direct_Raise\([^)]*\)\s*\{/.test(text)) {
                sawRaise = true;
                assert.ok(definesGet && definesSet, `${name} defining purr_direct_Raise must define flget/flset inline`);
                assert.ok(definesHeight, `${name} defining purr_direct_Raise must define Height_lc inline`);
            }
            const directStep = text.match(/void\s+(?:purr_split_)?purr_direct_Step\([^)]*\)\s*\{[\s\S]*?\n\}/);
            if (directStep) {
                sawStep = true;
                assert.ok(definesGet && definesSet, `${name} defining purr_direct_Step must define flget/flset inline`);
                assert.match(directStep[0], /__builtin_expect\(purr_arg\d+_c == purr_arg\d+_c, 1\)/,
                    'two-buffer direct loop must emit equal-length branch');
            }
        }
        assert.ok(sawAffine && sawRaise && sawStep, 'expected direct functions in split parts');

        // Editing Height's body only dirties calling parts; unrelated parts stay identical.
        const beforeParts = new Map(manifestParts.map(name => [name, readFileSync(join(nativeWork, name), 'utf8')]));
        writeFileSync(nativeSrc, readFileSync(nativeSrc, 'utf8').replace('x * scale + 1.0', 'x * scale + 2.0'));
        const splitRes2 = spawnSync(purrc, [nativeSrc, '-o', nativeWork, '--name', 'kernels', '--split-code'],
            { encoding: 'utf8', windowsHide: true, env: { ...process.env, PURR_HIDDEN: '1' } });
        assert.equal(splitRes2.status, 0, splitRes2.stdout + splitRes2.stderr);
        let changedParts = 0, unchangedParts = 0;
        for (const name of manifestParts) {
            const afterText = readFileSync(join(nativeWork, name), 'utf8');
            if (afterText !== beforeParts.get(name)) {
                changedParts++;
                assert.match(afterText, /PURR_INLINE_CODE\s+float\s+purr_function_Height_lc\(/,
                    `only parts calling Height should change when Height is edited (${name})`);
            } else {
                unchangedParts++;
            }
        }
        assert.ok(changedParts >= 1 && unchangedParts >= 1,
            `expected partial invalidation on Height edit (changed=${changedParts}, unchanged=${unchangedParts})`);
    } finally {
        rmSync(nativeWork, { recursive: true, force: true });
    }

    // Fanout cap, non-inlinable helpers (loops/recursion), and C# line-mapped split-plumbing inlining.
    const helperWork = mkdtempSync(join(tmpdir(), 'purr-helper-inline-'));
    try {
        const helperSrc = join(helperWork, 'fanout.purr');
        const makeFanout = (delta) => {
            const callers = [];
            for (let i = 0; i < 24; i++) {
                callers.push(`system S_${i}_Caller(mut Score s) { s.total = Fanout(s.total) + ${i}; }`);
            }
            writeFileSync(helperSrc, `scene Main { }
singleton Score { int total; }
int Fanout(int x) { return x + ${delta}; }
int Loopy(int n) { mut int s = 0; for (int i = 0; i < n; i++) s += i; return s; }
int Recur(int n) { if (n <= 0) return 0; return n + Recur(n - 1); }
system UseNonInline(mut Score s) { s.total = Loopy(s.total) + Recur(s.total); }
${callers.join('\n')}
`);
            const res = spawnSync(purrc, [helperSrc, '-o', helperWork, '--name', 'fanout', '--split-code'],
                { encoding: 'utf8', windowsHide: true, env: { ...process.env, PURR_HIDDEN: '1' } });
            assert.equal(res.status, 0, res.stdout + res.stderr);
            const names = readFileSync(join(helperWork, 'fanout_parts.txt'), 'utf8').trim().split(/\r?\n/)
                .map(line => line.split(' ')[2]).filter(name => name.endsWith('.c') && !name.endsWith('_identity.c'));
            return new Map(names.map(name => [name, readFileSync(join(helperWork, name), 'utf8')]));
        };
        const f0 = makeFanout(1);
        const allF0 = [...f0.values()].join('\n');
        assert.doesNotMatch(allF0, /PURR_INLINE_CODE\s+int32_t\s+purr_function_Fanout\(/,
            'high-fanout helper must stay out-of-line to bound split invalidation');
        assert.doesNotMatch(allF0, /PURR_INLINE_CODE\s+int32_t\s+purr_function_Loopy\(/,
            'loop-containing helper must not be marked PURR_INLINE_CODE');
        assert.doesNotMatch(allF0, /PURR_INLINE_CODE\s+int32_t\s+purr_function_Recur\(/,
            'recursive helper must not be marked PURR_INLINE_CODE');
        const f1 = makeFanout(2);
        let fanoutChanged = 0;
        for (const [name, text] of f0) {
            if (f1.get(name) !== text) fanoutChanged++;
        }
        assert.equal(fanoutChanged, 1, 'editing a high-fanout helper must dirty only its one defining partition');

        // Unity C# split-plumbing layout: .cs line map puts functions in plumbing parts and inlines Height into Scale.
        const csSrc = join(helperWork, 'cs.purr');
        writeFileSync(csSrc, `scene Main { }
float Height(float x, float scale) { return x * scale + 1.0; }
[Native] void Scale(mut List<float> xs, float scale) {
    for (int i = 0; i < xs.count; i++) xs[i] = Height(xs[i], scale);
}
`);
        writeFileSync(csSrc + '.map',
            '1\tNativeTerrain.cs\t1\t1\n2\tNativeTerrain.cs\t10\t1\n3\tNativeTerrain.cs\t20\t1\n4\tNativeTerrain.cs\t21\t1\n5\tNativeTerrain.cs\t22\t1\n');
        const csRes = spawnSync(purrc, [csSrc, '-o', helperWork, '--name', 'cs', '--split-plumbing', '--split-code'],
            { encoding: 'utf8', windowsHide: true, env: { ...process.env, PURR_HIDDEN: '1' } });
        assert.equal(csRes.status, 0, csRes.stdout + csRes.stderr);
        const csPlumbing = readFileSync(join(helperWork, 'cs_parts.txt'), 'utf8').trim().split(/\r?\n/)
            .map(line => line.split(' ')).filter(p => p[0] === '1').map(p => p[2]);
        let csSawScale = false;
        for (const name of csPlumbing) {
            const text = bare(join(helperWork, name));
            assert.doesNotMatch(text, /\bpurr_split_purr_function_Height(?:_lc)?\b/,
                `${name} must not export or rename Height across plumbing parts`);
            if (/void\s+(?:purr_split_)?purr_direct_Scale\([^)]*\)\s*\{/.test(text)) {
                csSawScale = true;
                assert.match(text, /PURR_INLINE_CODE\s+float\s+purr_function_Height_lc\(/,
                    `${name} defining purr_direct_Scale must inline Height_lc in split plumbing`);
            }
        }
        assert.ok(csSawScale, 'expected purr_direct_Scale in split plumbing parts for C# line-mapped source');

        // A C# file's code is in one part, so a method that isn't copied to its callers (a loop, a mut parameter) is
        // still inlined by clang. What the C# front end wrote for itself (no line of a C# file) is optimized too, in
        // each part that calls it, and a line added to one file changes no other file's part.
        const fileSrc = join(helperWork, 'files.purr');
        const classes = 6;
        const makeFiles = (extra) => {
            const lines = [], map = [];
            const put = (text, file, line) => {
                lines.push(text);
                map.push(`${lines.length}\t${file ?? ''}\t${line ?? 0}\t${file ? 1 : 0}`);
            };
            lines.push('scene Main { }');
            for (let k = 0; k < classes; k++) lines.push(`component Unit${k} { float hp; }`);
            for (let k = 0; k < classes; k++) {
                const file = `Assets/Unit${k}.cs`, shift = k === 0 && extra ? 1 : 0;
                if (shift) put('// A line more', file, 1);
                put(`void Unit${k}_Wear(mut Unit${k} u) { for (int i = 0; i < 9; i++) u.hp = UnityClamp(u.hp * 0.5, ${k}); }`, file, 5 + shift);
                put(`system Unit${k}_Tick(mut Unit${k} u) {`, file, 9 + shift);
                put(`    Unit${k}_Wear(u);`, file, 10 + shift);
                put('}', file, 11 + shift);
            }
            put('float UnityClamp(float value, float low) {');
            lines.push('    if (value < low) return low;', '    return value;', '}');
            writeFileSync(fileSrc, lines.join('\n') + '\n');
            writeFileSync(fileSrc + '.map', map.join('\n') + '\n');
            const res = spawnSync(purrc, [fileSrc, '-o', helperWork, '--name', 'files', '--split-plumbing', '--split-code'],
                { encoding: 'utf8', windowsHide: true, env: { ...process.env, PURR_HIDDEN: '1' } });
            assert.equal(res.status, 0, res.stdout + res.stderr);
            const listed = readFileSync(join(helperWork, 'files_parts.txt'), 'utf8').trim().split(/\r?\n/).map(line => line.split(' '))
                .filter(p => !p[2].endsWith('_identity.c'));
            const read = flag => new Map(listed.filter(p => p[0] === flag).map(p => [p[2], readFileSync(join(helperWork, p[2]), 'utf8')]));
            return { code: read('0'), plumbing: read('1') };
        };
        const files = makeFiles(false);
        const unlined = text => text.replace(/^#line .*\r?\n/gm, '');
        for (const [name, text] of files.code) {
            assert.doesNotMatch(unlined(text), /^\w[^;\n]*\bpurr_(?:function|system)_\w+\([^;\n]*\)\s*\n\{/m, `${name}, unoptimized, has no lowered code`);
        }
        const home = new Map(); // Each class's part
        for (let k = 0; k < classes; k++) {
            const body = new RegExp(`^PURR_CODE void purr_function_Unit${k}_Wear(?:_lc)?\\([^;\\n]*\\)\\s*\\n\\{`, 'm');
            const system = new RegExp(`^[^;\\n]*\\bpurr_system_Unit${k}_Tick\\([^;\\n]*\\)\\s*\\n\\{`, 'm');
            const parts = [...files.plumbing].map(([name, text]) => [name, unlined(text)])
                .filter(([, text]) => body.test(text) || system.test(text));
            assert.equal(parts.length, 1, `Unit${k}'s method and system are in one part`);
            assert.match(parts[0][1], body, `Unit${k}_Wear stays static, for clang to inline`);
            assert.match(parts[0][1], /PURR_INLINE_CODE float purr_function_UnityClamp(?:_lc)?\(/, `${parts[0][0]} has UnityClamp to inline`);
            home.set(k, parts[0][0]);
        }
        assert.ok(new Set(home.values()).size > 1, 'the files are spread over parts');
        const longer = makeFiles(true);
        for (const [name, text] of files.plumbing) {
            if (name !== home.get(0)) assert.equal(longer.plumbing.get(name), text, `a line added to Unit0.cs changed ${name}`);
        }
    } finally {
        rmSync(helperWork, { recursive: true, force: true });
    }
    // An engine's dev build (--code-optimized): each source file's code is in one of a few files of its own, and the
    // lines the C names of the Purr in another, so a line added to one C# file compiles that file's and the lines.
    const engineWork = mkdtempSync(join(tmpdir(), 'purr-engine-split-'));
    try {
        const engineSrc = join(engineWork, 'game.purr');
        const makeEngine = (added) => {
            // As a lowering writes it: a run of lines for each C# file, then what the lowering made itself, which no
            // C# line is
            const lines = [], map = [];
            const from = (file, ...text) => text.forEach((one, i) => {
                lines.push(one);
                if (file) map.push(`${lines.length}\t${file}\t${i + 1}\t1`);
            });
            from('Assets/Ball.cs', 'component Ball { int hp; }', 'int Ball_Harder(int by) { return Halved(by) + 1; }',
                'system Ball_Tick(mut Ball b)', '{', ...(added ? ['    b.hp += 100;'] : []), '    b.hp += Ball_Harder(b.hp);',
                '    if (b.hp > 10) Debug.Log("a ball is full");', '}');
            from('Assets/Dog.cs', 'component Dog { int bones; }', 'system Dog_Tick(mut Dog d)', '{',
                '    d.bones += Halved(d.bones);', '    if (d.bones > 9) Debug.Log("a dog has too many");', '}');
            from(null, 'int Halved(int by)', '{', '    mut int half = 0;', '    for (int i = 0; i + 1 < by; i += 2) half++;',
                '    return half;', '}', 'scene Main { }', 'event(EarlySpawned) Setup(with Main) { Spawn(Ball); Spawn(Dog); }');
            writeFileSync(engineSrc, lines.join('\n') + '\n');
            writeFileSync(engineSrc + '.map', map.join('\n') + '\n');
            const res = spawnSync(purrc, [engineSrc, '-o', engineWork, '--name', 'game', '--split-plumbing', '--code-optimized',
                '--split-code', '--embed'], { encoding: 'utf8', windowsHide: true, env: { ...process.env, PURR_HIDDEN: '1' } });
            assert.equal(res.status, 0, res.stdout + res.stderr);
            const list = readFileSync(join(engineWork, 'game_parts.txt'), 'utf8').trim().split(/\r?\n/);
            return { list, files: new Map(list.map(line => [line.slice(4), readFileSync(join(engineWork, line.slice(4)), 'utf8')])) };
        };
        const { list, files: was } = makeEngine(false);
        assert.ok(list.includes('0 0 game.c') && list.includes('0 0 game_lines.c') && list.includes('1 1 game_plumbing_code1.c')
            && list.includes('1 1 game_plumbing_code2.c'), `the code is the plumbing's, in files of its own: ${list}`);
        const defines = (files, name) => [...files].filter(([, text]) => new RegExp(`^[^\\n;]*\\b\\w*${name}\\([^;{]*\\)\\s*\\{`, 'm').test(text.replace(/^#line .*\n/gm, ''))).map(([file]) => file);
        const ball = defines(was, 'purr_system_Ball_Tick'), dog = defines(was, 'purr_system_Dog_Tick'), halved = defines(was, 'purr_function_Halved');
        assert.ok(ball.length === 1 && ball[0].startsWith('game_plumbing_code'), `Ball.cs's code: ${ball}`);
        assert.deepEqual(defines(was, 'purr_function_Ball_Harder'), ball, 'its functions are together');
        assert.ok(dog.length === 1 && dog[0].startsWith('game_plumbing_code') && dog[0] !== ball[0], `Dog.cs's: ${dog}, beside ${ball}`);
        assert.ok(halved.length === 1 && !halved[0].startsWith('game_plumbing_code'), `what no C# line is, is by its name: ${halved}`);
        assert.match(was.get(ball[0]), /^#line 6 "Assets\/Ball\.cs"$/m);
        for (const [name, text] of was) {
            assert.doesNotMatch(text, /^#line \d+ "[^"]*game\.purr"/m, `${name}: no line is the lowered Purr's`);
            assert.doesNotMatch(text, /purr_debug_log_at\([^;]*, \d+\)/, `${name}: a message's line isn't in the code that says it`);
        }
        assert.match(was.get('game_lines.c'), /const int32_t purr_at_Ball_Tick = 3;\n/);
        assert.match(was.get('game_lines.c'), /const int32_t purr_at_Dog_Tick = 9;\n/);
        const { files: now } = makeEngine(true);
        assert.match(now.get('game_lines.c'), /const int32_t purr_at_Dog_Tick = 10;\n/);
        assert.deepEqual([...now].filter(([name, text]) => text !== was.get(name)).map(([name]) => name).sort(),
            [ball[0], 'game_identity.c', 'game_lines.c'].sort(), 'a line added to Ball.cs changes its file, the lines and the identity');
        assert.deepEqual(makeEngine(false).files, was, 'and taken out, all is as it was');
    } finally {
        rmSync(engineWork, { recursive: true, force: true });
    }
    console.log('stable generated C partitions passed');
} finally {
    rmSync(work, { recursive: true, force: true });
}
