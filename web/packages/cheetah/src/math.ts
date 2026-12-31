// The values simulated TypeScript computes with. In simulated code they're lowered to Purr's
// float2, float3 and quaternion, and Purr's math runs them; here they're the page's own, which a view or the page's code
// uses, and what the match's vectors are read as.

/** A 32-bit float. `number` means this in simulated code. */
export type f32 = number;
/** A 32-bit whole number, like `hp: i32 = 3`. */
export type i32 = number;

const word = new Float32Array(1), bits = new Int32Array(word.buffer);
const rotl = (x: number, by: number) => x << by | x >>> 32 - by;

// Purr's Math.Hash (engine/include/purr/math.h): xxHash32 of the parts' 32-bit floats, without its top bit. Equal vectors
// have one number, so -0 is hashed as 0, and every NaN as the one a match has.
function hashOf(...parts: f32[]): i32 {
    const words = parts.map(part => {
        word[0] = part + 0;
        return part !== part ? 0xFFC00000 | 0 : bits[0]!;
    });
    let h: number;
    if (words.length === 4) {
        const lane = (from: number, at: number) => Math.imul(rotl(from + Math.imul(words[at]!, 0x85EBCA77) | 0, 13), 0x9E3779B1);
        h = rotl(lane(0x9E3779B1 + 0x85EBCA77, 0), 1) + rotl(lane(0x85EBCA77, 1), 7) + rotl(lane(0, 2), 12) + rotl(lane(-0x9E3779B1, 3), 18) + 16 | 0;
    } else {
        h = 0x165667B1 + words.length * 4 | 0;
        for (const one of words) h = Math.imul(rotl(h + Math.imul(one, 0xC2B2AE3D) | 0, 17), 0x27D4EB2F);
    }
    h = Math.imul(h ^ h >>> 15, 0x85EBCA77);
    h = Math.imul(h ^ h >>> 13, 0xC2B2AE3D);
    return (h ^ h >>> 16) & 0x7FFFFFFF;
}

/** A 2D point or direction. Immutable, so each operation returns a new one. */
export class Vec2 {
    /** `(0, 0)`. */
    static readonly zero = new Vec2(0, 0);
    /** `(1, 1)`. */
    static readonly one = new Vec2(1, 1);

    /** Its x. */
    readonly x: f32;
    /** Its y. */
    readonly y: f32;

    constructor(x: f32 = 0, y: f32 = 0) {
        this.x = x;
        this.y = y;
        Object.freeze(this);
    }

    /** The two added together. */
    add(v: Vec2): Vec2 { return new Vec2(this.x + v.x, this.y + v.y); }
    /** This one minus the other: the way from `v` to here. */
    sub(v: Vec2): Vec2 { return new Vec2(this.x - v.x, this.y - v.y); }
    /** Multiplies each component by the other's. */
    mul(v: Vec2): Vec2 { return new Vec2(this.x * v.x, this.y * v.y); }
    /** Multiplies each component by a number. */
    scale(s: f32): Vec2 { return new Vec2(this.x * s, this.y * s); }
    /** Divides each component by a number. */
    div(s: f32): Vec2 { return new Vec2(this.x / s, this.y / s); }
    /** The opposite way. */
    neg(): Vec2 { return new Vec2(-this.x, -this.y); }
    /** The dot product: above 0 when the two point the same way, 0 at a right angle, below 0 when they point apart. */
    dot(v: Vec2): f32 { return this.x * v.x + this.y * v.y; }
    /** How long it is. */
    length(): f32 { return Math.sqrt(this.dot(this)); }
    /** Its length times itself, which is cheaper to work out than `length()`. */
    lengthSq(): f32 { return this.dot(this); }
    /** How far it is from here to `v`. */
    distance(v: Vec2): f32 { return this.sub(v).length(); }
    /** The same direction with length 1, or zero for a vector too short to have one. */
    normalized(): Vec2 {
        const sq = this.dot(this);
        return sq <= 1.1754943508222875e-38 || sq !== sq ? Vec2.zero : this.scale(1 / Math.sqrt(sq));
    }
    /** The point between here and `to`: `t` is 0 for here, 1 for `to`, and 0.5 for half way. */
    lerp(to: Vec2, t: f32): Vec2 { return new Vec2(this.x + (to.x - this.x) * t, this.y + (to.y - this.y) * t); }
    /** A number from 0 to 2147483647, the same on every machine for the same value: `cell.hash() % 6`. */
    hash(): i32 { return hashOf(this.x, this.y); }
    /** Whether the two are exactly the same. */
    equals(v: Vec2): boolean { return this.x === v.x && this.y === v.y; }
    /** As text, like `(1, 2)`. */
    toString(): string { return `(${this.x}, ${this.y})`; }
}

