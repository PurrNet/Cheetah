#pragma once

// Simulated Unreal C++ made Purr: a project's headers and sources are read here, with no Unreal
// and no C++ compiler, and what of them is the match's is written as the Purr purrc compiles.

#include "../src/common.h"

// What a project's `sources` (their paths and text, which diagnostics show) become: the Purr in `purr`, and in `map` a line
// for each of its lines C++ wrote, and what C++ calls each of its functions. Into `fields` each UPROPERTY the match holds,
// `class or struct<TAB>its name<TAB>its name in Purr`, which is what a level's Actors are written by,
// each class whose prefab, Class_<its name>, the Purr asks for, `class<TAB>its name<TAB>it and its bases, a base first,
// by spaces`, and each method this machine hears an event with, `on<TAB>class<TAB>method<TAB>event<TAB>Verified or Predicted<TAB>
// Owned or Every`. Into `asks` what code asks of an Animation Blueprint, each with the C++ line that does, for the editor's
// bake: apart, as a line's number is none of the game's data (compiler/cli/edits.c, unlike). False when an error was said (diag_error_rule).
typedef struct unreal_match {
    sb purr, map, fields, asks;
} unreal_match;

// What the project says of its game, by its settings and its level (`purr unreal`'s own flags)
typedef struct unreal_game {
    const char *title;
    const char *level;   // The name of the one the match begins in, with no path
    float gravity;       // The World Settings', in cm/s2
    float top_spin;      // Project Settings > Physics > Max Angular Velocity, in degrees a second
    bool physics;        // The level has bodies, whether or not the code names one
    bool attached;       // ...and Actors attached to one another
    bool level_parents;  // ...and some to one that isn't in the match, while the code asks for a place on what it's attached to
    bool animator;       // ...and an animator, as one a Blueprint alone sets
    bool life_spans;     // Some have an InitialLifeSpan
    bool centered;       // Some have a body with a CenterOfMassOffset
    bool avoids;         // ...and some a Purr Character Movement with Use RVOAvoidance
    bool obstacles;      // Some cut the NavMeshes it finds paths over: a Dynamic Obstacle, a Nav Modifier
    bool links;          // ...and some have links from one part of them to another: a Nav Link Proxy, a Nav Link component
    bool constraints;    // One that code spawns is held by a Physics Constraint of its class's
    int tick_rate, max_players;
    int timeout;         // Seconds a silent player stays
    const char *late_joiners; // How a player joins a Consensus match under way, a member of Purr's LateJoiners. NULL for Checked,
    int late_join_limit;      // its default, and the seconds that may take then
    bool host_migration;
    bool owners_alone;   // An Actor's owner isn't given to those attached to it
    float max_rewind;    // Seconds, 0 for none
    const char *prediction; // How clients keep up, a member of Purr's Prediction. NULL for Rollback, its default
    float prediction_range; // ...and how far from its player a client predicts, in cm. 0 for everything
    bool late_inputs;    // Players don't hear each other's inputs before their ticks
    long long objects;   // The collision channels that are kinds of object, a bit each: the rest are for traces
    int own;             // How many of the sources are the project's. The rest are the plugin's simulated classes, which the
    const char *const *asked; // match has where its own code uses one, or a level does, which names it here
    int asked_count;
} unreal_game;

bool unreal_lower(source *sources, int count, const unreal_game *game, unreal_match *made);
