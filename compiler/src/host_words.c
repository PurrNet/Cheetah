// Core diagnostics in each host's words (host_words.h). A front end adds its words
// here: a text in its column for a message, and a type's name in host_types. HOST_ANY is said for any host whose own
// column is empty, so it must hold nothing one host says otherwise: no Purr, and no engine's own words.
#include "host_words.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { HOST_ANY = DIAG_HOST_COUNT, COLUMNS };

static const char *const texts[HW_COUNT][COLUMNS] = {
    [HW_PARAM_READ_ONLY] = {
        [DIAG_HOST_PURR] = "'%.*s' is read-only",
        [HOST_ANY] = "'%.*s' is a parameter, which simulated code can't change",
    },
    [HW_PARAM_COPY_NOTE] = {
        [DIAG_HOST_PURR] = "declare the parameter as 'mut %.*s %.*s' to change the caller's variable, or copy it into "
                           "a 'mut var'",
        [HOST_ANY] = "copy it into a local and change that",
        [DIAG_HOST_UNITY] = "copy it into a local variable and change that",
        [DIAG_HOST_GODOT_CSHARP] = "copy it into a local variable and change that",
        [DIAG_HOST_GODOT] = "copy it into a local var and change that",
        [DIAG_HOST_WEB] = "copy it into a let and change that",
        [DIAG_HOST_UNREAL] = "copy it into a local variable and change that, or take it by reference to change the caller's",
    },
    [HW_EVENT_READ_ONLY_NOTE] = {
        [DIAG_HOST_PURR] = "%s can't change once it's sent. Copy it into a 'mut var' to send a changed one",
        [HOST_ANY] = "%s can't change once it's sent. Copy it into a local to send a changed one",
        [DIAG_HOST_WEB] = "%s can't change once it's sent. Send a new one with the values it should have",
    },
    [HW_THROUGH_NEVER] = {
        [DIAG_HOST_PURR] = "no entity has both '%s' and '%s', so this is never there",
        [HOST_ANY] = "no object has both %s and %s, so this is never there",
        [DIAG_HOST_UNITY] = "no GameObject in a scene or prefab has both %s and %s, so this is never there",
        [DIAG_HOST_UNREAL] = "no Actor has both %s and %s, so this is never there",
    },
    [HW_THROUGH_NEVER_NOTE] = {
        [DIAG_HOST_PURR] = "spawn them together, 'Spawn(%s { ... }, %s { ... })', or use a plain 'Entity' instead of "
                           "Entity<%s>",
        [HOST_ANY] = "put %s and %s on the same object",
        [DIAG_HOST_UNITY] = "put %s and %s on the same GameObject, in its scene or its prefab",
        [DIAG_HOST_UNREAL] = "give one Actor both %s and %s, in its constructor or its Blueprint",
    },
    [HW_HANDLER_UNSENT] = {
        [DIAG_HOST_PURR] = "nothing sends '%.*s', so event handler '%.*s' never runs",
        [HOST_ANY] = "nothing sends '%.*s', so this handler never runs",
        [DIAG_HOST_GODOT] = "no simulated code emits the signal '%.*s', so '%.*s' never runs",
    },
    [HW_EVENT_UNSENT] = {
        [DIAG_HOST_PURR] = "nothing sends '%.*s', so nothing hears it",
        [HOST_ANY] = "nothing sends '%.*s', so nothing hears it",
        [DIAG_HOST_GODOT] = "no simulated code emits the signal '%.*s', so nothing hears it",
    },
    [HW_UNSENT_NOTE] = {
        [DIAG_HOST_PURR] = "send it with 'Send(%.*s { ... })' or 'entity.Send(...)'",
        [HOST_ANY] = "send '%.*s' from simulated code, or remove it",
        [DIAG_HOST_GODOT] = "emit it in a simulated function, '%.*s.emit(...)', or remove it",
        [DIAG_HOST_WEB] = "send it from a @simulate method, 'Match.send(%.*s, { ... })' or 'this.send(...)', or remove it",
        [DIAG_HOST_UNREAL] = "send it from a SIMULATE method, 'Match::Send(%.*s{...})' or 'Send(...)', or remove it",
    },
    [HW_STATE_TWICE] = {
        [DIAG_HOST_PURR] = "this machine has the state '%.*s' already: write what it runs in one 'case'",
        [HOST_ANY] = "'%.*s' is given twice: give each state once, with all of its methods",
        [DIAG_HOST_GODOT] = "'%.*s' is given twice: give each state one .state(...), with all of its functions",
        [DIAG_HOST_WEB] = "'%.*s' is given twice: give each state one .state(...), with all of its methods",
    },
    [HW_STATE_SAME_VALUE] = {
        [DIAG_HOST_PURR] = "'%.*s' has the value of '%.*s', so the machine can't tell them apart: give each its own value",
        [HOST_ANY] = "'%.*s' has the value of '%.*s', so the machine can't tell them apart: give each its own value in the enum",
    },
    [HW_MACHINE_EMPTY] = {
        [DIAG_HOST_PURR] = "'%.*s' has no states: write a 'case' for each, 'case Mode.Chase: simulate Chase(self);'",
        [HOST_ANY] = "'%.*s' has no states: add .State(...) for each",
        [DIAG_HOST_GODOT] = "'%.*s' has no states: add .state(<value>, enter, simulate, exit) for each",
        [DIAG_HOST_WEB] = "'%.*s' has no states: add .state(<value>, { enter, simulate, exit }) for each",
    },
    [HW_MACHINE_NEVER_RUN] = {
        [DIAG_HOST_PURR] = "'%.*s' is restarted or read but never run, so its states never run",
    },
    [HW_TREE_NEVER_RUN] = {
        [DIAG_HOST_PURR] = "'%.*s' is reset but never run, so its nodes never run",
    },
    [HW_MACHINE_RUN_NOTE] = {
        [DIAG_HOST_PURR] = "run it each tick, with a 'machine' or a 'tree' statement over '%.*s'",
        [HOST_ANY] = "call '%.*s.Run(this)' each tick, from a [Simulate] method",
        [DIAG_HOST_UNREAL] = "call '%.*s.Run(this)' each tick, from a SIMULATE method",
        [DIAG_HOST_GODOT] = "call '%.*s.run(self)' each tick, from a simulated function",
        [DIAG_HOST_WEB] = "call '%.*s.run(this)' each tick, from a @simulate method",
    },
    [HW_TREE_NO_CHILD] = {
        [DIAG_HOST_PURR] = "%s needs at least one child: with none, it never runs anything",
    },
    [HW_TREE_ONE_CHILD] = {
        [DIAG_HOST_PURR] = "%s takes exactly one child: put several in a Sequence or a Selector",
        [HOST_ANY] = "%s takes exactly one child: put several in a Sequence or a Selector",
        [DIAG_HOST_GODOT] = "%s takes exactly one child: put several in a sequence or a selector",
        [DIAG_HOST_WEB] = "%s takes exactly one child: put several in a sequence or a selector",
    },
    [HW_THREAD_EDIT] = {
        [DIAG_HOST_PURR] = "This changes another entity's %s, which keeps %s on one thread. If many entities do it in a tick, "
                           "send that entity an event instead, and change it in %s's own event handler.",
        // (The C# lowering's own say it of each line: PCS0904 to PCS0907)
        [DIAG_HOST_UNITY] = "",
        [DIAG_HOST_GODOT_CSHARP] = "",
        [DIAG_HOST_GODOT] = "This changes another node's %s, which keeps %s on one thread. If many nodes do it in a tick, emit a "
                            "signal of that node instead, and change it in %s's own #@on(...) function.",
        [DIAG_HOST_WEB] = "This changes another object's %s, which keeps %s on one thread. If many objects do it in a tick, "
                          "send that object an event instead, and change it in %s's own @on(...) method.",
        [DIAG_HOST_UNREAL] = "This changes another Actor's %s, which keeps %s on one thread. If many Actors do it in a tick, send "
                             "that Actor an event instead, and change it in %s's own ON(...) method.",
    },
    [HW_THREAD_EDIT_GRAPH] = {
        [DIAG_HOST_PURR] = "This changes another entity's %s, which keeps %s on one thread. If many entities do it in a tick, "
                           "send that entity an event instead, and change it in %s's own graph of the event.",
        [DIAG_HOST_UNREAL] = "This changes another Actor's %s, which keeps %s on one thread. If many Actors do it in a tick, send "
                             "that Actor an event instead, and change it in %s's own graph of the event.",
    },
    [HW_GIVEN_SAMPLE] = {
        [DIAG_HOST_PURR] = "'%.*s' is sampled from the devices and local singletons, and this needs %s",
        [HOST_ANY] = "'%.*s' is an input, read from the devices alone, and this needs %s",
    },
    [HW_GIVEN_SAMPLE_NOTE] = {
        [DIAG_HOST_PURR] = "copy what it needs into a local singleton from a view",
        [HOST_ANY] = "read what was pressed here, and work out what it means in simulated code",
    },
    [HW_GIVEN_SANITIZE] = {
        [DIAG_HOST_PURR] = "'%.*s' is checked and guessed from its own fields, and this needs %s",
        [HOST_ANY] = "'%.*s' is checked and guessed from its own fields, and this needs %s",
    },
    [HW_GIVEN_OWNERS] = {
        [DIAG_HOST_PURR] = "'%.*s' takes %s, which here is the owner's of this code's own entity, not of the one it's 'at'",
        [HOST_ANY] = "'%.*s' uses %s, and here that is the player who owns this, not the one who owns what it's called on",
    },
    [HW_GIVEN_OWNERS_NOTE] = {
        [DIAG_HOST_PURR] = "read it where the system runs for that entity, or pass the value",
        [HOST_ANY] = "call it from the other object's own code, or read what it needs here and pass it the value",
        [DIAG_HOST_GODOT] = "call it from the other node's own code, or read what it needs here and pass it the value",
    },
    [HW_GIVEN_WORKER] = {
        [DIAG_HOST_PURR] = "'%.*s' runs on a worker, which has only what it's passed, and this needs %s",
        [HOST_ANY] = "'%.*s' is a worker, so it has only what it's passed, and this reaches %s",
    },
    [HW_GIVEN_WORKER_NOTE] = {
        [DIAG_HOST_PURR] = "pass what it needs of that as a parameter",
        [HOST_ANY] = "pass what it needs of that as a parameter",
    },
    [HW_GIVEN_INPUT_TASK] = {
        [DIAG_HOST_PURR] = "'%.*s' takes %s, which is a tick's, and '%.*s' is a task, which goes on after it",
        [HOST_ANY] = "'%.*s' uses %s, which is one tick's, and '%.*s' waits, so it goes on after that tick",
    },
    [HW_GIVEN_INPUT_EACH] = {
        [DIAG_HOST_PURR] = "'%.*s' takes %s, which is one player's, and '%.*s' runs for every entity at once",
        [HOST_ANY] = "'%.*s' uses %s, and '%.*s' runs for every object at once, not for one player's",
        [DIAG_HOST_GODOT] = "'%.*s' uses %s, and '%.*s' runs for every node at once, not for one player's",
        [DIAG_HOST_UNREAL] = "'%.*s' uses %s, and '%.*s' runs for every Actor at once, not for one player's",
    },
    [HW_GIVEN_INPUT_NOTE] = {
        [DIAG_HOST_PURR] = "read it in a tick's system, and keep what's needed in a component",
        [HOST_ANY] = "read it in the code that runs each tick, and keep what you need in a field",
    },
    [HW_WORKER_ACTS] = {
        [DIAG_HOST_PURR] = "local worker '%.*s' can't send events, change entities or start tasks",
        [HOST_ANY] = "'%.*s' is a worker, so it can't send events, change the match or wait: it runs to its end on another thread",
    },
    [HW_WORKER_ACTS_NOTE] = {
        [DIAG_HOST_PURR] = "return what it worked out, and do that where it's awaited",
        [HOST_ANY] = "return what it worked out, and do that where you await it",
    },
    [HW_WORKER_ROLLS] = {
        [DIAG_HOST_PURR] = "local worker '%.*s' can't read the match's random generator or seed",
        [HOST_ANY] = "'%.*s' is a worker, so it can't use the match's random numbers",
    },
    [HW_WORKER_ROLLS_NOTE] = {
        [DIAG_HOST_PURR] = "pass a seed as a parameter, and make a Random of it",
        [HOST_ANY] = "pass a seed as a parameter, and work its numbers out from that",
    },
    [HW_LOCAL_EVENT_TAKES] = {
        [DIAG_HOST_PURR] = "a local event's handler can't take '%.*s', which is match state",
        [HOST_ANY] = "this event comes to one machine, in a match or not, so its handler can't use '%.*s', which is the match's",
    },
    [HW_LOCAL_EVENT_QUERIES] = {
        [DIAG_HOST_PURR] = "a local event's handler can't query '%.*s', which is match state",
        [HOST_ANY] = "this event comes to one machine, in a match or not, so its handler can't go through each '%.*s' of the match",
    },
    [HW_LOCAL_EVENT_FIELD] = {
        [DIAG_HOST_PURR] = "'%.*s' is a match field of '%.*s', and a local event's handler only has its local ones",
        [HOST_ANY] = "'%.*s' is the match's, and this event comes to one machine, in a match or not, so its handler can't use it",
    },
    [HW_LOCAL_EVENT_CALL] = {
        [DIAG_HOST_PURR] = "'%.*s' uses match fields of its '%.*s', and a local event's handler only has the local ones",
        [HOST_ANY] = "'%.*s' uses the match, and this event comes to one machine, in a match or not, so its handler can't call it",
    },
    [HW_LOCAL_EVENT_NOTE] = {
        [DIAG_HOST_PURR] = "read it in a view, or keep a copy in a local field while there's a match",
        [HOST_ANY] = "keep a copy of it on this machine while there's a match, and use that",
        [DIAG_HOST_UNITY] = "read it in a [View] method, or keep a copy in a [Local] static field while there's a match",
        [DIAG_HOST_GODOT_CSHARP] = "read it in a [View] method, or keep a copy in a [Local] static field while there's a match",
    },
    [HW_AWAITS_ITSELF] = {
        [DIAG_HOST_PURR] = "'%.*s' can't await itself",
        [HOST_ANY] = "'%.*s' can't wait for itself in simulated code",
    },
    [HW_AWAITS_ITSELF_NOTE] = {
        [DIAG_HOST_PURR] = "use a loop, or start it without 'await'",
        [HOST_ANY] = "use a loop, or start it without waiting for it: the call with no 'await'",
        [DIAG_HOST_UNITY] = "use a loop, or start it without waiting for it: 'StartCoroutine(...);' in place of 'yield return ...;', "
                            "or the call with no 'await'",
        [DIAG_HOST_UNREAL] = "use a loop, or start it without waiting for it: the call with no 'co_await'",
    },
    [HW_CHANGES_MATCH_NOTE] = {
        [DIAG_HOST_PURR] = "put the request in the input, and change the match in a system",
        [HOST_ANY] = "ask for it in the input or with a command, and change the match in simulated code",
        [DIAG_HOST_UNITY] = "ask for it in the input or with a command, and change the match in a [Simulate] or [Command] method",
        [DIAG_HOST_GODOT_CSHARP] = "ask for it in the input or with a command, and change the match in a [Simulate] or [Command] method",
    },
    [HW_MISSED] = {
        [DIAG_HOST_PURR] = "%s names no %s here: it was never set, it was spawned this tick (it is there once the tick ends), its "
                           "entity was destroyed, or it lost the component, so %s. %s",
        [HOST_ANY] = "%s names no %s here: it was never set, it was spawned this tick (it is there once the tick ends), its object "
                     "was destroyed, or it lost that component, so %s. %s",
        [DIAG_HOST_GODOT] = "%s names no %s here: it was never set, it was spawned this tick (it is there once the tick ends), its node "
                            "was freed, or it is a node of another class, so %s. %s",
        [DIAG_HOST_GODOT_CSHARP] = "%s names no %s here: it was never set, it was spawned this tick (it is there once the tick ends), "
                                   "its node was freed, or it is a node of another class, so %s. %s",
        [DIAG_HOST_WEB] = "%s names no %s here: it was never set, it was spawned this tick (it is there once the tick ends), its object "
                          "was destroyed, or it is one of another class, so %s. %s",
        [DIAG_HOST_UNREAL] = "%s names no %s here: it was never set, it was spawned this tick (it is there once the tick ends), its "
                             "Actor was destroyed, or it is one of another class, so %s. %s",
    },
    [HW_MISSED_OBJECT] = {
        [DIAG_HOST_PURR] = "%s names no %s here: it was never set, it was spawned this tick (it is there once the tick ends), or it was "
                           "destroyed, so %s. %s",
        [HOST_ANY] = "%s names no %s here: it was never set, it was spawned this tick (it is there once the tick ends), or it was "
                     "destroyed, so %s. %s",
        [DIAG_HOST_GODOT] = "%s names no %s here: it was never set, it was spawned this tick (it is there once the tick ends), or it was "
                            "freed, so %s. %s",
        [DIAG_HOST_GODOT_CSHARP] = "%s names no %s here: it was never set, it was spawned this tick (it is there once the tick ends), "
                                   "or it was freed, so %s. %s",
    },
    [HW_MISSED_GAVE] = {
        [DIAG_HOST_PURR] = "%s gave no %s here (one spawned this tick is there once the tick ends), so %s. %s",
        [HOST_ANY] = "%s gave no %s here (one spawned this tick is there once the tick ends), so %s. %s",
    },
    [HW_MISSED_MADE] = {
        [DIAG_HOST_PURR] = "The prefab '%s' has no %s, so setting it on the new entity did nothing. Add %s to it, or remove the line that sets it.",
        [HOST_ANY] = "The prefab '%s' has no %s, so setting it on the new object did nothing. Add a %s to it, or remove the line that sets it.",
        [DIAG_HOST_GODOT] = "The scene %s has no %s on its root, so setting it on the new node did nothing. Give its root a %s, or remove the line that sets it.",
        [DIAG_HOST_GODOT_CSHARP] = "The scene %s has no %s on its root, so setting it on the new node did nothing. Give its root a %s, or remove the line that sets it.",
    },
    [HW_MISSED_NOUN] = {
        [DIAG_HOST_PURR] = "entity",
        [HOST_ANY] = "object",
        [DIAG_HOST_GODOT] = "node",
        [DIAG_HOST_GODOT_CSHARP] = "node",
        [DIAG_HOST_UNREAL] = "Actor",
    },
    [HW_MISSED_SET] = {
        [DIAG_HOST_PURR] = "Set it before this line, or test it first: %s",
        [HOST_ANY] = "Set it before this line, or test it first: %s",
        [DIAG_HOST_UNITY] = "Set it in the Inspector, or test it first: %s",
        [DIAG_HOST_GODOT] = "Set it (in the Inspector where it is an @export), or test it first: %s",
        [DIAG_HOST_GODOT_CSHARP] = "Set it (in the Inspector where it is an [Export]), or test it first: %s",
    },
    [HW_MISSED_FIRST] = {
        [DIAG_HOST_PURR] = "Test it first: %s",
        [HOST_ANY] = "Test it first: %s",
    },
    [HW_MISSED_TEST] = {
        [DIAG_HOST_PURR] = "if (!world.Exists(%s)) return;",
        [HOST_ANY] = "if (%s == null) return;",
        [DIAG_HOST_GODOT] = "if not is_instance_valid(%s): return",
        [DIAG_HOST_WEB] = "if (!%s?.alive) return;", // (`=== null` isn't true of one that was destroyed)
        [DIAG_HOST_UNREAL] = "if (!IsValid(%s)) return;",
    },
    [HW_MISSED_TEST_LOOP] = {
        [DIAG_HOST_PURR] = "if (!world.Exists(%s)) continue;",
        [HOST_ANY] = "if (%s == null) continue;",
        [DIAG_HOST_GODOT] = "if not is_instance_valid(%s): continue",
        [DIAG_HOST_WEB] = "if (!%s?.alive) continue;",
        [DIAG_HOST_UNREAL] = "if (!IsValid(%s)) continue;",
    },
    // (A default every type of the method's has: C#'s and C++'s. GDScript and TypeScript have none, so the use goes inside)
    [HW_MISSED_TEST_VALUE] = {
        [DIAG_HOST_PURR] = "if (!world.Exists(%s)) return default;",
        [HOST_ANY] = "if (%s == null) return default;",
        [DIAG_HOST_GODOT] = "if is_instance_valid(%s):",
        [DIAG_HOST_WEB] = "if (%s?.alive) { ... }",
        [DIAG_HOST_UNREAL] = "if (!IsValid(%s)) return {};",
    },
    [HW_MISSED_TEST_TASK] = {
        [DIAG_HOST_PURR] = "if (!world.Exists(%s)) return;",
        [HOST_ANY] = "if (%s == null) return;",
        [DIAG_HOST_UNITY] = "if (%s != null) { ... }", // (A coroutine's `yield break;` is no async method's `return;`)
        [DIAG_HOST_GODOT] = "if not is_instance_valid(%s): return",
        [DIAG_HOST_WEB] = "if (!%s?.alive) return;",
        [DIAG_HOST_UNREAL] = "if (!IsValid(%s)) return;",
    },
    [HW_PARENT] = {
        [HOST_ANY] = "GetParent()",
        [DIAG_HOST_PURR] = "parent",
        [DIAG_HOST_UNITY] = "transform.parent",
        [DIAG_HOST_GODOT] = "get_parent()",
        [DIAG_HOST_WEB] = "parent",
        [DIAG_HOST_UNREAL] = "GetAttachParentActor()",
    },
    [HW_CHILD] = {
        [DIAG_HOST_PURR] = "GetChild(%s)",
        [DIAG_HOST_UNITY] = "transform.GetChild(%s)",
        [DIAG_HOST_GODOT] = "get_child(%s)",
        [DIAG_HOST_WEB] = "children[%s]",
    },
    [HW_LIST_COUNT] = {
        [DIAG_HOST_PURR] = "count",
        [HOST_ANY] = "Count",
        [DIAG_HOST_GODOT] = "size()",
        [DIAG_HOST_WEB] = "length",
        [DIAG_HOST_UNREAL] = "Num()",
    },
    [HW_COPY_LIST] = {
        [HOST_ANY] = "make a new one with the same values",
        [DIAG_HOST_PURR] = "copy it with '.Copy()'",
        [DIAG_HOST_GODOT] = "copy it with '.duplicate()'",
    },
    [HW_COPY_OBJECT] = {
        [HOST_ANY] = "make a new one with the same values",
        [DIAG_HOST_PURR] = "copy it with '.Copy()'",
    },
    [HW_HAND_LIST] = {
        [HOST_ANY] = "Hand it a new one there, with the same values",
        [DIAG_HOST_PURR] = "Hand it a copy there, with '.Copy()'",
        [DIAG_HOST_GODOT] = "Hand it a copy there, with '.duplicate()'",
    },
    [HW_HAND_OBJECT] = {
        [HOST_ANY] = "Hand it a new one there, with the same values",
        [DIAG_HOST_PURR] = "Hand it a copy there, with '.Copy()'",
    },
};

