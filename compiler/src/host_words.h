// A core diagnostic in the words of the language the developer wrote: the front end that lowered a file to Purr is its
// host (diag_host_of, common.h), and a message this table has for that host is said in place of Purr's own.
#ifndef PURR_HOST_WORDS_H
#define PURR_HOST_WORDS_H

#include <stdbool.h>
#include <stddef.h>

#include "common.h"

// One message each, said in every host's words. Every host's text takes the same printf arguments as Purr's, in the
// same order, or the first few of them (purrc_host_words checks it); a note that is "" for a host isn't said there.
typedef enum host_word {
    HW_PARAM_READ_ONLY,      // A parameter assigned: (int, const char *) its name, STR_ARG
    HW_PARAM_COPY_NOTE,      // ...of a function, its note: (int, const char *, int, const char *) type, name
    HW_EVENT_READ_ONLY_NOTE, // ...of an event or command handler, its note: (const char *) "a command"/"an event"
    HW_THROUGH_NEVER,        // A component reached through a reference of another no entity has with it: (%s, %s)
    HW_THROUGH_NEVER_NOTE,   // ...its note: (%s, %s, %s) the reference's, the component's, the reference's
    HW_HANDLER_UNSENT,       // A handler of an event nothing sends: (int, const char *, int, const char *) STR_ARG of the
                             // event, of the handler
    HW_EVENT_UNSENT,         // An event nothing sends, that only another program hears (purrc --embed): (int, const char *)
    HW_UNSENT_NOTE,          // ...either's note: (int, const char *) the event's name
    HW_STATE_TWICE,          // A machine's state given twice: (int, const char *) the enum's member
    HW_STATE_SAME_VALUE,     // ...or two of one value: (int, const char *, int, const char *) this one, the one before
    HW_MACHINE_EMPTY,        // A machine with no states: (int, const char *) its name, state_form_name
    HW_MACHINE_NEVER_RUN,    // One that's restarted or read and never run: (int, const char *) its name
    HW_MACHINE_RUN_NOTE,     // ...its note, and a tree's: (int, const char *) its name
    HW_TREE_NEVER_RUN,       // A tree that's reset and never run: (int, const char *) its name
    HW_TREE_NO_CHILD,        // A Selector or Sequence of nothing: (const char *) which, host_method_name
    HW_TREE_ONE_CHILD,       // An Inverter, Succeeder, Repeat or Cooldown of none or several: (const char *) which
    HW_THREAD_EDIT,          // A change of another entity's component that keeps its method on one thread: (const char *) the
                             // component, the method, the component. "" where the front end says its own of it (`.purr.hints`)
    HW_THREAD_EDIT_GRAPH,    // ...where the component's code is a graph (an Unreal Blueprint)
    HW_GIVEN_SAMPLE,         // An input's sampling reaching the match: (int, const char *) the input's name, (const char *)
                             // what's needed
    HW_GIVEN_SAMPLE_NOTE,    // ...its note
    HW_GIVEN_SANITIZE,       // ...its Sanitize or Extrapolate, which has the input's fields alone: the same
    HW_GIVEN_OWNERS,         // A method called on another object, which uses its owner's input or view time: (int, const char *)
                             // its name, (const char *) what
    HW_GIVEN_OWNERS_NOTE,    // ...its note
    HW_GIVEN_WORKER,         // A worker calling what needs the match: (int, const char *) the worker's name, (const char *) what
    HW_GIVEN_WORKER_NOTE,    // ...its note
    HW_GIVEN_INPUT_TASK,     // A task calling what uses the player's input: (int, const char *) what it calls, const char * what of theirs, (int, const char *) its name
    HW_GIVEN_INPUT_EACH,     // ...and a handler run for every object of its class at once: the same
    HW_GIVEN_INPUT_NOTE,     // ...their note
    HW_WORKER_ACTS,          // What a worker, or a function it calls, does to the match: (int, const char *) the worker's name
    HW_WORKER_ACTS_NOTE,     // ...its note
    HW_WORKER_ROLLS,         // A worker that uses the match's random numbers, itself or through a call: its name
    HW_WORKER_ROLLS_NOTE,    // ...its note
    HW_LOCAL_EVENT_TAKES,    // A local event's handler using the match, which may not be there: (int, const char *) what of it
    HW_LOCAL_EVENT_QUERIES,  // ...going through its entities: (int, const char *) the component
    HW_LOCAL_EVENT_FIELD,    // ...a field of a singleton's: (int, const char *, int, const char *) the field, the singleton
    HW_LOCAL_EVENT_CALL,     // ...through a function: (int, const char *, int, const char *) it, the singleton
    HW_LOCAL_EVENT_NOTE,     // ...their note: no arguments
    HW_AWAITS_ITSELF,        // A task that waits for itself: (int, const char *) its name
    HW_AWAITS_ITSELF_NOTE,   // ...its note: no arguments
    HW_CHANGES_MATCH_NOTE,   // Local code that changes the match, its note: no arguments
    // A use of a reference nothing tested, that found nothing (untested.c), said as the game runs
    HW_MISSED,               // (%s, %s, %s, %s) the reference, its class, what the use gave, the fix
    HW_MISSED_OBJECT,        // ...of an object as such, no class of it: the same
    HW_MISSED_GAVE,          // ...where the reference is what a call gave: the same
    HW_MISSED_MADE,          // A line that sets what a new object is made with, and its prefab has none: (%s, %s, %s) the prefab, the class, the class
    HW_MISSED_NOUN,          // An object as the host calls one: no arguments
    HW_MISSED_SET,           // The fix where a field names it: (%s) the test
    HW_MISSED_FIRST,         // ...and where nothing in the editor does: (%s) the test
    HW_MISSED_TEST,          // The test, in a method that gives nothing: (%s) the reference
    HW_MISSED_TEST_LOOP,     // ...in a loop's body
    HW_MISSED_TEST_VALUE,    // ...in a method that gives a value
    HW_MISSED_TEST_TASK,     // ...in one that waits
    HW_PARENT,               // What an object is under, after its dot: no arguments
    HW_CHILD,                // ...and what is under it: (%s) which
    HW_LIST_COUNT,           // How many a list has, after its dot: no arguments
    HW_COPY_LIST,            // What to do where a second place can't have one: a list, an array, a map or a set
    HW_COPY_OBJECT,          // ...or an object, which no language but Purr has a call for
    HW_HAND_LIST,            // ...and where a call hands one over
    HW_HAND_OBJECT,
    HW_COUNT
} host_word;

