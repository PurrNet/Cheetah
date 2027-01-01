// SPDX-FileCopyrightText: 2025 Erin Catto
// SPDX-License-Identifier: MIT

#pragma once

#include "arena_allocator.h"
#include "bitset.h"
#include "block_allocator.h"
#include "broad_phase.h"
#include "constraint_graph.h"
#include "id_pool.h"
#include "name_cache.h"

#include "box3d/types.h"

#define B3_DEBUG_POINT_CAPACITY 64
#define B3_DEBUG_LINE_CAPACITY 64

typedef struct b3Body b3Body;
typedef struct b3Recording b3Recording;
typedef struct b3Contact b3Contact;
typedef struct b3Island b3Island;
typedef struct b3Joint b3Joint;
typedef struct b3Sensor b3Sensor;
typedef struct b3SensorTaskContext b3SensorTaskContext;
typedef struct b3SensorHit b3SensorHit;
typedef struct b3Shape b3Shape;
typedef struct b3SolverSet b3SolverSet;

b3DeclareArray( b3BlockAllocator );
b3DeclareArray( b3Body );
b3DeclareArray( b3SolverSet );
b3DeclareArray( b3Joint );
b3DeclareArray( b3Contact );
b3DeclareArray( b3Island );
b3DeclareArray( b3AABB );
b3DeclareArray( b3Shape );
b3DeclareArray( b3Sensor );
b3DeclareArray( b3SensorTaskContext );
b3DeclareArray( b3SensorHit );
b3DeclareArray( b3BodyMoveEvent );
b3DeclareArray( b3SensorBeginTouchEvent );
b3DeclareArray( b3ContactBeginTouchEvent );
b3DeclareArray( b3SensorEndTouchEvent );
b3DeclareArray( b3ContactEndTouchEvent );
b3DeclareArray( b3ContactHitEvent );
b3DeclareArray( b3JointEvent );

enum b3SetType
{
	b3_staticSet = 0,
	b3_disabledSet = 1,
	b3_awakeSet = 2,
	b3_firstSleepingSet = 3,
};

typedef struct b3DebugPoint
{
	b3Pos p;
	int label;
	float value;
	b3HexColor color;
} b3DebugPoint;

typedef struct b3DebugLine
{
	b3Pos p1, p2;
	int label;
	b3HexColor color;
} b3DebugLine;

// Per thread task storage
typedef struct b3TaskContext
{
	b3Arena arena;

	// Collect per thread sensor continuous hit events.
	b3Array( b3SensorHit ) sensorHits;

	// Broad-phase pairs.
	b3Array( uint64_t ) pairKeys;

	// These bits align with the b3ConstraintGraph::contactBlocks and signal a change in contact status
	b3BitSet contactStateBitSet;

	// These bits align with the joint id capacity and signal a change in contact status
	b3BitSet jointStateBitSet;

	// These bits align with the contact id capacity and signal a hit event.
	b3BitSet hitEventBitSet;

	// Fast-path flag: true when this worker set at least one bit in hitEventBitSet this step.
	bool hasHitEvents;

	// Used to put islands to sleep
	b3BitSet awakeIslandBitSet;

	// Per worker split island candidate
	float splitSleepTime;
	int splitIslandId;

	// Profiling
	int satCallCount;
	int satCacheHitCount;
	int distanceIterations;
	int pushBackIterations;
	int rootIterations;

	// Number of contacts recycled this step (collide pass).
	int recycledContactCount;

	b3DebugPoint points[B3_DEBUG_POINT_CAPACITY];
	int pointCount;

	b3DebugLine lines[B3_DEBUG_LINE_CAPACITY];
	int lineCount;

	int manifoldCounts[B3_CONTACT_MANIFOLD_COUNT_BUCKETS];

	// Purr: how many bodies this step left without a number for their motion, by worker, and after the step in the
	// first worker's the count of them all, with the first of them (b3World_GetUnstableBody)
	int unstableCount;
	int unstableBodyId;

	// Prevent false sharing
	char cacheLine[64];
} b3TaskContext;

