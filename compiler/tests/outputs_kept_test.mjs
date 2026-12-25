// purrc leaves alone every file it would write the same (folder_write_kept, codegen.c's writers): its time and all,
// so a build that goes by times (Ninja's restat, purr's stamps) sees nothing changed and compiles nothing again.
// - Run twice into one folder, with every kind of output there is, it keeps every file's time but the depfile's
//   (Ninja deletes that one as it reads it). The files' times are put back to 2001 first, so a writer that writes
//   the same bytes again fails this on any file system, whatever its clock's steps.
// - A game split into parts (--split-code alone, which cuts the game's own code), changed in one function's body,
//   has new times on the files whose bytes changed and on no other: one part of its code, and the rest keep theirs.
// - A file that's longer, shorter or other in its middle than what's written comes out as written: one of the C
//   written as it's made (write_pinned) with more after it, a part of a cut that's shorter, the debugger's view
//   other in its middle, and the pack's C, of more than one piece compared (folder_output), other in its last.
//   A cut's record says which sizes and times its files had, so only its parts that differ from that are looked at.
import assert from 'node:assert/strict';
import { appendFileSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, statSync, truncateSync, utimesSync, writeFileSync }
    from 'node:fs';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';

const purrc = resolve(process.argv[2]);
const work = mkdtempSync(join(tmpdir(), 'purr-kept-'));
const old = new Date('2001-01-01T00:00:00Z');
try {
    const game = join(work, 'game');
    const out = join(work, 'out'), split = join(work, 'split');
    const source = join(game, 'game.purr');
    mkdirSync(game);
    mkdirSync(out);
    mkdirSync(split);
    // Rules long enough that the pack's C is more than the megabyte folder_output compares at a time
    writeFileSync(join(game, 'rules.txt'), 'the rules of the game\n'.repeat(16000));
    const write = (amount) => {
        writeFileSync(source, `asset string rules = "rules.txt";
tweak float Speed = 2;
scene Main { }
singleton Score { int total; float speed; }
int Shift(int value) { return value + ${amount}; }
system Step(mut Score score) { score.total = Shift(score.total) + rules.length; score.speed = Speed; }
`);
    };
    // Every kind of output there is into `out`; or, into `split`, the game's own code cut into parts
    const generate = (into = out) => {
        const every = ['--dev', '--split-plumbing', '--visualizers', '--pack-c', '--layout', '--strip-names'];
        const result = spawnSync(purrc, [source, '-o', into, '--name', 'game', '--split-code',
            ...(into === out ? every : []), '--depfile', join(into, 'game.d')],
            { encoding: 'utf8', windowsHide: true, env: { ...process.env, PURR_HIDDEN: '1' } });
        assert.equal(result.status, 0, result.stdout + result.stderr);
    };
    // Every file purrc made, by its name, with its bytes and its time
    const files = (from = out) => {
        const all = new Map();
        for (const name of readdirSync(from, { recursive: true })) {
            const path = join(from, name);
            const info = statSync(path, { bigint: true });
            if (info.isFile() && name !== 'game.d') all.set(name.replaceAll('\\', '/'), { bytes: readFileSync(path), time: info.mtimeNs });
        }
        return all;
    };
    const aged = (from = out) => {
        for (const name of files(from).keys()) utimesSync(join(from, name), old, old);
        return files(from);
    };

    write(1);
    generate();
    const first = aged();
    // Each kind of output there is: the header, the code, the identity, the plumbing's parts, the
    // manifest, the pack and its C, the debuggers' views, the names, the tweaks' values
    for (const name of ['game.h', 'game.c', 'game_identity.c', 'game_plumbing.c', 'game_plumbing_part1.c', 'game_plumbing_data.c',
        'game_parts.txt', 'game.pack', 'game_pack.c', 'game.natvis', 'game_lldb.py', 'game.names',
        'game_tweaks.bin']) {
        assert(first.has(name), `purrc wrote ${name}: ${[...first.keys()].join(' ')}`);
    }

    // Again, the same: nothing written, as each file is compared with what's there
    generate();
    const second = files();
    assert.deepEqual([...second.keys()].sort(), [...first.keys()].sort(), 'the same files');
    for (const [name, file] of first) {
        assert(second.get(name).bytes.equals(file.bytes), `${name} is the same bytes`);
        assert.equal(second.get(name).time, file.time, `${name} is left alone`);
    }

    // The game's own code in parts, one function's body edited: the files whose bytes changed are written, and no
    // other: of the code's parts, one, and the identity (game_identity.c), which an edit of the code changes; the
    // header, which every part includes, stays as it was
    generate(split);
    const cut = aged(split);
    for (const name of ['game.c', 'game_part1.c', 'game_part2.c', 'game_part3.c', 'game_data.c']) {
        assert(cut.has(name), `purrc wrote ${name}: ${[...cut.keys()].join(' ')}`);
    }
    generate(split);
    const standing = files(split);
    write(2);
    generate(split);
    const edited = files(split);
    const changed = [...edited].filter(([name, file]) => !file.bytes.equals(standing.get(name).bytes)).map(([name]) => name);
    const written = [...edited].filter(([name, file]) => file.time !== standing.get(name).time).map(([name]) => name);
    assert.deepEqual(written.sort(), changed.sort(), 'written: what changed');
    const parts = ['game.c', 'game_part1.c', 'game_part2.c', 'game_part3.c', 'game_data.c'];
    assert.equal(parts.filter(name => changed.includes(name)).length, 1, `a body's edit writes one part: ${changed.join(' ')}`);
    assert(changed.includes('game_identity.c') && !changed.includes('game.h'), `the identity, not the header: ${changed.join(' ')}`);
    write(1);

    // What's there and isn't what's written: longer, shorter, and other in its middle or its last piece. Each comes
    // out as written
    const reference = aged();
    const mended = ['game.c', 'game_plumbing_part1.c', 'game.natvis', 'game_pack.c'];
    assert(reference.get('game_pack.c').bytes.length > 1 << 20, 'the pack\'s C is more than one piece');
    appendFileSync(join(out, 'game.c'), 'int more_than_was_written;\n');
    truncateSync(join(out, 'game_plumbing_part1.c'), Math.floor(reference.get('game_plumbing_part1.c').bytes.length / 2));
    const middle = Buffer.from(reference.get('game.natvis').bytes);
    middle[Math.floor(middle.length / 2)] ^= 1;
    writeFileSync(join(out, 'game.natvis'), middle);
    const pack = Buffer.from(reference.get('game_pack.c').bytes);
    pack[pack.length - 2] ^= 1; // Its last piece: the pieces before it are the same
    writeFileSync(join(out, 'game_pack.c'), pack);
    for (const name of mended) utimesSync(join(out, name), old, old);
    generate();
    const repaired = files();
    for (const [name, file] of reference) assert(repaired.get(name).bytes.equals(file.bytes), `${name} comes out as written`);
    for (const name of mended) assert.notEqual(repaired.get(name).time, reference.get(name).time, `${name} is written`);
    for (const [name, file] of repaired) {
        if (!mended.includes(name)) assert.equal(file.time, reference.get(name).time, `${name} is left alone`);
    }
    console.log(`purrc left ${first.size} files alone, wrote the ${changed.length} a body's edit changed (${changed.join(' ')}), ` +
        'and mended four');
} finally {
    rmSync(work, { recursive: true, force: true });
}