// A core type in a host's words, by its Purr name with its namespace
static const struct {
    diag_host host;
    const char *purr, *name;
} host_types[] = {
    {DIAG_HOST_UNITY, "Box2D.Body", "PurrRigidbody2D"},
    {DIAG_HOST_UNITY, "Box2D.CharacterController", "PurrCharacterController2D"},
    {DIAG_HOST_UNITY, "Box3D.Body", "PurrRigidbody"},
    {DIAG_HOST_UNITY, "Box3D.Wheel", "PurrWheelCollider"},
    {DIAG_HOST_UNITY, "Box3D.Car", "PurrCar"},
    {DIAG_HOST_UNITY, "Box3D.MeshCollider", "PurrMeshCollider"},
    {DIAG_HOST_UNITY, "Box3D.CharacterController", "PurrCharacterController"},
    {DIAG_HOST_UNITY, "Box3D.Joint", "PurrJoint"},
    {DIAG_HOST_UNITY, "Box3D.RevoluteJoint", "PurrHingeJoint"},
    {DIAG_HOST_UNITY, "Box3D.WeldJoint", "PurrFixedJoint"},
    {DIAG_HOST_UNITY, "Box3D.DistanceJoint", "PurrSpringJoint"},
    {DIAG_HOST_UNITY, "Box3D.SphericalJoint", "PurrCharacterJoint"},
    {DIAG_HOST_UNITY, "Box2D.Joint", "PurrJoint2D"},
    {DIAG_HOST_UNITY, "Box2D.RevoluteJoint", "PurrHingeJoint2D"},
    {DIAG_HOST_UNITY, "Box2D.WeldJoint", "PurrFixedJoint2D"},
    {DIAG_HOST_UNITY, "Box2D.DistanceJoint", "PurrJoint2D"}, // (a DistanceJoint2D's or a SpringJoint2D's)
    {DIAG_HOST_UNITY, "Box2D.PrismaticJoint", "PurrSliderJoint2D"},
    {DIAG_HOST_UNITY, "Box2D.WheelJoint", "PurrWheelJoint2D"},
    {DIAG_HOST_UNITY, "Box2D.MotorJoint", "PurrFrictionJoint2D"},
    {DIAG_HOST_UNITY, "Animator.Animated", "PurrAnimator"},
    {DIAG_HOST_UNITY, "Navigation.Agent", "PurrNavMeshAgent"},
    {DIAG_HOST_UNITY, "Navigation.Obstacle", "NavMeshObstacle"},
    {DIAG_HOST_UNITY, "Navigation.Link", "NavMeshLink"},
    // Godot's: a body's node type (the lowering's components for them, by name in whatever namespace it puts them)
    {DIAG_HOST_GODOT, "Godot.Character3D", "SimulatedCharacterBody3D"},
    {DIAG_HOST_GODOT, "Godot.Character2D", "SimulatedCharacterBody2D"},
    {DIAG_HOST_GODOT, "Box3D.Body", "SimulatedRigidBody3D"},
    {DIAG_HOST_GODOT, "Box2D.Body", "SimulatedRigidBody2D"},
    {DIAG_HOST_GODOT, "Vehicles.Vehicle", "SimulatedVehicleBody3D"},
    {DIAG_HOST_GODOT, "Vehicles.VehicleWheel", "VehicleWheel3D"},
    {DIAG_HOST_GODOT, "Box3D.Wheel", "VehicleWheel3D"},
    {DIAG_HOST_GODOT, "Box3D.Car", "PurrCar"},
    {DIAG_HOST_GODOT, "Navigation.Follower", "PurrNavigationAgent3D"},
    {DIAG_HOST_GODOT_CSHARP, "Godot.Character3D", "SimulatedCharacterBody3D"},
    {DIAG_HOST_GODOT_CSHARP, "Godot.Character2D", "SimulatedCharacterBody2D"},
    {DIAG_HOST_GODOT_CSHARP, "Box3D.Body", "SimulatedRigidBody3D"},
    {DIAG_HOST_GODOT_CSHARP, "Box2D.Body", "SimulatedRigidBody2D"},
    {DIAG_HOST_GODOT_CSHARP, "Vehicles.Vehicle", "SimulatedVehicleBody3D"},
    {DIAG_HOST_GODOT_CSHARP, "Vehicles.VehicleWheel", "VehicleWheel3D"},
    {DIAG_HOST_GODOT_CSHARP, "Box3D.Wheel", "VehicleWheel3D"},
    {DIAG_HOST_GODOT_CSHARP, "Box3D.Car", "PurrCar"},
    {DIAG_HOST_GODOT_CSHARP, "Navigation.Follower", "PurrNavigationAgent3D"},
    {DIAG_HOST_WEB, "Box2D.Body", "Physics2D.Body"},
    {DIAG_HOST_WEB, "Box3D.Body", "Physics3D.Body"},
    {DIAG_HOST_WEB, "Box3D.Wheel", "Physics3D.WheelCollider"},
    {DIAG_HOST_WEB, "Box3D.Car", "Physics3D.Car"},
    {DIAG_HOST_WEB, "Animator.Animated", "PurrAnimator"},
    {DIAG_HOST_WEB, "Navigation.Agent", "PurrNavMeshAgent"},
    {DIAG_HOST_WEB, "Navigation.Obstacle", "PurrNavMeshObstacle"},
    {DIAG_HOST_WEB, "Navigation.Link", "PurrNavMeshLink"},
    {DIAG_HOST_UNREAL, "Box3D.Body", "UPurrBodyComponent"},
    {DIAG_HOST_UNREAL, "Box3D.Wheel", "UPurrWheelComponent"},
    {DIAG_HOST_UNREAL, "Box3D.Car", "UPurrCarComponent"},
    {DIAG_HOST_UNREAL, "Animator.Animated", "UPurrAnimatorComponent"},
    {DIAG_HOST_UNREAL, "Navigation.Follower", "UPurrPathFollowing"},
};

