// SPDX-FileCopyrightText: 2025 Erin Catto
// SPDX-License-Identifier: MIT

#include "solver_set.h"

#include "body.h"
#include "constraint_graph.h"
#include "contact.h"
#include "island.h"
#include "joint.h"
#include "physics_world.h"
#include "box3d/box3d.h"

#include <string.h>

void b3DestroySolverSet( b3World* world, int setIndex )
{
	// Purr: (see b3SnapTrack)
	b3SnapTouchSleepingSet( world, setIndex );

	b3SolverSet* set = b3Array_Get( world->solverSets, setIndex );

	b3Array_Destroy( set->bodySims );
	b3Array_Destroy( set->bodyStates );
	b3Array_Destroy( set->contactIndices );
	b3Array_Destroy( set->jointSims );
	b3Array_Destroy( set->islandSims );

	b3FreeId( &world->solverSetIdPool, setIndex );
	*set = (b3SolverSet){ 0 };
	set->setIndex = B3_NULL_INDEX;
}

// Purr: the touching contacts a set's bodies, which are waking, have with ones that were awake already, which took them as
// static ones (b3World_HoldBodies)
static void b3FindHeldContacts( b3World* world, const b3SolverSet* set, int* contactIds )
{
	int count = 0;
	for ( int i = 0; i < set->bodySims.count; ++i )
	{
		int contactKey = world->bodies.data[set->bodySims.data[i].bodyId].headContactKey;
		while ( contactKey != B3_NULL_INDEX )
		{
			const b3Contact* contact = b3Array_Get( world->contacts, contactKey >> 1 );
			if ( contact->setIndex == b3_awakeSet && contact->colorIndex != B3_NULL_INDEX )
			{
				contactIds[count++] = contactKey >> 1;
			}
			contactKey = contact->edges[contactKey & 1].nextKey;
		}
	}
}

// Purr: ...which are between two awake bodies once the set woke. Each was in the awake one's island alone, in a color the
// held one may have another contact in: it's in the island of both from here on, and a color neither is in.
static void b3RelinkHeldContacts( b3World* world, const int* contactIds, int count )
{
	for ( int i = 0; i < count; ++i )
	{
		b3Contact* contact = b3Array_Get( world->contacts, contactIds[i] );
		b3SnapTouchContact( world, contactIds[i] );
		b3RemoveContactFromGraph( world, contact->edges[0].bodyId, contact->edges[1].bodyId, contact->colorIndex,
								  contact->localIndex, ( contact->flags & b3_simMeshContact ) != 0 );
		contact->colorIndex = B3_NULL_INDEX;
		b3UnlinkContact( world, contact );
		b3LinkContact( world, contact );
	}
	for ( int i = 0; i < count; ++i )
	{
		b3AddContactToGraph( world, b3Array_Get( world->contacts, contactIds[i] ) );
	}
}

// Purr: whether a joint is between two islands: one whose other body isn't dynamic and stayed awake as this one was held
static inline bool b3IsPartedJoint( b3World* world, const b3Joint* joint )
{
	int islandIdA = world->bodies.data[joint->edges[0].bodyId].islandId;
	int islandIdB = world->bodies.data[joint->edges[1].bodyId].islandId;
	return joint->islandId != B3_NULL_INDEX && islandIdA != B3_NULL_INDEX && islandIdB != B3_NULL_INDEX && islandIdA != islandIdB;
}

// Purr: ...which makes them one island again, as the joint did when it was made. The bodies that woke are the awake
// set's `count` from `first` on.
static void b3RelinkHeldJoints( b3World* world, int first, int count )
{
	for ( int i = 0; i < count; ++i )
	{
		// Linking wakes the other body where it fell asleep since, whose bodies come after these
		int bodyId = world->solverSets.data[b3_awakeSet].bodySims.data[first + i].bodyId;
		int jointKey = world->bodies.data[bodyId].headJointKey;
		while ( jointKey != B3_NULL_INDEX )
		{
			b3Joint* joint = b3Array_Get( world->joints, jointKey >> 1 );
			jointKey = joint->edges[jointKey & 1].nextKey;
			if ( b3IsPartedJoint( world, joint ) )
			{
				b3UnlinkJoint( world, joint );
				b3LinkJoint( world, joint );
			}
		}
	}
}

