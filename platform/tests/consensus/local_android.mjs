// Only the explicitly selected emulator gets this checkout's Android peer.
// The relay and network impairment fixture stay bound to desktop loopback.
import { execFileSync } from 'node:child_process';
import { randomBytes } from 'node:crypto';
import { resolve } from 'node:path';

export function connect(serial, build, exec = execFileSync) {
    if (!/^emulator-[0-9]+$/.test(serial)) throw Error('Specify an Android emulator serial.');
    const sdk = process.env.ANDROID_HOME || process.env.ANDROID_SDK_ROOT;
    const adb = sdk ? resolve(sdk, 'platform-tools', process.platform === 'win32' ? 'adb.exe' : 'adb') : 'adb';
    const run = (...args) => exec(adb, ['-s', serial, ...args],
        { windowsHide: true, timeout: 10000, encoding: 'utf8' }).trim();
    if (run('shell', 'getprop', 'ro.kernel.qemu') !== '1' ||
        run('shell', 'getprop', 'ro.product.cpu.abi') !== 'x86_64')
        throw Error('Use an x86_64 Android emulator.');

    const peer = resolve(import.meta.dirname, '../../../build/android-release/bin/purr_platform_consensus');
    const remote = '/data/local/tmp/purr-consensus-' + randomBytes(12).toString('hex');
    const command = ['shell', '-T', 'env', 'PURR_HIDDEN=1', 'PURR_EXTERNAL_DIRS=', remote];
    function close() {
        run('shell', 'rm', '-f', remote);
    }

    try {
        run('push', peer, remote);
        run('shell', 'chmod', '700', remote);
        if (run(...command, '--frames', '600', '--build-id') !== build)
            throw Error('Rebuild both purr_platform_consensus targets from the same checkout.');
    } catch (error) { close(); throw error; }

    function play(start, args) {
        // adb shell combines arguments into a shell command. Only our fixed
        // modes and decimal numbers cross it.
        if (args.some(arg => !/^(?:--frames|--peer|--predict|--adaptive|[0-9]+)$/.test(arg)))
            throw Error('Unexpected Android peer argument.');
        return start(adb, ['-s', serial, ...command, ...args], 30000);
    }
    return { play, close };
}
