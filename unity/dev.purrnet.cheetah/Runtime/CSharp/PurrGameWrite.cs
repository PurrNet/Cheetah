// What dev.purrnet.cheetah.generated's writers of data structs call for what only game C#'s types hold:
// a grid, written from PurrNet.Cheetah.Api's Grid2/Grid3. Here
// because the runtime doesn't reference PurrNet.Cheetah.Api, and PurrNet.Cheetah.Api doesn't reference the runtime.

using System;

namespace PurrNet.Cheetah.Unity
{
    public static unsafe class PurrGameWrite
    {
        // A grid's cells for the local state, as the view packet has a grid (PurrRead.GridEntry): its header, then each
        // chunk it has, its place and its cells (to 8 bytes), each made the game's by `conv`. In the chunks the grid has
        // (the game's own where it was read from the match, others where a script made it): the game takes either.
        public static PurrGrid Grid2<C, L>(PurrLocalWriter writer, global::PurrNet.Cheetah.Grid2<C> grid, Func<C, PurrLocalWriter, L> conv)
            where C : struct where L : unmanaged
        {
            return Grid(writer, grid.cells, 2, conv);
        }

        public static PurrGrid Grid3<C, L>(PurrLocalWriter writer, global::PurrNet.Cheetah.Grid3<C> grid, Func<C, PurrLocalWriter, L> conv)
            where C : struct where L : unmanaged
        {
            return Grid(writer, grid.cells, 3, conv);
        }

        static PurrGrid Grid<C, L>(PurrLocalWriter writer, global::PurrNet.Cheetah.GridCells<C> cells, int dims, Func<C, PurrLocalWriter, L> conv)
            where C : struct where L : unmanaged
        {
            if (cells == null) return default;
            var perChunk = 1 << (cells.shiftX + cells.shiftY + cells.shiftZ);
            var each = 16 + ((perChunk * sizeof(L) + 7) & ~7);
            var count = cells.chunks.Count;
            var handle = writer.Reserve(48 + count * each, out var at);
            var head = (int*)writer.HeldAt(at);
            head[0] = dims;
            head[1] = sizeof(L);
            head[2] = cells.shiftX;
            head[3] = cells.shiftY;
            head[4] = cells.shiftZ;
            head[5] = cells.size.x;
            head[6] = cells.size.y;
            head[7] = dims == 3 ? cells.size.z : 0;
            head[8] = count;
            var r = 0;
            foreach (var pair in cells.chunks)
            {
                var chunk = at + 48 + r++ * each;
                var place = (int*)writer.HeldAt(chunk);
                place[0] = pair.Key.Item1;
                place[1] = pair.Key.Item2;
                place[2] = pair.Key.Item3;
                var values = pair.Value.values;
                for (var i = 0; i < perChunk && i < values.Length; i++)
                {
                    var cell = conv(values[i], writer);
                    ((L*)writer.HeldAt(chunk + 16))[i] = cell; // Where the cells are once `conv` is done
                }
            }
            return new PurrGrid { handle = handle };
        }

        // Whether two grids hold the same: their sizes, and every cell either has, by `same` (none the same as zero)
        public static bool SameGrid2<C>(global::PurrNet.Cheetah.Grid2<C> a, global::PurrNet.Cheetah.Grid2<C> b, Func<C, C, bool> same) where C : struct
        {
            return SameCells(a.cells, b.cells, same);
        }

        public static bool SameGrid3<C>(global::PurrNet.Cheetah.Grid3<C> a, global::PurrNet.Cheetah.Grid3<C> b, Func<C, C, bool> same) where C : struct
        {
            return SameCells(a.cells, b.cells, same);
        }

        static bool SameCells<C>(global::PurrNet.Cheetah.GridCells<C> a, global::PurrNet.Cheetah.GridCells<C> b, Func<C, C, bool> same) where C : struct
        {
            var sizeA = a?.size ?? default;
            var sizeB = b?.size ?? default;
            if (!sizeA.Equals(sizeB)) return false;
            return Within(a, b, same) && Within(b, a, same);
        }

        // Whether each cell `a`'s chunks have is the one `b` has there
        static bool Within<C>(global::PurrNet.Cheetah.GridCells<C> a, global::PurrNet.Cheetah.GridCells<C> b, Func<C, C, bool> same) where C : struct
        {
            if (a == null) return true;
            foreach (var pair in a.chunks)
            {
                var values = pair.Value.values;
                for (var i = 0; i < values.Length; i++)
                {
                    var x = (pair.Key.Item1 << a.shiftX) + (i & ((1 << a.shiftX) - 1));
                    var y = (pair.Key.Item2 << a.shiftY) + ((i >> a.shiftX) & ((1 << a.shiftY) - 1));
                    var z = (pair.Key.Item3 << a.shiftZ) + (i >> (a.shiftX + a.shiftY));
                    if (!same(values[i], b != null ? b.At(x, y, z) : default)) return false;
                }
            }
            return true;
        }
    }
}