// Wake a solver set. Does not merge islands.
// Contacts can be in several places:
// 1. non-touching contacts in the disabled set
// 2. non-touching contacts already in the awake set
// 3. touching contacts in the sleeping set
// This handles contact types 1 and 3. Type 2 doesn't need any action.
void b3WakeSolverSet( b3World* world, int setIndex )
{
	B3_ASSERT( setIndex >= b3_firstSleepingSet );
	b3SolverSet* set = b3Array_Get( world->solverSets, setIndex );
	b3SolverSet* awakeSet = b3Array_Get( world->solverSets, b3_awakeSet );
	b3SolverSet* disabledSet = b3Array_Get( world->solverSets, b3_disabledSet );

	// Purr: how many contacts its bodies have with awake ones that took them as static ones (b3World_HoldBodies)
	int heldCount = 0;

	// Purr: where the bodies that wake come in the awake set, and how many joints they have with one of another island
	int firstWoken = awakeSet->bodySims.count;
	int wokenCount = set->bodySims.count;
	int partedJoints = 0;

	b3Body* bodies = world->bodies.data;

	int bodyCount = set->bodySims.count;
	for ( int i = 0; i < bodyCount; ++i )
	{
		b3BodySim* simSrc = set->bodySims.data + i;

		b3Body* body = bodies + simSrc->bodyId;
		B3_ASSERT( body->setIndex == setIndex );

		// Purr: a body that wakes, with its shapes and its contacts. It's awake at the next image unless it
		// goes before then, and either way it was written here (see b3SnapTrack)
		b3SnapTouchBodyDeep( world, body );

		body->setIndex = b3_awakeSet;
		body->localIndex = awakeSet->bodySims.count;

		// Reset sleep timer
		body->sleepTime = 0.0f;

		b3BodySim* simDst = b3Array_Emplace( awakeSet->bodySims );
		memcpy( simDst, simSrc, sizeof( b3BodySim ) );

		b3BodyState* state = b3Array_Emplace( awakeSet->bodyStates );
		*state = b3_identityBodyState;
		state->flags = body->flags;

		// Move non-touching contacts from disabled set to awake set.
		int encodedBodySimIndex = body->localIndex;
		int contactKey = body->headContactKey;
		while ( contactKey != B3_NULL_INDEX )
		{
			int edgeIndex = contactKey & 1;
			int contactId = contactKey >> 1;

			b3Contact* contact = b3Array_Get( world->contacts, contactId );
			contactKey = contact->edges[edgeIndex].nextKey;

			if ( contact->setIndex != b3_disabledSet )
			{
				B3_ASSERT( contact->setIndex == b3_awakeSet || contact->setIndex == setIndex );

				// If this contact is awake but not touching I need to fixup the body sim index here.
				if ( contact->setIndex == b3_awakeSet )
				{
					// Purr: one that touches, whose other body was awake as this one was held, is linked anew
					heldCount += contact->colorIndex != B3_NULL_INDEX ? 1 : 0;
					if ( edgeIndex == 0 )
					{
						contact->encodedBodySimA = encodedBodySimIndex;
					}
					else
					{
						contact->encodedBodySimB = encodedBodySimIndex;
					}
				}

				continue;
			}

			int localIndex = contact->localIndex;

			B3_ASSERT( 0 <= localIndex && localIndex < disabledSet->contactIndices.count );
			B3_ASSERT( disabledSet->contactIndices.data[localIndex] == contactId );

			B3_ASSERT( ( contact->flags & b3_contactTouchingFlag ) == 0 && contact->manifoldCount == 0 );

			contact->setIndex = b3_awakeSet;
			contact->localIndex = awakeSet->contactIndices.count;
			b3Array_Push( awakeSet->contactIndices, contactId );

			if ( edgeIndex == 0 )
			{
				contact->encodedBodySimA = encodedBodySimIndex;
			}
			else
			{
				contact->encodedBodySimB = encodedBodySimIndex;
			}

			int movedLocalIndex = b3Array_RemoveSwap( disabledSet->contactIndices, localIndex );
			if ( movedLocalIndex != B3_NULL_INDEX )
			{
				// fix moved element
				int movedContactIndex = disabledSet->contactIndices.data[localIndex];
				b3Contact* movedContact = b3Array_Get( world->contacts, movedContactIndex );
				B3_ASSERT( movedContact->localIndex == movedLocalIndex );
				movedContact->localIndex = localIndex;
				// Purr: any contact between two sleeping bodies, anywhere in the world
				b3SnapTouchContact( world, movedContactIndex );
			}
		}
	}

	int* heldContacts = NULL;
	if ( heldCount > 0 )
	{
		heldContacts = b3AllocScratch( (size_t)heldCount * sizeof( int ) );
		b3FindHeldContacts( world, set, heldContacts );
	}

	// Transfer touching contacts from sleeping set to constraint graph.
	{
		int contactCount = set->contactIndices.count;
		for ( int i = 0; i < contactCount; ++i )
		{
			int contactIndex = set->contactIndices.data[i];
			b3Contact* contact = b3Array_Get( world->contacts, contactIndex );
			B3_ASSERT( contact->flags & b3_contactTouchingFlag );
			B3_ASSERT( contact->flags & b3_simTouchingFlag );
			B3_ASSERT( contact->setIndex == setIndex );
			b3AddContactToGraph( world, contact );
			contact->setIndex = b3_awakeSet;
		}
	}

	// transfer joints from sleeping set to awake set
	{
		int jointCount = set->jointSims.count;
		for ( int i = 0; i < jointCount; ++i )
		{
			b3JointSim* jointSim = set->jointSims.data + i;
			b3Joint* joint = b3Array_Get( world->joints, jointSim->jointId );
			B3_ASSERT( joint->setIndex == setIndex );
			b3AddJointToGraph( world, jointSim, joint );
			joint->setIndex = b3_awakeSet;
			partedJoints += b3IsPartedJoint( world, joint ) ? 1 : 0;
		}
	}

	// transfer island from sleeping set to awake set
	// Usually a sleeping set has only one island, but it is possible
	// that joints are created between sleeping islands and they
	// are moved to the same sleeping set.
	{
		int islandCount = set->islandSims.count;
		for ( int i = 0; i < islandCount; ++i )
		{
			b3IslandSim* islandSrc = set->islandSims.data + i;
			b3Island* island = b3Array_Get( world->islands, islandSrc->islandId );
			island->setIndex = b3_awakeSet;
			island->localIndex = awakeSet->islandSims.count;
			b3IslandSim* islandDst = b3Array_Emplace( awakeSet->islandSims );
			memcpy( islandDst, islandSrc, sizeof( b3IslandSim ) );
		}
	}

	// destroy the sleeping set
	// Purr: a held one that woke is held again (b3World_IsHolding)
	world->heldWoke |= set->held;
	b3DestroySolverSet( world, setIndex );

	if ( heldCount > 0 )
	{
		b3RelinkHeldContacts( world, heldContacts, heldCount );
		b3FreeScratch( heldContacts, (size_t)heldCount * sizeof( int ) );
	}
	if ( partedJoints > 0 )
	{
		b3RelinkHeldJoints( world, firstWoken, wokenCount );
	}
}

static void b3SleepIsland( b3World* world, int islandId );

