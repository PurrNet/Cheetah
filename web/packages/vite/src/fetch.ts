// The package's own purr fetched, as every engine's package fetches its own: the archive into a
// .part file, asked again from where it ends; its size and SHA-256 held to what the release names; unpacked into a
// .unpacking folder; that folder renamed to the purr's, so a folder of that name is whole. One program does it at a time
// (lock.ts). What it counts by and says is the one table every engine's has (fetch-words.ts).

import { createHash } from "node:crypto";
import { createReadStream, existsSync } from "node:fs";
import { chmod, mkdir, open, readFile, rename, rm, stat, writeFile, type FileHandle } from "node:fs/promises";
import { get as getHttp, type IncomingMessage } from "node:http";
import { get as getHttps } from "node:https";
import { dirname, join } from "node:path";
import { setTimeout as sleep } from "node:timers/promises";
import { inflateRawSync } from "node:zlib";
import { rules, says } from "./fetch-words.js";
import { hold } from "./lock.js";

/** One fetch: what it asks for and where it goes. */
export interface Job {
    readonly version: string;
    readonly url: string;
    /** The purr's folder, `<root>/<version>-<the hash's first 12 digits>`. */
    readonly folder: string;
    readonly bytes: number;
    readonly sha256: string;
    /** `purr.exe` or `purr`. */
    readonly executable: string;
    /** `<folder>/bin/<executable>`. */
    readonly command: string;
    readonly part: string;
    readonly unpacking: string;
    /** Whose fetch it is, of every engine's on the machine. */
    readonly lock: string;
    /** The first wait before asking again, which the others go by, and what silence ends an ask. */
    readonly waitMs: number;
    readonly silenceMs: number;
}

/** A failure that asking again may get past (a cut connection, a 5xx). */
class Again extends Error {}

/** Fetches the purr into its folder; throws an Error whose message says why it wasn't, and what to do. */
export async function fetchPurr(job: Job): Promise<void> {
    try {
        await fetchInto(job);
    } catch (e) {
        const said = e instanceof Error ? e.message : String(e);
        throw new Error(`purr: ${says.failed(job.version, said, job.url, job.folder)}`);
    }
}

async function fetchInto(job: Job): Promise<void> {
    await makeFolder(dirname(job.folder));
    const lock = await ours(job);
    try {
        // Another program may have fetched it as this one waited
        if (!existsSync(job.command)) await fetchWhole(job);
    } finally {
        await lock.close();
    }
}

// The lock, once no other program has it
async function ours(job: Job): Promise<FileHandle> {
    for (let refused = 0; ;) {
        try {
            const lock = await hold(job.lock);
            if (lock) return lock;
            refused = 0;
        } catch {
            // One that's being deleted is refused for a moment
            if (++refused >= rules.lockTries) throw new Error(says.noWrite(job.lock));
        }
        await sleep(rules.lockWaitMs);
    }
}

async function fetchWhole(job: Job): Promise<void> {
    // An archive that isn't the one named is fetched once more from its start: what was kept of an earlier fetch may
    // be of another file
    for (let whole = 0; ; whole++) {
        await download(job);
        const hash = await sha256(job.part);
        if (hash === job.sha256) break;
        await rm(job.part, { force: true });
        if (whole === 1) {
            throw new Error(says.wrongHash(job.url, hash, job.sha256));
        }
    }
    try {
        await unpack(job);
        if (!existsSync(join(job.unpacking, "bin", job.executable))) throw new Error(says.notPurr(job.url, job.executable));
        await place(job);
    } finally {
        // Where a scanner still holds one of its files, the next fetch starts by deleting it, and what failed is said
        await rm(job.unpacking, { recursive: true, force: true }).catch(() => undefined);
    }
    await rm(job.part, { force: true });
}

async function makeFolder(path: string): Promise<void> {
    try {
        await mkdir(path, { recursive: true });
    } catch {
        throw new Error(says.noFolder(path));
    }
}

