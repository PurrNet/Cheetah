#pragma once

#include "ast.h"

// Entities the code running has just spawned.
//
// A Spawn is made at the tick's end, with the tick's other changes: until then the entity has a handle and no row, so no
// system, query or event finds it. The code that spawned it does: for the rest of its run, a World call on the entity
// reads and changes what it will start with, where the Spawn waits in the queue (purr_made_run, purr/jobs.h). So
//
//     var ball = Spawn(BallPrefab);
//     world.Edit<Body>(ball, body) { body.linearVelocity = away; }
//
// spawns a ball that moves away, as it would had the Spawn said so. A run is one of a system, a view or a handler, for
// one entity where it's per entity, with the functions it calls; and of a task, from one wait to the next.
//
// Looking in the queue is only for a World call whose entity can be such a one, in code that a run that spawns gets to.
// This finds those, by following the handles a run's Spawns give through its locals, fields, parameters and what its
// functions return, and marks them:
//
// - expr.made: a World call that looks in the queue where its entity has no row
// - decl.made_looked: a component such a call asks for. expr.made_through: a change through an Entity<T> of one the run made
// - decl.made_started: an async function a run can start for one. Its first step, up to where it waits, is the run's: it has
//   the entity's components from where the Spawn waits
// - decl.made_run: a system, a view, a handler or an async function whose runs say where their Spawns start
// - decl.made_in: code such a run gets to, itself among it. decl.sees_made: ...that makes such a call, itself or in what it
//   calls. The queue is the run's thread's, so its loops that do go on that thread, and a system that does puts none of
//   its changes off
//
// Some of what an entity starts as is worked out as it's made: a body is where its Transform has it. A [Made] function says
// that (decl.made_by), the EarlySpawned handler calls it, and a look at the component runs it first, so both find the same.
//
// One it puts under another is there at once too: after what that has under it already, in the order they were put there.
// An entity that has a row is put under another when the tick's changes are done, but where the other is a made one: that
// has it at once, and what it was under doesn't.
//
// What the code adds to an entity waits in the queue the same way, and the code finds it there for the rest of its run
// (made_adds.inc). What a World call of the run sees of an entity is what the entity has once the tick's changes are done:
//
//     this.Add(Shield { power = 7 });
//     if (world.Has<Shield>(this)) ... // true
//
// the last value added, whether the entity had one or not, and nothing where the code took it away again. A Remove of what
// the code didn't add, and a Destroy, are seen when the tick's changes are done. What a [Made] function says is for a
// spawned entity: an Add says all of its value itself. A component that is [TickEnd] stays as it was for the code that
// adds it too.
//
// - expr.added: a call that asks the queue for that. decl.added_looked, added_through, added_changing: of which components
// - decl.sees_added: code that makes such a call, itself or in what it calls. stmt.adds_beyond: a foreach over a query one
//   step of which can ask for what the code before it or another step added, so its steps go in order, on the run's thread
//
// A handle it loses track of finds nothing, as one of an entity that's gone. So it follows more than can happen, never
// less: a field is made where any such field may be. What a prefab puts under an entity is made with it, so a field its
// text names one in (field.names_part) gives a made one, of a made entity.
void find_made(program *prog);

// Whether a call can run the [Made] function of what it looks at, and that takes `comp` of other entities
bool made_look_reads(const expr *e, const decl *comp);

// ...or that of the entity it looks at too: a change of either changes what the call gives
bool made_look_goes_by(const expr *e, const decl *comp);

// Whether a call asks for what is under an entity
bool looks_under(const expr *e);

// ...or what one that has a row is under or has under it, where a run can have changed that: it puts what it made under one
// (`beneath`), or one under what it made (`over`)
bool looks_moved(const expr *e, bool beneath, bool over);

// Where a statement of `code` can look at an entity the run made, itself or in what it calls: the first such call, or NULL
const expr *sees_made_in(const decl *code, const stmt *s);

// ...or ask for a component the run added
const expr *sees_added_in(const decl *code, const stmt *s);

// Whether a call asks for a change of an entity, which is done with the tick's others
bool changes_entity(const expr *e);