void b3TrySleepIsland( b3World* world, int islandId )
{
	b3Island* island = b3Array_Get( world->islands, islandId );
	B3_ASSERT( island->setIndex == b3_awakeSet );

	// Cannot put an island to sleep while it has a pending split and more than one body.
	if ( island->constraintRemoveCount > 0 && island->bodies.count > 1 )
	{
		return;
	}

	// Purr: nor while it touches a held body (b3World_HoldBodies), whose set is another
	if ( world->holding )
	{
		for ( int i = 0; i < island->contacts.count; ++i )
		{
			b3ContactLink* link = island->contacts.data + i;
			if ( b3IsHeldBody( world, b3Array_Get( world->bodies, link->bodyIdA ) ) ||
				 b3IsHeldBody( world, b3Array_Get( world->bodies, link->bodyIdB ) ) )
			{
				return;
			}
		}
	}

	b3SleepIsland( world, islandId );
}

// Purr: puts an awake island to sleep as it is, apart from whether it may (b3TrySleepIsland)
static void b3SleepIsland( b3World* world, int islandId )
{
	b3Island* island = b3Array_Get( world->islands, islandId );

	// island is sleeping
	// - create new sleeping solver set
	// - move island to sleeping solver set
	// - identify non-touching contacts that should move to sleeping solver set or disabled set
	// - remove old island
	// - fix island
	int sleepSetId = b3AllocId( &world->solverSetIdPool );
	if ( sleepSetId == world->solverSets.count )
	{
		b3SolverSet set = { 0 };
		set.setIndex = B3_NULL_INDEX;
		b3Array_Push( world->solverSets, set );
	}

	b3SolverSet* sleepSet = b3Array_Get( world->solverSets, sleepSetId );
	*sleepSet = (b3SolverSet){ 0 };

	// Purr: a new sleeping set (see b3SnapTrack)
	b3SnapTouchSleepingSet( world, sleepSetId );

	// grab awake set after creating the sleep set because the solver set array may have been resized
	b3SolverSet* awakeSet = b3Array_Get( world->solverSets, b3_awakeSet );
	b3SolverSet* disabledSet = b3Array_Get( world->solverSets, b3_disabledSet );
	B3_ASSERT( 0 <= island->localIndex && island->localIndex < awakeSet->islandSims.count );

	sleepSet->setIndex = sleepSetId;
	b3Array_Reserve( sleepSet->bodySims, island->bodies.count );
	b3Array_Reserve( sleepSet->contactIndices, island->contacts.count );
	b3Array_Reserve( sleepSet->jointSims, island->joints.count );

	// move awake bodies to sleeping set
	// this shuffles around bodies in the awake set
	{
		for ( int i = 0; i < island->bodies.count; ++i )
		{
			int bodyId = island->bodies.data[i];
			b3Body* body = b3Array_Get( world->bodies, bodyId );
			B3_ASSERT( body->setIndex == b3_awakeSet );
			B3_ASSERT( body->islandId == islandId );
			B3_ASSERT( body->islandIndex == i );

			// Purr: a body that falls asleep, with its shapes and its contacts: it isn't awake at the next
			// image, and it's written here (see b3SnapTrack)
			b3SnapTouchBodyDeep( world, body );

			// Update the body move event to indicate this body fell asleep
			// It could happen the body is forced asleep before it ever moves.
			if ( body->bodyMoveIndex != B3_NULL_INDEX )
			{
				// Purr: only where the world still has the event. A world that was made from an image has
				// none of its last step's (b3World_Restore clears them), and a body in the image still says
				// which was its own: upstream looks it up regardless, which is a write past the events when
				// a body is put to sleep (b3Body_SetAwake) before such a world's first step. The body says
				// it has none from here on either way, so its bytes in the next image are the same.
				if ( body->bodyMoveIndex < world->bodyMoveEvents.count )
				{
					b3BodyMoveEvent* moveEvent = world->bodyMoveEvents.data + body->bodyMoveIndex;
					if ( moveEvent->bodyId.index1 - 1 == bodyId && moveEvent->bodyId.generation == body->generation )
					{
						moveEvent->fellAsleep = true;
					}
				}
				body->bodyMoveIndex = B3_NULL_INDEX;
			}

			int awakeBodyIndex = body->localIndex;
			b3BodySim* awakeSim = b3Array_Get( awakeSet->bodySims, awakeBodyIndex );

			// move body sim to sleep set
			int sleepBodyIndex = sleepSet->bodySims.count;
			b3BodySim* sleepBodySim = b3Array_Emplace( sleepSet->bodySims );
			memcpy( sleepBodySim, awakeSim, sizeof( b3BodySim ) );

			// Purr: the awake set has a body fewer (see b3SnapTrack)
			world->snapTrack.awakeShrunk = true;
			int movedIndex = b3Array_RemoveSwap( awakeSet->bodySims, awakeBodyIndex );
			if ( movedIndex != B3_NULL_INDEX )
			{
				// fix local index on moved element
				b3BodySim* movedSim = awakeSet->bodySims.data + awakeBodyIndex;
				int movedId = movedSim->bodyId;
				b3Body* movedBody = b3Array_Get( world->bodies, movedId );
				B3_ASSERT( movedBody->localIndex == movedIndex );
				movedBody->localIndex = awakeBodyIndex;
				// Purr: another awake body (see b3SnapTrack)
				b3SnapTouchBody( world, movedId );

				if ( movedBody->islandId != islandId )
				{
					b3RefreshBodyContactIndices( world, movedBody );
				}
			}

			// destroy state, no need to clone
			b3Array_RemoveSwap( awakeSet->bodyStates, awakeBodyIndex );

			body->setIndex = sleepSetId;
			body->localIndex = sleepBodyIndex;

			// Move non-touching contacts to the disabled set.
			// Non-touching contacts may exist between sleeping islands and there is no clear ownership.
			int contactKey = body->headContactKey;
			while ( contactKey != B3_NULL_INDEX )
			{
				int contactId = contactKey >> 1;
				int edgeIndex = contactKey & 1;

				b3Contact* contact = b3Array_Get( world->contacts, contactId );

				B3_ASSERT( contact->setIndex == b3_awakeSet );

				contactKey = contact->edges[edgeIndex].nextKey;

				if ( contact->colorIndex != B3_NULL_INDEX )
				{
					// contact is touching and will be moved separately
					B3_ASSERT( ( contact->flags & b3_contactTouchingFlag ) != 0 );

					// Purr: but one of another island's, whose body stays awake as this one is held
					// (b3World_HoldBodies): the solver takes this one as a body that doesn't move
					if ( contact->islandId != islandId )
					{
						if ( edgeIndex == 0 )
						{
							contact->encodedBodySimA = B3_NULL_INDEX;
						}
						else
						{
							contact->encodedBodySimB = B3_NULL_INDEX;
						}
					}
					continue;
				}

				if ( edgeIndex == 0 )
				{
					contact->encodedBodySimA = B3_NULL_INDEX;
				}
				else
				{
					contact->encodedBodySimB = B3_NULL_INDEX;
				}

				// the other body may still be awake, it still may go to sleep and then it will be responsible
				// for moving this contact to the disabled set.
				int otherEdgeIndex = edgeIndex ^ 1;
				int otherBodyId = contact->edges[otherEdgeIndex].bodyId;
				b3Body* otherBody = b3Array_Get( world->bodies, otherBodyId );
				if ( otherBody->setIndex == b3_awakeSet )
				{
					continue;
				}

				int localIndex = contact->localIndex;
				B3_ASSERT( awakeSet->contactIndices.data[localIndex] == contactId );

				B3_ASSERT( contact->manifoldCount == 0 );
				B3_ASSERT( ( contact->flags & b3_contactTouchingFlag ) == 0 );

				// Move the non-touching contact to the disabled set.
				contact->setIndex = b3_disabledSet;

				// This is mandatory for validation to work correctly
				contact->localIndex = disabledSet->contactIndices.count;
				b3Array_Push( disabledSet->contactIndices, contact->contactId );

				int movedLocalIndex = b3Array_RemoveSwap( awakeSet->contactIndices, localIndex );
				if ( movedLocalIndex != B3_NULL_INDEX )
				{
					// fix moved element
					int movedContactIndex = awakeSet->contactIndices.data[localIndex];
					b3Contact* movedContact = b3Array_Get( world->contacts, movedContactIndex );
					B3_ASSERT( movedContact->localIndex == movedLocalIndex );
					movedContact->localIndex = localIndex;
					// Purr: another contact of the awake set (see b3SnapTrack)
					b3SnapTouchContact( world, movedContactIndex );
				}
			}
		}
	}

	// move touching contacts to sleeping set
	// this shuffles contacts in the awake set
	{
		for ( int i = 0; i < island->contacts.count; ++i )
		{
			int contactId = island->contacts.data[i].contactId;
			b3Contact* contact = b3Array_Get( world->contacts, contactId );
			B3_ASSERT( contact->setIndex == b3_awakeSet );
			B3_ASSERT( contact->islandId == islandId );
			B3_ASSERT( contact->islandIndex == i );
			int colorIndex = contact->colorIndex;
			B3_ASSERT( 0 <= colorIndex && colorIndex < B3_GRAPH_COLOR_COUNT );

			b3GraphColor* color = world->constraintGraph.colors + colorIndex;

			// Remove bodies from graph coloring associated with this constraint
			if ( colorIndex != B3_OVERFLOW_INDEX )
			{
				// might clear a bit for a static body, but this has no effect
				b3ClearBit( &color->bodySet, contact->edges[0].bodyId );
				b3ClearBit( &color->bodySet, contact->edges[1].bodyId );
			}

			int sleepContactIndex = sleepSet->contactIndices.count;
			b3Array_Push( sleepSet->contactIndices, contactId );

			int localIndex = contact->localIndex;
			if ( ( contact->flags & b3_simMeshContact ) || colorIndex == B3_OVERFLOW_INDEX )
			{
				int movedLocalIndex = b3Array_RemoveSwap( color->contacts, localIndex );
				if ( movedLocalIndex != B3_NULL_INDEX )
				{
					// fix moved element
					int movedContactId = color->contacts.data[localIndex].contactId;
					b3Contact* movedContact = b3Array_Get( world->contacts, movedContactId );
					B3_ASSERT( movedContact->localIndex == movedLocalIndex );
					movedContact->localIndex = localIndex;
					// Purr: another contact of the color (see b3SnapTrack)
					b3SnapTouchContact( world, movedContactId );
				}
			}
			else
			{
				int movedLocalIndex = b3Array_RemoveSwap( color->convexContacts, localIndex );
				if ( movedLocalIndex != B3_NULL_INDEX )
				{
					// fix moved element
					int movedContactId = color->convexContacts.data[localIndex];
					b3Contact* movedContact = b3Array_Get( world->contacts, movedContactId );
					B3_ASSERT( movedContact->localIndex == movedLocalIndex );
					movedContact->localIndex = localIndex;
					// Purr: another contact of the color (see b3SnapTrack)
					b3SnapTouchContact( world, movedContactId );
				}
			}

			contact->setIndex = sleepSetId;
			contact->colorIndex = B3_NULL_INDEX;
			contact->localIndex = sleepContactIndex;
			contact->encodedBodySimA = b3SleepBodySimIndex( contact->encodedBodySimA );
			contact->encodedBodySimB = b3SleepBodySimIndex( contact->encodedBodySimB );
		}
	}

	// move joints
	// this shuffles joints in the awake set
	{
		for ( int i = 0; i < island->joints.count; ++i )
		{
			int jointId = island->joints.data[i].jointId;
			b3Joint* joint = b3Array_Get( world->joints, jointId );
			B3_ASSERT( joint->setIndex == b3_awakeSet );
			B3_ASSERT( joint->islandId == islandId );
			B3_ASSERT( joint->islandIndex == i );
			int colorIndex = joint->colorIndex;
			int localIndex = joint->localIndex;

			B3_ASSERT( 0 <= colorIndex && colorIndex < B3_GRAPH_COLOR_COUNT );

			b3GraphColor* color = world->constraintGraph.colors + colorIndex;

			b3JointSim* awakeJointSim = b3Array_Get( color->jointSims, localIndex );

			if ( colorIndex != B3_OVERFLOW_INDEX )
			{
				// might clear a bit for a static body, but this has no effect
				b3ClearBit( &color->bodySet, joint->edges[0].bodyId );
				b3ClearBit( &color->bodySet, joint->edges[1].bodyId );
			}

			int sleepJointIndex = sleepSet->jointSims.count;
			b3JointSim* sleepJointSim = b3Array_Emplace( sleepSet->jointSims );
			memcpy( sleepJointSim, awakeJointSim, sizeof( b3JointSim ) );

			int movedIndex = b3Array_RemoveSwap( color->jointSims, localIndex );
			if ( movedIndex != B3_NULL_INDEX )
			{
				// fix moved element
				b3JointSim* movedJointSim = color->jointSims.data + localIndex;
				int movedId = movedJointSim->jointId;
				b3Joint* movedJoint = b3Array_Get( world->joints, movedId );
				B3_ASSERT( movedJoint->localIndex == movedIndex );
				movedJoint->localIndex = localIndex;
			}

			joint->setIndex = sleepSetId;
			joint->colorIndex = B3_NULL_INDEX;
			joint->localIndex = sleepJointIndex;
		}
	}

	// move island struct
	{
		B3_ASSERT( island->setIndex == b3_awakeSet );

		int islandIndex = island->localIndex;
		b3IslandSim* sleepIsland = b3Array_Emplace( sleepSet->islandSims );
		sleepIsland->islandId = islandId;

		int movedIslandIndex = b3Array_RemoveSwap( awakeSet->islandSims, islandIndex );
		if ( movedIslandIndex != B3_NULL_INDEX )
		{
			// fix index on moved element
			b3IslandSim* movedIslandSim = awakeSet->islandSims.data + islandIndex;
			int movedIslandId = movedIslandSim->islandId;
			b3Island* movedIsland = b3Array_Get( world->islands, movedIslandId );
			B3_ASSERT( movedIsland->localIndex == movedIslandIndex );
			movedIsland->localIndex = islandIndex;
		}

		island->setIndex = sleepSetId;
		island->localIndex = 0;
	}

	if ( world->splitIslandId == islandId )
	{
		world->splitIslandId = B3_NULL_INDEX;
	}

	b3ValidateSolverSets( world );
}

