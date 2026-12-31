#if PURR_UNITY_TILEMAP
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.Tilemaps;

namespace PurrNet.Cheetah.Editor
{
    // The Tilemaps, Grids and tiles of a game whose simulated code uses a Tilemap, exported for the simulation, which has their
    // cells as its own then and makes their colliders of them as they change (packages/tiles). A build lists each one it met in
    // PurrMeshes' wanted.txt, and reads each as this writes it, a text whose lines are in compiler/cli/unity_tilemaps.inc:
    // - `<file's guid> <fileID> tiles`, a Tilemap or a Grid of a scene or a prefab, found there by PurrShapes2D: where its cells
    //   are, asked of Unity's own Grid, and what's in them.
    // - `<guid> <fileID> tile`, a tile asset: its classes, and how it lies, is coloured and collides, asked of a Tilemap it's put
    //   in by itself; and for one that goes by the tiles around it (a Rule Tile), how it does with each way the eight can be.
    // A cell's shape is its sprite's: the outlines of its Custom Physics Shape, or of its mesh where it has none, as a
    // TilemapCollider2D takes it, and what Unity's PolygonCollider2D cuts them in. What a map's cells have that isn't as their
    // tile says (a color, a turn, a sprite a tile of the game's own picks by its place) is said of them.
    //
    // Exporting a map exports its tiles too, where theirs is missing or stale, so that the build after it has all of them.
    static class PurrTiles
    {
        internal const string MapHead = "PURRTILES 2", TileHead = "PURRTILE 1";
        const int Side = 16; // A chunk's cells along x and y (packages/tiles' SIDE)

        [Flags]
        enum Own { Shape = 1, Collider = 2, Turn = 4, Color = 8, Flags = 16 } // packages/tiles' Looks

        // How a tile lies and collides in a cell
        sealed class Look
        {
            internal Tile.ColliderType collider;
            internal string shape; // Its lines
            internal Matrix4x4 turn;

            internal static Look Of(Tilemap map, Vector3Int cell) => new Look
            {
                collider = map.GetColliderType(cell), shape = ShapeOf(map.GetSprite(cell)), turn = map.GetTransformMatrix(cell),
            };

            internal bool Is(Look other) => collider == other.collider && shape == other.shape && turn == other.turn;
        }

        // A tile, as it's in a cell no code has touched
        sealed class Kind
        {
            internal string guid;
            internal long id;
            internal bool drawn;
            internal Color color;
            internal TileFlags flags;
            internal Look alone;
            internal List<Look> looks; // What it is instead by the tiles around it, null for one that doesn't go by them,
            internal int[] around; // ...and which for each way those can be, by a bit for each that's the same tile (beside)

            internal Look At(Tilemap map, Vector3Int cell, TileBase tile)
            {
                if (looks == null) return alone;
                var way = 0;
                for (var i = 0; i < beside.Length; i++)
                {
                    if (map.GetTile(cell + beside[i]) == tile) way |= 1 << i;
                }
                return looks[around[around.Length > 256 && (cell.y & 1) != 0 ? 256 + way : way]];
            }
        }

        static readonly Vector3Int[] beside =
        {
            new Vector3Int(-1, -1, 0), new Vector3Int(0, -1, 0), new Vector3Int(1, -1, 0), new Vector3Int(-1, 0, 0),
            new Vector3Int(1, 0, 0), new Vector3Int(-1, 1, 0), new Vector3Int(0, 1, 0), new Vector3Int(1, 1, 0),
        };

        // ---------------------------------------------------------------------------
        // What an export asks Unity with: a Tilemap and a collider of its own, in a scene nothing shows
        // ---------------------------------------------------------------------------

        static Scene bench;
        static Tilemap map;
        static PolygonCollider2D cut;
        static readonly Dictionary<TileBase, Kind> kinds = new Dictionary<TileBase, Kind>();
        static readonly Dictionary<Sprite, string> shapes = new Dictionary<Sprite, string>();