b3DeclareArray( b3TaskContext );

// Purr: which of a world's bodies, shapes and contacts may differ from what its last image has of them (see
// ../CHANGES.md, and b3World_GetSnapshotParts in world_snapshot.c), so that the next image writes those and no
// others. A bit each, by id.
typedef struct b3SnapSet
{
	uint64_t* bits;
	int blockCount;
} b3SnapSet;

#define B3_SNAP_TRACK_SECTIONS 17

typedef struct b3SnapTrack
{
	// The sets say everything that may have changed since the last image. Not so until an image in
	// sections was taken, after a restore, and after anything was done to the world that the sets
	// don't follow: then the next image is written whole.
	bool sparse;

	b3SnapSet bodies;
	b3SnapSet shapes;
	b3SnapSet contacts;

	// The last image: where its sections were, how big each was, and how many bodies, shapes and
	// contacts it had room for
	int bases[B3_SNAP_TRACK_SECTIONS];
	int sizes[B3_SNAP_TRACK_SECTIONS];
	int bodyCount;
	int shapeCount;
	int contactCount;

	// One body in this many can be awake for an image to be written in parts, or 0 for the usual share
	// (b3World_SetSnapshotAwakeShare)
	int awakeShare;

	// Something was done to a sleeping set, or to the pairs, since the last image. Nothing writes these
	// but what says so (b3SnapTouchSleepingSet, b3SnapTouchPairs): the step leaves what's asleep alone,
	// and a pair comes and goes with its contact. An image in parts leaves out the one that wasn't touched.
	bool setsTouched;
	bool pairsTouched;

	// ...and which sleeping sets, by index: a resident commit marks those, with their islands, and not the
	// others (b3World_TouchChanged)
	b3SnapSet sets;

	// The awake set lost a body since the last commit: then it marks the awake set's bodies and their
	// states to the arrays' capacity, where they may have been written past where they end now; else to
	// their count, as they only grew
	bool awakeShrunk;

	// How many shapes had a material array of their own, or were a mesh, a height field or a compound,
	// when an image was last written whole. Only those, and the contacts they're in, have more in an
	// image than the room every shape and every contact takes, and none can come while the sets are
	// followed (b3CreateShapeInternal), so an image in parts looks for none when there were none.
	int oddShapeCount;

	// What b3World_GetSnapshotParts hands out, kept from one image to the next (b3SnapParts)
	void* parts;

	// For a resident commit alone (b3World_TouchChanged), since the last one: what was written of what never
	// moves, which a level is mostly made of and a step leaves alone. An image writes all of it every time and
	// reads none of these.
	//
	// An array of these that grew since is another allocation, which the arena marks whole as it hands it
	// out (the bridge's allocator): none of what follows is asked of that.
	//
	// The records the static set has of its bodies that were written, from the lowest to above the highest
	// (b3SnapTouchSim says each)
	int staticSimLow;
	int staticSimHigh;

	// ...how many times the static set was said to be written (b3SnapTouchSleepingSet), and how many times
	// which record of it: where the two differ something wrote the set and didn't say which record, and a
	// commit marks them all
	int staticSaid;
	int staticSimsSaid;

	// The tree of what never moves was built again, all of it (b3SnapTouchStaticTree). What a proxy made in
	// it, taken out or moved writes, and the clearing of those marks by the step that found their pairs, is
	// said node by node where it's written, from when whoever writes says it's about to until the next commit
	// (b3SnapTouchProxyType; dynamic_tree.c, b3_saidTree)
	bool staticTreeTouched;
} b3SnapTrack;

