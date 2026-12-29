// What's in a replay's source (purr replay --source), for tests of what purr writes and sends, and a source as a test
// wants one: compiler/cli/files.h's file, whose compressed pieces are engine/include/purr/pack.h's.

const MAGIC = 'PURREDT1PURRPKLZ', PIECE = 4 << 20;

// One LZ4 block
function expanded(from, size) {
    const to = Buffer.alloc(size);
    let at = 0, out = 0;
    const long = n => {
        for (let more = 255; n >= 15 && more === 255; n += more) more = from[at++];
        return n;
    };
    while (at < from.length) {
        const token = from[at++], literals = long(token >> 4);
        out += from.copy(to, out, at, at += literals);
        if (at >= from.length) break;
        const back = from.readUInt16LE(at);
        at += 2;
        for (let n = long(token & 15) + 4; n; n--, out++) to[out] = to[out - back];
    }
    if (out !== size) throw new Error('a piece of the source is cut short');
    return to;
}

/** A source's files, name to bytes; throws where it isn't one. */
export function sourceFiles(bytes) {
    if (bytes.toString('latin1', 0, 16) !== MAGIC || bytes.readUInt32LE(16) !== 1) throw new Error('not a source');
    const pieces = bytes.readUInt32LE(20), size = Number(bytes.readBigUInt64LE(24)), whole = [];
    let at = 32 + pieces * 4;
    for (let i = 0; i < pieces; i++) {
        const has = Math.min(PIECE, size - i * PIECE), takes = bytes.readUInt32LE(32 + i * 4), piece = bytes.subarray(at, at += takes);
        whole.push(takes === has ? piece : expanded(piece, has));
    }
    const all = Buffer.concat(whole), files = new Map();
    if (at !== bytes.length || all.length !== size) throw new Error('not a whole source');
    for (let p = 0; p < all.length;) {
        const name = all.toString('utf8', p + 4, p += 4 + all.readUInt32LE(p));
        files.set(name, all.subarray(p + 4, p += 4 + all.readUInt32LE(p)));
    }
    if (!files.has('source')) throw new Error('a source without its header');
    return files;
}

/** The source of these files, name to bytes or text, its pieces as they are. */
export function sourceOf(files) {
    const number = n => { const b = Buffer.alloc(4); b.writeUInt32LE(n); return b; };
    const all = Buffer.concat([...files].flatMap(([name, is]) => [number(Buffer.byteLength(name)), Buffer.from(name), number(Buffer.byteLength(is)), Buffer.from(is)]));
    const size = Buffer.alloc(8), pieces = Math.ceil(all.length / PIECE);
    size.writeBigUInt64LE(BigInt(all.length));
    return Buffer.concat([Buffer.from(MAGIC), number(1), number(pieces), size,
        ...Array.from({ length: pieces }, (_, i) => number(Math.min(PIECE, all.length - i * PIECE))), all]);
}
