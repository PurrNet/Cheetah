import { native } from "@purrnet/cheetah";

export class Terrain {
    @native scale(xs: Float32Array): void {} // expect: PTS0004
    @native static async wait(): Promise<void> {} // expect: PTS0004
    @native static list(xs: number[]): void {} // expect: PTS0004
    @native static optional(scale?: number): void {} // expect: PTS0004
    @native static text(): string { return "flat"; } // expect: PTS0004
}
