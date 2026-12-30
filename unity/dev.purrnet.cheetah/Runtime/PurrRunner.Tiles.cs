#if PURR_UNITY_TILEMAP
using System;
using System.Collections.Generic;
using UnityEngine;
using UnityEngine.Tilemaps;

namespace PurrNet.Cheetah.Unity
{
    // What a cell of a Tilemap has, to be put back
    struct PurrCellHome
    {
        TileBase tile;
        Color color;
        Matrix4x4 turn;
        TileFlags flags;
        Tile.ColliderType collider;

        internal static PurrCellHome Of(Tilemap map, Vector3Int cell) => new PurrCellHome
        {
            tile = map.GetTile(cell), color = map.GetColor(cell), turn = map.GetTransformMatrix(cell), flags = map.GetTileFlags(cell), collider = map.GetColliderType(cell),
        };

        internal TileBase Tile => tile;

        internal void Lay(Tilemap map, Vector3Int cell)
        {
            if (tile != null) PurrRunner.Laid(map, cell, color, turn, flags, collider);
        }
    }

    // A chunk of a map that the match changed: its cells, as they were last put on the Tilemap
    sealed class PurrTileChunk
    {
        internal long Hash;
        internal uint Seen; // The pass that last found it changed
        internal readonly long[] Are = new long[PurrTilesShown.Cells]; // What each was put as (PurrRunner.Puts), 0 for one that's as its scene has it
        internal PurrCellHome[] Homes; // ...and what the others had before
    }

    // A shown GameObject's Tilemap, where its entity has one
    internal sealed class PurrTilesShown
    {
        internal const int Side = 16, Cells = Side * Side, Words = Cells / 32; // packages/tiles' SIDE, CELLS and WORDS
        internal static readonly PurrTilesShown None = new PurrTilesShown(); // Its GameObject has none: code gave the entity one

        internal PurrRunner By;
        internal Tilemap Of;
        internal bool Collides; // It has a collider, which the match makes of its tiles
        internal long Hash; // Its tilemap's, as it was last put
        internal readonly Dictionary<Vector3Int, PurrTileChunk> Chunks = new Dictionary<Vector3Int, PurrTileChunk>();
    }

    // The match's tilemaps on Unity's own Tilemaps. Each is as its scene or prefab has it but for the chunks the match changed,
    // which say themselves which of their cells aren't (packages/tiles): those are put as the match has them, by the tile assets
    // the build lists and what it says the scenes' cells have (PurrUnityMap.tilemaps), and are as they were again once they are
    // in the match, or once the GameObject is let go. A game whose simulated code uses no Tilemap has no Tiles.Tilemap in its
    // schema, and none of this runs.
    public sealed unsafe partial class PurrRunner
    {
        [Flags]
        enum CellOwn { Collider = 2, Turn = 4, Color = 8, Flags = 16 } // packages/tiles' Looks, but the shape, which only a scene's cell has

        int tilemapType = -1;
        int tilemapBaked, tilemapHash, tilemapChunks, tilemapCells, tilemapDiffers, tilemapKinds;
        uint chunkSize, kindSize;
        int chunkAt, chunkHash, kindTile, kindOwn, kindCollider, kindTurn, kindMove, kindColor, kindFlags, kindHash;
        uint tilesStamp, tilesPass;
        PurrUnityMap tilesOf; // The map of assets the tiles are of
        TileBase[] tileRows; // The match's tiles by their rows, each found as it's first put somewhere
        bool[] tileFound;
        Dictionary<string, int> tileNames;
        readonly Dictionary<Tilemap, PurrTilesShown> tilesShown = new Dictionary<Tilemap, PurrTilesShown>();
        HashSet<string> tilesSaid;
        bool tilesPutting, tilesHeard;
        // What a pass puts, cell by cell: the kind of each (0 for none), or where it's -1, what it had at home
        readonly List<(Vector3Int cell, int number, PurrCellHome home)> putting = new List<(Vector3Int, int, PurrCellHome)>();
        readonly List<Vector3Int> chunksGone = new List<Vector3Int>();

