#pragma once

#include "CoreMinimal.h"
#include "PurrAnimGraph.h"

/** An animation as the match plays it: its poses on a mesh at even times, as PURRCLIP (packages/animator/animator_bridge.c). */
struct FPurrAnimClip
{
	double Length = 1, Rate = 1;
	int32 Frames = 1, Tracks = 0;
	TArray<int32> TrackOf; // Each bone's. None where it stays as it rests
	bool bRooted = false;
	TArray<uint8> Samples;

	FPurrAnimClip(const FPurrAnimGraph& Graph, const FPurrAnimGraph::FClip& Clip, const USkeletalMesh* Mesh);
};

/** One of an animation's curves, as the match has it: keys that hold their value until the next one, or go there evenly. */
struct FPurrAnimCurve
{
	struct FKey
	{
		double Time = 0, Value = 0;
		bool bHolds = false;
	};
	FName Name;
	TArray<FKey> Keys;

	/** The names of all an animation has, a composite's parts' too. */
	static TSet<FName> NamesOf(const UAnimSequenceBase* Of);
	static TArray<FPurrAnimCurve> Of(const FPurrAnimGraph::FClip& Clip, const USkeletalMesh* Mesh, TFunctionRef<bool(FName)> Wanted);
};
