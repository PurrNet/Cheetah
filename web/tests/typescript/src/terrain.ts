import { native, worker, type i32 } from "@purrnet/cheetah";

export class Terrain {
    @worker static async sum(values: number[]): Promise<number> {
        let total = 0.0;
        for (let i: i32 = 0; i < values.length; i++) total += values[i]!;
        return total;
    }

    @native static scale(xs: Float32Array, factor: number): void {
        for (let i: i32 = 0; i < xs.length; i++) xs[i] *= factor;
    }

    @native static touch(xs: Int32Array, ys: Int32Array): i32 {
        xs[1] = 17;
        return ys[0]!;
    }
}