        void TilesBound()
        {
            tilemapType = -1;
            tilesStamp = 0;
            var type = schema?.TypeIndex("Tiles.Tilemap") ?? -1;
            var t = schema?.Type(type);
            if (t == null) return;
            bool At(PurrSchemaType of, string name, uint size, out int offset)
            {
                var f = of?.Field(name);
                offset = f != null ? (int)f.offset : 0;
                return f != null && f.size == size && f.offset + size <= of.size;
            }
            PurrSchemaType Listed(string name, out int offset)
            {
                var f = t.Field(name);
                offset = f != null ? (int)f.offset : 0;
                var of = f != null && f.kind == "list" ? schema.Type(f.@ref) : null;
                return of != null && of.size == f.element ? of : null;
            }
            var chunk = Listed("chunks", out tilemapChunks);
            var kind = Listed("kinds", out tilemapKinds);
            var cells = t.Field("cells");
            var differs = t.Field("differs");
            if (chunk == null || kind == null || cells == null || cells.element != 4 || differs == null || differs.element != 4) return;
            if (!At(t, "baked", 4, out tilemapBaked) || !At(t, "hash", 8, out tilemapHash) || !At(chunk, "at", 12, out chunkAt) || !At(chunk, "hash", 8, out chunkHash)
                || !At(kind, "tile", 4, out kindTile) || !At(kind, "own", 4, out kindOwn) || !At(kind, "collider", 1, out kindCollider)
                || !At(kind, "turn", 16, out kindTurn) || !At(kind, "move", 12, out kindMove) || !At(kind, "color", 16, out kindColor)
                || !At(kind, "flags", 4, out kindFlags) || !At(kind, "hash", 8, out kindHash)) return;
            tilemapCells = (int)cells.offset;
            tilemapDiffers = (int)differs.offset;
            chunkSize = chunk.size;
            kindSize = kind.size;
            tilemapType = type;
            asked[ownerOf[type]] = true;
        }

        // Once the frame's objects are placed. A frame with the last one's rows and objects (`quiet`) has the same tiles
        void TilesPlaced(int count, bool quiet)
        {
            if (tilemapType < 0) return;
            var stamp = packet.Stamp((uint)tilemapType);
            if (quiet && stamp != 0 && stamp == tilesStamp) return;
            var n = packet.Rows((uint)tilemapType, out var stride, out var entities, out var values);
            if (n > 0 && values == null) return; // (Asked for this frame: the next one's packet has them)
            tilesStamp = stamp;
            for (var k = 0; k < n; k++)
            {
                var view = entities[k] < (uint)count ? byRow[entities[k]] : null;
                if (ReferenceEquals(view, null) || view == null) continue;
                var shown = view.Tiles;
                if (shown == null || (shown != PurrTilesShown.None && !ReferenceEquals(shown.By, this))) shown = TilesFound(view);
                if (shown == PurrTilesShown.None || shown.Of == null) continue;
                var row = values + (long)k * stride;
                if (*(long*)(row + tilemapHash) != shown.Hash) TilesGiven(shown, row);
            }
        }

        PurrTilesShown TilesFound(PurrEntity view)
        {
            if (!view.TryGetComponent<Tilemap>(out var of)) return view.Tiles = PurrTilesShown.None;
            var shown = view.Tiles ?? new PurrTilesShown();
            // A scene's object that showed another match, whose tiles it still has: all of those are put again
            if (shown.Chunks.Count > 0) shown.Hash = ~shown.Hash;
            foreach (var chunk in shown.Chunks.Values)
            {
                chunk.Hash = ~chunk.Hash;
                for (var i = 0; i < PurrTilesShown.Cells; i++) if (chunk.Are[i] != 0) chunk.Are[i] = -1;
            }
            shown.By = this;
            shown.Of = of;
            shown.Collides = schema.TypeIndex("Tiles.TileColliders") >= 0 && view.TryGetComponent<TilemapCollider2D>(out _);
            tilesShown[of] = shown;
            if (!tilesHeard && shown.Collides)
            {
                tilesHeard = true;
                Tilemap.tilemapTileChanged += TilesChanged;
            }
            return view.Tiles = shown;
        }

