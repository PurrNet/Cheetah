// SPDX-FileCopyrightText: 2026 Erin Catto
// SPDX-License-Identifier: MIT

#pragma once

#include "container.h"

#include "box3d/base.h"

// Purr: how many elements a block holds at most. Each allocator has its own count (blockExponent), a smaller one for
// large elements (see ../CHANGES.md, Manifold blocks)
#define B3_BLOCK_EXPONENT 8
#define B3_BLOCK_ALIGNMENT 16

typedef struct b3Block
{
	char* memory;
} b3Block;

b3DeclareArray( b3Block );

typedef struct b3BlockAllocator
{
	b3Array( b3Block ) blocks;
	void* freeList;
	int elementSize;
	int blockExponent; // A block holds 1 << blockExponent elements
	int nextIndex;
	int allocationCount;
} b3BlockAllocator;

// Element must be large enough to hold a pointer. The element size is rounded up to B3_BLOCK_ALIGNMENT.
// A block holds as many elements as fit in blockBytes, a power of two from 1 to 1 << B3_BLOCK_EXPONENT, and is
// allocated when an element first needs it.
b3BlockAllocator b3CreateBlockAllocator( int elementSize, int blockBytes );
void b3DestroyBlockAllocator( b3BlockAllocator* allocator );

static inline int b3GetBlockBytes( const b3BlockAllocator* allocator )
{
	return allocator->elementSize << allocator->blockExponent;
}

// Returns one element of elementSize contiguous bytes. Address is stable until freed.
void* b3AllocateElement( b3BlockAllocator* allocator );
void b3FreeElement( b3BlockAllocator* allocator, void* element );
