// Files other programs read as they're written: the page's TypeScript server, a dev server, antivirus

import { renameSync } from "node:fs";

/**
 * The file at `from` in the place of `to`. Windows refuses while another program has `to` open, which whatever looks at a
 * new file does for a moment: that's asked again until it's let go, for ten seconds at most (purr's own files the same,
 * engine/include/purr/internal/held_file.h).
 */
export function replaceFile(from: string, to: string): void {
    for (const end = Date.now() + 10_000; ;) {
        try {
            return renameSync(from, to);
        } catch (error) {
            const code = (error as NodeJS.ErrnoException).code;
            if (process.platform !== "win32" || (code !== "EPERM" && code !== "EACCES" && code !== "EBUSY") || Date.now() >= end) throw error;
            Atomics.wait(new Int32Array(new SharedArrayBuffer(4)), 0, 0, 20);
        }
    }
}