        static void Begin()
        {
            if (bench.IsValid()) return;
            bench = EditorSceneManager.NewPreviewScene();
            map = Made<Tilemap>("Tilemap");
            cut = Made<PolygonCollider2D>("Shape");
        }

        static T Made<T>(string name) where T : Component
        {
            var o = EditorUtility.CreateGameObjectWithHideFlags(name, HideFlags.HideAndDontSave, typeof(T));
            SceneManager.MoveGameObjectToScene(o, bench);
            return o.GetComponent<T>();
        }

        // The end of a pass: what it knows of the tiles is asked again in the next
        internal static void Done()
        {
            kinds.Clear();
            shapes.Clear();
            if (!bench.IsValid()) return;
            EditorSceneManager.ClosePreviewScene(bench);
            bench = default;
        }

        // ---------------------------------------------------------------------------
        // Tiles
        // ---------------------------------------------------------------------------

        // Whether a tile's export is there, and of what the tile is made with now
        internal static bool Current(string folder, string guid, long id, string path) => PurrShapes2D.Current(folder, guid, id, PurrShapes2D.TileWord, path);

        /// <summary>Exports the tile a build listed, where its export is missing or stale. Whether it did.</summary>
        internal static bool Export(string folder, string guid, long id)
        {
            var path = AssetDatabase.GUIDToAssetPath(guid);
            if (string.IsNullOrEmpty(path) || EditorApplication.isPlaying || Current(folder, guid, id, path)) return false;
            foreach (var o in AssetDatabase.LoadAllAssetsAtPath(path))
            {
                if (o is TileBase tile && AssetDatabase.TryGetGUIDAndLocalFileIdentifier(tile, out string _, out long local) && local == id)
                    return Export(folder, tile, guid, id, path);
            }
            return false; // Deleted since the build, and the next one names it no more
        }

        static bool Export(string folder, TileBase tile, string guid, long id, string path)
        {
            try
            {
                var used = new SortedSet<string>(StringComparer.Ordinal);
                foreach (var its in AssetDatabase.GetDependencies(path, false)) PurrShapes2D.Uses(its, used);
                PurrShapes2D.Put(folder, guid, id, PurrShapes2D.TileWord, Text(tile, KindOf(tile)), path, used, false);
                return true;
            }
            catch (Exception e)
            {
                PurrShapes2D.Say($"purr: can't export the tile {tile.name}, {path} ({e.Message}). It won't collide in the match where code puts it. Fix the reported problem and save.");
                return false;
            }
        }

        // What a tile asset is; null for one that's no asset, which no build can name
        static Kind KindOf(TileBase tile)
        {
            if (kinds.TryGetValue(tile, out var known)) return known;
            Kind it = null;
            if (AssetDatabase.Contains(tile) && AssetDatabase.TryGetGUIDAndLocalFileIdentifier(tile, out string guid, out long id))
            {
                Begin();
                it = new Kind { guid = guid, id = id };
                var cell = Vector3Int.zero;
                map.ClearAllTiles();
                map.SetTile(cell, tile);
                it.drawn = map.GetSprite(cell) != null;
                it.color = map.GetColor(cell);
                it.flags = map.GetTileFlags(cell);
                it.alone = Look.Of(map, cell);
                if (Asks(tile.GetType())) Around(tile, it);
                map.ClearAllTiles();
            }
            kinds[tile] = it;
            return it;
        }

        // Whether a tile's class says itself what's in a cell: Unity's Tile, and one of the game's that doesn't, is the same everywhere
        static bool Asks(Type type)
        {
            var says = type.GetMethod(nameof(TileBase.GetTileData), new[] { typeof(Vector3Int), typeof(ITilemap), typeof(TileData).MakeByRefType() });
            return says != null && says.DeclaringType != typeof(Tile) && says.DeclaringType != typeof(TileBase);
        }