// The world struct manages all physics entities, dynamic simulation,  and asynchronous queries.
// The world also contains efficient memory management facilities.
typedef struct b3World
{
	b3Stack stack;
	b3BroadPhase broadPhase;
	b3ConstraintGraph constraintGraph;

	// Manifold allocators have one allocator for each manifold count.
	b3Array( b3BlockAllocator ) manifoldAllocators;
	b3Mutex* manifoldAllocatorMutex;

	// The body id pool is used to allocate and recycle body ids. Body ids
	// provide a stable identifier for users, but incur caches misses when used
	// to access body data. Aligns with b3Body.
	b3IdPool bodyIdPool;

	// This is a sparse array that maps body ids to the body data
	// stored in solver sets. As sims move within a set or across set.
	// Indices come from id pool.
	b3Array( b3Body ) bodies;

	// Provides free list for solver sets.
	b3IdPool solverSetIdPool;

	// Solvers sets allow sims to be stored in contiguous arrays. The first
	// set is all static sims. The second set is active sims. The third set is disabled
	// sims. The remaining sets are sleeping islands.
	b3Array( b3SolverSet ) solverSets;

	// Used to create stable ids for joints
	b3IdPool jointIdPool;

	// This is a sparse array that maps joint ids to the joint data stored in the constraint graph
	// or in the solver sets.
	b3Array( b3Joint ) joints;

	// Used to create stable ids for contacts
	b3IdPool contactIdPool;

	// This is a sparse array that maps contact ids to the contact data stored in the constraint graph
	// or in the solver sets.
	b3Array( b3Contact ) contacts;

	// Used to create stable ids for islands
	b3IdPool islandIdPool;

	// This is a sparse array that maps island ids to the island data stored in the solver sets.
	b3Array( b3Island ) islands;

	b3IdPool shapeIdPool;

	// These are sparse arrays that point into the pools above
	b3Array( b3Shape ) shapes;

	// This follows the shape array and is split out for the hot path in the narrow phase.
	b3Array( b3AABB ) fatAABBs;

	// Compound shapes are static only, so only the broad-phase static pass can meet one. This
	// lets a world without compounds skip the shape type read in the pair batch.
	int compoundShapeCount;

	// Reference counted store of shared hull data keyed by content. Shapes hold a
	// pointer to the hull stored in the db. Type erased to avoid leaking the verstable map
	// type into this header.
	void* hullDatabase;

	// Purr: the geometry this world's images name, each once (b3SnapGeometry in world_snapshot.c). NULL
	// until an image is taken or restored.
	void* snapGeometry;

	// Name cache for shape and body names. This works with recording.
	b3NameCache names;

	// This is a dense array of sensor data.
	b3Array( b3Sensor ) sensors;

	// Per thread storage
	b3Array( b3TaskContext ) taskContexts;
	b3Array( b3SensorTaskContext ) sensorTaskContexts;

	b3Array( b3BodyMoveEvent ) bodyMoveEvents;
	b3Array( b3SensorBeginTouchEvent ) sensorBeginEvents;
	b3Array( b3ContactBeginTouchEvent ) contactBeginEvents;

	// End events are double buffered so that the user doesn't need to flush events
	b3Array( b3SensorEndTouchEvent ) sensorEndEvents[2];
	b3Array( b3ContactEndTouchEvent ) contactEndEvents[2];
	int endEventArrayIndex;

	b3Array( b3ContactHitEvent ) contactHitEvents;
	b3Array( b3JointEvent ) jointEvents;

	// Used to track debug draw
	b3BitSet debugBodySet;
	b3BitSet debugJointSet;
	b3BitSet debugContactSet;
	b3BitSet debugIslandSet;
	b3CreateDebugShapeCallback* createDebugShape;
	b3DestroyDebugShapeCallback* destroyDebugShape;
	void* userDebugShapeContext;

	// Id that is incremented every time step
	uint64_t stepIndex;

	// Identify islands for splitting as follows:
	// - I want to split islands so smaller islands can sleep
	// - when a body comes to rest and its sleep timer trips, I can look at the island and flag it for splitting
	//   if it has removed constraints
	// - islands that have removed constraints must be put split first because I don't want to wake bodies incorrectly
	// - otherwise I can use the awake islands that have bodies wanting to sleep as the splitting candidates
	// - if no bodies want to sleep then there is no reason to perform island splitting
	int splitIslandId;

	b3Vec3 gravity;
	float hitEventThreshold;
	float restitutionThreshold;
	int restitutionIterations;
	bool enableRestitutionPropagation;
	float maxLinearSpeed;
	float contactSpeed;
	float contactHertz;
	float contactDampingRatio;
	float contactRecycleDistance;

	b3FrictionCallback* frictionCallback;
	b3RestitutionCallback* restitutionCallback;

	uint16_t generation;

	b3Profile profile;
	int satCallCount;
	int satCacheHitCount;
	int manifoldCounts[B3_CONTACT_MANIFOLD_COUNT_BUCKETS];

	b3Capacity maxCapacity;

	b3PreSolveFcn* preSolveFcn;
	void* preSolveContext;

	b3CustomFilterFcn* customFilterFcn;
	void* customFilterContext;

	int workerCount;
	int simdWidth;
	b3EnqueueTaskCallback* enqueueTaskFcn;
	b3FinishTaskCallback* finishTaskFcn;
	void* userTaskContext;
	void* userTreeTask;

	struct b3Scheduler* scheduler;

	void* userData;

	// Non-NULL while a recording session is active. Set by b3World_StartRecording,
	// cleared by b3World_StopRecording. Hooks in mutators check this before writing.
	struct b3Recording* recording;

	// latest inverse sub-step
	float inv_h;

	// latest inverse full-step
	float inv_dt;

	int activeTaskCount;
	int taskCount;

	uint16_t worldId;

	bool enableSleep;

	// This indicates there is a world write operation in progress. This is for debugging and
	// not a real mutex. This should have minimal performance impact.
	bool locked;
	bool enableWarmStarting;
	bool enableContinuous;
	bool enableSpeculative;
	bool inUse;

	// Purr: what changed since the world's last image. Last, so that everything above is where upstream
	// has it.
	b3SnapTrack snapTrack;

	// Purr: some sleeping sets are held (b3World_HoldBodies), until the world is restored
	bool holding;

	// Purr: ...and one of them woke since: what's to be held is held again (b3World_IsHolding)
	bool heldWoke;

	// Purr: how shapes that don't say it themselves mix (b3World_SetMixing)
	uint32_t mixing;
} b3World;