async function size(path: string): Promise<number> {
    try {
        return (await stat(path)).size;
    } catch {
        return 0;
    }
}

// The archive into the .part file, from where it ends
async function download(job: Job): Promise<void> {
    let failed = 0;
    for (;;) {
        let have = await size(job.part);
        if (have > job.bytes) {
            await rm(job.part, { force: true });
            have = 0;
        }
        if (have === job.bytes) return;
        try {
            await more(job, have);
            failed = 0;
            continue;
        } catch (e) {
            if (!(e instanceof Again)) throw e;
            if (await size(job.part) > have) {
                failed = 0; // It gained something: the count is of asks that gain nothing
            } else if (++failed >= rules.attempts) {
                throw new Error(says.tried(e.message, rules.attempts));
            }
            const step = Math.min(Math.max(failed, 1), rules.waitsMs.length) - 1;
            await sleep(job.waitMs * rules.waitsMs[step] / rules.waitsMs[0]);
        }
    }
}

// One ask for the archive from `have` on, written to the .part file as it comes. Each ask starts at the source again,
// since a link it sends to may have ended.
async function more(job: Job, have: number): Promise<void> {
    const url = job.url;
    const response = await follow(job, have);
    const code = response.statusCode ?? 0;
    const refuse = (error: Error): never => {
        response.resume();
        throw error;
    };
    if (code === 416) {
        await rm(job.part, { force: true }); // What is kept isn't a start of the file there
        refuse(new Again(says.noResume(url, have)));
    }
    if (code === 404) refuse(new Error(says.gone(url)));
    if (code === 408 || code === 429 || code >= 500) refuse(new Again(says.status(url, code)));
    if (code !== 200 && code !== 206) refuse(new Error(says.status(url, code)));
    // A server that sends the whole file again, whatever was asked, is taken from the start
    const append = code === 206 && have > 0 && startsAt(String(response.headers["content-range"] ?? ""), have);
    if (code === 206 && !append && have > 0) refuse(new Again(says.wrongPart(url)));
    // A write that fails is the disk's, which asking again doesn't mend
    const kept = async <T>(writing: Promise<T>): Promise<T> => {
        try {
            return await writing;
        } catch {
            response.destroy();
            throw new Error(says.noWrite(job.part));
        }
    };
    const file = await kept(open(job.part, append ? "a" : "w"));
    let written = append ? have : 0;
    let longer = false;
    try {
        const chunks = (response as AsyncIterable<Buffer>)[Symbol.asyncIterator]();
        for (;;) {
            let next: IteratorResult<Buffer>;
            try {
                next = await chunks.next();
            } catch (e) {
                throw e instanceof Again ? e : new Again(says.cut(url, written, job.bytes));
            }
            if (next.done) break;
            if (written + next.value.length > job.bytes) {
                longer = true;
                response.destroy();
                break;
            }
            await kept(file.writeFile(next.value));
            written += next.value.length;
        }
    } finally {
        await kept(file.close());
    }
    if (longer) {
        await rm(job.part, { force: true }); // Another file's
        throw new Error(says.longer(url, job.bytes));
    }
    if (written < job.bytes) throw new Again(says.cut(url, written, job.bytes));
}

