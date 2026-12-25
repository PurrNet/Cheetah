import {
    command, Events, local, on, simulate, Simulated, Vec3, view, worker, Workers, type f32, type i32, type Sender, type WorkerTask,
} from "@purrnet/cheetah";

export enum Biome { Plains, Hills, Peaks }
const ROUGHNESS = 0.5;

/** What a piece's mesh is built from. */
export type ChunkInput = { seed: i32; size: i32 };
/** A named place on a piece. */
export type Corner = { at: Vec3; name: string };
/** What building a piece gives: lists, the input it came from, and a list of structs. */
export type ChunkMesh = {
    vertices: Vec3[];
    triangles: i32[];
    from: ChunkInput;
    /** Its four corners, named. */
    corners: Corner[];
};

/** A piece of ground: the match has its seed, and each machine builds its heights to show them. */
export class Terrain extends Simulated {
    seed: i32 = 1;
    biome = Biome.Hills;
    checked: i32 = 0;
    @local built: i32 = 0;
    @local label = "";
    @local meshing: WorkerTask<ChunkMesh> | null = null;

    @on(Events.Started)
    static start() {
        Terrain.spawn({ seed: 7 });
    }

    @simulate tick() {
        if (this.checked === 0) this.checked = Terrain.height(this.seed, 0, 0) > 0 ? 1 : -1;
    }

    /** What the match and the workers share: an undecorated static method both call. */
    static height(seed: i32, x: i32, z: i32): f32 {
        let h = (seed * 31 + x * 17 + z * 13) % 97;
        if (h < 0) h += 97;
        return h / 97 * ROUGHNESS;
    }

    static scaled(biome: Biome): f32 {
        return biome === Biome.Peaks ? 8 : biome === Biome.Hills ? 3 : 1;
    }

    /** The heights of a size by size piece, row by row. */
    @worker static async buildHeights(seed: i32, size: i32): Promise<f32[]> {
        const heights: f32[] = [];
        for (let z: i32 = 0; z < size; z++) {
            for (let x: i32 = 0; x < size; x++) heights.push(Terrain.height(seed, x, z));
        }
        return heights;
    }

    @worker static async describe(name: string, biome: Biome, at: Vec3): Promise<string> {
        return `${name}: ${Terrain.scaled(biome).toFixed(1)} at ${Math.floor(at.x)}`;
    }

    /** Lists, a Map and a Set in, a Map back. */
    @worker static async count(names: string[], weights: Map<string, f32>, skip: Set<i32>, points: Vec3[]): Promise<Map<string, i32>> {
        const counts = new Map<string, i32>();
        for (let i: i32 = 0; i < names.length; i++) {
            if (skip.has(i)) continue;
            const weight = weights.get(names[i]!) ?? 1;
            counts.set(names[i]!, (counts.get(names[i]!) ?? 0) + Math.floor(weight) + points.length);
        }
        return counts;
    }

    @worker static async nothing(): Promise<boolean> {
        return true;
    }

    /** Every call of this one waits behind the others, unless a call says its own priority. */
    @worker({ priority: "background" }) static async countTrees(seed: i32): Promise<i32> {
        return seed % 7;
    }

    @worker({ priority: "urgent" }) static async nearest(points: Vec3[], to: Vec3): Promise<i32> {
        let best: i32 = -1;
        for (let i: i32 = 0; i < points.length; i++) {
            if (best < 0 || points[i]!.distance(to) < points[best]!.distance(to)) best = i;
        }
        return best;
    }

    @worker({ priority: "normal" }) static async plain(seed: i32): Promise<i32> {
        return seed;
    }

    /** A struct and a list of structs in, a struct of lists back. */
    @worker static async buildMesh(input: ChunkInput, more: ChunkInput[]): Promise<ChunkMesh> {
        const mesh: ChunkMesh = { vertices: [], triangles: [], from: { ...input }, corners: [] };
        for (let z: i32 = 0; z < input.size; z++) {
            for (let x: i32 = 0; x < input.size; x++) {
                mesh.vertices.push(new Vec3(x, Terrain.height(input.seed, x, z), z));
                mesh.triangles.push(z * input.size + x);
            }
        }
        for (const other of more) mesh.triangles.push(other.seed + other.size);
        mesh.corners.push({ at: Vec3.zero, name: "origin" });
        mesh.corners.push(Terrain.corner(input, "far"));
        mesh.from.size = mesh.vertices.length;
        return mesh;
    }

    /** A struct the workers' code makes with a method both they and the match may call. */
    static corner(input: ChunkInput, name: string): Corner {
        return { at: new Vec3(input.size, 0, input.size), name };
    }

    /** A struct back, written where it is returned. */
    @worker static async inputOf(seed: i32): Promise<ChunkInput> {
        return { seed, size: seed > 100 ? 64 : 32 };
    }

    /** A view that waits isn't called again until it is done. */
    @view async show() {
        if (this.built === this.seed) return;
        const from = this.seed;
        const heights = await Terrain.buildHeights(from, 32);
        this.label = await Terrain.describe(`piece ${heights.length}`, this.biome, new Vec3(1, 2, 3));
        this.built = from;
    }

    @view static async all(terrain: Terrain) {
        if (terrain.label) return;
        await Terrain.nothing();
    }

    /** A task, for a call's own priority and to stop it: plain objects go in where the worker takes structs. */
    @view async showMesh() {
        if (this.meshing) return;
        this.meshing = Workers.start(Terrain.buildMesh, { priority: "urgent" }, { seed: this.seed, size: 8 }, [{ seed: 1, size: 2 }]);
        const made = await this.meshing;
        this.label = `${made.vertices.length} vertices from ${made.from.seed}, ${made.corners[0]!.name}`;
        this.meshing = null;
    }

    @command reseed(seed: i32, sender?: Sender) {
        if (sender === this.owner) this.seed = seed;
    }
}

// The page's own code starts one as a view does
export async function preview(): Promise<number> {
    const heights = await Terrain.buildHeights(1, 32);
    return heights.length;
}

// ...and stops one, or says how soon it is wanted
export function hurry(terrain: Terrain, wanted: boolean): void {
    if (wanted) terrain.meshing?.setPriority("urgent");
    else terrain.meshing?.cancel();
    const trees = Workers.start(Terrain.countTrees, {}, terrain.seed);
    trees.then(count => console.log(count), () => {});
}