// ---- The language's own types and math in a host's words ----

typedef struct host_name {
    const char *purr, *name;
} host_name;

// How a host writes the language's types. A "%s" is where a type it holds goes; NULL is as Purr does
typedef struct host_tongue {
    host_name words[16];                  // Whole words, a NULL last
    const char *list, *set, *map, *entity; // List<T>, Set<T>, Map<K, V>, Entity<T>
    host_name math[8];                    // Math's functions with a name of their own there, a NULL last
    const char *math_call;                // ...and the others, by their name as the host spells it (host_spelled)
} host_tongue;

static const host_tongue tongues[DIAG_HOST_COUNT] = {
    [DIAG_HOST_GODOT] = {
        .words = {{"float2", "Vector2"}, {"float3", "Vector3"}, {"float4", "Vector4"}, {"int2", "Vector2i"}, {"int3", "Vector3i"},
                  {"int4", "Vector4i"}, {"quaternion", "Quaternion"}, {"'string'", "'String'"}, {"an Entity", "a Node"}, {"Entity", "Node"}},
        .list = "Array[%s]", .map = "Dictionary[%s, %s]", .entity = "%s",
        .math = {{"Distance", "distance_to"}, {"DistanceSquared", "distance_squared_to"}, {"Normalize", "normalized"}},
        .math_call = "%s",
    },
    [DIAG_HOST_WEB] = {
        .words = {{"float2", "Vec2"}, {"float3", "Vec3"}, {"int3", "Int3"}, {"quaternion", "Quat"}, {"'float'", "'number'"},
                  {"'int'", "'i32'"}, {"'bool'", "'boolean'"}, {"Entity", "object"}},
        .list = "%s[]", .set = "Set<%s>", .map = "Map<%s, %s>", .entity = "%s",
        .math_call = "Math.%s",
    },
    [DIAG_HOST_UNREAL] = {
        .words = {{"float2", "FVector2D"}, {"float3", "FVector"}, {"float4", "FVector4"}, {"int2", "FIntPoint"}, {"int3", "FIntVector"},
                  {"quaternion", "FQuat"}, {"'string'", "'FString'"}, {"'int'", "'int32'"}, {"'long'", "'int64'"},
                  {"'byte'", "'uint8'"}, {"Color", "FLinearColor"}, {"Entity", "Actor"}},
        .list = "TArray<%s>", .set = "TSet<%s>", .map = "TMap<%s, %s>", .entity = "%s",
        .math_call = "FMath::%s",
    },
};

