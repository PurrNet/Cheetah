// The diagonal that splits each cell of Unity's own TerrainCollider (PhysX's height field), measured where the bake's
// height field splits every cell from its (x + 1, z) corner to its (x, z + 1) as Box3D's does.
// One vertex of a flat terrain of cells a meter wide is raised; a ray down in each of
// the four cells around it, at a point where the two diagonals give other heights, says which one each cell has. No
// match runs: a terrain of the test's own, 5,000 meters from the scene's objects.

using System.Collections;
using System.Text;
using NUnit.Framework;
using UnityEngine;
using UnityEngine.TestTools;

namespace Yard.Tests
{
    public class UnitysTerrainTests
    {
        const float Raised = 5; // Meters: the raised vertex's height

        // The height at (x, z) of a cell whose corners are h00 (x, z), h10 (x + 1, z), h01 (x, z + 1) and h11, split
        // from (x + 1, z) to (x, z + 1) (Box3D's) or from (x, z) to (x + 1, z + 1) (the other)
        static float Box3Ds(float x, float z, float h00, float h10, float h01, float h11) =>
            x + z <= 1 ? h00 + (h10 - h00) * x + (h01 - h00) * z : h11 + (h01 - h11) * (1 - x) + (h10 - h11) * (1 - z);

        static float Others(float x, float z, float h00, float h10, float h01, float h11) =>
            x >= z ? h00 + (h10 - h00) * x + (h11 - h10) * z : h00 + (h11 - h01) * x + (h01 - h00) * z;

        [UnityTest]
        public IEnumerator WhichDiagonalSplitsATerrainsCells()
        {
            var data = new TerrainData { heightmapResolution = 33 };
            data.size = new Vector3(32, 10, 32);
            var heights = new float[33, 33];
            heights[4, 4] = Raised / data.size.y; // [z, x]
            data.SetHeights(0, 0, heights);
            var terrain = Terrain.CreateTerrainGameObject(data);
            var at = new Vector3(5000, 0, 5000);
            terrain.transform.position = at;
            try
            {
                yield return null;
                Physics.SyncTransforms();
                var said = new StringBuilder();
                int box3Ds = 0, others = 0;
                // Each cell around the raised vertex (4, 4), and a point in it
                foreach (var (cx, cz, x, z) in new[] { (4, 4, 0.6f, 0.2f), (3, 4, 0.4f, 0.2f), (4, 3, 0.2f, 0.4f), (3, 3, 0.4f, 0.8f) })
                {
                    float H(int vx, int vz) => vx == 4 && vz == 4 ? Raised : 0;
                    var expected = Box3Ds(x, z, H(cx, cz), H(cx + 1, cz), H(cx, cz + 1), H(cx + 1, cz + 1));
                    var other = Others(x, z, H(cx, cz), H(cx + 1, cz), H(cx, cz + 1), H(cx + 1, cz + 1));
                    Assert.IsTrue(Physics.Raycast(at + new Vector3(cx + x, 50, cz + z), Vector3.down, out var hit, 100), $"the ray down in cell ({cx}, {cz}) meets the terrain");
                    var height = hit.point.y - at.y;
                    var which = Mathf.Abs(height - expected) < 0.01f ? "Box3D's" : Mathf.Abs(height - other) < 0.01f ? "the other" : "neither";
                    if (which == "Box3D's") box3Ds++;
                    if (which == "the other") others++;
                    said.Append($"; cell ({cx}, {cz}) at ({x}, {z}): {height:F4}, {which} (Box3D's diagonal gives {expected:F4}, the other {other:F4})");
                }
                Debug.Log($"[measured] a TerrainCollider's diagonals, Unity {Application.unityVersion}{said}");
                Assert.AreEqual(4, box3Ds + others, "each cell is split by one of the two diagonals");
            }
            finally
            {
                Object.Destroy(terrain);
            }
        }
    }
}