// This is called when joints are created between sets. I want to allow the sets
// to continue sleeping if both are asleep. Otherwise one set is waked.
// Islands will get merge when the set is woke.
void b3MergeSolverSets( b3World* world, int setId1, int setId2 )
{
	// Purr: sleeping bodies and contacts change sets, which nothing follows one by one (see b3SnapTrack)
	b3SnapTouchAll( world );

	B3_ASSERT( setId1 >= b3_firstSleepingSet );
	B3_ASSERT( setId2 >= b3_firstSleepingSet );
	b3SolverSet* set1 = b3Array_Get( world->solverSets, setId1 );
	b3SolverSet* set2 = b3Array_Get( world->solverSets, setId2 );

	// Move the fewest number of bodies
	if ( set1->bodySims.count < set2->bodySims.count )
	{
		b3SolverSet* tempSet = set1;
		set1 = set2;
		set2 = tempSet;

		int tempId = setId1;
		setId1 = setId2;
		setId2 = tempId;
	}

	// transfer bodies
	{
		b3Body* bodies = world->bodies.data;
		int bodyCount = set2->bodySims.count;
		for ( int i = 0; i < bodyCount; ++i )
		{
			b3BodySim* simSrc = set2->bodySims.data + i;

			b3Body* body = bodies + simSrc->bodyId;
			B3_ASSERT( body->setIndex == setId2 );
			body->setIndex = setId1;
			body->localIndex = set1->bodySims.count;

			b3BodySim* simDst = b3Array_Emplace( set1->bodySims );
			memcpy( simDst, simSrc, sizeof( b3BodySim ) );
		}
	}

	// transfer contacts
	{
		int contactCount = set2->contactIndices.count;
		for ( int i = 0; i < contactCount; ++i )
		{
			int contactIndex = set2->contactIndices.data[i];
			b3Contact* contact = b3Array_Get( world->contacts, contactIndex );
			B3_ASSERT( contact->setIndex == setId2 );
			contact->setIndex = setId1;
			contact->localIndex = set1->contactIndices.count;
			b3Array_Push( set1->contactIndices, contactIndex );
		}
	}

	// transfer joints
	{
		int jointCount = set2->jointSims.count;
		for ( int i = 0; i < jointCount; ++i )
		{
			b3JointSim* jointSrc = set2->jointSims.data + i;

			b3Joint* joint = b3Array_Get( world->joints, jointSrc->jointId );
			B3_ASSERT( joint->setIndex == setId2 );
			joint->setIndex = setId1;
			joint->localIndex = set1->jointSims.count;

			b3JointSim* jointDst = b3Array_Emplace( set1->jointSims );
			memcpy( jointDst, jointSrc, sizeof( b3JointSim ) );
		}
	}

	// transfer islands
	{
		int islandCount = set2->islandSims.count;
		for ( int i = 0; i < islandCount; ++i )
		{
			b3IslandSim* islandSrc = set2->islandSims.data + i;
			int islandId = islandSrc->islandId;

			b3Island* island = b3Array_Get( world->islands, islandId );
			island->setIndex = setId1;
			island->localIndex = set1->islandSims.count;

			b3IslandSim* islandDst = b3Array_Emplace( set1->islandSims );
			memcpy( islandDst, islandSrc, sizeof( b3IslandSim ) );
		}
	}

	// Purr: a held set joined with one that isn't holds nothing from here on: what's to be held is held again
	if ( set1->held != set2->held )
	{
		set1->held = false;
		world->heldWoke = true;
	}

	// destroy the merged set
	// Warning: need to be careful not to destroy things that got transferred, like triangle caches.
	b3DestroySolverSet( world, setId2 );

	b3ValidateSolverSets( world );
}

