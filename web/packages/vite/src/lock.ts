// One program at a time: `<purr's folder>.lock`, which every engine's fetch of that purr holds while it fetches,
// and the system frees with its program. On Windows the file is open,
// shared with nobody, and gone as it's closed; elsewhere it's under flock(2), and stays.

import { spawnSync } from "node:child_process";
import { constants } from "node:fs";
import { open, type FileHandle } from "node:fs/promises";

const { O_RDWR, O_CREAT, O_NONBLOCK } = constants;
// What Node passes on to the system without a name for it: libuv's UV_FS_O_EXLOCK and UV_FS_O_TEMPORARY, and macOS's O_EXLOCK
const EXCLUSIVE = process.platform === "win32" ? 0x10000000 | 0x40 : process.platform === "darwin" ? 0x20 | O_NONBLOCK : 0;

/** The lock, which closing it lets go; null while it's another program's. Throws where the file can't be had. */
export async function hold(path: string): Promise<FileHandle | null> {
    let file: FileHandle;
    try {
        file = await open(path, O_RDWR | O_CREAT | EXCLUSIVE, 0o666);
    } catch (e) {
        const code = (e as NodeJS.ErrnoException).code;
        if (code === "EBUSY" || code === "EAGAIN") return null;
        throw e;
    }
    // Node has no flock(2) of its own: the program's lock is of the file it's handed, so it's this one's once that ends. A
    // system without the program goes on with no lock, as the folder's rename decides
    if (EXCLUSIVE || spawnSync("flock", ["-n", "3"], { stdio: ["ignore", "ignore", "ignore", file.fd] }).status !== 1) return file;
    await file.close();
    return null;
}
