// Written by tools/fetch_words.mjs from frontends/purr-fetch.json: change the table, and run it.

/** What the fetch of the package's own purr counts by: the one table every engine's has. */
export const rules = {
    attempts: 6,
    silenceMs: 30000,
    redirects: 8,
    renames: 41,
    renameWaitMs: 250,
    lockWaitMs: 200,
    lockTries: 5,
    waitsMs: [2000, 4000, 8000],
} as const;

/** What it says. */
export const says = {
    unread: (): string =>
        `@purrnet/vite's purr.json can't be read. Install @purrnet/vite again, or set another purr in purr({ purr }) in vite.config or the environment variable PURR_COMMAND.`,
    invalid: (host: string): string =>
        `@purrnet/vite's purr.json has an invalid archive for ${host}. Install @purrnet/vite again, or set another purr in purr({ purr }) in vite.config or the environment variable PURR_COMMAND.`,
    missing: (version: string, host: string): string =>
        `purr ${version} has no release for this system (${host}). Build purr from source and set its path in purr({ purr }) in vite.config or the environment variable PURR_COMMAND.`,
    failed: (version: string, why: string, url: string, folder: string): string =>
        `purr ${version}, which builds the game, couldn't be downloaded: ${why}. The next build tries again (a dev server start, a save or vite build). Or download ${url}, unpack it as the folder ${folder}, or set another purr in purr({ purr }) in vite.config or the environment variable PURR_COMMAND.`,
    other: (named: string, purr: string, has: string, version: string): string =>
        `${named} names ${purr}${has}, but @purrnet/vite needs purr ${version}. Set a purr ${version} there, or clear it to use @purrnet/vite's own.`,
    absent: (named: string, purr: string): string =>
        `${named} names ${purr}, which isn't there. Set the path of a purr's bin/purr there, or clear it to use @purrnet/vite's own.`,
    noFolder: (path: string): string =>
        `can't create ${path}. Check that the disk has room and that you may write there`,
    noWrite: (path: string): string =>
        `can't write ${path}. Check that the disk has room and that you may write there`,
    noRead: (path: string): string =>
        `can't read ${path}`,
    noRename: (from: string, to: string): string =>
        `can't rename ${from} to ${to}`,
    address: (url: string): string =>
        `${url} isn't an http or https address`,
    unreachable: (url: string, why: string): string =>
        `can't reach ${url} (${why})`,
    noTls: (url: string): string =>
        `${url} has no secure connection this system trusts. Check this machine's date and certificates`,
    noOpenssl: (url: string): string =>
        `${url} needs OpenSSL for its secure connection, and this system has none that loads (libssl.so.4, libssl.so.3 or libssl.so.1.1). Install the system's openssl package`,
    insecure: (url: string, to: string): string =>
        `${url} redirects to ${to}, which isn't https`,
    nowhere: (url: string, status: number): string =>
        `${url} redirects (${status}) without an address`,
    round: (url: string): string =>
        `${url} redirects too many times`,
    gone: (url: string): string =>
        `${url} isn't there (404), so that release may have been removed`,
    status: (url: string, status: number): string =>
        `${url} answered with HTTP ${status}`,
    noResume: (url: string, start: number): string =>
        `${url} can't be resumed from byte ${start}`,
    wrongPart: (url: string): string =>
        `${url} sent the wrong part of the file`,
    longer: (url: string, bytes: number): string =>
        `${url} is longer than the expected ${bytes} bytes`,
    cut: (url: string, got: number, bytes: number): string =>
        `${url} ended after ${got} of ${bytes} bytes`,
    silent: (url: string, seconds: number): string =>
        `${url} didn't answer for ${seconds} seconds`,
    tried: (why: string, times: number): string =>
        `${why} (asked ${times} times)`,
    wrongHash: (url: string, hash: string, expected: string): string =>
        `${url} has the wrong SHA-256, ${hash} instead of ${expected}`,
    damaged: (url: string, why: string): string =>
        `${url} is damaged (${why})`,
    outside: (url: string, name: string): string =>
        `${url} has a file that would land outside its folder (${name})`,
    notPurr: (url: string, program: string): string =>
        `${url} has no bin/${program}, so it isn't purr for this system`,
};