static bool in_word(const char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

// Purr's Clamp as `host` spells a function: snake_case in GDScript, camelCase in TypeScript
static void host_spelled(const diag_host host, const char *name, const size_t n, sb *out)
{
    for (size_t i = 0; i < n; i++) {
        const bool upper = name[i] >= 'A' && name[i] <= 'Z';
        const char lower = upper ? (char)(name[i] - 'A' + 'a') : name[i];
        if (upper && i > 0 && host == DIAG_HOST_GODOT) sb_put(out, "_");
        sb_putn(out, upper && (host == DIAG_HOST_GODOT || (host == DIAG_HOST_WEB && i == 0)) ? &lower : &name[i], 1);
    }
}

static void host_say(diag_host host, const char *text, size_t n, bool quoted, sb *out, bool *changed);

// `text` is what's in a type's <>: its types, one or two, each said, into the form
static bool host_form(const diag_host host, const char *form, const char *text, const size_t n, sb *out, bool *changed)
{
    size_t comma = n;
    int depth = 0;
    for (size_t i = 0; i < n && comma == n; i++) {
        depth += (text[i] == '<') - (text[i] == '>');
        if (text[i] == ',' && !depth) comma = i;
    }
    const char *second = strstr(form, "%s");
    second = second ? strstr(second + 2, "%s") : NULL;
    if ((comma < n) != (second != NULL)) return false;
    size_t from = comma + 1;
    while (from < n && text[from] == ' ') from++;
    int held = 0;
    for (const char *p = form; *p; p++) {
        if (p[0] == '%' && p[1] == 's') {
            // (alone in a type's <>, 'int' is a type as it is in quotes)
            if (held++ == 0) host_say(host, text, comma, true, out, changed);
            else host_say(host, text + from, n - from, true, out, changed);
            p++;
        } else {
            sb_putn(out, p, 1);
        }
    }
    *changed = true;
    return true;
}

static bool word_at(const char *text, const size_t n, const size_t i, const char *word)
{
    const size_t m = strlen(word);
    return i + m <= n && memcmp(text + i, word, m) == 0 && (i + m == n || !in_word(text[i + m]) || !in_word(word[m - 1]));
}

// `quoted`: all of it is one type's name, as what's between quotes is
static void host_say(const diag_host host, const char *text, const size_t n, const bool quoted, sb *out, bool *changed)
{
    const host_tongue *t = &tongues[host];
    for (size_t i = 0; i < n;) {
        if (i > 0 && in_word(text[i - 1])) { // Inside a word: 'MyList'
            sb_putn(out, text + i++, 1);
            continue;
        }
        // List<Health>, Map<int, float3>, Entity<Enemy>
        const struct { const char *name, *form; } forms[] = {{"List<", t->list}, {"Set<", t->set}, {"Map<", t->map}, {"Entity<", t->entity}};
        bool said = false;
        for (size_t f = 0; f < sizeof forms / sizeof forms[0] && !said; f++) {
            const size_t m = strlen(forms[f].name);
            if (!forms[f].form || i + m > n || memcmp(text + i, forms[f].name, m) != 0) continue;
            int depth = 1;
            size_t end = i + m;
            while (end < n && (depth += (text[end] == '<') - (text[end] == '>')) > 0) end++;
            if (depth || !host_form(host, forms[f].form, text + i + m, end - i - m, out, changed)) continue;
            i = end + 1;
            said = true;
        }
        if (said) continue;
        if (t->math_call && i + 6 < n && memcmp(text + i, "Math.", 5) == 0 && text[i + 5] >= 'A' && text[i + 5] <= 'Z') {
            size_t end = i + 5;
            while (end < n && in_word(text[end])) end++;
            const char *own = NULL;
            for (const host_name *m = t->math; m->purr && !own; m++)
                if (strlen(m->purr) == end - i - 5 && memcmp(m->purr, text + i + 5, end - i - 5) == 0) own = m->name;
            if (own) {
                sb_put(out, own);
            } else {
                sb_putn(out, t->math_call, (int)(strchr(t->math_call, '%') - t->math_call));
                host_spelled(host, text + i + 5, end - i - 5, out);
            }
            *changed = true;
            i = end;
            continue;
        }
        for (const host_name *w = t->words; w->purr && !said; w++) {
            const size_t m = strlen(w->purr), named = strlen(w->name);
            if (w->purr[0] == '\'') { // An English word too, 'int': a type's name only where it's all there is
                if (quoted && n == m - 2 && i == 0 && memcmp(text, w->purr + 1, m - 2) == 0) {
                    sb_putn(out, w->name + 1, (int)named - 2);
                    i = n;
                    said = true;
                } else if (word_at(text, n, i, w->purr)) {
                    sb_put(out, w->name);
                    i += m;
                    said = true;
                }
            } else if (word_at(text, n, i, w->purr)) {
                sb_put(out, w->name);
                i += m;
                said = true;
            }
        }
        *changed |= said;
        if (!said) sb_putn(out, text + i++, 1);
    }
}

char *host_language(const diag_host host, const char *message)
{
    if (host < 0 || host >= DIAG_HOST_COUNT || !tongues[host].words[0].purr) return NULL;
    sb out = {0};
    bool changed = false;
    host_say(host, message, strlen(message), false, &out, &changed);
    if (!changed) return NULL; // (a builder's text is the arena's)
    char *copy = malloc(out.len + 1);
    if (copy) memcpy(copy, out.data, out.len + 1);
    return copy;
}

const char *host_text_of(const diag_host host, const host_word w)
{
    return w >= 0 && w < HW_COUNT && host >= 0 && host < DIAG_HOST_COUNT ? texts[w][host] : NULL;
}

const char *host_text(const loc at, const host_word w)
{
    return host_text_in(diag_host_of(at), w);
}

const char *host_text_in(const diag_host host, const host_word w)
{
    const char *own = texts[w][host];
    if (own) return own;
    if (host != DIAG_HOST_PURR && texts[w][HOST_ANY]) return texts[w][HOST_ANY];
    return texts[w][DIAG_HOST_PURR];
}

void diag_error_host(const loc at, const int w, ...)
{
    char message[1024];
    va_list args;
    va_start(args, w);
    vsnprintf(message, sizeof message, host_text(at, (host_word)w), args);
    va_end(args);
    diag_error_rule(at, "%s", message);
}

void diag_warning_host(const loc at, const int w, ...)
{
    char message[1024];
    va_list args;
    va_start(args, w);
    vsnprintf(message, sizeof message, host_text(at, (host_word)w), args);
    va_end(args);
    diag_warning(at, "%s", message);
}

void diag_note_host(const loc at, const int w, ...)
{
    const char *text = host_text(at, (host_word)w);
    if (!text[0]) return;
    char message[1024];
    va_list args;
    va_start(args, w);
    vsnprintf(message, sizeof message, text, args);
    va_end(args);
    diag_note("%s", message);
}

const char *host_type_name(const loc at, const char *qualified, char *out, const size_t room)
{
    const diag_host host = diag_host_of(at);
    const char *dot = strrchr(qualified, '.');
    if (!host_type_of(host, qualified, out, room)) snprintf(out, room, "%s", host == DIAG_HOST_PURR || !dot ? qualified : dot + 1);
    return out;
}

bool host_type_of(const diag_host host, const char *qualified, char *out, const size_t room)
{
    const char *dot = strrchr(qualified, '.');
    const char *name = dot ? dot + 1 : qualified;
    for (size_t i = 0; i < sizeof host_types / sizeof host_types[0]; i++) {
        // An entry with a namespace is that type; one without, a type of that name in any (the front end's own)
        const char *entry = host_types[i].purr;
        if (host_types[i].host == host && strcmp(entry, strchr(entry, '.') ? qualified : name) == 0) {
            snprintf(out, room, "%s", host_types[i].name);
            return true;
        }
    }
    return false;
}

const char *host_prefab_name(const loc at, const char *name, char *out, const size_t room)
{
    const diag_host host = diag_host_of(at);
    if ((host != DIAG_HOST_GODOT && host != DIAG_HOST_GODOT_CSHARP) || strncmp(name, "Scene_", 6) != 0) {
        snprintf(out, room, "%s", name);
        return out;
    }
    size_t n = 0;
    for (const char *p = name + 6; *p && n + 1 < room; p++) {
        unsigned code = 0;
        int end = 0;
        if (p[0] == '_' && p[1] == '_') {
            out[n++] = '/';
            p++;
        } else if (sscanf(p, "_x%x_%n", &code, &end) == 1 && end > 0 && code < 128) {
            out[n++] = (char)code;
            p += end - 1;
        } else out[n++] = *p;
    }
    out[n] = 0;
    return out;
}

const char *host_method_name(const loc at, const char *name, char *out, const size_t room)
{
    const diag_host host = diag_host_of(at);
    size_t n = 0;
    for (const char *p = name; *p && n + 2 < room; p++) {
        const bool upper = *p >= 'A' && *p <= 'Z';
        if (upper && host == DIAG_HOST_GODOT && p > name) out[n++] = '_';
        out[n++] = upper && (host == DIAG_HOST_GODOT || (host == DIAG_HOST_WEB && p == name)) ? (char)(*p - 'A' + 'a') : *p;
    }
    out[n] = 0;
    return out;
}

str state_form_name(const str field)
{
    static const char *const kept[] = {"purrMachine_", "purrTree_"};
    for (int i = 0; i < 2; i++) {
        const int n = (int)strlen(kept[i]);
        if (field.len > n && memcmp(field.ptr, kept[i], (size_t)n) == 0) return (str){field.ptr + n, field.len - n};
    }
    return field;
}

// A text's printf conversions, each as its letter (a '*' width or precision is one of its own), into `out`
static void conversions(const char *text, char *out, const size_t room)
{
    size_t n = 0;
    for (const char *p = text; *p && n + 2 < room; p++) {
        if (*p != '%') continue;
        if (*++p == '%') continue;
        for (; *p && !strchr("csdiuxXfgeEp", *p); p++)
            if (*p == '*') out[n++] = '*';
        if (*p) out[n++] = *p;
        if (!*p) break;
    }
    out[n] = 0;
}

const char *host_words_mismatch(void)
{
    static char said[64];
    for (int w = 0; w < HW_COUNT; w++) {
        char purr[32];
        if (!texts[w][DIAG_HOST_PURR]) {
            snprintf(said, sizeof said, "%d/purr", w);
            return said;
        }
        conversions(texts[w][DIAG_HOST_PURR], purr, sizeof purr);
        for (int h = 0; h < COLUMNS; h++) {
            if (!texts[w][h]) continue;
            char own[32];
            conversions(texts[w][h], own, sizeof own);
            if (strncmp(own, purr, strlen(own)) != 0) {
                snprintf(said, sizeof said, "%d/%d", w, h);
                return said;
            }
        }
    }
    return NULL;
}