        // Each way the eight tiles around one can be the same tile or not, at a cell of an even y and at one of an odd y, as a
        // staggered Grid's rows have others beside them
        static void Around(TileBase tile, Kind it)
        {
            var looks = new List<Look>();
            var around = new int[512];
            var block = new TileBase[9];
            for (var i = 0; i < around.Length; i++)
            {
                var cell = new Vector3Int(0, i >> 8, 0);
                for (var k = 0; k < block.Length; k++) block[k] = k == 4 || (i >> (k < 4 ? k : k - 1) & 1) != 0 ? tile : null;
                map.ClearAllTiles();
                map.SetTilesBlock(new BoundsInt(-1, cell.y - 1, 0, 3, 3, 1), block);
                var look = Look.Of(map, cell);
                around[i] = looks.FindIndex(l => l.Is(look));
                if (around[i] >= 0) continue;
                around[i] = looks.Count;
                looks.Add(look);
            }
            if (looks.Count == 1 && looks[0].Is(it.alone)) return;
            it.looks = looks;
            it.around = around.Skip(256).SequenceEqual(around.Take(256)) ? around.Take(256).ToArray() : around;
        }

        static string Text(TileBase tile, Kind it)
        {
            var text = new StringBuilder(TileHead).Append('\n');
            text.Append("name ").Append(tile.name.Replace('\n', ' ').Replace('\r', ' ')).Append('\n');
            for (var type = tile.GetType(); type != null && type != typeof(TileBase); type = type.BaseType)
                text.Append("class ").Append((type.IsGenericType ? type.GetGenericTypeDefinition() : type).FullName).Append('\n');
            Add(text, it.alone);
            text.Append("color");
            Add(text, it.color);
            text.Append("\nflags ").Append(I((int)it.flags)).Append("\ndrawn ").Append(it.drawn ? "1\n" : "0\n");
            if (it.looks == null) return text.ToString();
            foreach (var look in it.looks)
            {
                text.Append("look\n");
                Add(text, look);
            }
            text.Append("around");
            foreach (var which in it.around) text.Append(' ').Append(I(which));
            return text.Append('\n').ToString();
        }

        static string I(int v) => v.ToString(CultureInfo.InvariantCulture);

        static void Add(StringBuilder text, params float[] all)
        {
            // (a sprite's own points may be so near 0 that it's one of them)
            foreach (var v in all) text.Append(' ').Append((Mathf.Abs(v) < 1e-30f ? 0 : v).ToString("R", CultureInfo.InvariantCulture));
        }

        static void Add(StringBuilder text, Color c) => Add(text, c.r, c.g, c.b, c.a);

        static void Add(StringBuilder text, Matrix4x4 turn)
        {
            text.Append("turn");
            Add(text, turn.m00, turn.m10, turn.m01, turn.m11, turn.m03, turn.m13, turn.m23);
            text.Append('\n');
        }

        static void Add(StringBuilder text, Look look)
        {
            text.Append("collider ").Append(I((int)look.collider)).Append('\n');
            Add(text, look.turn);
            text.Append(look.shape);
        }

        // ---------------------------------------------------------------------------
        // A sprite's shape
        // ---------------------------------------------------------------------------