        void TilesGiven(PurrTilesShown shown, byte* row)
        {
            var chunks = packet.List(*(uint*)(row + tilemapChunks), chunkSize, out var count);
            var cells = (int*)packet.List(*(uint*)(row + tilemapCells), 4, out var cellCount);
            var differs = (int*)packet.List(*(uint*)(row + tilemapDiffers), 4, out var wordCount);
            var kinds = packet.List(*(uint*)(row + tilemapKinds), kindSize, out var kindCount);
            if ((long)cellCount < (long)count * PurrTilesShown.Cells || (long)wordCount < (long)count * PurrTilesShown.Words) return;
            var baked = BakedKinds(*(int*)(row + tilemapBaked));
            tilesPass++;
            putting.Clear();
            for (var c = 0; c < count; c++)
            {
                var chunk = chunks + (long)c * chunkSize;
                var at = *(Vector3Int*)(chunk + chunkAt);
                if (!shown.Chunks.TryGetValue(at, out var had)) shown.Chunks[at] = had = new PurrTileChunk { Hash = ~*(long*)(chunk + chunkHash) };
                had.Seen = tilesPass;
                if (had.Hash == *(long*)(chunk + chunkHash)) continue;
                had.Hash = *(long*)(chunk + chunkHash);
                var its = cells + (long)c * PurrTilesShown.Cells;
                var which = differs + (long)c * PurrTilesShown.Words;
                for (var i = 0; i < PurrTilesShown.Cells; i++)
                {
                    var number = its[i];
                    var own = number - baked.Length - 1; // Which of its own kinds
                    if (own >= kindCount) continue;
                    var put = (which[i >> 5] >> (i & 31) & 1) == 0 ? 0 : number <= baked.Length ? number + 1 : *(long*)(kinds + (long)own * kindSize + kindHash);
                    if (had.Are[i] != put) Puts(shown, at, had, i, put, number);
                }
            }
            chunksGone.Clear();
            foreach (var pair in shown.Chunks)
            {
                if (pair.Value.Seen == tilesPass) continue;
                chunksGone.Add(pair.Key);
                for (var i = 0; i < PurrTilesShown.Cells; i++)
                {
                    if (pair.Value.Are[i] != 0) Puts(shown, pair.Key, pair.Value, i, 0, 0);
                }
            }
            foreach (var at in chunksGone) shown.Chunks.Remove(at);
            TilesPut(shown.Of, baked, kinds);
            shown.Hash = *(long*)(row + tilemapHash);
        }

        // A cell is to be as its scene has it (`put` 0), or as the match has it, which `put` is another number for each of
        void Puts(PurrTilesShown shown, Vector3Int at, PurrTileChunk chunk, int i, long put, int number)
        {
            var cell = new Vector3Int(at.x * PurrTilesShown.Side + i % PurrTilesShown.Side, at.y * PurrTilesShown.Side + i / PurrTilesShown.Side, at.z);
            chunk.Homes ??= new PurrCellHome[PurrTilesShown.Cells];
            if (chunk.Are[i] == 0) chunk.Homes[i] = PurrCellHome.Of(shown.Of, cell);
            chunk.Are[i] = put;
            putting.Add(put == 0 ? (cell, -1, chunk.Homes[i]) : (cell, number, default));
        }

