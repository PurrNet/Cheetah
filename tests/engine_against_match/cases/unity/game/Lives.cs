// When Unity calls a script: its start, its end, off and on, what it makes, and its waits
using EngineAgainstMatch;
using UnityEngine;

public class Lives : CasesGame
{
    protected override void Make()
    {
        Scenario("lives/of_the_scene", 0.3f, "Awake, OnEnable, Start and FixedUpdate of an object of the scene, and how often.");
        Watch(Script(Thing("It"), "Life"), "own awakes starts fixedUpdates");
        Scenario("lives/off_as_it_starts", 0.5f, "An object that is off in the scene and turned on at tick 10.");
        var off = Watch(Script(Thing("It"), "Life"), "own awakes starts fixedUpdates");
        off.SetActive(false);
        Script(Thing("Toggler"), "Toggler", "target", off, "how", 7);
        var hows = new[] { "set_active", "enabled", "destroy", "destroy_later", "destroy_script", "off_and_on_at_once", "parent_off" };
        for (var how = 0; how < hows.Length; how++)
        {
            Scenario($"lives/{hows[how]}", 0.8f, $"What a script is called of as another does {hows[how].Replace('_', ' ')} to it. Which of the two Unity calls first in a tick isn't always the same.", Count(1), Number(1.1f, 1));
            var log = Watch(Script(Thing("Log"), "Log"), "said");
            var it = Script(Thing("It", default, default, Thing("Parent")), "Life", "log", log);
            Watch(it, how is 2 or 3 ? "on" : "fixedUpdates");
            Watch(Script(Thing("Toggler"), "Toggler", "target", it, "how", how), "there active activeSelf");
        }
        foreach (var kind in new[] { "none", "turned_uneven" })
        {
            Scenario($"lives/made_{(kind == "none" ? "at_a_place" : "under_a_parent")}", 0.8f, "A script makes one of a prefab, reads it on the next line, and ends it.");
            var log = Watch(Script(Thing("Log"), "Log"), "said");
            var one = Thing("One", V(1, 0, 0), V(0, 0, 45));
            one.transform.localScale = V(2, 2, 2);
            var prefab = Prefab(Script(one, "Life"));
            Watch(Script(Thing("Maker"), "LifeMaker", "prefab", prefab, "log", log, "under", Parent(kind)), "own there at size awakesAtOnce startsAtOnce");
        }
        Scenario("lives/made_by_choice", 0.4f, "A script makes one of two prefabs, chosen by ?: in the line that makes it.");
        Watch(Script(Thing("Chooser"), "Chooser", "first", Prefab(Script(Thing("First"), "Life")), "second", Prefab(Script(Thing("Second"), "Life"))), "at");
        Scenario("lives/order_in_a_tick", 1.2f, "The order in a tick: FixedUpdate, a resting ball's OnCollisionStay and coroutines of WaitForFixedUpdate and null.", Word(0));
        Ground();
        Watch(Script(Body(Ball("Ball", V(0, 2))), "Sequence", "last", 45), "said");

        var waits = new[] { "null", "seconds", "fixed_update", "until", "while", "nested", "stopped", "by_name", "stop_all", "invoke", "invoke_repeating", "cancel_invoke", "no_seconds", "break", "short", "fade", "invoke_0", "until_each" };
        for (var how = 0; how < waits.Length; how++)
        {
            Scenario($"waits/{waits[how]}", 1.2f, $"A coroutine or an Invoke counts on: {waits[how].Replace('_', ' ')}.", how == 15 ? Count(2) : Count(1));
            After(0.1f);
            Watch(Script(Thing("It"), "Waits", "how", how), how == 15 ? "ended" : "count");
        }
        Scenario("waits/start", 0.8f, "Start is a coroutine.");
        Watch(Script(Thing("It"), "StartWaits"), "count ticks");
        Scenario("waits/start_marked", 0.8f, "...as the compiler says to write it.");
        Watch(Script(Thing("It"), "SpawnWaits"), "count ticks");
        foreach (var (name, how) in new[] { ("object_off", 0), ("script_off", 1), ("destroyed", 2) })
        {
            Scenario($"waits/{name}", 1.2f, $"What becomes of a coroutine whose {name.Replace('_', ' ')}: Unity ends it with its object, and it goes on with its script off.");
            var it = Script(Script(Thing("It"), "Waits", "how", 10), "Life");
            if (how < 2) Watch(it, "count");
            else Watch(it, "on");
            Script(Thing("Toggler"), "Toggler", "target", it, "how", how);
            Scenario($"waits/coroutine_{name}", 1.2f, "The same of a coroutine that waits for seconds.");
            it = Script(Script(Thing("It"), "Waits", "how", 1), "Life");
            if (how < 2) Watch(it, "count");
            else Watch(it, "on");
            Script(Thing("Toggler"), "Toggler", "target", it, "how", how);
        }
    }
}