        // The lines of a tile's shape: its outlines, counterclockwise round what's solid and clockwise round a hole, and the
        // convex pieces Unity makes of them
        static string ShapeOf(Sprite sprite)
        {
            if (sprite == null) return "";
            if (shapes.TryGetValue(sprite, out var known)) return known;
            Begin();
            var rings = new List<List<Vector2>>();
#if UNITY_7000_0_OR_NEWER
            var count = sprite.GetPhysicsOutlineCount();
#else
            var count = sprite.GetPhysicsShapeCount();
#endif
            for (var i = 0; i < count; i++)
            {
                var points = new List<Vector2>();
#if UNITY_7000_0_OR_NEWER
                sprite.GetPhysicsOutline(i, points);
#else
                sprite.GetPhysicsShape(i, points);
#endif
                rings.Add(points);
            }
            if (count == 0) rings = Outlines(sprite);
            for (var i = rings.Count - 1; i >= 0; i--)
            {
                var ring = rings[i];
                for (var k = ring.Count - 1; k >= 0 && ring.Count > 1; k--)
                {
                    if (ring[k] == ring[(k + 1) % ring.Count]) ring.RemoveAt(k);
                }
                if (ring.Count < 3 || Area(ring) == 0) rings.RemoveAt(i);
            }
            var text = new StringBuilder();
            for (var i = 0; i < rings.Count; i++)
            {
                var ring = rings[i];
                var hole = rings.Where((other, k) => k != i && Inside(other, ring[0])).Count() % 2 != 0;
                if (Area(ring) < 0 != hole) ring.Reverse();
                Add(text, "ring", ring);
            }
            if (rings.Count > 0)
            {
                cut.pathCount = rings.Count;
                for (var i = 0; i < rings.Count; i++) cut.SetPath(i, rings[i]);
                var group = new PhysicsShapeGroup2D();
                if (cut.shapeCount > 0) cut.GetShapes(group);
                for (var i = 0; i < group.shapeCount; i++)
                {
                    var shape = group.GetShape(i);
                    if (shape.shapeType != PhysicsShapeType2D.Polygon) continue;
                    var piece = new List<Vector2>();
                    for (var k = 0; k < shape.vertexCount; k++) piece.Add(group.localToWorldMatrix.MultiplyPoint3x4(group.GetShapeVertex(i, k)));
                    if (Area(piece) < 0) piece.Reverse();
                    Add(text, "piece", piece);
                }
            }
            return shapes[sprite] = text.ToString();
        }

        static void Add(StringBuilder text, string word, List<Vector2> points)
        {
            text.Append(word).Append(' ').Append(I(points.Count));
            foreach (var p in points) Add(text, p.x, p.y);
            text.Append('\n');
        }

        static float Area(List<Vector2> ring) // Twice it: more than 0 where it's counterclockwise
        {
            var area = 0f;
            for (var i = 0; i < ring.Count; i++)
            {
                var (a, b) = (ring[i], ring[(i + 1) % ring.Count]);
                area += a.x * b.y - a.y * b.x;
            }
            return area;
        }

        static bool Inside(List<Vector2> ring, Vector2 p)
        {
            var inside = false;
            for (var i = 0; i < ring.Count; i++)
            {
                var (a, b) = (ring[i], ring[(i + 1) % ring.Count]);
                if (a.y > p.y != b.y > p.y && p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x) inside = !inside;
            }
            return inside;
        }

        // Round a sprite's mesh: the sides only one of its triangles has, one after the other
        static List<List<Vector2>> Outlines(Sprite sprite)
        {
            var points = sprite.vertices;
            var corners = sprite.triangles;
            var one = new Dictionary<Vector2, int>();
            var same = new int[points.Length]; // Of the points at one place, the first
            for (var i = 0; i < points.Length; i++)
            {
                if (!one.TryGetValue(points[i], out same[i])) one[points[i]] = same[i] = i;
            }
            var sides = new HashSet<(int from, int to)>();
            for (var i = 0; i + 2 < corners.Length; i += 3)
            {
                var (a, b, c) = (same[corners[i]], same[corners[i + 1]], same[corners[i + 2]]);
                var turns = (points[b].x - points[a].x) * (points[c].y - points[a].y) - (points[b].y - points[a].y) * (points[c].x - points[a].x);
                if (turns == 0) continue;
                if (turns < 0) (b, c) = (c, b);
                foreach (var side in new[] { (a, b), (b, c), (c, a) })
                {
                    if (!sides.Remove((side.Item2, side.Item1))) sides.Add(side);
                }
            }
            var next = sides.OrderBy(s => s.from).ThenBy(s => s.to).ToLookup(s => s.from, s => s.to);
            var rings = new List<List<Vector2>>();
            foreach (var first in sides.OrderBy(s => s.from).ThenBy(s => s.to).ToList())
            {
                if (!sides.Contains(first)) continue;
                var ring = new List<Vector2>();
                var at = first;
                while (sides.Remove(at))
                {
                    ring.Add(points[at.from]);
                    var from = at.to;
                    var to = next[from].Where(t => sides.Contains((from, t))).DefaultIfEmpty(-1).First();
                    if (to < 0) break;
                    at = (from, to);
                }
                rings.Add(ring);
            }
            return rings;
        }

