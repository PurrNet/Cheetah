import assert from 'node:assert/strict';
import test from 'node:test';
import { pageHost, pageProgram, unityPage } from '../../../cmake/page_host.mjs';

test('web commands forward four identity words without numeric merging', () => {
    let received, there = true;
    const program = pageProgram({ purr_page_command(...words) { received = words; return 1; } });
    const { library, HEAPU8 } = unityPage({ Purr: { host: pageHost(() => (there ? program : null)) } });
    const call = library.PurrWebCommand;
    const words = [0xabcdef01, 0x12345678, 0x76543210, 0xfedcba98];
    HEAPU8.set([5, 6, 7, 8], 128);
    assert.equal(call(7, ...words, 128, 4), 1);
    const at = received[5];
    assert.deepEqual(received, [7, ...words, at, 4]);
    assert.deepEqual([...new Uint8Array(program.memory.buffer, at, 4)], [5, 6, 7, 8]);
    assert.equal(call(7, ...words, 0, 0), 1);
    assert.deepEqual(received, [7, ...words, 0, 0]);
    const signed = words.map(value => value | 0); // Emscripten may expose i32 arguments signed.
    assert.equal(call(7, ...signed, 0, 0), 1);
    assert.deepEqual(received, [7, ...signed, 0, 0]);
    there = false;
    assert.equal(call(7, ...words, 0, 0), 0);
});

test('the start a page holds takes the scenes Unity has open', () => {
    let received, started = 0, there = true;
    const program = pageProgram({ purr_page_opening(...given) { received = given; return 1; } });
    const page = { start() { started++; }, host: pageHost(() => (there ? program : null)) };
    const { library, HEAP32, HEAPU8 } = unityPage({ Purr: page });
    HEAP32[4] = 1; // argc
    assert.equal(library.PurrWebCreate(0), 1);
    assert.deepEqual([...page.arguments], []);
    HEAPU8[40] = 1; // PurrEmbedDesc.startHeld
    assert.equal(library.PurrWebCreate(0), 1);
    assert.deepEqual([...page.arguments], ['--start-held']);
    assert.equal(started, 1);
    HEAPU8.set([9, 8, 7, 6], 64);
    assert.equal(library.PurrWebOpening(3, 64, 4), 1);
    assert.deepEqual([received[0], received[2]], [3, 4]);
    assert.deepEqual([...new Uint8Array(program.memory.buffer, received[1], 4)], [9, 8, 7, 6]);
    there = false;
    assert.equal(library.PurrWebOpening(3, 64, 4), 0);
});