// The answer to a GET of `url`, its redirects followed by hand, and never from https to anything else
async function follow(job: Job, have: number): Promise<IncomingMessage> {
    const url = job.url;
    if (!/^https?:\/\//.test(url)) throw new Error(says.address(url));
    const secure = url.startsWith("https://");
    let at = url;
    for (let hop = 0; hop <= rules.redirects; hop++) {
        if (!at.startsWith("https://") && (secure || !at.startsWith("http://"))) throw new Error(says.insecure(url, at));
        const answer = await ask(at, have, job);
        const code = answer.statusCode ?? 0;
        if (code < 300 || code >= 400 || code === 304) return answer;
        answer.resume();
        const to = answer.headers.location;
        if (!to) throw new Error(says.nowhere(url, code));
        at = new URL(to, at).href;
    }
    throw new Error(says.round(url));
}

// One GET, answered: its headers, the body still to read
function ask(at: string, have: number, job: Job): Promise<IncomingMessage> {
    return new Promise((done, fail) => {
        const headers: Record<string, string> = { "User-Agent": "PurrNet-Cheetah", "Accept-Encoding": "identity" };
        if (have > 0) headers.Range = `bytes=${have}-`;
        const request = (at.startsWith("https://") ? getHttps : getHttp)(at, { headers }, answer => {
            body = answer;
            done(answer);
        });
        let body: IncomingMessage | null = null;
        // Nothing for so long, in the connect, the answer or the body
        request.setTimeout(job.silenceMs, () => {
            const silent = new Again(says.silent(job.url, job.silenceMs / 1000));
            if (body) body.destroy(silent);
            else request.destroy(silent);
        });
        request.on("error", error => fail(error instanceof Again ? error
            : new Again(says.unreachable(job.url, error.message))));
    });
}

// "bytes 1000-1999/2000" starts at 1000
function startsAt(range: string, at: number): boolean {
    const m = /^bytes (\d+)-/.exec(range.trim());
    return m !== null && Number(m[1]) === at;
}

function sha256(path: string): Promise<string> {
    return new Promise((done, fail) => {
        const hash = createHash("sha256");
        createReadStream(path).on("data", chunk => hash.update(chunk)).on("error", fail)
            .on("end", () => done(hash.digest("hex")));
    });
}

// ---------------------------------------------------------------------------
// The zip, read here: no program is needed to get the first program

interface Entry {
    readonly name: string;
    readonly method: number;
    readonly flags: number;
    readonly compressed: number;
    readonly size: number;
    readonly offset: number;
    /** The Unix mode the zip has for it, 0 for none. */
    readonly mode: number;
}

// The archive into the .unpacking folder, which nothing else reads
async function unpack(job: Job): Promise<void> {
    await rm(job.unpacking, { recursive: true, force: true });
    await makeFolder(job.unpacking);
    const zip = await readFile(job.part);
    const entries = centralDirectory(zip, job.url);
    // Every name is checked before anything is written
    for (const entry of entries) {
        const parts = entry.name.replace(/\\/g, "/").split("/");
        if (entry.name.startsWith("/") || entry.name.startsWith("\\") || entry.name.includes(":") || parts.includes("..")) {
            throw new Error(says.outside(job.url, entry.name));
        }
    }
    for (const entry of entries) {
        const name = entry.name.replace(/\\/g, "/");
        const to = join(job.unpacking, ...name.split("/").filter(p => p !== "" && p !== "."));
        if (name.endsWith("/")) {
            await makeFolder(to);
            continue;
        }
        await makeFolder(dirname(to));
        const bytes = contents(zip, entry, job.url);
        try {
            await writeFile(to, bytes);
        } catch {
            throw new Error(says.noWrite(to));
        }
        if (process.platform !== "win32") {
            // A file keeps the mode the zip has for it, and a program stays one: everything in bin
            const mode = name.startsWith("bin/") ? 0o755 : entry.mode & 0o777;
            if (mode) await chmod(to, mode);
        }
    }
}

function centralDirectory(zip: Buffer, url: string): Entry[] {
    const broken = (why: string) => new Error(says.damaged(url, why));
    let end = -1;
    for (let i = zip.length - 22; i >= Math.max(0, zip.length - 22 - 0xffff); i--) {
        if (zip.readUInt32LE(i) === 0x06054b50) {
            end = i;
            break;
        }
    }
    if (end < 0) throw broken("it has no central directory");
    let count = zip.readUInt16LE(end + 10);
    let at = zip.readUInt32LE(end + 16);
    if (count === 0xffff || at === 0xffffffff) {
        // Zip64: the locator before the end names the zip64 end, which has the counts
        const locator = end - 20;
        if (locator < 0 || zip.readUInt32LE(locator) !== 0x07064b50) throw broken("its zip64 directory is missing");
        const record = Number(zip.readBigUInt64LE(locator + 8));
        if (record + 56 > zip.length || zip.readUInt32LE(record) !== 0x06064b50) throw broken("its zip64 directory can't be read");
        count = Number(zip.readBigUInt64LE(record + 32));
        at = Number(zip.readBigUInt64LE(record + 48));
    }
    const entries: Entry[] = [];
    for (let n = 0; n < count; n++) {
        if (at + 46 > zip.length || zip.readUInt32LE(at) !== 0x02014b50) throw broken(`its entry ${n} can't be read`);
        const madeBy = zip.readUInt16LE(at + 4);
        const flags = zip.readUInt16LE(at + 8);
        const nameLength = zip.readUInt16LE(at + 28);
        const extraLength = zip.readUInt16LE(at + 30);
        const commentLength = zip.readUInt16LE(at + 32);
        const nameBytes = zip.subarray(at + 46, at + 46 + nameLength);
        let compressed = zip.readUInt32LE(at + 20);
        let size = zip.readUInt32LE(at + 24);
        let offset = zip.readUInt32LE(at + 42);
        // Zip64's sizes and offset, in that order, for those that are all ones
        const extra = zip.subarray(at + 46 + nameLength, at + 46 + nameLength + extraLength);
        for (let e = 0; e + 4 <= extra.length;) {
            const id = extra.readUInt16LE(e);
            const length = extra.readUInt16LE(e + 2);
            if (id === 0x0001) {
                let p = e + 4;
                const next = () => { const v = Number(extra.readBigUInt64LE(p)); p += 8; return v; };
                if (size === 0xffffffff) size = next();
                if (compressed === 0xffffffff) compressed = next();
                if (offset === 0xffffffff) offset = next();
            }
            e += 4 + length;
        }
        entries.push({
            name: nameBytes.toString(flags & 0x800 ? "utf8" : "latin1"),
            method: zip.readUInt16LE(at + 10),
            flags, compressed, size, offset,
            mode: madeBy >> 8 === 3 ? zip.readUInt32LE(at + 38) >>> 16 : 0,
        });
        at += 46 + nameLength + extraLength + commentLength;
    }
    return entries;
}

function contents(zip: Buffer, entry: Entry, url: string): Buffer {
    const broken = (why: string) => new Error(says.damaged(url, `${entry.name} ${why}`));
    if (entry.flags & 1) throw broken("is encrypted");
    if (entry.offset + 30 > zip.length || zip.readUInt32LE(entry.offset) !== 0x04034b50) throw broken("has no local header");
    const start = entry.offset + 30 + zip.readUInt16LE(entry.offset + 26) + zip.readUInt16LE(entry.offset + 28);
    const data = zip.subarray(start, start + entry.compressed);
    if (data.length !== entry.compressed) throw broken("is cut short");
    let out: Buffer;
    if (entry.method === 0) out = data;
    else if (entry.method === 8) {
        try {
            out = inflateRawSync(data);
        } catch (e) {
            throw broken(`can't be inflated (${e instanceof Error ? e.message : String(e)})`);
        }
    } else {
        throw broken(`uses compression method ${entry.method}, and only stored and deflated files are supported`);
    }
    if (out.length !== entry.size) throw broken(`is ${out.length} bytes instead of ${entry.size}`);
    return out;
}

// The unpacked folder becomes the purr's, in one step: a folder of that name is whole. A virus scanner may hold a file of
// this one for a moment.
async function place(job: Job): Promise<void> {
    for (let tries = 0; tries < rules.renames; tries++) {
        if (existsSync(job.command)) return;
        // What is there without its purr is no folder this made whole: one made by hand and left half
        try {
            if (existsSync(job.folder)) await rm(job.folder, { recursive: true, force: true });
            await rename(job.unpacking, job.folder);
            return;
        } catch {
            await sleep(rules.renameWaitMs);
        }
    }
    throw new Error(says.noRename(job.unpacking, job.folder));
}