        // ---------------------------------------------------------------------------
        // Maps
        // ---------------------------------------------------------------------------

        // The text of a Tilemap, or of a Grid, where the tiles of the first are exported too, and counted in `exported`
        internal static string Text(GridLayout of, string folder, string path, ref int exported)
        {
            Begin();
            var text = new StringBuilder(MapHead).Append('\n');
            Places(text, of);
            if (of is Tilemap its) Cells(text, its, folder, path, ref exported);
            return text.ToString();
        }

        static readonly int[] usual = { 0, 1, 2 };
        static bool? asided;

        // Whether a tile that collides as its whole cell has it about what the tile is placed by, its cell's middle there, as
        // Unity 2022.3 does, rather than where the cell is. Asked of a tile that's placed by its cell's first corner
        static bool Asided()
        {
            if (asided is bool known) return known;
            var grid = Made<Grid>("Grid");
            var its = Made<Tilemap>("Asked");
            its.transform.SetParent(grid.transform, false);
            its.tileAnchor = Vector3.zero;
            var tile = ScriptableObject.CreateInstance<Tile>();
            tile.colliderType = Tile.ColliderType.Grid;
            its.SetTile(Vector3Int.zero, tile);
            var collider = its.gameObject.AddComponent<TilemapCollider2D>();
            collider.ProcessTilemapChanges();
            var group = new PhysicsShapeGroup2D();
            if (collider.shapeCount > 0) collider.GetShapes(group);
            var points = Enumerable.Range(0, group.shapeCount).SelectMany(i => Enumerable.Range(0, group.GetShape(i).vertexCount).Select(k => group.localToWorldMatrix.MultiplyPoint3x4(group.GetShapeVertex(i, k)))).ToList();
            UnityEngine.Object.DestroyImmediate(grid.gameObject);
            UnityEngine.Object.DestroyImmediate(tile);
            if (points.Count == 0) throw new InvalidOperationException("Unity says no shape for a tile that collides as its whole cell");
            asided = points.Min(p => p.x) < -0.25f;
            return asided.Value;
        }

