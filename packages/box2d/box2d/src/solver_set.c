// SPDX-FileCopyrightText: 2023 Erin Catto
// SPDX-License-Identifier: MIT

#include "solver_set.h"

#include "body.h"
#include "constraint_graph.h"
#include "contact.h"
#include "core.h"
#include "island.h"
#include "joint.h"
#include "physics_world.h"
#include "box2d/box2d.h"

#include <string.h>

void b2DestroySolverSet( b2World* world, int setIndex )
{
	// Purr: a set that goes (see b2SnapTrack)
	b2SnapTouchSet( world, setIndex );
	b2SolverSet* set = b2Array_Get( world->solverSets, setIndex );
	b2Array_Destroy( set->bodySims );
	b2Array_Destroy( set->bodyStates );
	b2Array_Destroy( set->contactSims );
	b2Array_Destroy( set->jointSims );
	b2Array_Destroy( set->islandSims );
	b2FreeId( &world->solverSetIdPool, setIndex );
	*set = (b2SolverSet){ 0 };
	set->setIndex = B2_NULL_INDEX;
}

// Purr: a touching contact of a body that's waking with one that was awake already, which took it as a static one
// (b2World_HoldBodies)
typedef struct b2HeldContact
{
	int contactId;
	b2ContactSim sim;
} b2HeldContact;

b2DeclareArray( b2HeldContact );

// Purr: ...which are between two awake bodies once the set woke. Each was in the awake one's island alone, in a color the
// other may have another contact in: it's in the island of both from here on, and a color neither is in.
static void b2RelinkHeldContacts( b2World* world, b2HeldContact* contacts, int count )
{
	for ( int i = 0; i < count; ++i )
	{
		b2Contact* contact = b2Array_Get( world->contacts, contacts[i].contactId );
		const b2GraphColor* color = world->constraintGraph.colors + contact->colorIndex;
		contacts[i].sim = color->contactSims.data[contact->localIndex];
		b2RemoveContactFromGraph( world, contact->edges[0].bodyId, contact->edges[1].bodyId, contact->colorIndex,
								  contact->localIndex );
		contact->colorIndex = B2_NULL_INDEX;
		contact->localIndex = B2_NULL_INDEX;
		b2UnlinkContact( world, contact );
		b2LinkContact( world, contact );
	}
	for ( int i = 0; i < count; ++i )
	{
		b2AddContactToGraph( world, &contacts[i].sim, b2Array_Get( world->contacts, contacts[i].contactId ) );
	}
}

// Purr: whether a joint is between two islands: one whose other body isn't dynamic and stayed awake as this one was held
static inline bool b2IsPartedJoint( b2World* world, const b2Joint* joint )
{
	int islandIdA = world->bodies.data[joint->edges[0].bodyId].islandId;
	int islandIdB = world->bodies.data[joint->edges[1].bodyId].islandId;
	return joint->islandId != B2_NULL_INDEX && islandIdA != B2_NULL_INDEX && islandIdB != B2_NULL_INDEX && islandIdA != islandIdB;
}