// Purr: a body, a shape or a contact may be another than the world's last image has it (b3SnapTrack). Said
// wherever one is written that isn't an awake body's own: an awake body, its shapes and the contacts it's in
// are taken to have changed anyway, as the step writes them on its worker threads. These are only called
// from code that runs on one thread.
void b3SnapGrowSet( b3SnapSet* set, int blockCount );

static inline void b3SnapSetBit( b3SnapSet* set, int index )
{
	int block = index >> 6;
	if ( block >= set->blockCount )
	{
		b3SnapGrowSet( set, block + 1 );
	}
	set->bits[block] |= (uint64_t)1 << ( index & 63 );
}

static inline bool b3SnapHasBit( const b3SnapSet* set, int index )
{
	int block = index >> 6;
	return block < set->blockCount && ( set->bits[block] & ( (uint64_t)1 << ( index & 63 ) ) ) != 0;
}

static inline void b3SnapTouchBody( b3World* world, int bodyId )
{
	if ( world->snapTrack.sparse && bodyId >= 0 )
	{
		b3SnapSetBit( &world->snapTrack.bodies, bodyId );
	}
}

static inline void b3SnapTouchShape( b3World* world, int shapeId )
{
	if ( world->snapTrack.sparse && shapeId >= 0 )
	{
		b3SnapSetBit( &world->snapTrack.shapes, shapeId );
	}
}

static inline void b3SnapTouchContact( b3World* world, int contactId )
{
	if ( world->snapTrack.sparse && contactId >= 0 )
	{
		b3SnapSetBit( &world->snapTrack.contacts, contactId );
	}
}

// Purr: something was done that the sets don't follow: the next image is written whole
static inline void b3SnapTouchAll( b3World* world )
{
	world->snapTrack.sparse = false;
}

