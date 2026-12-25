import assert from 'node:assert/strict';
import test from 'node:test';
import { connect } from './local_android.mjs';

const serial = 'emulator-5554';
function fixture({ qemu = '1', abi = 'x86_64' } = {}) {
    const calls = [];
    function exec(program, args) {
        assert.deepEqual(args.slice(0, 2), ['-s', serial]);
        calls.push(args.slice(2));
        if (args.at(-1) === 'ro.kernel.qemu') return qemu;
        if (args.at(-1) === 'ro.product.cpu.abi') return abi;
        if (args.at(-1) === '--build-id') return 'build';
        return '';
    }
    return { calls, exec };
}

test('only an explicitly named x86_64 emulator accepts a test executable', () => {
    const device = fixture();
    assert.throws(() => connect('phone', 'build', device.exec));
    assert.equal(device.calls.length, 0);
    for (const blocked of [fixture({ qemu: '0' }), fixture({ abi: 'arm64-v8a' })]) {
        assert.throws(() => connect(serial, 'build', blocked.exec));
        assert.ok(blocked.calls.every(([cmd, verb]) => cmd === 'shell' && verb === 'getprop'));
    }
    assert.throws(() => connect(serial, 'old', device.exec), /Rebuild both/);
    const remote = device.calls.find(c => c[0] === 'push').at(-1);
    assert.match(remote, /^\/data\/local\/tmp\/purr-consensus-[0-9a-f]{24}$/);
    assert.deepEqual(device.calls.at(-1), ['shell', 'rm', '-f', remote]);
});

test('the Android peer passes only trial arguments and leaves no tunnels, including on failure', () => {
    const { exec, calls } = fixture();
    const emulator = connect(serial, 'build', exec);
    const peer = ['--frames', '600', '--adaptive', '12345', '1', '2', '1847', '0', '1'];
    assert.throws(() => emulator.play(null, peer.with(3, '12345;')), /Unexpected Android/);
    assert.throws(() => emulator.play((_, args) => {
        assert.deepEqual(args.slice(-peer.length), peer);
        throw Error('failed to start');
    }, peer), /failed to start/);
    emulator.close();
    assert.ok(!calls.some(c => c[0] === 'reverse'));
    assert.deepEqual(calls.at(-1), ['shell', 'rm', '-f', calls.find(c => c[0] === 'push').at(-1)]);
});