void b3TransferBody( b3World* world, b3SolverSet* targetSet, b3SolverSet* sourceSet, b3Body* body )
{
	B3_ASSERT( body->headContactKey == B3_NULL_INDEX );

	if ( targetSet == sourceSet )
	{
		return;
	}

	int sourceIndex = body->localIndex;
	b3BodySim* sourceSim = b3Array_Get( sourceSet->bodySims, sourceIndex );

	int targetIndex = targetSet->bodySims.count;

	// Purr: a body changes sets (see b3SnapTrack): the body, its record in the set it goes to, and the place it
	// leaves in the one it was in, which the last of that set's records is moved into. Either may be the static
	// set or a sleeping one. The moved body is said below, and its contacts by b3RefreshBodyContactIndices.
	b3SnapTouchBody( world, body->id );
	b3SnapTouchSleepingSet( world, sourceSet->setIndex );
	b3SnapTouchSim( world, sourceSet->setIndex, sourceIndex );
	b3SnapTouchSleepingSet( world, targetSet->setIndex );
	b3SnapTouchSim( world, targetSet->setIndex, targetIndex );
	b3BodySim* targetSim = b3Array_Emplace( targetSet->bodySims );
	memcpy( targetSim, sourceSim, sizeof( b3BodySim ) );

	// Clear transient body flags
	body->flags &= ~b3_bodyTransientFlags;
	targetSim->flags &= ~(b3_isFast | b3_bodyTransientFlags);

	// Remove body sim from solver set that owns it
	// Purr: the set has a body fewer, which may be the awake one (see b3SnapTrack)
	world->snapTrack.awakeShrunk = true;
	int movedIndex = b3Array_RemoveSwap( sourceSet->bodySims, sourceIndex );
	if ( movedIndex != B3_NULL_INDEX )
	{
		// Fix moved body index
		b3BodySim* movedSim = sourceSet->bodySims.data + sourceIndex;
		int movedId = movedSim->bodyId;
		b3Body* movedBody = b3Array_Get( world->bodies, movedId );
		B3_ASSERT( movedBody->localIndex == movedIndex );
		movedBody->localIndex = sourceIndex;
		// Purr: the body moved in its set (see b3SnapTrack)
		b3SnapTouchBody( world, movedId );
		b3RefreshBodyContactIndices( world, movedBody );
	}

	if ( sourceSet->setIndex == b3_awakeSet )
	{
		b3Array_RemoveSwap( sourceSet->bodyStates, sourceIndex );
	}
	else if ( targetSet->setIndex == b3_awakeSet )
	{
		b3BodyState* state = b3Array_Emplace( targetSet->bodyStates );
		*state = b3_identityBodyState;
		state->flags = body->flags;
	}

	body->setIndex = targetSet->setIndex;
	body->localIndex = targetIndex;
}