// Purr: something was written in a solver set, which matters when it's a sleeping one: a body's place or
// mass, a contact or an island taken out, the set made or destroyed
static inline void b3SnapTouchSleepingSet( b3World* world, int setIndex )
{
	if ( setIndex >= b3_firstSleepingSet )
	{
		world->snapTrack.setsTouched = true;
		b3SnapSetBit( &world->snapTrack.sets, setIndex );
	}
	else if ( setIndex == b3_staticSet )
	{
		// The static set too, for a resident commit, which marks it when this was said of it and not otherwise
		// (b3World_TouchChanged). An image writes it every time: setsTouched is the sleeping sets' alone.
		b3SnapSetBit( &world->snapTrack.sets, setIndex );
		world->snapTrack.staticSaid += 1;
	}
}

// Purr: the record a body's set has of it is written (b3BodySim), for a body that may be static: which of the
// static set's, so that a resident commit marks those and not the scenery's every one. Said with
// b3SnapTouchSleepingSet wherever such a record is written, once for each time that is: a commit that finds the
// static set said of more times than a record of it was marks them all.
static inline void b3SnapTouchSim( b3World* world, int setIndex, int localIndex )
{
	b3SnapTrack* track = &world->snapTrack;
	if ( setIndex != b3_staticSet || localIndex < 0 )
	{
		return;
	}
	track->staticSimsSaid += 1;
	if ( track->staticSimHigh <= track->staticSimLow )
	{
		track->staticSimLow = localIndex;
		track->staticSimHigh = localIndex + 1;
		return;
	}
	if ( localIndex < track->staticSimLow )
	{
		track->staticSimLow = localIndex;
	}
	if ( localIndex >= track->staticSimHigh )
	{
		track->staticSimHigh = localIndex + 1;
	}
}

// Purr: the tree of what never moves is written, all of it (b3SnapTrack.staticTreeTouched)
static inline void b3SnapTouchStaticTree( b3World* world )
{
	world->snapTrack.staticTreeTouched = true;
}

// Purr: the tree of what never moves is about to be written a node at a time, each of which is said as it's
// written from here on (dynamic_tree.c, b3_saidTree)
static inline void b3SnapSayStaticTree( b3World* world )
{
	b3DynamicTree_Say( world->broadPhase.trees + b3_staticBody );
}

// Purr: a proxy is made, taken out or moved in the tree its key names, or in the one of `type` for a proxy not
// made yet (B3_PROXY_TYPE; the static tree is tree 0): said before the broad phase is asked, by whoever asks it
// of a shape that may be static
static inline void b3SnapTouchProxyType( b3World* world, int type )
{
	if ( type == b3_staticBody )
	{
		b3SnapSayStaticTree( world );
	}
}

// Purr: a pair was added or removed
static inline void b3SnapTouchPairs( b3World* world )
{
	world->snapTrack.pairsTouched = true;
}

// Purr: a body, its shapes and every contact it's in
void b3SnapTouchBodyDeep( b3World* world, const b3Body* body );

// Purr: what a call does to the world, by the name its recording has: the sets follow the calls named here,
// through b3SnapTouchBody and the like where they write, and any other writes the next image whole. So a call
// nobody looked at costs an image, and can't make a wrong one.
void b3SnapNoteOp( b3World* world, int op );

b3World* b3GetUnlockedWorldFromId( b3WorldId id );
b3World* b3GetWorldFromId( b3WorldId id );

b3World* b3GetUnlockedWorld( int index );
b3World* b3GetWorld( int index );

void b3World_RebuildStaticTree( b3WorldId worldId );

void b3ValidateConnectivity( b3World* world );
void b3ValidateSolverSets( b3World* world );
void b3ValidateContacts( b3World* world );

// Register a hull in the world database, returning the owned shared copy. Identical hulls
// share one copy with a reference count. The input may be freed after this call.
const b3HullData* b3AddHullToDatabase( b3World* world, const b3HullData* src );

// Like b3AddHullToDatabase but takes ownership of a heap hull: inserted directly on a miss,
// freed on a hit. Avoids cloning data the caller already allocated.
const b3HullData* b3AddOwnedHullToDatabase( b3World* world, b3HullData* owned );