        // Where the cells are, as packages/tiles' Layout has it: a cell's place and those after it, and where a tile is put in one,
        // asked of the map's own Grid
        static void Places(StringBuilder text, GridLayout of)
        {
            var on = of is Tilemap its ? its.layoutGrid : (Grid)of;
            if (on == null) // A map that's under no Grid has every cell at its own place, and no whole cell
            {
                text.Append("layout 0 0 0 0 0 0 0 0 0 0\nsize");
                Add(text, of.cellSize.x, of.cellSize.y, of.cellSize.z);
                text.Append('\n');
                return;
            }
            var swizzled = Grid.Swizzle(on.cellSwizzle, new Vector3(0, 1, 2));
            var axes = new[] { Mathf.RoundToInt(swizzled.x), Mathf.RoundToInt(swizzled.y), Mathf.RoundToInt(swizzled.z) };
            var flat = axes[2] == 2;
            if (flat) axes = usual; // (each step is said as it goes on the map's own axes)
            Vector3 At(int x, int y, int z)
            {
                var place = of.CellToLocal(new Vector3Int(x, y, z));
                return flat ? place : Grid.InverseSwizzle(on.cellSwizzle, place);
            }
            var stepX = At(2, 0, 0) / 2;
            var stepY = At(0, 2, 0) / 2;
            var stepZ = At(0, 0, 1);
            var oddRow = At(0, 1, 0) - stepY;
            var oddColumn = At(1, 0, 0) - stepX;
            text.Append("layout");
            Add(text, stepX.x, stepX.y, stepY.x, stepY.y, stepZ.x, stepZ.y, oddRow.x, oddRow.y, oddColumn.x, oddColumn.y);
            var size = on.cellSize;
            var (w, h) = (size.x, size.y);
            var hexes = on.cellLayout == GridLayout.CellLayout.Hexagon;
            var outline = !flat ? new Vector2[0] : hexes
                ? new[] { new Vector2(0, -h / 2), new Vector2(w / 2, -h / 4), new Vector2(w / 2, h / 4), new Vector2(0, h / 2), new Vector2(-w / 2, h / 4), new Vector2(-w / 2, -h / 4) }
                : on.cellLayout == GridLayout.CellLayout.Rectangle
                    ? new[] { new Vector2(0, 0), new Vector2(w, 0), new Vector2(w, h), new Vector2(0, h) }
                    : new[] { new Vector2(0, 0), new Vector2(w / 2, h / 2), new Vector2(0, h), new Vector2(-w / 2, h / 2) };
            if (on.cellSwizzle == GridLayout.CellSwizzle.YXZ) outline = outline.Select(p => new Vector2(p.y, p.x)).Reverse().ToArray();
            text.Append("\noutline ").Append(I(outline.Length));
            foreach (var p in outline) Add(text, p.x, p.y);
            var anchor = Vector3.zero;
            if (of is Tilemap placing)
            {
                // So much of the cell, which its Cell Gap is no part of
                anchor = placing.tileAnchor;
                for (var i = 0; i < 3; i++)
                {
                    if (size[i] + on.cellGap[i] != 0) anchor[i] *= size[i] / (size[i] + on.cellGap[i]);
                }
                anchor = on.CellToLocalInterpolated(anchor);
            }
            var middle = of is Tilemap tiled ? tiled.GetCellCenterLocal(Vector3Int.zero) : on.GetCellCenterLocal(Vector3Int.zero);
            if (flat && of is Tilemap && Asided())
            {
                var cells = on.GetCellCenterLocal(Vector3Int.zero); // (a Tilemap's own is where it places a tile)
                text.Append("\naside");
                Add(text, anchor.x - cells.x, anchor.y - cells.y);
            }
            text.Append("\nlattice ").Append(hexes ? '0' : '1');
            text.Append("\nanchor");
            Add(text, anchor.x, anchor.y);
            text.Append("\nmiddle");
            Add(text, middle.x, middle.y, middle.z);
            text.Append("\ndepth");
            Add(text, stepZ.z);
            text.Append("\naxes ").Append(string.Join(" ", axes.Select(I))).Append("\nsize");
            Add(text, size.x, size.y, size.z);
            text.Append("\ngap");
            Add(text, on.cellGap.x, on.cellGap.y, on.cellGap.z);
            text.Append('\n');
        }

