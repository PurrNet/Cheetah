// 2D rays, casts and overlaps: what they find of each shape and how many times
using EngineAgainstMatch;
using UnityEngine;

public class Queries2D : Cases2D
{
    const string Hit = "hit distance fraction point normal", Casts = "rays lines circles boxes capsules first last", Overlaps = "inCircle inBox inCapsule atPoint";

    static readonly string[] Kinds = { "box", "box_turned", "circle", "capsule", "star", "hollow", "two_paths", "edge", "compound", "two_on_one", "scaled", "parent" };

    // The match's first tick finds nothing: queries/first_tick shows that, and the rest begin after
    void Asking(string name, string says, params Allowed[] allow)
    {
        Scenario("queries/" + name, 0.5f, says, allow);
        After(0.1f);
    }

    static GameObject Asker(string script, Vector3 at, params object[] values) => Script(Thing("Asker", at), script, values);

    static GameObject Target(string kind)
    {
        switch (kind)
        {
            case "box": return Box("Target", V(0, 0), P(1, 2));
            case "box_turned": return Box("Target", V(0, 0), P(1, 2), 25);
            case "circle": return Ball("Target", V(0, 0.2f), 1);
            case "capsule": return Capsule("Target", V(0, 0), P(1, 3), 20);
            case "star": return Polygon("Target", V(0, 0), Star);
            case "hollow": return Polygon("Target", V(0, 0), Hollow);
            case "two_paths": return Polygon("Target", V(0, 0), new[] { P(-1, -1), P(0, -1), P(0, 1), P(-1, 1) }, new[] { P(1, -1), P(2, -1), P(2, 1), P(1, 1) });
            case "edge": return Edge("Target", V(0, 0), P(-0.5f, -1), P(0.2f, 0), P(-0.5f, 1), P(1, 1), P(1, -1));
            case "compound":
                var it = Body(Thing("Target"), 1, 0);
                Box("Near", V(-0.5f, 0), P(0.5f, 2), 0, it);
                Box("Far", V(1, 0), P(0.5f, 2), 0, it);
                return it;
            case "two_on_one":
                it = Box("Target", V(-0.5f, 0), P(0.5f, 2));
                it.AddComponent<BoxCollider2D>().offset = P(1.5f, 0);
                return it;
            case "scaled": it = Box("Target", V(0, 0), Vector2.one, 20); it.transform.localScale = V(-1.5f, 2, 1); return it;
            default:
                it = Thing("Parent", V(0.5f, 0), V(0, 0, 90));
                it.transform.localScale = V(2, 2, 2);
                return Box("Target", V(0, 0), P(1, 0.5f), 0, it);
        }
    }