void b3TransferJoint( b3World* world, b3SolverSet* targetSet, b3SolverSet* sourceSet, b3Joint* joint )
{
	if ( targetSet == sourceSet )
	{
		return;
	}

	int localIndex = joint->localIndex;
	int colorIndex = joint->colorIndex;

	// Retrieve source.
	b3JointSim* sourceSim;
	if ( sourceSet->setIndex == b3_awakeSet )
	{
		B3_ASSERT( 0 <= colorIndex && colorIndex < B3_GRAPH_COLOR_COUNT );
		b3GraphColor* color = world->constraintGraph.colors + colorIndex;

		sourceSim = b3Array_Get( color->jointSims, localIndex );
	}
	else
	{
		B3_ASSERT( colorIndex == B3_NULL_INDEX );
		sourceSim = b3Array_Get( sourceSet->jointSims, localIndex );
	}

	// Create target and copy. Fix joint.
	if ( targetSet->setIndex == b3_awakeSet )
	{
		b3AddJointToGraph( world, sourceSim, joint );
		joint->setIndex = b3_awakeSet;
	}
	else
	{
		joint->setIndex = targetSet->setIndex;
		joint->localIndex = targetSet->jointSims.count;
		joint->colorIndex = B3_NULL_INDEX;

		b3JointSim* targetSim = b3Array_Emplace( targetSet->jointSims );
		memcpy( targetSim, sourceSim, sizeof( b3JointSim ) );
	}

	// Destroy source.
	if ( sourceSet->setIndex == b3_awakeSet )
	{
		b3RemoveJointFromGraph( world, joint->edges[0].bodyId, joint->edges[1].bodyId, colorIndex, localIndex );
	}
	else
	{
		int movedIndex = b3Array_RemoveSwap( sourceSet->jointSims, localIndex );
		if ( movedIndex != B3_NULL_INDEX )
		{
			// fix swapped element
			b3JointSim* movedJointSim = sourceSet->jointSims.data + localIndex;
			int movedId = movedJointSim->jointId;
			b3Joint* movedJoint = b3Array_Get( world->joints, movedId );
			movedJoint->localIndex = localIndex;
		}
	}
}

// Purr: whether a body is in a held set (b3World_HoldBodies)
bool b3IsHeldBody( b3World* world, const b3Body* body )
{
	return world->holding && body->setIndex >= b3_firstSleepingSet &&
		   b3Array_Get( world->solverSets, body->setIndex )->held;
}

// Purr: how many bodies of a set's or an island's are among those given (a bit for each body id)
static int b3CountGiven( const uint64_t* given, const int* bodyIds, int count, int stride )
{
	int found = 0;
	for ( int i = 0; i < count; ++i )
	{
		int bodyId = *(const int*)( (const char*)bodyIds + (size_t)i * (size_t)stride );
		found += (int)( given[bodyId >> 6] >> ( bodyId & 63 ) & 1 );
	}
	return found;
}