        static void Cells(StringBuilder text, Tilemap of, string folder, string path, ref int exported)
        {
            var bounds = of.cellBounds;
            text.Append("bounds");
            foreach (var v in new[] { bounds.min, bounds.max })
                text.Append(' ').Append(I(v.x)).Append(' ').Append(I(v.y)).Append(' ').Append(I(v.z));
            text.Append('\n');
            var last = bounds.max - Vector3Int.one;
            var count = of.GetTilesRangeCount(bounds.min, last);
            var cells = new Vector3Int[count];
            var tiles = new TileBase[count];
            if (count > 0) count = of.GetTilesRangeNonAlloc(bounds.min, last, cells, tiles);

            var chunks = new SortedDictionary<(int z, int y, int x), int[]>();
            for (var i = 0; i < count; i++)
            {
                if (tiles[i] == null) continue; // A tile whose asset is gone
                var at = (cells[i].z, cells[i].y >> 4, cells[i].x >> 4);
                if (!chunks.TryGetValue(at, out var its)) chunks[at] = its = new int[Side * Side];
                its[(cells[i].y & Side - 1) * Side + (cells[i].x & Side - 1)] = i + 1;
            }
            var numbers = new Dictionary<TileBase, int>(); // Which of the map's tiles each is
            var plain = new Dictionary<TileBase, int>(); // The kind of a cell that's just as its tile says
            var own = new Dictionary<string, int>(); // ...and of one that isn't
            var (named, said, filled) = (new StringBuilder(), new StringBuilder(), new StringBuilder());
            var kindCount = 0;
            var strays = new SortedSet<string>(StringComparer.Ordinal);
            foreach (var chunk in chunks)
            {
                var any = false;
                for (var k = 0; k < chunk.Value.Length; k++)
                {
                    var i = chunk.Value[k] - 1;
                    if (i < 0) continue;
                    var kind = KindOf(tiles[i]);
                    if (kind == null)
                    {
                        strays.Add(tiles[i].name);
                        chunk.Value[k] = 0;
                        continue;
                    }
                    any = true;
                    if (!numbers.TryGetValue(tiles[i], out var number))
                    {
                        numbers[tiles[i]] = number = numbers.Count;
                        named.Append("tile ").Append(kind.guid).Append(' ').Append(kind.id.ToString(CultureInfo.InvariantCulture)).Append('\n');
                        var asset = AssetDatabase.GUIDToAssetPath(kind.guid);
                        if (!Current(folder, kind.guid, kind.id, asset) && Export(folder, tiles[i], kind.guid, kind.id, asset)) exported++;
                    }
                    var lines = OwnOf(of, cells[i], tiles[i], kind, number);
                    if (lines == null ? !plain.TryGetValue(tiles[i], out var which) : !own.TryGetValue(lines, out which))
                    {
                        which = ++kindCount;
                        if (lines == null) plain[tiles[i]] = which;
                        else own[lines] = which;
                        said.Append(lines ?? "kind " + I(number) + " 0\n");
                    }
                    chunk.Value[k] = which;
                }
                if (!any) continue;
                filled.Append("chunk ").Append(I(chunk.Key.x)).Append(' ').Append(I(chunk.Key.y)).Append(' ').Append(I(chunk.Key.z));
                foreach (var which in chunk.Value) filled.Append(' ').Append(I(which));
                filled.Append('\n');
            }
            text.Append(named).Append(said).Append(filled);
            if (strays.Count > 0)
            {
                PurrShapes2D.Say($"purr: {of.name}, a Tilemap in {path}, has tiles that aren't assets of the project ({string.Join(", ", strays)}), so the match has none there. "
                    + "Save each as an asset (Assets > Create > 2D > Tiles) and paint with that.");
            }
        }

        // What a cell has that its tile doesn't say, as the kind it is: null where that's nothing
        static string OwnOf(Tilemap of, Vector3Int cell, TileBase tile, Kind kind, int number)
        {
            var (now, look) = (Look.Of(of, cell), kind.At(of, cell, tile));
            var (color, flags) = (of.GetColor(cell), of.GetTileFlags(cell));
            var own = (now.shape != look.shape ? Own.Shape : 0) | (now.collider != look.collider ? Own.Collider : 0) | (now.turn != look.turn ? Own.Turn : 0)
                | (color != kind.color ? Own.Color : 0) | (flags != kind.flags ? Own.Flags : 0);
            if (own == 0) return null;
            var text = new StringBuilder("kind ").Append(I(number)).Append(' ').Append(I((int)own)).Append('\n');
            if ((own & Own.Collider) != 0) text.Append("collider ").Append(I((int)now.collider)).Append('\n');
            if ((own & Own.Turn) != 0) Add(text, now.turn);
            if ((own & Own.Color) != 0)
            {
                text.Append("color");
                Add(text, color);
                text.Append('\n');
            }
            if ((own & Own.Flags) != 0) text.Append("flags ").Append(I((int)flags)).Append('\n');
            if ((own & Own.Shape) != 0) text.Append(now.shape);
            return text.ToString();
        }
    }
}
#endif
