import { Chunks, Chunk, Events, Int3, Simulated, on, type i32 } from "@purrnet/cheetah";

export class Prop extends Simulated {
    kind: i32 = 0;
}

export class WorldStreamer extends Simulated {
    static loaded: i32 = 0;
    static lastKey = "";
    chunks: i32 = 0;
    last = "";

    @on(Events.Started)
    static start(): void {
        WorldStreamer.spawn({});
    }

    @on(Events.EarlySpawned)
    setup(): void {
        Chunks.size = 32;
        Chunks.linger = 30;
        Chunks.setViewer(this, this.owner, new Int3(2, 1, 2));
    }

    @on(Chunks.Loading)
    static fill(chunk: Chunk): void {
        WorldStreamer.loaded += 1;
        WorldStreamer.lastKey = chunk.key;
        const c = chunk.center;
        const idx = Chunks.chunkAt(c, Chunks.size);
        if (idx.x === chunk.at.x) {
            Prop.spawn({ kind: 1, position: c, inChunk: chunk });
        }
    }

    // Every streamer's, as a chunk's loading is said to the match
    @on(Chunks.Loading)
    count(chunk: Chunk): void {
        this.chunks += 1;
        this.last = chunk.key;
    }

    @on(Chunks.Unloading)
    static save(chunk: Chunk): void {
        if (chunk.unloading) WorldStreamer.loaded -= 1;
    }
}