        // Puts what's in `putting`. A cell is emptied first, as Unity's keeps what was laid in it for the tile that's put over it;
        // and each is laid once all are there, as those beside it may have a tile ask again what it is
        void TilesPut(Tilemap map, PurrUnityMap.Kind[] baked, byte* kinds)
        {
            if (putting.Count == 0) return;
            tilesPutting = true;
            try
            {
                var many = putting.Count > 8;
                var cells = many ? new Vector3Int[putting.Count] : null;
                var tiles = many ? new TileBase[putting.Count] : null;
                for (var i = 0; i < putting.Count; i++)
                {
                    var (cell, number, home) = putting[i];
                    if (many) cells[i] = cell;
                    else map.SetTile(cell, null);
                }
                if (many) map.SetTiles(cells, tiles);
                for (var i = 0; i < putting.Count; i++)
                {
                    var (cell, number, home) = putting[i];
                    var tile = number < 0 ? home.Tile : number == 0 ? null
                        : TileOf(number <= baked.Length ? RowNamed(baked[number - 1].tile) : *(int*)(kinds + (long)(number - baked.Length - 1) * kindSize + kindTile));
                    if (many) tiles[i] = tile;
                    else if (tile != null) map.SetTile(cell, tile);
                }
                if (many) map.SetTiles(cells, tiles);
                foreach (var (cell, number, home) in putting)
                {
                    if (number < 0) home.Lay(map, cell);
                    else if (number > baked.Length) Lay(map, cell, kinds + (long)(number - baked.Length - 1) * kindSize);
                    else if (number > 0) Lay(map, cell, baked[number - 1]);
                }
            }
            finally
            {
                tilesPutting = false;
                putting.Clear();
            }
        }

        void Lay(Tilemap map, Vector3Int cell, byte* kind) => Lay(map, cell, (CellOwn)(*(int*)(kind + kindOwn)), *(Vector4*)(kind + kindTurn), *(Vector3*)(kind + kindMove),
            *(Color*)(kind + kindColor), *(int*)(kind + kindFlags), kind[kindCollider]);

        static void Lay(Tilemap map, Vector3Int cell, PurrUnityMap.Kind kind) => Lay(map, cell, (CellOwn)kind.own,
            kind.turn.Length == 4 ? new Vector4(kind.turn[0], kind.turn[1], kind.turn[2], kind.turn[3]) : new Vector4(1, 0, 0, 1),
            kind.move.Length == 3 ? new Vector3(kind.move[0], kind.move[1], kind.move[2]) : Vector3.zero,
            kind.color.Length == 4 ? new Color(kind.color[0], kind.color[1], kind.color[2], kind.color[3]) : Color.white, kind.flags, kind.collider);

        // What's a cell's own, over what its tile says of it
        static void Lay(Tilemap map, Vector3Int cell, CellOwn own, Vector4 turn, Vector3 move, Color color, int flags, int collider)
        {
            own &= CellOwn.Collider | CellOwn.Turn | CellOwn.Color | CellOwn.Flags;
            if (own == 0) return;
            var lies = Matrix4x4.identity;
            (lies.m00, lies.m10, lies.m01, lies.m11) = (turn.x, turn.y, turn.z, turn.w);
            (lies.m03, lies.m13, lies.m23) = (move.x, move.y, move.z);
            Laid(map, cell, (own & CellOwn.Color) != 0 ? color : map.GetColor(cell), (own & CellOwn.Turn) != 0 ? lies : map.GetTransformMatrix(cell),
                (own & CellOwn.Flags) != 0 ? (TileFlags)flags : map.GetTileFlags(cell), (own & CellOwn.Collider) != 0 ? (Tile.ColliderType)collider : map.GetColliderType(cell));
        }

        internal static void Laid(Tilemap map, Vector3Int cell, Color color, Matrix4x4 turn, TileFlags flags, Tile.ColliderType collider)
        {
            map.SetTileFlags(cell, TileFlags.None); // (which may lock the others)
            map.SetColor(cell, color);
            map.SetTransformMatrix(cell, turn);
            map.SetTileFlags(cell, flags);
            if (map.GetColliderType(cell) != collider) map.SetColliderType(cell, collider);
        }