/** A 3D point or direction. Immutable, so each operation returns a new one. */
export class Vec3 {
    /** `(0, 0, 0)`. */
    static readonly zero = new Vec3(0, 0, 0);
    /** `(1, 1, 1)`. */
    static readonly one = new Vec3(1, 1, 1);
    /** `(0, 1, 0)`. */
    static readonly up = new Vec3(0, 1, 0);
    /** `(0, -1, 0)`. */
    static readonly down = new Vec3(0, -1, 0);
    /** `(1, 0, 0)`. */
    static readonly right = new Vec3(1, 0, 0);
    /** `(-1, 0, 0)`. */
    static readonly left = new Vec3(-1, 0, 0);
    /** +z, the direction an unrotated object faces. */
    static readonly forward = new Vec3(0, 0, 1);
    /** `(0, 0, -1)`. */
    static readonly back = new Vec3(0, 0, -1);

    /** Its x. */
    readonly x: f32;
    /** Its y. */
    readonly y: f32;
    /** Its z. */
    readonly z: f32;

    constructor(x: f32 = 0, y: f32 = 0, z: f32 = 0) {
        this.x = x;
        this.y = y;
        this.z = z;
        Object.freeze(this);
    }

    /** The two added together. */
    add(v: Vec3): Vec3 { return new Vec3(this.x + v.x, this.y + v.y, this.z + v.z); }
    /** This one minus the other: the way from `v` to here. */
    sub(v: Vec3): Vec3 { return new Vec3(this.x - v.x, this.y - v.y, this.z - v.z); }
    /** Multiplies each component by the other's. */
    mul(v: Vec3): Vec3 { return new Vec3(this.x * v.x, this.y * v.y, this.z * v.z); }
    /** Multiplies each component by a number. */
    scale(s: f32): Vec3 { return new Vec3(this.x * s, this.y * s, this.z * s); }
    /** Divides each component by a number. */
    div(s: f32): Vec3 { return new Vec3(this.x / s, this.y / s, this.z / s); }
    /** The opposite way. */
    neg(): Vec3 { return new Vec3(-this.x, -this.y, -this.z); }
    /** The dot product: above 0 when the two point the same way, 0 at a right angle, below 0 when they point apart. */
    dot(v: Vec3): f32 { return this.x * v.x + this.y * v.y + this.z * v.z; }
    /** The cross product: a vector at a right angle to both. */
    cross(v: Vec3): Vec3 {
        return new Vec3(this.y * v.z - this.z * v.y, this.z * v.x - this.x * v.z, this.x * v.y - this.y * v.x);
    }
    /** How long it is. */
    length(): f32 { return Math.sqrt(this.dot(this)); }
    /** Its length times itself, which is cheaper to work out than `length()`. */
    lengthSq(): f32 { return this.dot(this); }
    /** How far it is from here to `v`. */
    distance(v: Vec3): f32 { return this.sub(v).length(); }
    /** The same direction with length 1, or zero for a vector too short to have one. */
    normalized(): Vec3 {
        const sq = this.dot(this);
        return sq <= 1.1754943508222875e-38 || sq !== sq ? Vec3.zero : this.scale(1 / Math.sqrt(sq));
    }
    /** The point between here and `to`: `t` is 0 for here, 1 for `to`, and 0.5 for half way. */
    lerp(to: Vec3, t: f32): Vec3 {
        return new Vec3(this.x + (to.x - this.x) * t, this.y + (to.y - this.y) * t, this.z + (to.z - this.z) * t);
    }
    /** Moves up to `step` toward `to`, without passing it. */
    moveTowards(to: Vec3, step: f32): Vec3 {
        const left = to.sub(this);
        const length = left.length();
        return length <= step || length === 0 ? to : this.add(left.scale(step / length));
    }
    /** A number from 0 to 2147483647, the same on every machine for the same value: `cell.hash() % 6`. */
    hash(): i32 { return hashOf(this.x, this.y, this.z); }
    /** Whether the two are exactly the same. */
    equals(v: Vec3): boolean { return this.x === v.x && this.y === v.y && this.z === v.z; }
    /** As text, like `(1, 2, 3)`. */
    toString(): string { return `(${this.x}, ${this.y}, ${this.z})`; }
}

/** A rotation. Immutable, so each operation returns a new one. */
export class Quat {
    /** No rotation. */
    static readonly identity = new Quat(0, 0, 0, 1);

    /** The x of the quaternion, not an angle. */
    readonly x: f32;
    /** The y of the quaternion, not an angle. */
    readonly y: f32;
    /** The z of the quaternion, not an angle. */
    readonly z: f32;
    /** The w of the quaternion. */
    readonly w: f32;