// Purr: how many bodies that would be held stay awake for what they do to the ones that aren't: this many and one more
// for every four of those (b3KeepReached)
#define B3_REACH_LEAST 64
#define B3_REACH_SHARE 4

static inline bool b3IsGiven( const uint64_t* given, int bodyId )
{
	return ( given[bodyId >> 6] & ( (uint64_t)1 << ( bodyId & 63 ) ) ) != 0;
}

static inline void b3TakeGiven( uint64_t* given, int bodyId )
{
	given[bodyId >> 6] &= ~( (uint64_t)1 << ( bodyId & 63 ) );
}

// Purr: wakes the sleeping sets whose bodies awake ones touch: ones held before, where another held one woke or the
// world was made from an image since. What's between them is one island again, to be held or not by what's far now, as a
// contact of two bodies that sleep in two sets would be in the wrong one once either wakes.
static void b3WakeTouched( b3World* world )
{
	const b3SolverSet* awakeSet = b3Array_Get( world->solverSets, b3_awakeSet );
	int contactCount = 0;
	for ( int i = 0; i < awakeSet->islandSims.count; ++i )
	{
		contactCount += world->islands.data[awakeSet->islandSims.data[i].islandId].contacts.count;
	}
	size_t idsSize = (size_t)( contactCount > 0 ? contactCount : 1 ) * sizeof( int );
	int* bodyIds = b3AllocScratch( idsSize );
	int count = 0;
	for ( int i = 0; i < awakeSet->islandSims.count; ++i )
	{
		const b3Island* island = world->islands.data + awakeSet->islandSims.data[i].islandId;
		for ( int k = 0; k < island->contacts.count; ++k )
		{
			const b3ContactLink* link = island->contacts.data + k;
			if ( world->bodies.data[link->bodyIdA].setIndex >= b3_firstSleepingSet )
			{
				bodyIds[count++] = link->bodyIdA;
			}
			else if ( world->bodies.data[link->bodyIdB].setIndex >= b3_firstSleepingSet )
			{
				bodyIds[count++] = link->bodyIdB;
			}
		}
	}
	for ( int i = 0; i < count; ++i )
	{
		int setIndex = world->bodies.data[bodyIds[i]].setIndex;
		if ( setIndex >= b3_firstSleepingSet )
		{
			b3WakeSolverSet( world, setIndex );
		}
	}
	b3FreeScratch( bodyIds, idsSize );
}

// Purr: takes from the bodies to hold the ones that move what isn't held: all that's joined to a dynamic body that
// stays awake, by any number of joints, and what touches one, the nearest by contacts first, as far as
// B3_REACH_LEAST goes. So a crate being pushed gives way as it does on the server, a rag doll isn't torn in two, and
// a pile a body is in the middle of doesn't come along whole. A body that isn't dynamic feels nothing, so nothing
// stays awake for it.
static void b3KeepReached( b3World* world, uint64_t* given )
{
	b3SolverSet* awakeSet = b3Array_Get( world->solverSets, b3_awakeSet );
	int awakeCount = awakeSet->bodySims.count;
	size_t queueSize = (size_t)( awakeCount > 0 ? awakeCount : 1 ) * sizeof( int );
	int* queue = b3AllocScratch( queueSize );
	int count = 0;
	for ( int i = 0; i < awakeCount; ++i )
	{
		int bodyId = awakeSet->bodySims.data[i].bodyId;
		if ( b3IsGiven( given, bodyId ) == false )
		{
			queue[count++] = bodyId;
		}
	}

	int left = B3_REACH_LEAST + count / B3_REACH_SHARE;
	for ( int i = 0; i < count; ++i )
	{
		b3Body* body = b3Array_Get( world->bodies, queue[i] );
		if ( body->type != b3_dynamicBody )
		{
			continue;
		}

		int jointKey = body->headJointKey;
		while ( jointKey != B3_NULL_INDEX )
		{
			b3Joint* joint = b3Array_Get( world->joints, jointKey >> 1 );
			int otherId = joint->edges[( jointKey & 1 ) ^ 1].bodyId;
			jointKey = joint->edges[jointKey & 1].nextKey;
			if ( b3IsGiven( given, otherId ) && world->bodies.data[otherId].setIndex == b3_awakeSet )
			{
				b3TakeGiven( given, otherId );
				queue[count++] = otherId;
			}
		}

		int contactKey = left > 0 ? body->headContactKey : B3_NULL_INDEX;
		while ( contactKey != B3_NULL_INDEX && left > 0 )
		{
			b3Contact* contact = b3Array_Get( world->contacts, contactKey >> 1 );
			int otherId = contact->edges[( contactKey & 1 ) ^ 1].bodyId;
			contactKey = contact->edges[contactKey & 1].nextKey;
			if ( ( contact->flags & b3_contactTouchingFlag ) != 0 && b3IsGiven( given, otherId ) &&
				 world->bodies.data[otherId].setIndex == b3_awakeSet )
			{
				b3TakeGiven( given, otherId );
				queue[count++] = otherId;
				left -= 1;
			}
		}
	}
	b3FreeScratch( queue, queueSize );
}

// Purr: an awake body that isn't to be held
static inline bool b3StaysAwake( b3World* world, const uint64_t* given, int bodyId )
{
	return world->bodies.data[bodyId].setIndex == b3_awakeSet && b3IsGiven( given, bodyId ) == false;
}