        // What the cells of the scene's map have, by its row
        PurrUnityMap.Kind[] BakedKinds(int row)
        {
            if (tilesOf != map)
            {
                tilesOf = map;
                var rows = map?.DataOf(PurrUnityMap.Tiles)?.rows ?? Array.Empty<PurrUnityMap.Row>();
                tileRows = new TileBase[rows.Length + 1];
                tileFound = new bool[rows.Length + 1];
                tileNames = new Dictionary<string, int>(rows.Length);
                for (var i = 0; i < rows.Length; i++) tileNames[rows[i].name] = i + 1;
            }
            return row > 0 && map != null && row <= map.tilemaps.Length ? map.tilemaps[row - 1].kinds : Array.Empty<PurrUnityMap.Kind>();
        }

        int RowNamed(string name) => tileNames.TryGetValue(name, out var row) ? row : 0;

        TileBase TileOf(int row)
        {
            if (row <= 0 || row >= tileRows.Length) return null;
            if (tileFound[row]) return tileRows[row];
            tileFound[row] = true;
            var said = map.DataOf(PurrUnityMap.Tiles).rows[row - 1];
            tileRows[row] = PurrBuilt.AssetOf(said.guid, said.file) as TileBase;
            if (tileRows[row] == null)
                Debug.LogWarning(Application.isEditor
                    ? $"Purr: the tile {said.name} is no longer in the project, so cells the match put it in show nothing until the game builds again."
                    : $"Purr: this player is missing the tile {said.name}, so cells the match put it in show nothing. Build the player again in Unity with the PurrNet Cheetah package.");
            return tileRows[row];
        }

        // Plain code put a tile in a map that collides in the match: said once a map
        void TilesChanged(Tilemap map, Tilemap.SyncTile[] cells)
        {
            if (tilesPutting || map == null || !tilesShown.TryGetValue(map, out var shown) || !shown.Collides) return;
            tilesSaid ??= new HashSet<string>();
            if (!tilesSaid.Add(map.name)) return;
            Debug.LogWarning($"Purr: {map.name}'s tiles were changed outside simulated code, so the match collides with the tiles it had. " +
                "Change them in a [Simulate], [On<T>] or [Command] method, like `tilemap.SetTile(cell, tile);`, or use a Tilemap without a collider for what only this player sees.", map);
        }

        // A GameObject let go has its tiles as its file does
        static void TilesHome(PurrEntity view)
        {
            var shown = view.Tiles;
            view.Tiles = null;
            shown?.By?.TilesGone(shown);
        }

        // The match is over: its maps stay as it last had them, as its objects do, and what changes them now is nobody's concern
        void TilesEnd()
        {
            tilesShown.Clear();
            tilesSaid = null;
            if (!tilesHeard) return;
            tilesHeard = false;
            Tilemap.tilemapTileChanged -= TilesChanged;
        }

        void TilesGone(PurrTilesShown shown)
        {
            tilesShown.Remove(shown.Of);
            if (tilesShown.Count == 0) TilesEnd();
            if (shown.Of == null) return;
            putting.Clear();
            foreach (var pair in shown.Chunks)
            {
                for (var i = 0; i < PurrTilesShown.Cells; i++)
                {
                    if (pair.Value.Are[i] != 0) Puts(shown, pair.Key, pair.Value, i, 0, 0);
                }
            }
            TilesPut(shown.Of, Array.Empty<PurrUnityMap.Kind>(), null);
        }
    }
}
#else
namespace PurrNet.Cheetah.Unity
{
    // A project without Unity's Tilemap module has no Tilemap to show one on
    public sealed unsafe partial class PurrRunner
    {
        void TilesBound() { }
        void TilesPlaced(int count, bool quiet) { }
        static void TilesHome(PurrEntity view) { }
        void TilesEnd() { }
    }
}
#endif