    constructor(x: f32 = 0, y: f32 = 0, z: f32 = 0, w: f32 = 1) {
        this.x = x;
        this.y = y;
        this.z = z;
        this.w = w;
        Object.freeze(this);
    }

    /** A rotation of `angle` radians about `axis`. */
    static axisAngle(axis: Vec3, angle: f32): Quat {
        const a = axis.normalized(), s = Math.sin(angle / 2);
        return new Quat(a.x * s, a.y * s, a.z * s, Math.cos(angle / 2));
    }

    /** Rotates about z, then x, then y, in radians (Unity's order). */
    static euler(x: f32, y: f32, z: f32): Quat {
        return Quat.axisAngle(Vec3.up, y).mul(Quat.axisAngle(Vec3.right, x)).mul(Quat.axisAngle(Vec3.forward, z));
    }

    /** The rotation that faces +z along `forward`, with +y toward `up`. Along `up` itself, it's the shortest turn from +z. */
    static lookRotation(forward: Vec3, up: Vec3 = Vec3.up): Quat {
        const f = forward.normalized();
        if (!(f.lengthSq() > 0)) return Quat.identity;
        const side = up.normalized().cross(f);
        // The match's own answer there, purr_fromto_q(+z, forward) in engine/include/purr/math.h
        if (!(side.lengthSq() >= 1e-10)) return f.x === 0 && f.y === 0 && f.z < 0 ? new Quat(0, 1, 0, 0) : Quat.shortest(f);
        const r = side.normalized();
        const u = f.cross(r);
        const m00 = r.x, m01 = u.x, m02 = f.x, m10 = r.y, m11 = u.y, m12 = f.y, m20 = r.z, m21 = u.z, m22 = f.z;
        const trace = m00 + m11 + m22;
        if (trace > 0) {
            const s = Math.sqrt(trace + 1) * 2;
            return new Quat((m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s, s / 4);
        }
        if (m00 > m11 && m00 > m22) {
            const s = Math.sqrt(1 + m00 - m11 - m22) * 2;
            return new Quat(s / 4, (m01 + m10) / s, (m02 + m20) / s, (m21 - m12) / s);
        }
        if (m11 > m22) {
            const s = Math.sqrt(1 + m11 - m00 - m22) * 2;
            return new Quat((m01 + m10) / s, s / 4, (m12 + m21) / s, (m02 - m20) / s);
        }
        const s = Math.sqrt(1 + m22 - m00 - m11) * 2;
        return new Quat((m02 + m20) / s, (m12 + m21) / s, s / 4, (m10 - m01) / s);
    }

    /** The shortest turn from +z to `f`, which has length 1 and isn't -z. */
    private static shortest(f: Vec3): Quat {
        // Near -z, 1 + f.z would round to 0 where the turn's sideways part still says which way it goes
        const w = f.z < 0 ? Math.hypot(f.x, f.y) / Math.sqrt(2 * (1 - f.z)) : Math.sqrt((1 + f.z) / 2);
        return new Quat(-f.y / (2 * w), f.x / (2 * w), 0, w);
    }

    /** Applies `q`'s rotation, then this one. */
    mul(q: Quat): Quat {
        return new Quat(
            this.w * q.x + this.x * q.w + this.y * q.z - this.z * q.y,
            this.w * q.y - this.x * q.z + this.y * q.w + this.z * q.x,
            this.w * q.z + this.x * q.y - this.y * q.x + this.z * q.w,
            this.w * q.w - this.x * q.x - this.y * q.y - this.z * q.z);
    }

    /** `v` rotated by this. */
    rotate(v: Vec3): Vec3 {
        const t = new Vec3(this.x, this.y, this.z).cross(v).scale(2);
        return v.add(t.scale(this.w)).add(new Vec3(this.x, this.y, this.z).cross(t));
    }

    /** The rotation that undoes this one. */
    inverse(): Quat {
        const sq = this.x * this.x + this.y * this.y + this.z * this.z + this.w * this.w;
        return sq === 0 ? Quat.identity : new Quat(-this.x / sq, -this.y / sq, -this.z / sq, this.w / sq);
    }

    /** The direction this rotation faces (+z). */
    forward(): Vec3 { return this.rotate(Vec3.forward); }

    /** A number from 0 to 2147483647, the same on every machine for the same value: `cell.hash() % 6`. */
    hash(): i32 { return hashOf(this.x, this.y, this.z, this.w); }
    /** Whether the two are exactly the same. */
    equals(q: Quat): boolean { return this.x === q.x && this.y === q.y && this.z === q.z && this.w === q.w; }
    /** As text, like `(0, 0, 0, 1)`. */
    toString(): string { return `(${this.x}, ${this.y}, ${this.z}, ${this.w})`; }
}