// Purr: the bodies of an awake island that are to be held, into an island of their own, with what's between them alone.
// A contact with a body that stays awake is that one's, as when one starts (b3LinkContact). Which island it is.
static int b3PartHeld( b3World* world, const uint64_t* given, int islandId, int heldCount )
{
	int partId = b3CreateIsland( world, b3_awakeSet )->islandId;
	b3Island* part = b3Array_Get( world->islands, partId );
	b3Island* island = b3Array_Get( world->islands, islandId );
	b3Array_Reserve( part->bodies, heldCount );
	b3Array_Reserve( part->contacts, island->contacts.count );
	b3Array_Reserve( part->joints, island->joints.count );

	int kept = 0;
	for ( int i = 0; i < island->bodies.count; ++i )
	{
		int bodyId = island->bodies.data[i];
		b3Body* body = b3Array_Get( world->bodies, bodyId );
		if ( b3IsGiven( given, bodyId ) )
		{
			body->islandId = partId;
			body->islandIndex = part->bodies.count;
			b3Array_Push( part->bodies, bodyId );
		}
		else
		{
			body->islandIndex = kept;
			island->bodies.data[kept++] = bodyId;
		}
	}
	island->bodies.count = kept;

	kept = 0;
	for ( int i = 0; i < island->contacts.count; ++i )
	{
		b3ContactLink link = island->contacts.data[i];
		b3Contact* contact = b3Array_Get( world->contacts, link.contactId );
		if ( b3StaysAwake( world, given, link.bodyIdA ) || b3StaysAwake( world, given, link.bodyIdB ) )
		{
			contact->islandIndex = kept;
			island->contacts.data[kept++] = link;
		}
		else
		{
			contact->islandId = partId;
			contact->islandIndex = part->contacts.count;
			b3Array_Push( part->contacts, link );
		}
	}
	island->contacts.count = kept;

	// All that's joined to a dynamic body that stays awake stays awake (b3KeepReached), so a joint with a held
	// body moves nothing that isn't
	kept = 0;
	for ( int i = 0; i < island->joints.count; ++i )
	{
		b3JointLink link = island->joints.data[i];
		b3Joint* joint = b3Array_Get( world->joints, link.jointId );
		if ( b3IsGiven( given, link.bodyIdA ) == false && b3IsGiven( given, link.bodyIdB ) == false )
		{
			joint->islandIndex = kept;
			island->joints.data[kept++] = link;
		}
		else
		{
			joint->islandId = partId;
			joint->islandIndex = part->joints.count;
			b3Array_Push( part->joints, link );
		}
	}
	island->joints.count = kept;

	// Neither may be connected any more
	part->constraintRemoveCount = island->constraintRemoveCount + 1;
	island->constraintRemoveCount += 1;
	return partId;
}

// Purr: hold bodies for a client's predicted ticks, which leave out what's far from its player (box3d.h).
// What it writes is followed as falling asleep is (b3SleepIsland), and the sets with them (b3SnapTrack).
void b3World_HoldBodies( b3WorldId worldId, const b3BodyId* bodyIds, int count )
{
	b3World* world = b3GetWorldFromId( worldId );
	B3_ASSERT( world->locked == false );
	if ( world->locked || b3World_IsHolding( worldId ) || count <= 0 )
	{
		return;
	}

	b3WakeTouched( world );

	// The static ones are left out: they're in no island, and nothing else tells them from an awake one below
	int words = ( world->bodies.count + 63 ) >> 6;
	uint64_t* given = b3AllocScratch( (size_t)words * sizeof( uint64_t ) );
	memset( given, 0, (size_t)words * sizeof( uint64_t ) );
	for ( int i = 0; i < count; ++i )
	{
		if ( b3Body_IsValid( bodyIds[i] ) == false )
		{
			continue;
		}
		int bodyId = bodyIds[i].index1 - 1;
		if ( world->bodies.data[bodyId].setIndex >= b3_awakeSet )
		{
			given[bodyId >> 6] |= (uint64_t)1 << ( bodyId & 63 );
		}
	}
	b3KeepReached( world, given );

	// Sleeping sets of given bodies alone stay so. A set made by an island falling asleep below isn't
	// looked at again: it's held as it's made.
	int setCount = world->solverSets.count;
	for ( int setIndex = b3_firstSleepingSet; setIndex < setCount; ++setIndex )
	{
		b3SolverSet* set = world->solverSets.data + setIndex;
		if ( set->setIndex == B3_NULL_INDEX || set->bodySims.count == 0 || set->held )
		{
			continue;
		}
		if ( b3CountGiven( given, &set->bodySims.data[0].bodyId, set->bodySims.count, (int)sizeof( b3BodySim ) ) ==
			 set->bodySims.count )
		{
			set->held = true;
			b3SnapTouchSleepingSet( world, setIndex );
		}
	}

	// The given bodies of awake islands fall asleep, held. Which islands, first: each one that falls asleep
	// moves others in the awake set's array.
	b3SolverSet* awakeSet = b3Array_Get( world->solverSets, b3_awakeSet );
	int islandCount = awakeSet->islandSims.count;
	size_t idsSize = (size_t)( islandCount > 0 ? islandCount : 1 ) * sizeof( int );
	int* islandIds = b3AllocScratch( idsSize );
	for ( int i = 0; i < islandCount; ++i )
	{
		islandIds[i] = awakeSet->islandSims.data[i].islandId;
	}

	world->holding = true;
	world->heldWoke = false;
	for ( int i = 0; i < islandCount; ++i )
	{
		int islandId = islandIds[i];
		b3Island* island = b3Array_Get( world->islands, islandId );
		int heldCount = b3CountGiven( given, island->bodies.data, island->bodies.count, (int)sizeof( int ) );
		if ( heldCount == 0 )
		{
			continue;
		}
		if ( heldCount < island->bodies.count )
		{
			islandId = b3PartHeld( world, given, islandId, heldCount );
		}
		int firstBodyId = b3Array_Get( world->islands, islandId )->bodies.data[0];
		b3SleepIsland( world, islandId );
		b3Array_Get( world->solverSets, world->bodies.data[firstBodyId].setIndex )->held = true;
	}

	b3FreeScratch( islandIds, idsSize );
	b3FreeScratch( given, (size_t)words * sizeof( uint64_t ) );
	b3ValidateSolverSets( world );
	b3ValidateContacts( world );
}

bool b3World_IsHolding( b3WorldId worldId )
{
	b3World* world = b3GetWorldFromId( worldId );
	return world != NULL && world->holding && world->heldWoke == false;
}