// Release a reference to a shared hull. The owned copy is freed when the count reaches zero.
void b3RemoveHullFromDatabase( b3World* world, const b3HullData* data );

static inline b3Manifold* b3AllocateManifolds( b3World* world, int count )
{
	if ( count == 0 )
	{
		return NULL;
	}

	int index = count - 1;

	// Need lock because this is called from the parallel narrow phase
	b3LockMutex( world->manifoldAllocatorMutex );
	int currentCount = world->manifoldAllocators.count;
	for ( int i = currentCount; i < count; ++i )
	{
		// Purr: no block before one is needed, and none larger than the most common contact's, of one manifold
		// (see ../CHANGES.md, Manifold blocks)
		b3BlockAllocator allocator =
			b3CreateBlockAllocator( ( i + 1 ) * sizeof( b3Manifold ), sizeof( b3Manifold ) << B3_BLOCK_EXPONENT );
		b3Array_Push( world->manifoldAllocators, allocator );
	}

	b3BlockAllocator* allocator = b3Array_Get( world->manifoldAllocators, index );
	b3Manifold* manifolds = (b3Manifold*)b3AllocateElement( allocator );
	b3UnlockMutex( world->manifoldAllocatorMutex );
	memset( manifolds, 0, count * sizeof( b3Manifold ) );
	return manifolds;
}

static inline void b3FreeManifolds( b3World* world, b3Manifold* manifolds, int count )
{
	if ( count == 0 )
	{
		return;
	}

	int index = count - 1;
	b3LockMutex( world->manifoldAllocatorMutex );
	b3BlockAllocator* allocator = b3Array_Get( world->manifoldAllocators, index );
	b3FreeElement( allocator, manifolds );
	b3UnlockMutex( world->manifoldAllocatorMutex );
}

// Purr: two values that touch made one, by the later of the two shapes' ways (b3MixingWay). There is one, not the usual
static inline float b3MixBy( uint32_t wayA, uint32_t wayB, float a, float b )
{
	switch ( wayA > wayB ? wayA : wayB )
	{
		case b3_mixAverage:
			return 0.5f * ( a + b );
		case b3_mixMinimum:
			return b3MinFloat( a, b );
		case b3_mixMultiply:
			return a * b;
		case b3_mixAdded:
			return b3MinFloat( a + b, 1.0f );
		case b3_mixOwn:
			return wayA != b3_mixOwn ? b : wayB != b3_mixOwn ? a : b3MaxFloat( a, b );
		case b3_mixTaken:
			return wayA == wayB ? 0.0f : b3ClampFloat( wayA == b3_mixTaken ? b - a : a - b, 0.0f, 1.0f );
		default:
			return b3MaxFloat( a, b );
	}
}

// Purr: a shape's way in this byte of its mixing, or else the world's
static inline uint32_t b3WayOf( uint32_t mixing, uint32_t worlds, int byte )
{
	uint32_t way = mixing >> byte & 0xFF;
	return way != b3_mixUsual ? way : worlds >> byte & 0xFF;
}

// Purr: the friction and the restitution of two shapes that touch: the callbacks', but where a shape or the world says how
// they mix
static inline void b3MixMaterials( const b3World* world, const b3SurfaceMaterial* a, const b3SurfaceMaterial* b, float* friction,
								   float* restitution )
{
	uint32_t wayA = b3WayOf( a->mixing, world->mixing, 0 ), wayB = b3WayOf( b->mixing, world->mixing, 0 );
	*friction = ( wayA | wayB ) != 0 ? b3MixBy( wayA, wayB, a->friction, b->friction )
									 : world->frictionCallback( a->friction, a->userMaterialId, b->friction, b->userMaterialId );
	wayA = b3WayOf( a->mixing, world->mixing, 8 );
	wayB = b3WayOf( b->mixing, world->mixing, 8 );
	*restitution = ( wayA | wayB ) != 0
					   ? b3MixBy( wayA, wayB, a->restitution, b->restitution )
					   : world->restitutionCallback( a->restitution, a->userMaterialId, b->restitution, b->userMaterialId );
}
