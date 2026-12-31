// Guards cold-build codegen invariants for games with many archetypes:
// - unused split partitions are omitted from manifest-driven builds
// - archetype column enums in game.h stay guarded by #ifndef PURR_GENERATED_C
// - previous-tick tables, plain spawns, prefab-ready flags, field edit writers,
//   and hierarchy parent tables stay indexed/shared and keep sized const tables in data;
// - the view a frame draws keeps a writer of its own for each component.
import assert from 'node:assert/strict';
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';

const purrc = resolve(process.argv[2]);
const work = mkdtempSync(join(tmpdir(), 'purr-cold-codegen-'));
const TAGS = 6;
const KINDS = 48;
const range = n => [...Array(n).keys()];
const spawn = (comp, kind) =>
    `    Spawn(${[comp, ...range(TAGS).filter(b => kind >> b & 1).map(b => `Tag${b} { }`)].join(', ')});\n`;

const source = `component Body { float3 pos; float3 vel; bool active; }
component Meter { int count; float rate; }
component Hull { int armor; }
${range(TAGS).map(b => `component Tag${b} { }`).join('\n')}
singleton Score { int total; }
scene Main { }

prefab Pod
{
    Transform { localPosition = float3(0.0, 0.0, 0.0) };
    Body { pos = float3(1.0, 2.0, 3.0), active = true };
    entity Child { Transform { localPosition = float3(0.0, 1.0, 0.0) }; Meter { count = 1, rate = 0.5 }; }
}

event(EarlySpawned) Setup(with Main)
{
${range(KINDS).map(k => spawn(`Body { pos = float3(${k}.0, 0.0, 0.0) }, Meter { count = ${k} }, Transform { }`, k)).join('')}${range(KINDS).map(k => spawn(`Meter { count = ${k} }, Hull { armor = ${k} }, Transform { }`, k)).join('')}    Spawn(Pod);
}

system Integrate(mut Body b, query (previous Body other) others, mut Score s)
{
    foreach (var o in others) b.pos += o.other.vel;
    s.total += 1;
}

extern system StepBodies(mut Body b, Meter m);

system ReadPositions(Transform t, Meter m, mut Score s)
{
    if (t.position.x > 0.0) s.total += m.count;
}
`;

try {
    const dir = join(work, 'out');
    mkdirSync(dir);
    const file = join(work, 'game.purr');
    writeFileSync(file, source);
    const run = spawnSync(purrc, [
        file, '-o', dir, '--name', 'game',
        '--split-plumbing', '--code-optimized', '--split-code', '--embed',
    ], { encoding: 'utf8', windowsHide: true, env: { ...process.env, PURR_HIDDEN: '1' } });
    assert.equal(run.status, 0, run.stdout + run.stderr);

    const manifest = readFileSync(join(dir, 'game_parts.txt'), 'utf8').trim().split(/\r?\n/).map(l => l.split(' ')[2]);
    const header = readFileSync(join(dir, 'game.h'), 'utf8');
    const files = new Map(manifest.map(name => [name, readFileSync(join(dir, name), 'utf8')]));
    const allC = [...files.values()].join('\n');
    const dataC = files.get('game_plumbing_data.c') || '';
    const nonDataC = [...files].filter(([n]) => n !== 'game_plumbing_data.c').map(([, t]) => t).join('\n');

    // 1. Unused fixed-list code partitions emit a minimal C17 stub instead of full declarations.
    const codeFiles = manifest.filter(n => n.startsWith('game_plumbing_code'));
    const stubFiles = codeFiles.filter(n => files.get(n).includes('purr_empty_partition'));
    assert.ok(stubFiles.length >= 1, `expected unused code partitions to be minimal stubs, got ${codeFiles}`);
    for (const name of stubFiles) {
        assert.ok(files.get(name).length < 256, `unused stub ${name} should be minimal, got ${files.get(name).length} bytes`);
    }

    // 2. Archetype column enums in game.h stay guarded by #ifndef PURR_GENERATED_C.
    assert.match(header, /#ifndef PURR_GENERATED_C\r?\n[\s\S]*?purr_column_arch/);
    assert.match(files.get('game.c'), /#define PURR_GENERATED_C 1/);

    // 3. Previous-tick tables stay indexed instead of per-archetype fields.
    assert.match(allC, /purr_table tables\[\d+\];/);
    assert.doesNotMatch(allC, /purr_table kept0;/);
    assert.match(allC, /purr_kept_index\[PURR_ARCHETYPE_COUNT\]/);

    // 4. Sized static const archetype tables stay in game_plumbing_data.c, not duplicated across parts.
    assert.match(dataC, /purr_comp_col_Body\[PURR_ARCHETYPE_COUNT\]\s*=/);
    assert.doesNotMatch(nonDataC, /purr_comp_col_Body\[PURR_ARCHETYPE_COUNT\]\s*=/);

    // 5. Plain field edits share a table-driven writer. What a frame draws doesn't: each component has a writer of its
    // own there, as one for all of them took half as long again.
    assert.match(allC, /purr_embed_edit_plain\(/);
    assert.doesNotMatch(allC, /purr_embed_edit_Body\(/);
    assert.doesNotMatch(allC, /purr_embed_edit_Meter\(/);
    assert.doesNotMatch(allC, /purr_embed_edit_Hull\(/);
    assert.match(allC, /purr_embed_view_c\d+\(w, [^\n]*\/\/ Body\n/);

    // 6. Plain spawns and prefab-ready flags stay table-driven.
    assert.match(allC, /purr_apply_spawn_plain\(/);
    assert.match(allC, /purr_prefab_ready_flags\[PURR_ARCHETYPE_COUNT\]/);

    // 7. Hierarchy parent tables stay at file scope (not duplicated inside function bodies).
    assert.match(allC, /purr_parents_lifts\[\d+\]/);
    assert.doesNotMatch(allC, /static const uint64_t children\[\]\[\d+\]/);

    // 8. Extern system task counts and row bindings stay table-driven.
    assert.match(allC, /purr_extern_arches_StepBodies\[/);
    assert.doesNotMatch(allC, /purr_rows_StepBodies_\d+\[/);

    console.log('cold-build codegen invariants passed');
} finally {
    rmSync(work, { recursive: true, force: true });
}