    protected override void Make()
    {
        Scenario("queries/first_tick", 0.5f, "A ray in each tick, from the first on.");
        Target("box");
        Watch(Asker("RayAsker2D", V(-5, 0)), Hit);
        var hows = new[] { "ray", "circle", "box", "capsule" };
        foreach (var kind in Kinds)
        {
            for (var how = 0; how < 4; how++)
            {
                Asking($"{hows[how]}_{kind}", $"A cast of a {hows[how]} at a {kind.Replace('_', ' ')}.", Number(0.04f));
                Target(kind);
                Watch(Asker("RayAsker2D", V(-5, 0.12f), "how", how), Hit);
            }
            Asking($"all_{kind}", $"RaycastAll and the other All casts through a {kind.Replace('_', ' ')}: how many hits.", Number(0.04f));
            Target(kind);
            Watch(Asker("AllAsker2D", V(-5, 0.7f)), Casts);
            Asking($"overlaps_{kind}", $"OverlapCircleAll and the other overlaps on a {kind.Replace('_', ' ')}: how many.");
            Target(kind);
            Watch(Asker("AllAsker2D", V(-0.7f, 0.1f)), Overlaps);
            Asking($"overlaps_{kind}_wide", $"The same around the whole {kind.Replace('_', ' ')}.");
            Target(kind);
            Watch(Asker("AllAsker2D", V(0, 0), "size", 3f), Overlaps);
        }
        Asking("ray_from_inside", "A ray that begins in a box: Unity's 2D meets it at once.");
        Target("box");
        Watch(Asker("RayAsker2D", V(0, 0)), Hit);
        Asking("circle_from_inside", "A CircleCast that begins in a box.");
        Target("box");
        Watch(Asker("RayAsker2D", V(0, 0), "how", 1), "hit distance fraction");
        Asking("own_collider", "A body's script casts a ray from its own middle: Unity's 2D meets the body itself.");
        Target("box");
        Watch(Script(Body(Ball("Asker", V(-5, 0)), 1, 0), "RayAsker2D"), Hit);
        Asking("row", "RaycastAll through five boxes in a row, nearest first.");
        for (var i = 0; i < 5; i++) Box("Box" + i, V(i * 3 % 5 * 2, 0), Vector2.one);
        Watch(Asker("AllAsker2D", V(-5, 0)), Casts);
        Asking("non_alloc", "The NonAlloc forms with arrays of three, through five boxes.");
        for (var i = 0; i < 5; i++) Box("Box" + i, V(i * 2, 0), Vector2.one);
        Watch(Asker("NonAllocAsker2D", V(-5, 0)), "rays circles overlaps areas");
        Asking("non_alloc_star", "The NonAlloc forms with arrays of three on a star.");
        Target("star");
        Watch(Asker("NonAllocAsker2D", V(-5, 0.12f)), "rays circles overlaps areas");
        Asking("single", "The single overlaps on a box, and where it is.");
        Target("box");
        Watch(Asker("SingleAsker2D", V(-0.7f, 0)), "circle box point area line whose");
        Asking("single_none", "The single overlaps on nothing.");
        Target("box");
        Watch(Asker("SingleAsker2D", V(-4, 0)), "circle box point area line whose");
        Asking("mask", "A ray with a mask of Enemy passes a box of Default.");
        Target("box");
        Layer(Box("Behind", V(4, 0), Vector2.one), Enemy);
        Watch(Asker("RayAsker2D", V(-5, 0), "mask", 1 << Enemy), Hit);
        Asking("trigger", "A ray at a trigger and a box behind it: Unity's Queries Hit Triggers is on.");
        Trigger(Box("Zone", V(-2, 0), Vector2.one));
        Target("box");
        Watch(Asker("RayAsker2D", V(-5, 0)), Hit);
        Asking("ignore_raycast", "A box of Ignore Raycast with a mask of everything.");
        Layer(Target("box"), 2);
        Watch(Asker("RayAsker2D", V(-5, 0)), Hit);
        Asking("who", "Whom a ray hit: a coin with no body.");
        var coin = Script(Layer(Box("Target", V(1, 0.3f), Vector2.one), Enemy), "Listener2D");
        coin.tag = "Coin";
        Watch(Asker("WhoAsker2D", V(-5, 0)), "tagged layer scripted hasBody at colliderLayer colliderAt");
        Asking("who_compound", "Whom a ray hit where the collider is a body's child: hit.transform is the body, hit.collider the child.");
        var body = Script(Body(Thing("Target", V(1, 0.5f)), 1, 0), "Listener2D");
        coin = Layer(Box("Part", V(0, -0.3f), Vector2.one, 0, body), Enemy);
        coin.tag = "Coin";
        Watch(Asker("WhoAsker2D", V(-5, 0)), "tagged layer scripted hasBody at colliderLayer colliderAt");
        Asking("distances", "ClosestPoint, OverlapPoint, IsTouching, Distance and Cast of a box beside another.");
        var other = Box("Other", V(3, 0.2f), Vector2.one);
        Watch(Script(Body(Box("Box", V(0, 0), Vector2.one, 15), 1, 0), "Distances2D", "other", other), "closest inside touches touchesLayers distance cast");
        foreach (var gap in new[] { 2, 10, 20, 50 })
        {
            Asking($"cast_along_{gap}", $"A body casts itself along a floor {gap} mm under it, as a character of one's own does: Unity's meets nothing.");
            other = Ground();
            Watch(Script(Kinematic(Box("Box", V(0, 0.5f + gap * 0.001f), Vector2.one)), "Distances2D", "other", other), "cast touches");
            Asking($"cast_box_along_{gap}", "The same by BoxCast from an object with no collider.");
            Ground();
            Watch(Asker("RayAsker2D", V(0, 0.5f + gap * 0.001f), "how", 2), Hit);
        }
        Asking("distances_touching", "The same of a box that lies on the other.");
        other = Ground();
        Watch(Script(Body(Box("Box", V(0, 0.51f), Vector2.one)), "Distances2D", "other", other), "inside touches touchesLayers cast");
    }
}
