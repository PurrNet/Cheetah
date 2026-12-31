// Transforms: what they read, each way to write them, and changes of parent, under a plain parent of each kind
using EngineAgainstMatch;
using UnityEngine;

public class Transforms : CasesGame
{
    static readonly string[] Ways = { "position", "local_position", "rotation", "local_rotation", "euler_angles", "local_euler_angles", "forward", "local_scale", "translate", "translate_world", "rotate", "rotate_world", "rotate_axis", "rotate_around", "look_at", "set_position_and_rotation", "position_along_forward", "local_position_more", "look_rotation", "rotation_times" };
    static readonly string[] Rare = { "up", "right", "set_local_position_and_rotation", "look_at_other", "look_at_with_up", "translate_by_other", "rotate_axis_world", "rotate_numbers", "translate_numbers" };

    protected override void Make()
    {
        foreach (var (kind, _, _, _) in Parents)
        {
            var under = kind == "none" ? "with no parent" : $"under a plain parent that is {kind.Replace('_', ' ')}";
            Scenario($"transforms/reads_{kind}", 0.2f, $"What an object says of its Transform {under}.");
            var it = Thing("It", V(1, 2, 3), V(10, 20, 30), Parent(kind));
            Watch(Script(it, "TransformReader", "of", it), "at localAt euler localEuler scale forward right up point unpoint direction undirection vector unvector");
            Scenario($"transforms/reads_child_{kind}", 0.2f, $"What it says of a plain child of its own, itself {under}.");
            it = Thing("It", V(1, 2, 3), V(10, 20, 30), Parent(kind));
            var child = Thing("Child", V(0, 1, 0), V(0, 45, 0), it);
            child.transform.localScale = V(2, 2, 2);
            Watch(Script(it, "TransformReader", "of", child), "at localAt euler localEuler scale forward right up point unpoint direction undirection vector unvector");
            Scenario($"transforms/reads_other_{kind}", 0.2f, $"What it says of a plain object of the scene that is {under}.");
            child = Thing("Other", V(1, 2, 3), V(10, 20, 30), Parent(kind));
            Watch(Script(Thing("It"), "TransformReader", "of", child), "at localAt euler localEuler scale forward right up point unpoint direction undirection vector unvector");
            Scenario($"transforms/reads_hit_{kind}", 0.4f, $"What it says of a ball with a script that a ray meets, {under}.");
            After(0.1f); // (3d/queries/first_tick)
            var met = Script(Ball("Ball", V(1, 2, 3), 0.5f, Parent(kind)), "Named"); // A turned box is no box under an uneven one
            met.transform.localEulerAngles = V(10, 20, 30);
            Watch(Script(Thing("It", met.transform.position + V(0, 30, 0)), "HitReader"), "at localAt localEuler scale");
            for (var way = 0; way < Ways.Length; way++)
            {
                Scenario($"transforms/{Ways[way]}_{kind}", 0.2f, $"A script writes its Transform by {Ways[way].Replace('_', ' ')} each tick {under}.");
                it = Watch(Script(Thing("It", V(1, 0, 1), V(0, 30, 0), Parent(kind)), "Setter", "way", way), "place turn size told");
                Watch(Thing("Child", V(1, 0, 0), V(0, 0, 0), it), "place turn size");
            }
            for (var way = 0; way < Rare.Length; way++)
            {
                Scenario($"transforms/{Rare[way]}_{kind}", 0.2f, $"A script writes its Transform by {Rare[way].Replace('_', ' ')} each tick {under}.");
                Watch(Script(Thing("It", V(1, 0, 1), V(0, 30, 0), Parent(kind)), "RareSetter", "way", way, "other", Thing("Other", V(3, 1, 5), V(0, 60, 0))), "place turn size");
            }
            if (kind == "none") continue;
            foreach (var stays in new[] { true, false })
            {
                Scenario($"parents/set_{(stays ? "keeps" : "local")}_{kind}", 0.5f, $"SetParent(it, {stays}) puts an object under a plain one that is {kind.Replace('_', ' ')}, and SetParent(null) takes it out.", Count(1));
                it = Thing("It", V(3, 2, 1), V(0, 30, 0));
                Watch(Script(it, "Parenter", "to", Parent(kind), "stays", stays), "place turn size at localAt children");
                Watch(Thing("Child", V(1, 0, 0), V(0, 0, 0), it), "place turn size");
            }
            Scenario($"parents/leaves_{kind}", 0.5f, $"An object that begins under a plain one that is {kind.Replace('_', ' ')} is taken out by SetParent(null).");
            var parent = Parent(kind);
            Watch(Script(Thing("It", V(3, 2, 1), V(0, 30, 0), parent), "Parenter", "to", parent), "place turn size");
        }
        Scenario("transforms/reads_hit_scenery", 0.4f, "What it says of a wall with no script that a ray meets.");
        After(0.1f);
        Box("Wall", V(1, 2, 3), V(1, 1, 1), V(10, 20, 30));
        Watch(Script(Thing("It", V(1, 32, 3)), "HitReader"), "at localAt localEuler scale");
        Scenario("transforms/family", 0.2f, "Who is parent, root and child: of an object of the scene with no parent.");
        var root = Thing("It", V(1, 2, 3));
        Watch(Script(root, "FamilyReader", "child", Thing("Child", V(1, 0), default, root)), "noParent isRoot childsRoot childsParent childOf parentless children index rootAt");
        Scenario("transforms/family_under_plain", 0.2f, "The same of one under a plain parent.");
        root = Thing("It", V(1, 2, 3), default, Thing("Parent", V(5, 5, 5)));
        Watch(Script(root, "FamilyReader", "child", Thing("Child", V(1, 0), default, root)), "noParent isRoot childsRoot childsParent childOf parentless children index rootAt");
        Scenario("transforms/family_of_others", 0.2f, "The same of a child elsewhere, which has a script.");
        root = Thing("It", V(1, 2, 3));
        Watch(Script(root, "FamilyReader", "child", Script(Thing("Child", V(1, 0), default, Thing("Parent", V(5, 5, 5))), "Mover")), "noParent isRoot childsRoot childsParent childOf parentless children index rootAt");
        Scenario("transforms/searches", 0.2f, "Find, GetComponentsInChildren, GetComponentInParent and the scene's searches.");
        root = Thing("It", V(1, 2, 3), default, Script(Thing("Parent", V(5, 5, 5)), "Mover"));
        var first = Script(Thing("Child", V(1, 0), default, root), "Named");
        first.tag = "Coin";
        Script(Thing("Deep", V(0, 1), default, first), "Named");
        Script(Thing("Elsewhere"), "Named").tag = "Coin";
        Watch(Script(root, "Searcher"), "inChildren coins all found foundDeep foundNone ofParent tagged childAt firstAt");
        Scenario("transforms/searches_with_off", 0.2f, "The same where the child is off, and the other object.");
        root = Thing("It", V(1, 2, 3), default, Script(Thing("Parent", V(5, 5, 5)), "Mover"));
        first = Script(Thing("Child", V(1, 0), default, root), "Named");
        first.tag = "Coin";
        first.SetActive(false);
        Script(Thing("Elsewhere"), "Named").SetActive(false);
        Watch(Script(root, "Searcher"), "inChildren coins all found foundDeep foundNone ofParent tagged childAt firstAt");
        Scenario("transforms/searches_that_find_off", 0.2f, "Find, childCount, a loop over the children, and the searches that include what is off, with children and another object that are.");
        root = Thing("It", V(1, 2, 3));
        first = Script(Thing("Child", V(1, 0), default, root), "Named");
        first.SetActive(false);
        first = Thing("Plain", V(0, 1), default, root);
        first.SetActive(false);
        Script(Thing("Deep", V(0, 0, 1), default, first), "Named");
        Script(Thing("Elsewhere"), "Named").SetActive(false);
        Watch(Script(root, "OffSearcher"), "children looped under on all found deep childAt plainAt");
        foreach (var (kind, _, _, _) in Parents)
        {
            if (kind == "none") continue;
            Scenario($"parents/moving_{kind}", 0.6f, $"A script moves and turns a parent that is {kind.Replace('_', ' ')}: a plain child of it, one with a script, and that one's child.");
            var parent = Script(Parent(kind), "Mover", "move", V(3, 0, 1), "turn", V(0, 90, 0));
            Watch(Thing("Plain", V(1, 1, 0), V(0, 20, 0), parent), "place turn size");
            var scripted = Script(Thing("Scripted", V(-1, 1, 0), V(0, 20, 0), parent), "Mover", "turn", V(0, 0, 90));
            Watch(scripted, "place turn size");
            Watch(Thing("Under", V(0, 1, 0), V(0, 0, 0), scripted), "place turn size");
        }
        foreach (var stays in new[] { true, false })
        {
            Scenario($"parents/carried{(stays ? "" : "_local")}", 2, $"A script picks a box up into its hand by SetParent(hand{(stays ? "" : ", false")}) and a localPosition of nothing, carries it and throws it.", Place(0.15f, 3), Turn(12, 4));
            Ground();
            var holder = Capsule("Holder", V(0, 1));
            Object.DestroyImmediate(holder.GetComponent<Collider>());
            var box = Watch(Body(Box("Box", V(2, 0.26f, 1), V(0.5f, 0.5f, 0.5f))), "place");
            Watch(Script(holder, stays ? "Holder" : "LocalHolder", "hand", Thing("Hand", V(0.5f, 0.5f, 0.5f), V(0, 30, 0), holder), "thing", box), "place turn");
        }
        foreach (var kind in new[] { "plain", "scripted" })
        {
            Scenario($"parents/held_{kind}", 1.6f, $"The same with a {kind} object that has no body: SetParent(hand, false), a localPosition of nothing, and SetParent(null) at tick 60.");
            var holder = Thing("Holder", V(0, 1));
            var thing = Thing("Thing", V(2, 0, 1), V(0, 0, 20));
            Watch(kind == "plain" ? thing : Script(thing, "Mover"), "place turn");
            Watch(Script(holder, "Keeper", "hand", Thing("Hand", V(0.5f, 0.5f, 0.5f), V(0, 30, 0), holder), "thing", thing), "place turn");
        }
        Scenario("parents/prefab_under", 0.5f, "A prefab instance with a scale of its own and an overridden child, under a parent that is turned and uneven.");
        var made = Thing("Made");
        Thing("Part", V(1, 0, 0), V(0, 0, 45), made);
        var prefab = Prefab(Script(made, "Mover", "move", V(1, 0, 0), "turn", V(0, 90, 0)));
        var instance = Instance(prefab, "One", V(1, 1, 1), V(0, 45, 0), Parent("turned_uneven"));
        instance.transform.localScale = V(2, 1, 1);
        Under(instance, "Part").transform.localPosition = V(2, 1, 0);
        Watch(instance, "place turn size");
        Watch(Under(instance, "Part"), "place turn size");
    }
}
