import { createHash } from "node:crypto";
import { lstatSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { basename, join } from "node:path";

const digest = bytes => createHash("sha256").update(bytes).digest("hex");

// Only the supervisor's own compiler output is eligible. Keep the executable
// separate from both the replaceable build output and the relay's directory.
// The race has no external assets. Its procedural course is part of the game.
export function retain(work, executable) {
    const bytes = readFileSync(executable);
    const root = mkdtempSync(join(work, "approved-"));
    const file = join(root, basename(executable));
    try {
        writeFileSync(file, bytes, { flag: "wx", mode: 0o500 });
        return Object.freeze({ file, size: bytes.length, sha256: digest(bytes),
            dispose: () => rmSync(root, { recursive: true, force: true }) });
    } catch (error) {
        rmSync(root, { recursive: true, force: true });
        throw error;
    }
}

// The expected size, digest and path always come from the supervisor's
// trusted selection. Never resolve a program named by a receipt or a player.
export function checkedExecutable({ file, size, sha256 }) {
    const entry = lstatSync(file);
    if (!entry.isFile() || entry.size !== size || digest(readFileSync(file)) !== sha256)
        throw new Error("The retained replay build differs from the approved executable.");
    return file;
}