// `w`'s text for `at`'s host, or Purr's where the host has none
const char *host_text(loc at, host_word w);
// `w` is a host_word, as an int: va_start takes no enum
void diag_error_host(loc at, int w, ...);
void diag_warning_host(loc at, int w, ...);
void diag_note_host(loc at, int w, ...); // Nothing where the host's text is ""

// A core type as `at`'s host names it, by its Purr name with its namespace ("Box2D.Body"): the host's, or `name`
// (the part after the namespace) where it has none. Into `out`, which it returns.
const char *host_type_name(loc at, const char *qualified, char *out, size_t room);
// ...as `host` does, into `out`: false where the table has no name for it
bool host_type_of(diag_host host, const char *qualified, char *out, size_t room);
// A prefab as `at`'s host names it, by its name in Purr: in Godot it is a scene, `Scene_pickups__coin_x2d_2` for
// res://pickups/coin-2.tscn (PurrLowerScene.prefab_of). Its own name in any other. Into `out`, which it returns
const char *host_prefab_name(loc at, const char *name, char *out, size_t room);
// `w`'s text for `host`, as host_text gives it for a place's
const char *host_text_in(diag_host host, host_word w);

// A method of the core's as `at`'s host spells it, by its Purr name: OnlyIf is only_if in GDScript, onlyIf in
// TypeScript. Into `out`, which it returns.
const char *host_method_name(loc at, const char *name, char *out, size_t room);

// A state machine or a behavior tree by the hidden field that keeps it: purrMachine_Mode is Mode, purrTree_Brain Brain
str state_form_name(str field);

// `message`, which purrc worked out of Purr, with the language's own types and math as `host` names them: 'float3' is a
// Vector3 in GDScript, an FVector in Unreal's C++, a Vec3 in TypeScript, 'List<int>' an Array[int], a TArray<int32>, an
// i32[]. Malloc'd, or NULL where nothing in it is named otherwise there (or the host names them as Purr does).
char *host_language(diag_host host, const char *message);

// For purrc_host_words: the first text whose arguments aren't Purr's (or their first few), as "word/host", or NULL
const char *host_words_mismatch(void);
// For purrc_host_words: `w`'s text for `host` as the table has it, NULL for none
const char *host_text_of(diag_host host, host_word w);

#endif