// Purr: ...which makes them one island again, as the joint did when it was made. The bodies that woke are the awake
// set's `count` from `first` on.
static void b2RelinkHeldJoints( b2World* world, int first, int count )
{
	for ( int i = 0; i < count; ++i )
	{
		// Linking wakes the other body where it fell asleep since, whose bodies come after these
		int bodyId = world->solverSets.data[b2_awakeSet].bodySims.data[first + i].bodyId;
		int jointKey = world->bodies.data[bodyId].headJointKey;
		while ( jointKey != B2_NULL_INDEX )
		{
			b2Joint* joint = b2Array_Get( world->joints, jointKey >> 1 );
			jointKey = joint->edges[jointKey & 1].nextKey;
			if ( b2IsPartedJoint( world, joint ) )
			{
				b2UnlinkJoint( world, joint );
				b2LinkJoint( world, joint );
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
void b2WakeSolverSet( b2World* world, int setIndex )
{
	B2_ASSERT( setIndex >= b2_firstSleepingSet );
	b2SolverSet* set = b2Array_Get( world->solverSets, setIndex );
	b2SolverSet* awakeSet = b2Array_Get( world->solverSets, b2_awakeSet );
	b2SolverSet* disabledSet = b2Array_Get( world->solverSets, b2_disabledSet );

	// Purr: where the bodies that wake come in the awake set, and how many joints they have with one of another island
	int firstWoken = awakeSet->bodySims.count;
	int wokenCount = set->bodySims.count;
	int partedJoints = 0;

	b2Body* bodies = world->bodies.data;

	b2Array( b2HeldContact ) heldContacts = { 0 };

	int bodyCount = set->bodySims.count;
	for ( int i = 0; i < bodyCount; ++i )
	{
		b2BodySim* simSrc = set->bodySims.data + i;

		b2Body* body = bodies + simSrc->bodyId;
		B2_ASSERT( body->setIndex == setIndex );

		// Purr: a body that wakes, with its shapes and its contacts: one that's awake between two images and
		// at neither is written (see b2SnapTrack)
		b2SnapTouchBodyDeep( world, body );

		body->setIndex = b2_awakeSet;
		body->localIndex = awakeSet->bodySims.count;

		// Reset sleep timer
		body->sleepTime = 0.0f;

		b2BodySim* simDst = b2Array_Emplace( awakeSet->bodySims );
		memcpy( simDst, simSrc, sizeof( b2BodySim ) );

		b2BodyState* state = b2Array_Emplace( awakeSet->bodyStates );
		*state = b2_identityBodyState;
		state->flags = body->flags;

		// Move non-touching contacts from disabled set to awake set.
		int encodedBodySimIndex = body->localIndex;
		int contactKey = body->headContactKey;
		while ( contactKey != B2_NULL_INDEX )
		{
			int edgeIndex = contactKey & 1;
			int contactId = contactKey >> 1;

			b2Contact* contact = b2Array_Get( world->contacts, contactId );

			contactKey = contact->edges[edgeIndex].nextKey;

			if ( contact->setIndex != b2_disabledSet )
			{
				B2_ASSERT( contact->setIndex == b2_awakeSet || contact->setIndex == setIndex );

				// If this contact is awake but not touching I need to fixup the body sim index here.
				if ( contact->setIndex == b2_awakeSet )
				{
					// Purr: but one that touches, whose other body was awake as this one was held, is linked anew
					if ( contact->colorIndex != B2_NULL_INDEX )
					{
						b2HeldContact* heldContact = b2Array_Emplace( heldContacts );
						heldContact->contactId = contactId;
						continue;
					}
					b2ContactSim* awakeContactSim = b2Array_Get( awakeSet->contactSims, contact->localIndex );
					if ( edgeIndex == 0 )
					{
						awakeContactSim->encodedBodySimA = encodedBodySimIndex;
					}
					else
					{
						awakeContactSim->encodedBodySimB = encodedBodySimIndex;
					}
				}

				continue;
			}

			int localIndex = contact->localIndex;
			b2ContactSim* contactSim = b2Array_Get( disabledSet->contactSims, localIndex );

			B2_ASSERT( ( contact->flags & b2_contactTouchingFlag ) == 0 && contactSim->manifold.pointCount == 0 );

			contact->setIndex = b2_awakeSet;
			contact->localIndex = awakeSet->contactSims.count;
			b2ContactSim* awakeContactSim = b2Array_Emplace( awakeSet->contactSims );
			memcpy( awakeContactSim, contactSim, sizeof( b2ContactSim ) );

			if ( edgeIndex == 0 )
			{
				awakeContactSim->encodedBodySimA = encodedBodySimIndex;
			}
			else
			{
				awakeContactSim->encodedBodySimB = encodedBodySimIndex;
			}

			// Purr: the disabled set, and another contact of it, which is any contact between two sleeping
			// bodies, anywhere in the world (see b2SnapTrack)
			b2SnapTouchSet( world, b2_disabledSet );
			int movedLocalIndex = b2Array_RemoveSwap( disabledSet->contactSims, localIndex );
			if ( movedLocalIndex != B2_NULL_INDEX )
			{
				// fix moved element
				b2ContactSim* movedContactSim = disabledSet->contactSims.data + localIndex;
				b2Contact* movedContact = b2Array_Get( world->contacts, movedContactSim->contactId );
				B2_ASSERT( movedContact->localIndex == movedLocalIndex );
				movedContact->localIndex = localIndex;
				b2SnapTouchContact( world, movedContactSim->contactId );
			}
		}
	}

	// transfer touching contacts from sleeping set to contact graph
	{
		int contactCount = set->contactSims.count;
		for ( int i = 0; i < contactCount; ++i )
		{
			b2ContactSim* contactSim = set->contactSims.data + i;
			b2Contact* contact = b2Array_Get( world->contacts, contactSim->contactId );
			B2_ASSERT( contact->flags & b2_contactTouchingFlag );
			B2_ASSERT( contactSim->simFlags & b2_simTouchingFlag );
			B2_ASSERT( contactSim->manifold.pointCount > 0 );
			B2_ASSERT( contact->setIndex == setIndex );
			b2AddContactToGraph( world, contactSim, contact );
			contact->setIndex = b2_awakeSet;
		}
	}

	// transfer joints from sleeping set to awake set
	{
		int jointCount = set->jointSims.count;
		for ( int i = 0; i < jointCount; ++i )
		{
			b2JointSim* jointSim = set->jointSims.data + i;
			b2Joint* joint = b2Array_Get( world->joints, jointSim->jointId );
			B2_ASSERT( joint->setIndex == setIndex );
			b2AddJointToGraph( world, jointSim, joint );
			joint->setIndex = b2_awakeSet;
			partedJoints += b2IsPartedJoint( world, joint ) ? 1 : 0;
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
			b2IslandSim* islandSrc = set->islandSims.data + i;
			b2Island* island = b2Array_Get( world->islands, islandSrc->islandId );
			// Purr: an island that's told its set (see b2SnapTrack)
			b2SnapTouchIslands( world );
			island->setIndex = b2_awakeSet;
			island->localIndex = awakeSet->islandSims.count;
			b2IslandSim* islandDst = b2Array_Emplace( awakeSet->islandSims );
			memcpy( islandDst, islandSrc, sizeof( b2IslandSim ) );
		}
	}

	// destroy the sleeping set
	// Purr: a held one that woke is held again (b2World_IsHolding)
	world->heldWoke |= set->held;
	b2DestroySolverSet( world, setIndex );

	b2RelinkHeldContacts( world, heldContacts.data, heldContacts.count );
	b2Array_Destroy( heldContacts );
	if ( partedJoints > 0 )
	{
		b2RelinkHeldJoints( world, firstWoken, wokenCount );
	}
}

static void b2SleepIsland( b2World* world, int islandId );

// Islands need to have a deterministic order because data is moved to a sleeping set according
// to island order.
void b2TrySleepIsland( b2World* world, int islandId )
{
	b2Island* island = b2Array_Get( world->islands, islandId );
	B2_ASSERT( island->setIndex == b2_awakeSet );

	// Cannot put an island to sleep while it has a pending split and more than one body.
	if ( island->constraintRemoveCount > 0 && island->bodies.count > 1 )
	{
		return;
	}

	// Purr: nor while it touches a held body (b2World_HoldBodies), whose set is another
	if ( world->holding )
	{
		for ( int i = 0; i < island->contacts.count; ++i )
		{
			b2ContactLink* link = island->contacts.data + i;
			if ( b2IsHeldBody( world, b2Array_Get( world->bodies, link->bodyIdA ) ) ||
				 b2IsHeldBody( world, b2Array_Get( world->bodies, link->bodyIdB ) ) )
			{
				return;
			}
		}
	}

	b2SleepIsland( world, islandId );
}

// Purr: puts an awake island to sleep as it is, apart from whether it may (b2TrySleepIsland)
static void b2SleepIsland( b2World* world, int islandId )
{
	b2Island* island = b2Array_Get( world->islands, islandId );

	// island is sleeping
	// - create new sleeping solver set
	// - move island to sleeping solver set
	// - identify non-touching contacts that should move to sleeping solver set or disabled set
	// - remove old island
	// - fix island
	int sleepSetId = b2AllocId( &world->solverSetIdPool );
	if ( sleepSetId == world->solverSets.count )
	{
		b2SolverSet set = { 0 };
		set.setIndex = B2_NULL_INDEX;
		b2Array_Push( world->solverSets, set );
	}

	b2SolverSet* sleepSet = b2Array_Get( world->solverSets, sleepSetId );
	*sleepSet = (b2SolverSet){ 0 };

	// Purr: a set that comes (see b2SnapTrack)
	b2SnapTouchSet( world, sleepSetId );

	// grab awake set after creating the sleep set because the solver set array may have been resized
	b2SolverSet* awakeSet = b2Array_Get( world->solverSets, b2_awakeSet );
	B2_ASSERT( 0 <= island->localIndex && island->localIndex < awakeSet->islandSims.count );

	sleepSet->setIndex = sleepSetId;
	b2Array_CreateN( sleepSet->bodySims, island->bodies.count );
	b2Array_CreateN( sleepSet->contactSims, island->contacts.count );
	b2Array_CreateN( sleepSet->jointSims, island->joints.count );

	// move awake bodies to sleeping set
	// this shuffles around bodies in the awake set
	{
		b2SolverSet* disabledSet = b2Array_Get( world->solverSets, b2_disabledSet );
		for ( int i = 0; i < island->bodies.count; ++i )
		{
			int bodyId = island->bodies.data[i];
			b2Body* body = b2Array_Get( world->bodies, bodyId );
			B2_ASSERT( body->setIndex == b2_awakeSet );
			B2_ASSERT( body->islandId == islandId );
			B2_ASSERT( body->islandIndex == i );

			// Purr: a body that falls asleep, with its shapes and its contacts: one that's awake between two
			// images and at neither is written (see b2SnapTrack)
			b2SnapTouchBodyDeep( world, body );

			body->flags &= ~b2_bodyTransientFlags;

			// Update the body move event to indicate this body fell asleep
			// It could happen the body is forced asleep before it ever moves.
			if ( body->bodyMoveIndex != B2_NULL_INDEX )
			{
				// Purr: only where the world still has the event. A world that was made from an image has
				// none of its last step's (b2World_Restore clears them), and a body in the image still says
				// which was its own: upstream looks it up regardless, which is a write past the events when
				// a body is put to sleep (b2Body_SetAwake) before such a world's first step. The body says
				// it has none from here on either way, so its bytes in the next image are the same.
				if ( body->bodyMoveIndex < world->bodyMoveEvents.count )
				{
					b2BodyMoveEvent* moveEvent = world->bodyMoveEvents.data + body->bodyMoveIndex;
					if ( moveEvent->bodyId.index1 - 1 == bodyId && moveEvent->bodyId.generation == body->generation )
					{
						moveEvent->fellAsleep = true;
					}
				}
				body->bodyMoveIndex = B2_NULL_INDEX;
			}

			int awakeBodyIndex = body->localIndex;
			b2BodySim* awakeSim = b2Array_Get( awakeSet->bodySims, awakeBodyIndex );
			awakeSim->flags &= ~b2_bodyTransientFlags;

			// move body sim to sleep set
			int sleepBodyIndex = sleepSet->bodySims.count;
			b2BodySim* sleepBodySim = b2Array_Emplace( sleepSet->bodySims );
			memcpy( sleepBodySim, awakeSim, sizeof( b2BodySim ) );

			b2Body* movedBody = b2RemoveBodySim( world, awakeSet, awakeBodyIndex );
			if ( movedBody != NULL && movedBody->islandId != islandId )
			{
				// Update the contact sims for the moved body.
				b2RefreshBodyContactIndices( world, movedBody );
			}

			// Destroy state, no need to clone.
			(void)b2Array_RemoveSwap( awakeSet->bodyStates, awakeBodyIndex );

			body->setIndex = sleepSetId;
			body->localIndex = sleepBodyIndex;

			// Move non-touching contacts to the disabled set.
			// Non-touching contacts may exist between sleeping islands and there is no clear ownership.
			int contactKey = body->headContactKey;
			while ( contactKey != B2_NULL_INDEX )
			{
				int contactId = contactKey >> 1;
				int edgeIndex = contactKey & 1;

				b2Contact* contact = b2Array_Get( world->contacts, contactId );

				B2_ASSERT( contact->setIndex == b2_awakeSet );

				contactKey = contact->edges[edgeIndex].nextKey;

				if ( contact->colorIndex != B2_NULL_INDEX )
				{
					// contact is touching and will be moved separately
					B2_ASSERT( ( contact->flags & b2_contactTouchingFlag ) != 0 );

					// Purr: but one of another island's, whose body stays awake as this one is held
					// (b2World_HoldBodies): the solver takes this one as a body that doesn't move
					if ( contact->islandId != islandId )
					{
						b2ContactSim* contactSim = b2GetContactSim( world, contact );
						if ( edgeIndex == 0 )
						{
							contactSim->encodedBodySimA = B2_NULL_INDEX;
						}
						else
						{
							contactSim->encodedBodySimB = B2_NULL_INDEX;
						}
					}
					continue;
				}

				int localIndex = contact->localIndex;
				b2ContactSim* contactSim = b2Array_Get( awakeSet->contactSims, localIndex );

				if ( edgeIndex == 0 )
				{
					contactSim->encodedBodySimA = B2_NULL_INDEX;
				}
				else
				{
					contactSim->encodedBodySimB = B2_NULL_INDEX;
				}

				// the other body may still be awake, it still may go to sleep and then it will be responsible
				// for moving this contact to the disabled set.
				int otherEdgeIndex = edgeIndex ^ 1;
				int otherBodyId = contact->edges[otherEdgeIndex].bodyId;
				b2Body* otherBody = b2Array_Get( world->bodies, otherBodyId );
				if ( otherBody->setIndex == b2_awakeSet )
				{
					continue;
				}

				B2_ASSERT( contactSim->manifold.pointCount == 0 );
				B2_ASSERT( ( contact->flags & b2_contactTouchingFlag ) == 0 );

				// move the non-touching contact to the disabled set
				// Purr: which is written then (see b2SnapTrack)
				b2SnapTouchSet( world, b2_disabledSet );
				contact->setIndex = b2_disabledSet;
				contact->localIndex = disabledSet->contactSims.count;
				b2ContactSim* disabledContactSim = b2Array_Emplace( disabledSet->contactSims );
				memcpy( disabledContactSim, contactSim, sizeof( b2ContactSim ) );

				int movedLocalIndex = b2Array_RemoveSwap( awakeSet->contactSims, localIndex );
				if ( movedLocalIndex != B2_NULL_INDEX )
				{
					// fix moved element
					b2ContactSim* movedContactSim = awakeSet->contactSims.data + localIndex;
					b2Contact* movedContact = b2Array_Get( world->contacts, movedContactSim->contactId );
					B2_ASSERT( movedContact->localIndex == movedLocalIndex );
					movedContact->localIndex = localIndex;
					// Purr: another contact of the awake set
					b2SnapTouchContact( world, movedContactSim->contactId );
				}
			}
		}
	}

	// move touching contacts
	// this shuffles contacts in the awake set
	{
		for ( int i = 0; i < island->contacts.count; ++i )
		{
			b2ContactLink* link = island->contacts.data + i;
			b2Contact* contact = b2Array_Get( world->contacts, link->contactId );
			B2_ASSERT( contact->setIndex == b2_awakeSet );
			B2_ASSERT( contact->islandId == islandId );
			int colorIndex = contact->colorIndex;
			B2_ASSERT( 0 <= colorIndex && colorIndex < B2_GRAPH_COLOR_COUNT );

			b2GraphColor* color = world->constraintGraph.colors + colorIndex;

			// Remove bodies from graph coloring associated with this constraint
			if ( colorIndex != B2_OVERFLOW_INDEX )
			{
				// might clear a bit for a static body, but this has no effect
				b2ClearBit( &color->bodySet, contact->edges[0].bodyId );
				b2ClearBit( &color->bodySet, contact->edges[1].bodyId );
			}

			int localIndex = contact->localIndex;
			b2ContactSim* awakeContactSim = b2Array_Get( color->contactSims, localIndex );

			int sleepContactIndex = sleepSet->contactSims.count;
			b2ContactSim* sleepContactSim = b2Array_Emplace( sleepSet->contactSims );
			memcpy( sleepContactSim, awakeContactSim, sizeof( b2ContactSim ) );

			sleepContactSim->encodedBodySimA = b2SleepBodySimIndex( sleepContactSim->encodedBodySimA );
			sleepContactSim->encodedBodySimB = b2SleepBodySimIndex( sleepContactSim->encodedBodySimB );

			int movedLocalIndex = b2Array_RemoveSwap( color->contactSims, localIndex );
			if ( movedLocalIndex != B2_NULL_INDEX )
			{
				// fix moved element
				b2ContactSim* movedContactSim = color->contactSims.data + localIndex;
				b2Contact* movedContact = b2Array_Get( world->contacts, movedContactSim->contactId );
				B2_ASSERT( movedContact->localIndex == movedLocalIndex );
				movedContact->localIndex = localIndex;
				// Purr: another contact of the color (see b2SnapTrack)
				b2SnapTouchContact( world, movedContactSim->contactId );
			}

			contact->setIndex = sleepSetId;
			contact->colorIndex = B2_NULL_INDEX;
			contact->localIndex = sleepContactIndex;
		}
	}

	// move joints
	// this shuffles joints in the awake set
	{
		for ( int i = 0; i < island->joints.count; ++i )
		{
			b2JointLink* link = island->joints.data + i;
			b2Joint* joint = b2Array_Get( world->joints, link->jointId );
			B2_ASSERT( joint->setIndex == b2_awakeSet );
			B2_ASSERT( joint->islandId == islandId );
			int colorIndex = joint->colorIndex;
			int localIndex = joint->localIndex;

			B2_ASSERT( 0 <= colorIndex && colorIndex < B2_GRAPH_COLOR_COUNT );

			b2GraphColor* color = world->constraintGraph.colors + colorIndex;

			b2JointSim* awakeJointSim = b2Array_Get( color->jointSims, localIndex );

			if ( colorIndex != B2_OVERFLOW_INDEX )
			{
				// might clear a bit for a static body, but this has no effect
				b2ClearBit( &color->bodySet, joint->edges[0].bodyId );
				b2ClearBit( &color->bodySet, joint->edges[1].bodyId );
			}

			int sleepJointIndex = sleepSet->jointSims.count;
			b2JointSim* sleepJointSim = b2Array_Emplace( sleepSet->jointSims );
			memcpy( sleepJointSim, awakeJointSim, sizeof( b2JointSim ) );

			int movedIndex = b2Array_RemoveSwap( color->jointSims, localIndex );
			if ( movedIndex != B2_NULL_INDEX )
			{
				// fix moved element
				b2JointSim* movedJointSim = color->jointSims.data + localIndex;
				int movedId = movedJointSim->jointId;
				b2Joint* movedJoint = b2Array_Get( world->joints, movedId );
				B2_ASSERT( movedJoint->localIndex == movedIndex );
				movedJoint->localIndex = localIndex;
			}

			joint->setIndex = sleepSetId;
			joint->colorIndex = B2_NULL_INDEX;
			joint->localIndex = sleepJointIndex;
		}
	}

	// move island struct
	{
		B2_ASSERT( island->setIndex == b2_awakeSet );

		// Purr: an island that's told its set, and another of the awake set, which is told where it is in it
		// now (see b2SnapTrack)
		b2SnapTouchIslands( world );

		int islandIndex = island->localIndex;
		b2IslandSim* sleepIsland = b2Array_Emplace( sleepSet->islandSims );
		sleepIsland->islandId = islandId;

		int movedIslandIndex = b2Array_RemoveSwap( awakeSet->islandSims, islandIndex );
		if ( movedIslandIndex != B2_NULL_INDEX )
		{
			// fix index on moved element
			b2IslandSim* movedIslandSim = awakeSet->islandSims.data + islandIndex;
			int movedIslandId = movedIslandSim->islandId;
			b2Island* movedIsland = b2Array_Get( world->islands, movedIslandId );
			B2_ASSERT( movedIsland->localIndex == movedIslandIndex );
			movedIsland->localIndex = islandIndex;
		}

		island->setIndex = sleepSetId;
		island->localIndex = 0;
	}

	if ( world->splitIslandId == islandId )
	{
		world->splitIslandId = B2_NULL_INDEX;
	}

	b2ValidateSolverSets( world );
}

// This is called when joints are created between sets. I want to allow the sets
// to continue sleeping if both are asleep. Otherwise one set is waked.
// Islands will get merge when the set is waked.
void b2MergeSolverSets( b2World* world, int setId1, int setId2 )
{
	B2_ASSERT( setId1 >= b2_firstSleepingSet );
	B2_ASSERT( setId2 >= b2_firstSleepingSet );

	// Purr: every body, contact and joint of a set is moved: not followed one at a time (see b2SnapTrack)
	b2SnapTouchAll( world );

	b2SolverSet* set1 = b2Array_Get( world->solverSets, setId1 );
	b2SolverSet* set2 = b2Array_Get( world->solverSets, setId2 );

	// Move the fewest number of bodies
	if ( set1->bodySims.count < set2->bodySims.count )
	{
		b2SolverSet* tempSet = set1;
		set1 = set2;
		set2 = tempSet;

		int tempId = setId1;
		setId1 = setId2;
		setId2 = tempId;
	}

	// transfer bodies
	{
		b2Body* bodies = world->bodies.data;
		int bodyCount = set2->bodySims.count;
		for ( int i = 0; i < bodyCount; ++i )
		{
			b2BodySim* simSrc = set2->bodySims.data + i;

			b2Body* body = bodies + simSrc->bodyId;
			B2_ASSERT( body->setIndex == setId2 );
			body->setIndex = setId1;
			body->localIndex = set1->bodySims.count;

			b2BodySim* simDst = b2Array_Emplace( set1->bodySims );
			memcpy( simDst, simSrc, sizeof( b2BodySim ) );
		}
	}

	// transfer contacts
	{
		int contactCount = set2->contactSims.count;
		for ( int i = 0; i < contactCount; ++i )
		{
			b2ContactSim* contactSrc = set2->contactSims.data + i;

			b2Contact* contact = b2Array_Get( world->contacts, contactSrc->contactId );
			B2_ASSERT( contact->setIndex == setId2 );
			contact->setIndex = setId1;
			contact->localIndex = set1->contactSims.count;

			b2ContactSim* contactDst = b2Array_Emplace( set1->contactSims );
			memcpy( contactDst, contactSrc, sizeof( b2ContactSim ) );
		}
	}

	// transfer joints
	{
		int jointCount = set2->jointSims.count;
		for ( int i = 0; i < jointCount; ++i )
		{
			b2JointSim* jointSrc = set2->jointSims.data + i;

			b2Joint* joint = b2Array_Get( world->joints, jointSrc->jointId );
			B2_ASSERT( joint->setIndex == setId2 );
			joint->setIndex = setId1;
			joint->localIndex = set1->jointSims.count;

			b2JointSim* jointDst = b2Array_Emplace( set1->jointSims );
			memcpy( jointDst, jointSrc, sizeof( b2JointSim ) );
		}
	}

	// transfer islands
	{
		int islandCount = set2->islandSims.count;
		for ( int i = 0; i < islandCount; ++i )
		{
			b2IslandSim* islandSrc = set2->islandSims.data + i;
			int islandId = islandSrc->islandId;

			b2Island* island = b2Array_Get( world->islands, islandId );
			island->setIndex = setId1;
			island->localIndex = set1->islandSims.count;

			b2IslandSim* islandDst = b2Array_Emplace( set1->islandSims );
			memcpy( islandDst, islandSrc, sizeof( b2IslandSim ) );
		}
	}

	// Purr: a held set joined with one that isn't holds nothing from here on: what's to be held is held again
	if ( set1->held != set2->held )
	{
		set1->held = false;
		world->heldWoke = true;
	}

	// destroy the merged set
	b2DestroySolverSet( world, setId2 );

	b2ValidateSolverSets( world );
}

// Remove a body from a solver set and return the body swapped into the slot.
b2Body* b2RemoveBodySim( b2World* world, b2SolverSet* set, int localIndex )
{
	b2Array( b2BodySim )* bodySims = &set->bodySims;
	B2_ASSERT( 0 <= localIndex && localIndex < bodySims->count );
	int lastIndex = bodySims->count - 1;
	bodySims->count -= 1;

	// Purr: the set a body is taken out of (see b2SnapTrack)
	b2SnapTouchSet( world, set->setIndex );

	if ( localIndex == lastIndex )
	{
		return NULL;
	}

	bodySims->data[localIndex] = bodySims->data[lastIndex];
	b2Body* movedBody = b2Array_Get( world->bodies, bodySims->data[localIndex].bodyId );
	B2_ASSERT( movedBody->localIndex == lastIndex );
	movedBody->localIndex = localIndex;
	// Purr: and another body of that set, which is told where it is now
	b2SnapTouchBody( world, movedBody->id );

	return movedBody;
}

void b2TransferBody( b2World* world, b2SolverSet* targetSet, b2SolverSet* sourceSet, b2Body* body )
{
	B2_ASSERT( body->headContactKey == B2_NULL_INDEX );

	// Purr: not followed (see b2SnapTrack): the calls that come here write the next image whole anyway
	b2SnapTouchAll( world );

	if ( targetSet == sourceSet )
	{
		return;
	}

	// The use cases for transfer body (set body type, disable, etc) destroy all the contacts
	// first. Double check here because this function wouldn't work correctly otherwise.
	B2_ASSERT( body->headContactKey == B2_NULL_INDEX );

	int sourceIndex = body->localIndex;
	b2BodySim* sourceSim = b2Array_Get( sourceSet->bodySims, sourceIndex );

	int targetIndex = targetSet->bodySims.count;
	b2BodySim* targetSim = b2Array_Emplace( targetSet->bodySims );
	memcpy( targetSim, sourceSim, sizeof( b2BodySim ) );

	// Clear transient body flags
	body->flags &= ~b2_bodyTransientFlags;
	targetSim->flags &= ~( b2_isFast | b2_bodyTransientFlags );

	// Remove body sim from solver set that owns it
	b2Body* movedBody = b2RemoveBodySim( world, sourceSet, sourceIndex );
	if ( movedBody != NULL )
	{
		// Fixup the moved body's contact sims.
		b2RefreshBodyContactIndices( world, movedBody );
	}

	if ( sourceSet->setIndex == b2_awakeSet )
	{
		(void)b2Array_RemoveSwap( sourceSet->bodyStates, sourceIndex );
	}
	else if ( targetSet->setIndex == b2_awakeSet )
	{
		b2BodyState* state = b2Array_Emplace( targetSet->bodyStates );
		*state = b2_identityBodyState;
		state->flags = body->flags;
	}

	body->setIndex = targetSet->setIndex;
	body->localIndex = targetIndex;
}

void b2TransferJoint( b2World* world, b2SolverSet* targetSet, b2SolverSet* sourceSet, b2Joint* joint )
{
	if ( targetSet == sourceSet )
	{
		return;
	}

	// Purr: not followed (see b2SnapTrack)
	b2SnapTouchAll( world );

	int localIndex = joint->localIndex;
	int colorIndex = joint->colorIndex;

	// Retrieve source.
	b2JointSim* sourceSim;
	if ( sourceSet->setIndex == b2_awakeSet )
	{
		B2_ASSERT( 0 <= colorIndex && colorIndex < B2_GRAPH_COLOR_COUNT );
		b2GraphColor* color = world->constraintGraph.colors + colorIndex;

		sourceSim = b2Array_Get( color->jointSims, localIndex );
	}
	else
	{
		B2_ASSERT( colorIndex == B2_NULL_INDEX );
		sourceSim = b2Array_Get( sourceSet->jointSims, localIndex );
	}

	// Create target and copy. Fix joint.
	if ( targetSet->setIndex == b2_awakeSet )
	{
		b2AddJointToGraph( world, sourceSim, joint );
		joint->setIndex = b2_awakeSet;
	}
	else
	{
		joint->setIndex = targetSet->setIndex;
		joint->localIndex = targetSet->jointSims.count;
		joint->colorIndex = B2_NULL_INDEX;

		b2JointSim* targetSim = b2Array_Emplace( targetSet->jointSims );
		memcpy( targetSim, sourceSim, sizeof( b2JointSim ) );
	}

	// Destroy source.
	if ( sourceSet->setIndex == b2_awakeSet )
	{
		b2RemoveJointFromGraph( world, joint->edges[0].bodyId, joint->edges[1].bodyId, colorIndex, localIndex );
	}
	else
	{
		int movedIndex = b2Array_RemoveSwap( sourceSet->jointSims, localIndex );
		if ( movedIndex != B2_NULL_INDEX )
		{
			// fix swapped element
			b2JointSim* movedJointSim = sourceSet->jointSims.data + localIndex;
			int movedId = movedJointSim->jointId;
			b2Joint* movedJoint = b2Array_Get( world->joints, movedId );
			movedJoint->localIndex = localIndex;
		}
	}
}

// Purr: whether a body is in a held set (b2World_HoldBodies)
bool b2IsHeldBody( b2World* world, const b2Body* body )
{
	return world->holding && body->setIndex >= b2_firstSleepingSet &&
		   b2Array_Get( world->solverSets, body->setIndex )->held;
}

// Purr: how many bodies of a set's or an island's are among those given (a bit for each body id)
static int b2CountGiven( const uint64_t* given, const int* bodyIds, int count, int stride )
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
// for every four of those (b2KeepReached)
#define B2_REACH_LEAST 64
#define B2_REACH_SHARE 4

static inline bool b2IsGiven( const uint64_t* given, int bodyId )
{
	return ( given[bodyId >> 6] & ( (uint64_t)1 << ( bodyId & 63 ) ) ) != 0;
}

static inline void b2TakeGiven( uint64_t* given, int bodyId )
{
	given[bodyId >> 6] &= ~( (uint64_t)1 << ( bodyId & 63 ) );
}

// Purr: wakes the sleeping sets whose bodies awake ones touch: ones held before, where another held one woke or the
// world was made from an image since. What's between them is one island again, to be held or not by what's far now, as a
// contact of two bodies that sleep in two sets would be in the wrong one once either wakes.
static void b2WakeTouched( b2World* world )
{
	const b2SolverSet* awakeSet = b2Array_Get( world->solverSets, b2_awakeSet );
	int contactCount = 0;
	for ( int i = 0; i < awakeSet->islandSims.count; ++i )
	{
		contactCount += world->islands.data[awakeSet->islandSims.data[i].islandId].contacts.count;
	}
	size_t idsSize = (size_t)( contactCount > 0 ? contactCount : 1 ) * sizeof( int );
	int* bodyIds = b2Alloc( idsSize );
	int count = 0;
	for ( int i = 0; i < awakeSet->islandSims.count; ++i )
	{
		const b2Island* island = world->islands.data + awakeSet->islandSims.data[i].islandId;
		for ( int k = 0; k < island->contacts.count; ++k )
		{
			const b2ContactLink* link = island->contacts.data + k;
			if ( world->bodies.data[link->bodyIdA].setIndex >= b2_firstSleepingSet )
			{
				bodyIds[count++] = link->bodyIdA;
			}
			else if ( world->bodies.data[link->bodyIdB].setIndex >= b2_firstSleepingSet )
			{
				bodyIds[count++] = link->bodyIdB;
			}
		}
	}
	for ( int i = 0; i < count; ++i )
	{
		int setIndex = world->bodies.data[bodyIds[i]].setIndex;
		if ( setIndex >= b2_firstSleepingSet )
		{
			b2WakeSolverSet( world, setIndex );
		}
	}
	b2Free( bodyIds, idsSize );
}

// Purr: takes from the bodies to hold the ones that move what isn't held: all that's joined to a dynamic body that
// stays awake, by any number of joints, and what touches one, the nearest by contacts first, as far as
// B2_REACH_LEAST goes. So a crate being pushed gives way as it does on the server, a rag doll isn't torn in two, and
// a pile a body is in the middle of doesn't come along whole. A body that isn't dynamic feels nothing, so nothing
// stays awake for it.
static void b2KeepReached( b2World* world, uint64_t* given )
{
	b2SolverSet* awakeSet = b2Array_Get( world->solverSets, b2_awakeSet );
	int awakeCount = awakeSet->bodySims.count;
	size_t queueSize = (size_t)( awakeCount > 0 ? awakeCount : 1 ) * sizeof( int );
	int* queue = b2Alloc( queueSize );
	int count = 0;
	for ( int i = 0; i < awakeCount; ++i )
	{
		int bodyId = awakeSet->bodySims.data[i].bodyId;
		if ( b2IsGiven( given, bodyId ) == false )
		{
			queue[count++] = bodyId;
		}
	}

	int left = B2_REACH_LEAST + count / B2_REACH_SHARE;
	for ( int i = 0; i < count; ++i )
	{
		b2Body* body = b2Array_Get( world->bodies, queue[i] );
		if ( body->type != b2_dynamicBody )
		{
			continue;
		}

		int jointKey = body->headJointKey;
		while ( jointKey != B2_NULL_INDEX )
		{
			b2Joint* joint = b2Array_Get( world->joints, jointKey >> 1 );
			int otherId = joint->edges[( jointKey & 1 ) ^ 1].bodyId;
			jointKey = joint->edges[jointKey & 1].nextKey;
			if ( b2IsGiven( given, otherId ) && world->bodies.data[otherId].setIndex == b2_awakeSet )
			{
				b2TakeGiven( given, otherId );
				queue[count++] = otherId;
			}
		}

		int contactKey = left > 0 ? body->headContactKey : B2_NULL_INDEX;
		while ( contactKey != B2_NULL_INDEX && left > 0 )
		{
			b2Contact* contact = b2Array_Get( world->contacts, contactKey >> 1 );
			int otherId = contact->edges[( contactKey & 1 ) ^ 1].bodyId;
			contactKey = contact->edges[contactKey & 1].nextKey;
			if ( ( contact->flags & b2_contactTouchingFlag ) != 0 && b2IsGiven( given, otherId ) &&
				 world->bodies.data[otherId].setIndex == b2_awakeSet )
			{
				b2TakeGiven( given, otherId );
				queue[count++] = otherId;
				left -= 1;
			}
		}
	}
	b2Free( queue, queueSize );
}

// Purr: an awake body that isn't to be held
static inline bool b2StaysAwake( b2World* world, const uint64_t* given, int bodyId )
{
	return world->bodies.data[bodyId].setIndex == b2_awakeSet && b2IsGiven( given, bodyId ) == false;
}

// Purr: the bodies of an awake island that are to be held, into an island of their own, with what's between them alone.
// A contact with a body that stays awake is that one's, as when one starts (b2LinkContact). Which island it is.
static int b2PartHeld( b2World* world, const uint64_t* given, int islandId, int heldCount )
{
	int partId = b2CreateIsland( world, b2_awakeSet )->islandId;
	b2Island* part = b2Array_Get( world->islands, partId );
	b2Island* island = b2Array_Get( world->islands, islandId );
	b2Array_Reserve( part->bodies, heldCount );
	b2Array_Reserve( part->contacts, island->contacts.count );
	b2Array_Reserve( part->joints, island->joints.count );

	int kept = 0;
	for ( int i = 0; i < island->bodies.count; ++i )
	{
		int bodyId = island->bodies.data[i];
		b2Body* body = b2Array_Get( world->bodies, bodyId );
		if ( b2IsGiven( given, bodyId ) )
		{
			body->islandId = partId;
			body->islandIndex = part->bodies.count;
			b2Array_Push( part->bodies, bodyId );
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
		b2ContactLink link = island->contacts.data[i];
		b2Contact* contact = b2Array_Get( world->contacts, link.contactId );
		if ( b2StaysAwake( world, given, link.bodyIdA ) || b2StaysAwake( world, given, link.bodyIdB ) )
		{
			contact->islandIndex = kept;
			island->contacts.data[kept++] = link;
		}
		else
		{
			contact->islandId = partId;
			contact->islandIndex = part->contacts.count;
			b2Array_Push( part->contacts, link );
		}
	}
	island->contacts.count = kept;

	// All that's joined to a dynamic body that stays awake stays awake (b2KeepReached), so a joint with a held
	// body moves nothing that isn't
	kept = 0;
	for ( int i = 0; i < island->joints.count; ++i )
	{
		b2JointLink link = island->joints.data[i];
		b2Joint* joint = b2Array_Get( world->joints, link.jointId );
		if ( b2IsGiven( given, link.bodyIdA ) == false && b2IsGiven( given, link.bodyIdB ) == false )
		{
			joint->islandIndex = kept;
			island->joints.data[kept++] = link;
		}
		else
		{
			joint->islandId = partId;
			joint->islandIndex = part->joints.count;
			b2Array_Push( part->joints, link );
		}
	}
	island->joints.count = kept;

	// Neither may be connected any more
	part->constraintRemoveCount = island->constraintRemoveCount + 1;
	island->constraintRemoveCount += 1;
	return partId;
}

// Purr: hold bodies for a client's predicted ticks, which leave out what's far from its player (box2d.h).
// What it writes is followed as falling asleep is (b2SleepIsland). Which sets are held isn't in an image.
void b2World_HoldBodies( b2WorldId worldId, const b2BodyId* bodyIds, int count )
{
	b2World* world = b2GetWorldFromId( worldId );
	B2_ASSERT( world->locked == false );
	if ( world->locked || b2World_IsHolding( worldId ) || count <= 0 )
	{
		return;
	}

	b2WakeTouched( world );

	// The static ones are left out: they're in no island, and nothing else tells them from an awake one below
	int words = ( world->bodies.count + 63 ) >> 6;
	uint64_t* given = b2Alloc( (size_t)words * sizeof( uint64_t ) );
	memset( given, 0, (size_t)words * sizeof( uint64_t ) );
	for ( int i = 0; i < count; ++i )
	{
		if ( b2Body_IsValid( bodyIds[i] ) == false )
		{
			continue;
		}
		int bodyId = bodyIds[i].index1 - 1;
		if ( world->bodies.data[bodyId].setIndex >= b2_awakeSet )
		{
			given[bodyId >> 6] |= (uint64_t)1 << ( bodyId & 63 );
		}
	}
	b2KeepReached( world, given );

	// Sleeping sets of given bodies alone stay so. A set made by an island falling asleep below isn't
	// looked at again: it's held as it's made.
	int setCount = world->solverSets.count;
	for ( int setIndex = b2_firstSleepingSet; setIndex < setCount; ++setIndex )
	{
		b2SolverSet* set = world->solverSets.data + setIndex;
		if ( set->setIndex == B2_NULL_INDEX || set->bodySims.count == 0 || set->held )
		{
			continue;
		}
		if ( b2CountGiven( given, &set->bodySims.data[0].bodyId, set->bodySims.count, (int)sizeof( b2BodySim ) ) ==
			 set->bodySims.count )
		{
			set->held = true;
		}
	}

	// The given bodies of awake islands fall asleep, held. Which islands, first: each one that falls asleep
	// moves others in the awake set's array.
	b2SolverSet* awakeSet = b2Array_Get( world->solverSets, b2_awakeSet );
	int islandCount = awakeSet->islandSims.count;
	size_t idsSize = (size_t)( islandCount > 0 ? islandCount : 1 ) * sizeof( int );
	int* islandIds = b2Alloc( idsSize );
	for ( int i = 0; i < islandCount; ++i )
	{
		islandIds[i] = awakeSet->islandSims.data[i].islandId;
	}

	world->holding = true;
	world->heldWoke = false;
	for ( int i = 0; i < islandCount; ++i )
	{
		int islandId = islandIds[i];
		b2Island* island = b2Array_Get( world->islands, islandId );
		int heldCount = b2CountGiven( given, island->bodies.data, island->bodies.count, (int)sizeof( int ) );
		if ( heldCount == 0 )
		{
			continue;
		}
		if ( heldCount < island->bodies.count )
		{
			islandId = b2PartHeld( world, given, islandId, heldCount );
		}
		int firstBodyId = b2Array_Get( world->islands, islandId )->bodies.data[0];
		b2SleepIsland( world, islandId );
		b2Array_Get( world->solverSets, world->bodies.data[firstBodyId].setIndex )->held = true;
	}

	b2Free( islandIds, idsSize );
	b2Free( given, (size_t)words * sizeof( uint64_t ) );
	b2ValidateSolverSets( world );
	b2ValidateContacts( world );
}

bool b2World_IsHolding( b2WorldId worldId )
{
	b2World* world = b2GetWorldFromId( worldId );
	return world != NULL && world->holding && world->heldWoke == false;
}
