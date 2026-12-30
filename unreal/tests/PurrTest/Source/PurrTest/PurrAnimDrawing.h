#pragma once

// Animations and Animation Blueprints drawn as the editor would, on the body Unreal comes with

#include "AnimGraphNode_Root.h"
#include "AnimGraphNode_SequencePlayer.h"
#include "AnimGraphNode_StateMachine.h"
#include "AnimGraphNode_StateResult.h"
#include "AnimGraphNode_TransitionResult.h"
#include "AnimStateEntryNode.h"
#include "AnimStateNode.h"
#include "AnimStateTransitionNode.h"
#include "Animation/AnimSequence.h"
#include "AnimationStateGraph.h"
#include "AnimationStateMachineGraph.h"
#include "AnimationTransitionGraph.h"
#include "Engine/SkeletalMesh.h"
#include "Kismet/KismetMathLibrary.h"
#include "PurrDrawing.h"

inline const TCHAR* const Character = TEXT("/Engine/Tutorial/SubEditors/TutorialAssets/Character/");

inline USkeletalMesh* Body()
{
	return LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("%sTutorialTPP.TutorialTPP"), Character));
}

inline UAnimSequence* Known(const TCHAR* Name)
{
	return LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("%s%s.%s"), Character, Name, Name));
}

// A sequence that turns some bones away from their rest and back so many times, by so many degrees in the middle of each
inline UAnimSequence* Turning(const TCHAR* Name, USkeletalMesh* On, int32 Frames, TArrayView<const TPair<const TCHAR*, FRotator>> Bones, int32 Times = 1)
{
	UAnimSequence* Made = NewObject<UAnimSequence>(CreatePackage(*(FString(TEXT("/Temp/")) + Name)), Name, RF_Public | RF_Standalone);
	Made->SetSkeleton(On->GetSkeleton());
	IAnimationDataController& To = Made->GetController();
	To.InitializeModel();
	To.OpenBracket(FText::FromString(Name), false);
	To.SetFrameRate(FFrameRate(30, 1), false);
	To.SetNumberOfFrames(Frames, false);
	const FReferenceSkeleton& Skeleton = On->GetRefSkeleton();
	for (const TPair<const TCHAR*, FRotator>& One : Bones)
	{
		const FTransform& Rest = Skeleton.GetRefBonePose()[Skeleton.FindBoneIndex(One.Key)];
		TArray<FVector3f> Places, Scales;
		TArray<FQuat4f> Turns;
		for (int32 i = 0; i <= Frames; i++)
		{
			Places.Add(FVector3f(Rest.GetLocation()));
			Scales.Add(FVector3f::OneVector);
			Turns.Add(FQuat4f(Rest.GetRotation() * (One.Value * FMath::Abs(FMath::Sin(UE_PI * Times * i / Frames))).Quaternion()));
		}
		To.AddBoneCurve(One.Key, false);
		To.SetBoneTrackKeys(One.Key, Places, Turns, Scales, false);
	}
	To.NotifyPopulated();
	To.CloseBracket(false);
	return Made;
}

/** An Animation Blueprint, a state and a way between two at a time. */
struct FAnimDrawing : FDrawing
{
	using FDrawing::FDrawing;

	UAnimGraphNode_SequencePlayer* Plays(UAnimSequence* Sequence, bool bLoop)
	{
		UAnimGraphNode_SequencePlayer* Node = Add<UAnimGraphNode_SequencePlayer>([](UAnimGraphNode_SequencePlayer*) {});
		Node->Node.SetSequence(Sequence);
		Node->Node.SetLoopAnimation(bLoop);
		return Node;
	}

	UAnimStateNode* State(UEdGraph* Machine, const TCHAR* Name, TFunctionRef<UEdGraphNode*()> Pose)
	{
		Graph = Machine;
		UAnimStateNode* Node = Add<UAnimStateNode>([](UAnimStateNode*) {});
		FBlueprintEditorUtils::RenameGraph(Node->BoundGraph, Name);
		Graph = Node->BoundGraph;
		Wire(Pose(), TEXT("Pose"), CastChecked<UAnimationStateGraph>(Graph)->MyResultNode, TEXT("Result"));
		return Node;
	}

	UAnimStateNode* State(UEdGraph* Machine, const TCHAR* Name, UAnimSequence* Sequence, bool bLoop)
	{
		return State(Machine, Name, [=, this] { return Plays(Sequence, bLoop); });
	}

	// The nodes of a rule that compares a variable of real numbers with one
	UEdGraphNode* Compares(const TCHAR* Variable, const TCHAR* How, const TCHAR* Than)
	{
		UEdGraphNode* Is = Call(UKismetMathLibrary::StaticClass(), How);
		Wire(Get(Variable), Variable, Is, TEXT("A"));
		Say(Is, TEXT("B"), Than);
		return Is;
	}

	// The machine a new Animation Blueprint shows
	UAnimationStateMachineGraph* Machine(const TCHAR* Name, UAnimGraphNode_StateMachine*& Node)
	{
		Node = Add<UAnimGraphNode_StateMachine>([](UAnimGraphNode_StateMachine*) {});
		FBlueprintEditorUtils::RenameGraph(Node->EditorStateMachineGraph, Name);
		return Node->EditorStateMachineGraph;
	}

	// What the whole graph gives
	void Gives(UEdGraph* Whole, UEdGraphNode* Pose)
	{
		TArray<UAnimGraphNode_Root*> Out;
		Whole->GetNodesOfClass(Out);
		Graph = Whole;
		Wire(Pose, TEXT("Pose"), Out[0], TEXT("Result"));
	}

	// Rule: gives the node and the pin of a bool that says when, of the transition's own graph. None: as the state's animation ends
	UAnimStateTransitionNode* Way(UEdGraph* Machine, UAnimStateNode* From, UAnimStateNode* To, float Seconds, TFunction<UEdGraphNode*()> Rule, const TCHAR* Gives = TEXT("ReturnValue"))
	{
		Graph = Machine;
		UAnimStateTransitionNode* Node = Add<UAnimStateTransitionNode>([](UAnimStateTransitionNode*) {});
		Node->CreateConnections(From, To);
		Node->CrossfadeDuration = Seconds;
		Node->bAutomaticRuleBasedOnSequencePlayerInState = !Rule;
		Graph = Node->BoundGraph;
		if (Rule)
		{
			Wire(Rule(), Gives, CastChecked<UAnimationTransitionGraph>(Graph)->MyResultNode, TEXT("bCanEnterTransition"));
		}
		return Node;
	}
};
