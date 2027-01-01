// Animation Blueprints: state machines, blends, blend spaces, notifies and root motion, by where the bones are after each tick

#include "Actors.h"
#include "AnimGraphNode_ApplyAdditive.h"
#include "AnimGraphNode_BlendListByBool.h"
#include "AnimGraphNode_BlendListByInt.h"
#include "AnimGraphNode_BlendSpaceEvaluator.h"
#include "AnimGraphNode_BlendSpacePlayer.h"
#include "AnimGraphNode_Inertialization.h"
#include "AnimGraphNode_LayeredBoneBlend.h"
#include "AnimGraphNode_SaveCachedPose.h"
#include "AnimGraphNode_SequenceEvaluator.h"
#include "AnimGraphNode_TwoWayBlend.h"
#include "AnimGraphNode_UseCachedPose.h"
#include "AnimStateConduitNode.h"
#include "Animation/BlendSpace.h"
#include "Animation/BlendSpace1D.h"
#include "K2Node_AnimGetter.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "PurrAnimDrawing.h"
#include "Scene.h"

using namespace Against;

namespace
{
	const TCHAR* const Bones = TEXT("Hand* Foot* Head* Arm");
	const TCHAR* const Over = TEXT("Greater_DoubleDouble");
	const TCHAR* const Under = TEXT("Less_DoubleDouble");

	// ---- Animations ----

	UAnimSequence* Kept(const TCHAR* Name, TFunctionRef<UAnimSequence*()> Make) // Made once
	{
		static TMap<FString, UAnimSequence*> Had;
		UAnimSequence*& Is = Had.FindOrAdd(Name);
		if (!Is) (Is = Make())->AddToRoot();
		return Is;
	}
	UAnimSequence* Idle() { return Known(TEXT("Tutorial_Idle")); }
	UAnimSequence* Walk() { return Known(TEXT("Tutorial_Walk_Fwd")); }
	UAnimSequence* Raise()
	{
		return Kept(TEXT("Against_Raise"), [] { return Turning(TEXT("Against_Raise"), Body(), 60, { { TEXT("upperarm_r"), FRotator(0, 70, 30) }, { TEXT("lowerarm_r"), FRotator(0, 0, 45) } }); });
	}
	UAnimSequence* Bow()
	{
		return Kept(TEXT("Against_Bow"), [] { return Turning(TEXT("Against_Bow"), Body(), 24, { { TEXT("spine_02"), FRotator(0, 40, 0) }, { TEXT("calf_l"), FRotator(0, 40, 0) } }); });
	}
	UAnimSequence* Stride()
	{
		return Kept(TEXT("Against_Stride"), [] { return Turning(TEXT("Against_Stride"), Body(), 36, { { TEXT("thigh_l"), FRotator(0, 30, 0) }, { TEXT("spine_02"), FRotator(0, 0, 30) } }); });
	}
	UAnimSequence* Jog()
	{
		return Kept(TEXT("Against_Jog"), [] { return Turning(TEXT("Against_Jog"), Body(), 21, { { TEXT("thigh_l"), FRotator(0, 60, 0) }, { TEXT("spine_02"), FRotator(0, 0, 60) } }); });
	}
	void Says(UAnimSequence* On, const TCHAR* Name, float At)
	{
		FAnimNotifyEvent& Is = On->Notifies.AddDefaulted_GetRef();
		Is.NotifyName = Name;
		Is.Link(On, At);
		Is.TriggerTimeOffset = GetTriggerTimeOffsetForType(On->CalculateOffsetForNotify(At));
		Is.TrackIndex = 0;
		On->RefreshCacheData();
	}
	// A swing of 0.6 s that strikes at some time of it
	UAnimSequence* Swing(const TCHAR* Name, std::initializer_list<float> At, const TCHAR* Also = nullptr)
	{
		return Kept(Name, [&]
		{
			UAnimSequence* Is = Turning(Name, Body(), 18, { { TEXT("spine_02"), FRotator(0, 40, 20) }, { TEXT("upperarm_r"), FRotator(50, 0, 60) } });
			for (const float One : At) Says(Is, TEXT("Struck"), One);
			if (Also) Says(Is, Also, *At.begin());
			return Is;
		});
	}
	UAnimSequence* Swing() { return Swing(TEXT("Against_Swing"), { 0.25f }); }

	// One that swings and steps, whose notifies are set up otherwise
	UAnimSequence* Told(const TCHAR* Name, UAnimSequence* (*Like)(), TFunctionRef<void(FAnimNotifyEvent&)> Set)
	{
		return Kept(Name, [&]
		{
			UAnimSequence* Is = DuplicateObject<UAnimSequence>(Like(), CreatePackage(*(FString(TEXT("/Temp/")) + Name)), Name);
			Is->SetFlags(RF_Public | RF_Standalone);
			for (FAnimNotifyEvent& One : Is->Notifies) Set(One);
			Is->RefreshCacheData();
			return Is;
		});
	}
	UAnimSequence* Step()
	{
		return Kept(TEXT("Against_Step"), []
		{
			UAnimSequence* Is = Turning(TEXT("Against_Step"), Body(), 18, { { TEXT("thigh_l"), FRotator(0, 40, 0) }, { TEXT("upperarm_r"), FRotator(0, 50, 0) } });
			Says(Is, TEXT("Stepped"), 0.27f);
			return Is;
		});
	}

	// One whose first bone goes ahead by so much, and turns. (Unreal finds its track only where it's the first)
	UAnimSequence* Goes(const TCHAR* Name, const FVector& By, double Turn)
	{
		return Kept(Name, [&]
		{
			const FName Root = Body()->GetRefSkeleton().GetBoneName(0);
			const FString First = Root.ToString();
			UAnimSequence* Is = Turning(Name, Body(), 30, { { *First, FRotator::ZeroRotator }, { TEXT("thigh_l"), FRotator(0, 30, 0) } });
			const FTransform Rest = Body()->GetRefSkeleton().GetRefBonePose()[0];
			TArray<FVector3f> Places, Scales;
			TArray<FQuat4f> Turns;
			for (int32 i = 0; i <= 30; i++)
			{
				Places.Add(FVector3f(Rest.GetLocation() + By * i / 30.0));
				Turns.Add(FQuat4f(FQuat(FVector::UpVector, FMath::DegreesToRadians(Turn * i / 30.0)) * Rest.GetRotation()));
				Scales.Add(FVector3f::OneVector);
			}
			Is->GetController().SetBoneTrackKeys(Root, Places, Turns, Scales, false);
			Is->bEnableRootMotion = true;
			return Is;
		});
	}

	// One whose hip grows to twice its size and back
	UAnimSequence* Swells()
	{
		return Kept(TEXT("Against_Swells"), []
		{
			UAnimSequence* Is = Turning(TEXT("Against_Swells"), Body(), 30, { { TEXT("pelvis"), FRotator::ZeroRotator } });
			const FReferenceSkeleton& Skeleton = Body()->GetRefSkeleton();
			const FTransform Rest = Skeleton.GetRefBonePose()[Skeleton.FindBoneIndex(TEXT("pelvis"))];
			TArray<FVector3f> Places, Scales;
			TArray<FQuat4f> Turns;
			for (int32 i = 0; i <= 30; i++)
			{
				Places.Add(FVector3f(Rest.GetLocation()));
				Turns.Add(FQuat4f(Rest.GetRotation()));
				Scales.Add(FVector3f(1 + FMath::Abs(FMath::Sin(UE_PI * i / 30))));
			}
			Is->GetController().SetBoneTrackKeys(TEXT("pelvis"), Places, Turns, Scales, false);
			return Is;
		});
	}

	// A box on its hip, and no other
	UPhysicsAsset* Hip(const TCHAR* Name, bool bKeeps)
	{
		static TMap<FString, UPhysicsAsset*> Had;
		UPhysicsAsset*& Is = Had.FindOrAdd(Name);
		if (Is) return Is;
		Is = DuplicateObject<UPhysicsAsset>(Body()->GetPhysicsAsset(), CreatePackage(*(FString(TEXT("/Temp/")) + Name)), Name);
		Is->SetFlags(RF_Public | RF_Standalone);
		Is->AddToRoot();
		Is->ConstraintSetup.Reset();
		Is->SkeletalBodySetups.RemoveAll([](const TObjectPtr<USkeletalBodySetup>& One) { return One->BoneName != TEXT("pelvis"); });
		check(Is->SkeletalBodySetups.Num() == 1);
		USkeletalBodySetup* Its = Is->SkeletalBodySetups[0];
		Its->AggGeom.EmptyElements();
		Its->AggGeom.BoxElems.Add(FKBoxElem(20, 30, 40));
		Its->bSkipScaleFromAnimation = bKeeps;
		Its->InvalidatePhysicsData();
		Its->CreatePhysicsMeshes();
		Is->UpdateBodySetupIndexMap();
		Is->UpdateBoundsBodiesArray();
		return Is;
	}

	struct FSample
	{
		UAnimSequence* Of;
		FVector At;
	};
	template <typename T>
	T* Space(const TCHAR* Name, double Most, std::initializer_list<FSample> Has, TFunction<void(T&)> Set = {})
	{
		static TMap<FString, T*> Had;
		T*& Is = Had.FindOrAdd(Name);
		if (Is) return Is;
		Is = NewObject<T>(CreatePackage(*(FString(TEXT("/Temp/")) + Name)), Name, RF_Public | RF_Standalone);
		Is->AddToRoot();
		Is->SetSkeleton(Body()->GetSkeleton());
		const FStructProperty* Axes = FindFProperty<FStructProperty>(UBlendSpace::StaticClass(), TEXT("BlendParameters"));
		for (int32 i = 0; i < 2; i++)
		{
			FBlendParameter* One = Axes->ContainerPtrToValuePtr<FBlendParameter>(Is, i);
			One->Min = i ? -1 : 0;
			One->Max = i ? 1 : Most;
		}
		if (Set) Set(*Is);
		for (const FSample& One : Has) Is->AddSample(One.Of, One.At);
		Is->ValidateSampleData();
		Is->ResampleData();
		return Is;
	}

	// ---- Graphs ----

	struct FPlays : FAnimDrawing
	{
		UEdGraph* Whole;
		UAnimationStateMachineGraph* States = nullptr;

		FPlays(const TCHAR* Name) : FAnimDrawing(Name, Body()->GetSkeleton())
		{
			FBlueprintEditorUtils::AddMemberVariable(Blueprint, TEXT("Speed"), Type(S::PC_Real));
			FBlueprintEditorUtils::AddMemberVariable(Blueprint, TEXT("Lean"), Type(S::PC_Real));
			FBlueprintEditorUtils::AddMemberVariable(Blueprint, TEXT("Along"), Type(S::PC_Real));
			FBlueprintEditorUtils::AddMemberVariable(Blueprint, TEXT("Stance"), Type(S::PC_Int));
			FBlueprintEditorUtils::AddMemberVariable(Blueprint, TEXT("Strike"), Type(S::PC_Boolean));
			Compile();
			Whole = Graph;
		}
		void Gives(UEdGraphNode* Pose) { FAnimDrawing::Gives(Whole, Pose); }
		// A number of a node's Details
		static UAnimGraphNode_SequencePlayer* Of(UAnimGraphNode_SequencePlayer* Node, const TCHAR* Name, float Is)
		{
			*CastFieldChecked<FFloatProperty>(FAnimNode_SequencePlayer::StaticStruct()->FindPropertyByName(Name))->ContainerPtrToValuePtr<float>(&Node->Node) = Is;
			return Node;
		}
		// ...or the pin that it has once it's asked for there
		static void Show(UAnimGraphNode_Base* Node, const TCHAR* Name)
		{
			Node->SetPinVisibility(true, Node->ShowPinForProperties.IndexOfByPredicate([Name](const FOptionalPinFromProperty& One) { return One.PropertyName == Name; }));
		}
		UAnimGraphNode_StateMachine* Machine(const TCHAR* Name = TEXT("Moves"))
		{
			Graph = Whole;
			UAnimGraphNode_StateMachine* Node = nullptr;
			States = FAnimDrawing::Machine(Name, Node);
			return Node;
		}
		UAnimStateNode* State(const TCHAR* Name, UAnimSequence* Of, bool bLoop = true) { return FAnimDrawing::State(States, Name, Of, bLoop); }
		UAnimStateNode* State(const TCHAR* Name, TFunctionRef<UEdGraphNode*()> Pose) { return FAnimDrawing::State(States, Name, Pose); }
		void Starts(UAnimStateNode* At) { States->EntryNode->Pins[0]->MakeLinkTo(At->GetInputPin()); }
		// By a variable of real numbers
		UAnimStateTransitionNode* When(UAnimStateNode* From, UAnimStateNode* To, float Seconds, const TCHAR* How, const TCHAR* Than, const TCHAR* Of = TEXT("Speed"))
		{
			return Way(States, From, To, Seconds, [=, this] { return Compares(Of, How, Than); });
		}
		UAnimStateTransitionNode* WhenStruck(UAnimStateNode* From, UAnimStateNode* To, float Seconds)
		{
			return Way(States, From, To, Seconds, [this] { return Get(TEXT("Strike")); }, TEXT("Strike"));
		}
		UAnimStateTransitionNode* AtTheEnd(UAnimStateNode* From, UAnimStateNode* To, float Seconds) { return Way(States, From, To, Seconds, nullptr); }
		// By how much is left of what a state plays, or how long it has been in it
		UAnimStateTransitionNode* ByTime(UAnimStateNode* From, UAnimStateNode* To, float Seconds, const TCHAR* Asks, const TCHAR* How, const TCHAR* Than)
		{
			return Way(States, From, To, Seconds, [=, this]
			{
				UEdGraphNode* Asked = Add<UK2Node_AnimGetter>([&](UK2Node_AnimGetter* Node)
				{
					Node->SetFromFunction(UAnimInstance::StaticClass()->FindFunctionByName(Asks));
					Node->GetterClass = UAnimInstance::StaticClass();
					Node->SourceAnimBlueprint = CastChecked<UAnimBlueprint>(Blueprint);
					Node->SourceNode = States->OwnerAnimGraphNode;
					Node->SourceStateNode = From;
				});
				UEdGraphNode* Is = Call(UKismetMathLibrary::StaticClass(), How);
				Wire(Asked, TEXT("ReturnValue"), Is, TEXT("A"));
				Say(Is, TEXT("B"), Than);
				return Is;
			});
		}
		// By a variable's time, put there or gone to
		UAnimGraphNode_SequenceEvaluator* At(UAnimSequence* Of, const TCHAR* By, bool bPut)
		{
			UAnimGraphNode_SequenceEvaluator* Node = Add<UAnimGraphNode_SequenceEvaluator>([](UAnimGraphNode_SequenceEvaluator*) {});
			Node->Node.SetSequence(Of);
			CastFieldChecked<FBoolProperty>(FAnimNode_SequenceEvaluator::StaticStruct()->FindPropertyByName(TEXT("bTeleportToExplicitTime")))->SetPropertyValue_InContainer(&Node->Node, bPut);
			Wire(Get(By), By, Node, TEXT("ExplicitTime"));
			return Node;
		}
		UEdGraphNode* At(UBlendSpace* Of, const TCHAR* By, bool bPut)
		{
			UAnimGraphNode_BlendSpaceEvaluator* Node = Add<UAnimGraphNode_BlendSpaceEvaluator>([](UAnimGraphNode_BlendSpaceEvaluator*) {});
			Node->Node.SetBlendSpace(Of);
			Node->Node.bTeleportToNormalizedTime = bPut;
			Wire(Get(TEXT("Speed")), TEXT("Speed"), Node, TEXT("X"));
			Wire(Get(By), By, Node, TEXT("NormalizedTime"));
			return Node;
		}
		// Two over each other, in step
		UEdGraphNode* InStep(UAnimSequence* Leads, UAnimSequence* Follows)
		{
			UAnimGraphNode_LayeredBoneBlend* Both = Add<UAnimGraphNode_LayeredBoneBlend>([](UAnimGraphNode_LayeredBoneBlend*) {});
			Both->Node.LayerSetup[0].BranchFilters.AddDefaulted();
			Both->Node.LayerSetup[0].BranchFilters[0].BoneName = TEXT("spine_01");
			for (UAnimSequence* One : { Leads, Follows })
			{
				UAnimGraphNode_SequencePlayer* Node = Plays(One, true);
				Node->Node.SetGroupName(TEXT("Feet"));
				Node->Node.SetGroupMethod(EAnimSyncMethod::SyncGroup);
				Node->Node.SetGroupRole(One == Leads ? EAnimGroupRole::AlwaysLeader : EAnimGroupRole::AlwaysFollower);
				Wire(Node, TEXT("Pose"), Both, One == Leads ? TEXT("BasePose") : TEXT("BlendPoses_0"));
			}
			return Both;
		}
		UEdGraphNode* Mixes(UBlendSpace* Of, const TCHAR* X = TEXT("Speed"), const TCHAR* Y = nullptr)
		{
			UAnimGraphNode_BlendSpacePlayer* Node = Add<UAnimGraphNode_BlendSpacePlayer>([](UAnimGraphNode_BlendSpacePlayer*) {});
			Node->Node.SetBlendSpace(Of);
			Wire(Get(X), X, Node, TEXT("X"));
			if (Y) Wire(Get(Y), Y, Node, TEXT("Y"));
			return Node;
		}
	};

	UClass* Of(const TCHAR* Name, const TFunction<void(FPlays&)>& Draw) // Drawn once
	{
		static TMap<FString, UClass*> Had;
		UClass*& Is = Had.FindOrAdd(Name);
		if (!Is)
		{
			FString Called = FString(TEXT("ABP_")) + Name;
			Called.ReplaceInline(TEXT("/"), TEXT("_"));
			FPlays It(*Called);
			Draw(It);
			Is = It.Compile();
			Drawn(It.Blueprint);
			Is->AddToRoot();
			It.Blueprint->AddToRoot();
		}
		return Is;
	}
	void Acts(const TCHAR* Name, double Seconds, const FString& Says, TFunction<void(FPlays&)> Draw, const FString& Also = FString(), TFunction<void(AActs&)> Set = {})
	{
		Scene(Name, Seconds, Says, [=]
		{
			UClass* Class = Of(Name, Draw);
			Allow(TEXT("place"), 1.5, 2);
			Allow(TEXT("turn"), 2, 2);
			Allow(TEXT("count"), 1, 2);
			Allow(TEXT("word"), 1, 2);
			AActor* One = PutOf(Also.Contains(TEXT("State")) ? AActsByName::StaticClass() : AActs::StaticClass(), FTransform(FVector(0, 0, 90)), [&](AActor* Is)
			{
				AActs& Its = *CastChecked<AActs>(Is);
				Its.Mesh->SetSkeletalMeshAsset(Body());
				Its.Mesh->SetAnimInstanceClass(Class);
				if (Set) Set(Its);
			});
			Watch(TEXT("body"), One, FString(Bones) + TEXT(" ") + Also);
		});
	}

	void Grows(const TCHAR* Name, const FString& Says, bool bKeeps, const FVector& Scale)
	{
		Scene(Name, 2, Says, [=]
		{
			UClass* Class = Of(Name, [](FPlays& On) { On.Gives(On.Plays(Swells(), true)); });
			AActor* One = PutOf(AGrows::StaticClass(), FTransform(FVector(0, 0, 90)), [&](AActor* Is)
			{
				USkeletalMeshComponent* Its = CastChecked<AActs>(Is)->Mesh;
				Its->SetSkeletalMeshAsset(Body());
				Its->SetPhysicsAsset(Hip(bKeeps ? TEXT("Against_KeepsHip") : TEXT("Against_Hip"), bKeeps));
				Its->SetCollisionProfileName(TEXT("BlockAllDynamic"));
				Its->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
				Its->SetRelativeScale3D(Scale);
				Its->SetAnimInstanceClass(Class);
			});
			Watch(TEXT("body"), One, TEXT("Ahead Beside Above"));
			Allow(TEXT("number"), 0.5, 2);
			From(2); // (A trace meets nothing in the match's first)
		});
	}

	void Quick() // The match reads a variable a tick sooner than Unreal does, and a pose that blends fast is elsewhere by then
	{
		Allow(TEXT("place"), 4, 2);
		Allow(TEXT("turn"), 8, 2);
	}

	// Idle, walk by speed, and a swing that ends by itself
	UAnimGraphNode_StateMachine* Fights(FPlays& On, float Seconds, TFunctionRef<void(TArrayView<UAnimStateTransitionNode*>)> Set = [](TArrayView<UAnimStateTransitionNode*>) {}, UAnimSequence* Strikes = nullptr)
	{
		UAnimGraphNode_StateMachine* Its = On.Machine();
		UAnimStateNode* Rests = On.State(TEXT("Idle"), Idle());
		UAnimStateNode* Walks = On.State(TEXT("Walk"), Walk());
		UAnimStateNode* Swings = On.State(TEXT("Swing"), Strikes ? Strikes : Swing(), false);
		Swings->StateLeft.NotifyName = TEXT("Rested");
		On.Starts(Rests);
		UAnimStateTransitionNode* Ways[] = { On.When(Rests, Walks, Seconds, Over, TEXT("10")), On.When(Walks, Rests, Seconds, Under, TEXT("10")), On.WhenStruck(Rests, Swings, Seconds),
			On.WhenStruck(Walks, Swings, Seconds), On.AtTheEnd(Swings, Rests, Seconds) };
		Set(Ways);
		On.Gives(Its);
		return Its;
	}
}

CASES(animation)
{
	// One sequence
	Acts(TEXT("sequence/loops"), 2, TEXT("A walk plays over and over."), [](FPlays& On) { On.Gives(On.Plays(Walk(), true)); });
	Acts(TEXT("sequence/once"), 1.5, TEXT("A swing of 0.6 s plays once, and stays at its end."), [](FPlays& On) { On.Gives(On.Plays(Swing(), false)); }, TEXT("Strikes"));
	Acts(TEXT("sequence/faster"), 2, TEXT("A walk plays at a rate of 1.7."), [](FPlays& On) { On.Gives(On.Of(On.Plays(Walk(), true), TEXT("PlayRate"), 1.7f)); });
	Acts(TEXT("sequence/backwards"), 2, TEXT("A walk plays backwards."), [](FPlays& On) { On.Gives(On.Of(On.Plays(Walk(), true), TEXT("PlayRate"), -1)); });
	Acts(TEXT("sequence/rate_by_a_variable"), 2, TEXT("A swing plays at the rate a variable says, 0 to 1."), [](FPlays& On)
	{
		UAnimGraphNode_SequencePlayer* Is = On.Plays(Swing(), true);
		On.Show(Is, TEXT("PlayRate"));
		On.Wire(On.Get(TEXT("Lean")), TEXT("Lean"), Is, TEXT("PlayRate"));
		On.Gives(Is);
	}, TEXT("Strikes"));
	Acts(TEXT("sequence/from_the_middle"), 1.5, TEXT("A swing begins at 0.3 s."), [](FPlays& On) { On.Gives(On.Of(On.Plays(Swing(), true), TEXT("StartPosition"), 0.3f)); }, TEXT("Strikes"));
	Acts(TEXT("sequence/hurries"), 2, TEXT("The whole animator goes twice as fast after a second."), [](FPlays& On) { On.Gives(On.Plays(Raise(), true)); }, FString(), [](AActs& Is) { Is.bHurries = true; Quick(); });

	// Where the body is
	Acts(TEXT("placed/turns"), 1.5, TEXT("The Actor turns as its body walks."), [](FPlays& On) { On.Gives(On.Plays(Walk(), true)); }, FString(), [](AActs& Is) { Is.bTurns = true; });
	Acts(TEXT("placed/uneven"), 1, TEXT("The Actor is turned and unevenly scaled."), [](FPlays& On) { On.Gives(On.Plays(Raise(), true)); }, FString(), [](AActs& Is) { Is.SetActorScale3D(V(1, 2, 0.5)); Is.SetActorRotation(FRotator(0, 30, 0)); });
	Acts(TEXT("placed/mirrored"), 1, TEXT("The body is mirrored."), [](FPlays& On) { On.Gives(On.Plays(Raise(), true)); }, FString(), [](AActs& Is) { Is.Mesh->SetRelativeScale3D(V(-1, 1, 1)); });

	// Notifies
	Acts(TEXT("notifies/of_a_loop"), 3, TEXT("A swing that loops strikes once each time round."), [](FPlays& On) { On.Gives(On.Plays(Swing(), true)); }, TEXT("Strikes"));
	Acts(TEXT("notifies/at_the_start"), 2, TEXT("One at 0 s of a loop."), [](FPlays& On) { On.Gives(On.Plays(Swing(TEXT("Against_SwingStart"), { 0.0f }), true)); }, TEXT("Strikes"));
	Acts(TEXT("notifies/at_the_end"), 2, TEXT("One at the very end of a loop."), [](FPlays& On) { On.Gives(On.Plays(Swing(TEXT("Against_SwingEnd"), { 0.6f }), true)); }, TEXT("Strikes"));
	Acts(TEXT("notifies/at_the_end_once"), 1.5, TEXT("One at the very end of a swing that plays once."), [](FPlays& On) { On.Gives(On.Plays(Swing(TEXT("Against_SwingEnd"), { 0.6f }), false)); }, TEXT("Strikes"));
	Acts(TEXT("notifies/two_at_once"), 2, TEXT("Two at the same time, of two names."), [](FPlays& On) { On.Gives(On.Plays(Swing(TEXT("Against_SwingTwo"), { 0.3f }, TEXT("Stepped")), true)); }, TEXT("Strikes Steps"));
	Acts(TEXT("notifies/several"), 2, TEXT("Three in one swing, at ten times the speed."), [](FPlays& On)
	{
		On.Gives(On.Of(On.Plays(Swing(TEXT("Against_SwingThree"), { 0.1f, 0.12f, 0.5f }), true), TEXT("PlayRate"), 10));
	}, TEXT("Strikes"));
	Acts(TEXT("notifies/backwards"), 2, TEXT("One of a loop that plays backwards."), [](FPlays& On) { On.Gives(On.Of(On.Plays(Swing(), true), TEXT("PlayRate"), -1)); }, TEXT("Strikes"));

	// State machines
	Acts(TEXT("states/walks_and_swings"), 3.5, TEXT("It walks by speed, swings when told, and rests as the swing ends."), [](FPlays& On) { Fights(On, 0.2f); }, TEXT("State Strikes Rests"));
	Acts(TEXT("states/at_once"), 3.5, TEXT("The same with transitions of 0 s."), [](FPlays& On) { Fights(On, 0); }, TEXT("State Strikes Rests"));
	Acts(TEXT("states/long_blends"), 3.5, TEXT("The same with transitions of 0.7 s, that others interrupt."), [](FPlays& On) { Fights(On, 0.7f); }, TEXT("State Strikes Rests"));
	Acts(TEXT("states/cubic"), 3.5, TEXT("The same with blends that ease in and out."), [](FPlays& On) { Fights(On, 0.3f, [](TArrayView<UAnimStateTransitionNode*> Ways) { for (UAnimStateTransitionNode* One : Ways) One->BlendMode = EAlphaBlendOption::HermiteCubic; }); }, TEXT("State"));
	Acts(TEXT("states/sinusoidal"), 3.5, TEXT("The same with another curve."), [](FPlays& On) { Fights(On, 0.3f, [](TArrayView<UAnimStateTransitionNode*> Ways) { for (UAnimStateTransitionNode* One : Ways) One->BlendMode = EAlphaBlendOption::Sinusoidal; }); }, TEXT("State"));
	Acts(TEXT("states/ends_early"), 3.5, TEXT("The swing's end is taken 0.25 s before it."), [](FPlays& On) { Fights(On, 0.2f, [](TArrayView<UAnimStateTransitionNode*> Ways) { Ways[4]->AutomaticRuleTriggerTime = 0.25f; }); }, TEXT("State"), [](AActs&) { Allow(TEXT("place"), 6, 2); Allow(TEXT("turn"), 8, 2); });
	Acts(TEXT("states/notify_in_a_blend"), 3.5, TEXT("The swing strikes at 0.05 s, as it is still blended in."), [](FPlays& On) { Fights(On, 0.4f, [](TArrayView<UAnimStateTransitionNode*>) {}, Swing(TEXT("Against_SwingEarly"), { 0.05f })); }, TEXT("State Strikes"));
	Acts(TEXT("states/inertialized"), 3.5, TEXT("Its transitions are inertialized ones."), [](FPlays& On)
	{
		UAnimGraphNode_StateMachine* Its = Fights(On, 0.3f, [](TArrayView<UAnimStateTransitionNode*> Ways) { for (UAnimStateTransitionNode* One : Ways) One->LogicType = ETransitionLogicType::TLT_Inertialization; });
		UEdGraphNode* Eases = On.Add<UAnimGraphNode_Inertialization>([](UAnimGraphNode_Inertialization*) {});
		Its->FindPin(TEXT("Pose"))->BreakAllPinLinks();
		On.Wire(Its, TEXT("Pose"), Eases, TEXT("Source"));
		On.Gives(Eases);
	});
	Acts(TEXT("states/first_of_two"), 3, TEXT("Two transitions hold at once, and the one of the lower priority order wins."), [](FPlays& On)
	{
		UAnimGraphNode_StateMachine* Its = On.Machine();
		UAnimStateNode* Rests = On.State(TEXT("Idle"), Idle());
		UAnimStateNode* Raises = On.State(TEXT("Raise"), Raise());
		UAnimStateNode* Bows = On.State(TEXT("Bow"), Bow());
		On.Starts(Rests);
		On.When(Rests, Raises, 0.1f, Over, TEXT("10"))->PriorityOrder = 2;
		On.When(Rests, Bows, 0.1f, Over, TEXT("5"))->PriorityOrder = 1;
		On.When(Bows, Rests, 0.1f, Under, TEXT("1"));
		On.When(Raises, Rests, 0.1f, Under, TEXT("1"));
		On.Gives(Its);
	}, TEXT("State"));
	Acts(TEXT("states/through_two"), 3, TEXT("A state whose way out holds as it's entered is passed in the same tick, or not."), [](FPlays& On)
	{
		UAnimGraphNode_StateMachine* Its = On.Machine();
		UAnimStateNode* Rests = On.State(TEXT("Idle"), Idle());
		UAnimStateNode* Bows = On.State(TEXT("Bow"), Bow());
		UAnimStateNode* Raises = On.State(TEXT("Raise"), Raise());
		On.Starts(Rests);
		On.When(Rests, Bows, 0.1f, Over, TEXT("10"));
		On.When(Bows, Raises, 0.1f, Over, TEXT("10"));
		On.When(Raises, Rests, 0.1f, Under, TEXT("1"));
		On.Gives(Its);
	}, TEXT("State"));
	Acts(TEXT("states/by_time_left"), 3, TEXT("A bow is left when less than 0.3 s of it is left."), [](FPlays& On)
	{
		UAnimGraphNode_StateMachine* Its = On.Machine();
		UAnimStateNode* Bows = On.State(TEXT("Bow"), Bow(), false);
		UAnimStateNode* Raises = On.State(TEXT("Raise"), Raise(), false);
		On.Starts(Bows);
		On.ByTime(Bows, Raises, 0.1f, TEXT("GetRelevantAnimTimeRemaining"), Under, TEXT("0.3"));
		On.ByTime(Raises, Bows, 0.1f, TEXT("GetRelevantAnimTimeRemainingFraction"), Under, TEXT("0.5"));
		On.Gives(Its);
	}, TEXT("State"));
	Acts(TEXT("states/by_time_in_it"), 3, TEXT("A state is left after half a second in it."), [](FPlays& On)
	{
		UAnimGraphNode_StateMachine* Its = On.Machine();
		UAnimStateNode* Bows = On.State(TEXT("Bow"), Bow());
		UAnimStateNode* Raises = On.State(TEXT("Raise"), Raise());
		On.Starts(Bows);
		On.ByTime(Bows, Raises, 0.1f, TEXT("GetInstanceCurrentStateElapsedTime"), Over, TEXT("0.5"));
		On.ByTime(Raises, Bows, 0.1f, TEXT("GetRelevantAnimTime"), Over, TEXT("0.7"));
		On.Gives(Its);
	}, TEXT("State"));
	Acts(TEXT("states/starts_over"), 3, TEXT("A state always starts over as it's entered, and another goes on."), [](FPlays& On)
	{
		UAnimGraphNode_StateMachine* Its = On.Machine();
		UAnimStateNode* Bows = On.State(TEXT("Bow"), Bow());
		UAnimStateNode* Raises = On.State(TEXT("Raise"), Raise());
		Bows->bAlwaysResetOnEntry = true;
		On.Starts(Bows);
		On.When(Bows, Raises, 0.4f, Over, TEXT("200"));
		On.When(Raises, Bows, 0.4f, Under, TEXT("200"));
		On.Gives(Its);
	}, TEXT("State"));
	Acts(TEXT("states/two_machines"), 3, TEXT("One machine of the legs, and one of the arm over it."), [](FPlays& On)
	{
		UAnimGraphNode_StateMachine* Legs = On.Machine(TEXT("Legs"));
		UAnimStateNode* Rests = On.State(TEXT("Idle"), Idle());
		UAnimStateNode* Walks = On.State(TEXT("Walk"), Walk());
		On.Starts(Rests);
		On.When(Rests, Walks, 0.2f, Over, TEXT("10"));
		On.When(Walks, Rests, 0.2f, Under, TEXT("10"));
		UAnimGraphNode_StateMachine* Arms = On.Machine(TEXT("Arms"));
		UAnimStateNode* Hangs = On.State(TEXT("Hang"), Idle());
		UAnimStateNode* Strikes = On.State(TEXT("Strike"), Swing(), false);
		On.Starts(Hangs);
		On.WhenStruck(Hangs, Strikes, 0.1f);
		On.AtTheEnd(Strikes, Hangs, 0.2f);
		On.Graph = On.Whole;
		UAnimGraphNode_LayeredBoneBlend* Both = On.Add<UAnimGraphNode_LayeredBoneBlend>([](UAnimGraphNode_LayeredBoneBlend*) {});
		Both->Node.LayerSetup[0].BranchFilters.AddDefaulted();
		Both->Node.LayerSetup[0].BranchFilters[0].BoneName = TEXT("spine_01");
		On.Wire(Legs, TEXT("Pose"), Both, TEXT("BasePose"));
		On.Wire(Arms, TEXT("Pose"), Both, TEXT("BlendPoses_0"));
		On.Gives(Both);
	}, TEXT("Strikes"));

	// A transition from a state to itself, as it's told to strike
	const auto Again = [](const TCHAR* Name, const FString& Says, bool bAllowed, bool bStartsOver)
	{
		Acts(Name, 3, Says, [=](FPlays& On)
		{
			UAnimGraphNode_StateMachine* Its = On.Machine();
			UAnimStateNode* Rests = On.State(TEXT("Idle"), Idle());
			UAnimStateNode* Swings = On.State(TEXT("Swing"), Swing());
			Swings->bAlwaysResetOnEntry = bStartsOver;
			On.Starts(Rests);
			On.When(Rests, Swings, 0.1f, Over, TEXT("10"));
			CastFieldChecked<FBoolProperty>(UAnimStateTransitionNode::StaticClass()->FindPropertyByName(TEXT("bAllowInertializationForSelfTransitions")))->SetPropertyValue_InContainer(On.WhenStruck(Swings, Swings, 0.2f), bAllowed);
			On.Gives(Its);
			if (!bStartsOver) return;
			On.Graph = On.Whole;
			UEdGraphNode* Eases = On.Add<UAnimGraphNode_Inertialization>([](UAnimGraphNode_Inertialization*) {});
			Its->FindPin(TEXT("Pose"))->BreakAllPinLinks();
			On.Wire(Its, TEXT("Pose"), Eases, TEXT("Source"));
			On.Gives(Eases);
		}, bStartsOver ? TEXT("Strikes") : TEXT("State Strikes"), [=](AActs&) { if (bStartsOver) Quick(); }); // (A state's name is asked of the Blueprint's first node)
	};
	Again(TEXT("states/to_itself"), TEXT("A swing that loops is gone to from itself, and goes on."), true, false);
	Again(TEXT("states/to_itself_from_its_start"), TEXT("The same, whose state starts over as it's entered."), true, true);
	Again(TEXT("states/to_itself_without_the_setting"), TEXT("The same, of a transition that isn't allowed to."), false, true);
	Acts(TEXT("states/ends_unheeded"), 2, TEXT("A swing that no rule is to ask of ends, and its state isn't left."), [](FPlays& On)
	{
		UAnimGraphNode_StateMachine* Its = On.Machine();
		UAnimStateNode* Swings = On.State(TEXT("Swing"), [&]
		{
			UAnimGraphNode_SequencePlayer* Node = On.Plays(Swing(), false);
			CastFieldChecked<FBoolProperty>(FAnimNode_SequencePlayer::StaticStruct()->FindPropertyByName(TEXT("bIgnoreForRelevancyTest")))->SetPropertyValue_InContainer(&Node->Node, true);
			return Node;
		});
		UAnimStateNode* Raises = On.State(TEXT("Raise"), Raise());
		On.Starts(Swings);
		On.AtTheEnd(Swings, Raises, 0.1f);
		On.Gives(Its);
	}, TEXT("State"));

	// By a time, that goes over a strike at 0.25 s
	Acts(TEXT("timed/put"), 2.5, TEXT("A swing is put at a variable's time, so nothing on the way is told."), [](FPlays& On) { On.Gives(On.At(Swing(), TEXT("Lean"), true)); }, TEXT("Strikes"));
	Acts(TEXT("timed/gone_to"), 2.5, TEXT("The same, that goes there."), [](FPlays& On) { On.Gives(On.At(Swing(), TEXT("Lean"), false)); }, TEXT("Strikes"));
	const auto Both = [](const TCHAR* Name, ENotifyTriggerMode::Type How)
	{
		return Space<UBlendSpace1D>(Name, 400, { { Swing(), V(0, 0, 0) }, { Step(), V(400, 0, 0) } }, [=](UBlendSpace1D& Is) { Is.NotifyTriggerMode = How; });
	};
	Acts(TEXT("timed/a_space_put"), 2.5, TEXT("A blend space is put at a variable's time."), [=](FPlays& On) { On.Gives(On.At(Both(TEXT("Against_TellsAll"), ENotifyTriggerMode::AllAnimations), TEXT("Lean"), true)); }, TEXT("Strikes Steps"));
	Acts(TEXT("timed/a_space_gone_to"), 2.5, TEXT("The same, that goes there."), [=](FPlays& On) { On.Gives(On.At(Both(TEXT("Against_TellsAll"), ENotifyTriggerMode::AllAnimations), TEXT("Lean"), false)); }, TEXT("Strikes Steps"));

	Acts(TEXT("timed/round_a_loop"), 3, TEXT("A time goes over the swing's end, stays there and is at its start again."), [](FPlays& On) { On.Gives(On.At(Swing(), TEXT("Along"), false)); }, TEXT("Strikes"), [](AActs&) { Quick(); });
	Acts(TEXT("timed/a_space_round_a_loop"), 3, TEXT("The same, of a blend space."), [=](FPlays& On) { On.Gives(On.At(Both(TEXT("Against_TellsAll"), ENotifyTriggerMode::AllAnimations), TEXT("Along"), false)); }, TEXT("Strikes Steps"), [](AActs&) { Quick(); });
	Acts(TEXT("timed/once"), 3, TEXT("The same, of a swing that doesn't loop, and so goes back over it."), [](FPlays& On)
	{
		UAnimGraphNode_SequenceEvaluator* Is = On.At(Swing(), TEXT("Along"), false);
		CastFieldChecked<FBoolProperty>(FAnimNode_SequenceEvaluator::StaticStruct()->FindPropertyByName(TEXT("bShouldLoop")))->SetPropertyValue_InContainer(&Is->Node, false);
		On.Gives(Is);
	}, TEXT("Strikes"), [](AActs&) { Quick(); });
	const auto From = [](const TCHAR* Name, const FString& Says, ESequenceEvalReinit::Type How)
	{
		Acts(Name, 2, Says, [=](FPlays& On)
		{
			UAnimGraphNode_StateMachine* Its = On.Machine();
			UAnimStateNode* Rests = On.State(TEXT("Idle"), Idle());
			UAnimStateNode* Swings = On.State(TEXT("Swing"), [&]
			{
				UAnimGraphNode_SequenceEvaluator* Is = On.At(Swing(), TEXT("Lean"), false);
				*CastFieldChecked<FFloatProperty>(FAnimNode_SequenceEvaluator::StaticStruct()->FindPropertyByName(TEXT("StartPosition")))->ContainerPtrToValuePtr<float>(&Is->Node) = 0.24f;
				*CastFieldChecked<FByteProperty>(FAnimNode_SequenceEvaluator::StaticStruct()->FindPropertyByName(TEXT("ReinitializationBehavior")))->ContainerPtrToValuePtr<uint8>(&Is->Node) = How;
				return Is;
			});
			On.Starts(Rests);
			On.When(Rests, Swings, 0.1f, Over, TEXT("200"));
			On.Gives(Its);
		}, TEXT("State Strikes"));
	};
	From(TEXT("timed/from_a_start"), TEXT("A state is entered whose swing goes from 0.24 s to 0.5 s."), ESequenceEvalReinit::StartPosition);
	From(TEXT("timed/from_its_time"), TEXT("The same, that is at 0.5 s as it's entered."), ESequenceEvalReinit::ExplicitTime);

	// Which notifies of two that blend are told
	Acts(TEXT("spaces/tells_the_most"), 3, TEXT("Of a swing and a step, the notifies of the one that shows most."), [=](FPlays& On) { On.Gives(On.Mixes(Both(TEXT("Against_TellsMost"), ENotifyTriggerMode::HighestWeightedAnimation))); }, TEXT("Strikes Steps"), [](AActs&) { Quick(); });
	Acts(TEXT("spaces/tells_all"), 3, TEXT("The notifies of both."), [=](FPlays& On) { On.Gives(On.Mixes(Both(TEXT("Against_TellsAll"), ENotifyTriggerMode::AllAnimations))); }, TEXT("Strikes Steps"), [](AActs&) { Quick(); });
	Acts(TEXT("spaces/tells_none"), 3, TEXT("No notifies."), [=](FPlays& On) { On.Gives(On.Mixes(Both(TEXT("Against_TellsNone"), ENotifyTriggerMode::None))); }, TEXT("Strikes Steps"), [](AActs&) { Quick(); });
	Acts(TEXT("notifies/told_from_a_half"), 3, TEXT("A strike that is told where its swing shows by 0.6 or more, in a blend by a variable."), [](FPlays& On)
	{
		UAnimGraphNode_TwoWayBlend* Is = On.Add<UAnimGraphNode_TwoWayBlend>([](UAnimGraphNode_TwoWayBlend*) {});
		On.Wire(On.Plays(Raise(), true), TEXT("Pose"), Is, TEXT("A"));
		On.Wire(On.Plays(Told(TEXT("Against_SwingMost"), Swing, [](FAnimNotifyEvent& One) { One.TriggerWeightThreshold = 0.6f; }), true), TEXT("Pose"), Is, TEXT("B"));
		On.Wire(On.Get(TEXT("Lean")), TEXT("Lean"), Is, TEXT("Alpha"));
		On.Gives(Is);
	}, TEXT("Strikes"));
	Acts(TEXT("notifies/of_a_follower"), 3, TEXT("A swing leads a step in a sync group, whose notifies are left out."), [](FPlays& On) { On.Gives(On.InStep(Swing(), Step())); }, TEXT("Strikes Steps"));
	Acts(TEXT("notifies/told_by_a_follower"), 3, TEXT("The same, of a step that is told of by a follower too."), [](FPlays& On)
	{
		On.Gives(On.InStep(Swing(), Told(TEXT("Against_StepFollows"), Step, [](FAnimNotifyEvent& One) { One.bTriggerOnFollower = true; })));
	}, TEXT("Strikes Steps"));

	// Blend spaces
	Acts(TEXT("spaces/idle_to_walk"), 3, TEXT("From standing to a walk of 300: at 150 it is half of each, at the pace the editor shows."), [](FPlays& On)
	{
		On.Gives(On.Mixes(Space<UBlendSpace1D>(TEXT("Against_IdleWalk"), 300, { { Raise(), V(0, 0, 0) }, { Stride(), V(300, 0, 0) } })));
	});
	Acts(TEXT("spaces/walk_to_jog"), 3, TEXT("From a stride of 1.2 s to one of 0.7 s."), [](FPlays& On)
	{
		On.Gives(On.Mixes(Space<UBlendSpace1D>(TEXT("Against_WalkJog"), 300, { { Stride(), V(0, 0, 0) }, { Jog(), V(300, 0, 0) } })));
	});
	Acts(TEXT("spaces/three"), 3, TEXT("Three samples in a row."), [](FPlays& On)
	{
		On.Gives(On.Mixes(Space<UBlendSpace1D>(TEXT("Against_Three"), 300, { { Idle(), V(0, 0, 0) }, { Stride(), V(100, 0, 0) }, { Jog(), V(300, 0, 0) } })));
	});
	Acts(TEXT("spaces/same_length"), 3, TEXT("Two samples of the same length, that no pace tells apart."), [](FPlays& On)
	{
		On.Gives(On.Mixes(Space<UBlendSpace1D>(TEXT("Against_Same"), 300, { { Swing(), V(0, 0, 0) }, { Swing(TEXT("Against_SwingThree"), { 0.1f, 0.12f, 0.5f }), V(300, 0, 0) } })));
	});
	Acts(TEXT("spaces/of_two"), 3, TEXT("Speed one way and lean the other, five samples."), [](FPlays& On)
	{
		On.Gives(On.Mixes(Space<UBlendSpace>(TEXT("Against_Two"), 300, { { Idle(), V(0, 0, 0) }, { Stride(), V(300, 0, 0) }, { Jog(), V(300, 1, 0) }, { Raise(), V(0, 1, 0) }, { Bow(), V(300, -1, 0) } }), TEXT("Speed"), TEXT("Lean")));
	});
	Acts(TEXT("spaces/smoothed"), 3, TEXT("Its axis has a smoothing time of 0.3 s."), [](FPlays& On)
	{
		On.Gives(On.Mixes(Space<UBlendSpace1D>(TEXT("Against_Smooth"), 300, { { Raise(), V(0, 0, 0) }, { Swing(), V(300, 0, 0) } }, [](UBlendSpace1D& Is) { Is.InterpolationParam[0].InterpolationTime = 0.3f; })));
	});
	Acts(TEXT("spaces/in_a_state"), 3, TEXT("A blend space in a state that a swing interrupts."), [](FPlays& On)
	{
		UAnimGraphNode_StateMachine* Its = On.Machine();
		UAnimStateNode* Moves = On.State(TEXT("Moves"), [&] { return On.Mixes(Space<UBlendSpace1D>(TEXT("Against_WalkJog"), 300, { { Stride(), V(0, 0, 0) }, { Jog(), V(300, 0, 0) } })); });
		UAnimStateNode* Strikes = On.State(TEXT("Strike"), Swing(), false);
		On.Starts(Moves);
		On.WhenStruck(Moves, Strikes, 0.1f);
		On.AtTheEnd(Strikes, Moves, 0.2f);
		On.Gives(Its);
	}, TEXT("State Strikes"));

	// Blends
	Acts(TEXT("blends/by_a_bool"), 3, TEXT("Blend Poses by Bool, with a time each way."), [](FPlays& On)
	{
		UAnimGraphNode_BlendListByBool* Is = On.Add<UAnimGraphNode_BlendListByBool>([](UAnimGraphNode_BlendListByBool*) {});
		On.Wire(On.Plays(Swing(), true), TEXT("Pose"), Is, TEXT("BlendPose_0"));
		On.Wire(On.Plays(Raise(), true), TEXT("Pose"), Is, TEXT("BlendPose_1"));
		On.Wire(On.Get(TEXT("Strike")), TEXT("Strike"), Is, TEXT("bActiveValue"));
		On.Say(Is, TEXT("BlendTime_0"), TEXT("0.05"));
		On.Say(Is, TEXT("BlendTime_1"), TEXT("0.4"));
		On.Gives(Is);
	}, FString(), [](AActs&) { Quick(); });
	Acts(TEXT("blends/by_an_int"), 3, TEXT("Blend Poses by Int of three poses."), [](FPlays& On)
	{
		UAnimGraphNode_BlendListByInt* Is = On.Add<UAnimGraphNode_BlendListByInt>([](UAnimGraphNode_BlendListByInt*) {});
		Is->AddPinToBlendList();
		On.Wire(On.Plays(Bow(), true), TEXT("Pose"), Is, TEXT("BlendPose_0"));
		On.Wire(On.Plays(Raise(), true), TEXT("Pose"), Is, TEXT("BlendPose_1"));
		On.Wire(On.Plays(Stride(), true), TEXT("Pose"), Is, TEXT("BlendPose_2"));
		On.Wire(On.Get(TEXT("Stance")), TEXT("Stance"), Is, TEXT("ActiveChildIndex"));
		for (const TCHAR* Time : { TEXT("BlendTime_0"), TEXT("BlendTime_1"), TEXT("BlendTime_2") }) On.Say(Is, Time, TEXT("0.25"));
		On.Gives(Is);
	});
	Acts(TEXT("blends/two"), 3, TEXT("A Blend of two poses by a variable."), [](FPlays& On)
	{
		UAnimGraphNode_TwoWayBlend* Is = On.Add<UAnimGraphNode_TwoWayBlend>([](UAnimGraphNode_TwoWayBlend*) {});
		On.Wire(On.Plays(Bow(), true), TEXT("Pose"), Is, TEXT("A"));
		On.Wire(On.Plays(Raise(), true), TEXT("Pose"), Is, TEXT("B"));
		On.Wire(On.Get(TEXT("Lean")), TEXT("Lean"), Is, TEXT("Alpha"));
		On.Gives(Is);
	});
	Acts(TEXT("blends/an_arm"), 3, TEXT("A raised arm over a walk, by a variable's weight."), [](FPlays& On)
	{
		UAnimGraphNode_LayeredBoneBlend* Is = On.Add<UAnimGraphNode_LayeredBoneBlend>([](UAnimGraphNode_LayeredBoneBlend*) {});
		Is->Node.LayerSetup[0].BranchFilters.AddDefaulted();
		Is->Node.LayerSetup[0].BranchFilters[0].BoneName = TEXT("clavicle_r");
		On.Wire(On.Plays(Walk(), true), TEXT("Pose"), Is, TEXT("BasePose"));
		On.Wire(On.Plays(Raise(), true), TEXT("Pose"), Is, TEXT("BlendPoses_0"));
		On.Wire(On.Get(TEXT("Lean")), TEXT("Lean"), Is, TEXT("BlendWeights_0"));
		On.Gives(Is);
	});
	Acts(TEXT("blends/an_arm_deep"), 3, TEXT("The same, whose bones take it on over a depth of three."), [](FPlays& On)
	{
		UAnimGraphNode_LayeredBoneBlend* Is = On.Add<UAnimGraphNode_LayeredBoneBlend>([](UAnimGraphNode_LayeredBoneBlend*) {});
		Is->Node.LayerSetup[0].BranchFilters.AddDefaulted();
		Is->Node.LayerSetup[0].BranchFilters[0].BoneName = TEXT("spine_01");
		Is->Node.LayerSetup[0].BranchFilters[0].BlendDepth = 3;
		On.Wire(On.Plays(Walk(), true), TEXT("Pose"), Is, TEXT("BasePose"));
		On.Wire(On.Plays(Raise(), true), TEXT("Pose"), Is, TEXT("BlendPoses_0"));
		On.Gives(Is);
	});
	Acts(TEXT("blends/added"), 3, TEXT("An additive bow over a walk."), [](FPlays& On)
	{
		UAnimSequence* Adds = Kept(TEXT("Against_Adds"), []
		{
			UAnimSequence* Is = Turning(TEXT("Against_Adds"), Body(), 24, { { TEXT("spine_02"), FRotator(0, 40, 0) } });
			Is->AdditiveAnimType = AAT_LocalSpaceBase;
			Is->RefPoseType = ABPT_RefPose;
			return Is;
		});
		UAnimGraphNode_ApplyAdditive* Is = On.Add<UAnimGraphNode_ApplyAdditive>([](UAnimGraphNode_ApplyAdditive*) {});
		On.Wire(On.Plays(Walk(), true), TEXT("Pose"), Is, TEXT("Base"));
		On.Wire(On.Plays(Adds, true), TEXT("Pose"), Is, TEXT("Additive"));
		On.Wire(On.Get(TEXT("Lean")), TEXT("Lean"), Is, TEXT("Alpha"));
		On.Gives(Is);
	});
	Acts(TEXT("blends/cached"), 3, TEXT("One cached pose is both the base and the arm's."), [](FPlays& On)
	{
		UAnimGraphNode_SaveCachedPose* Saves = On.Add<UAnimGraphNode_SaveCachedPose>([](UAnimGraphNode_SaveCachedPose* Node) { Node->CacheName = TEXT("Walks"); });
		On.Wire(On.Plays(Walk(), true), TEXT("Pose"), Saves, TEXT("Pose"));
		const auto Uses = [&] { return On.Add<UAnimGraphNode_UseCachedPose>([&](UAnimGraphNode_UseCachedPose* Node) { Node->SaveCachedPoseNode = Saves; }); };
		UAnimGraphNode_BlendListByBool* Picks = On.Add<UAnimGraphNode_BlendListByBool>([](UAnimGraphNode_BlendListByBool*) {});
		On.Wire(On.Plays(Swing(), true), TEXT("Pose"), Picks, TEXT("BlendPose_0"));
		On.Wire(Uses(), TEXT("Pose"), Picks, TEXT("BlendPose_1"));
		On.Wire(On.Get(TEXT("Strike")), TEXT("Strike"), Picks, TEXT("bActiveValue"));
		UAnimGraphNode_LayeredBoneBlend* Is = On.Add<UAnimGraphNode_LayeredBoneBlend>([](UAnimGraphNode_LayeredBoneBlend*) {});
		Is->Node.LayerSetup[0].BranchFilters.AddDefaulted();
		Is->Node.LayerSetup[0].BranchFilters[0].BoneName = TEXT("spine_01");
		On.Wire(Uses(), TEXT("Pose"), Is, TEXT("BasePose"));
		On.Wire(Picks, TEXT("Pose"), Is, TEXT("BlendPoses_0"));
		On.Gives(Is);
	}, FString(), [](AActs&) { Quick(); });

	// How large hit bones are
	Grows(TEXT("hit_bones/grow"), TEXT("An animation makes its hip twice as large, and the hip's box with it."), false, V(1, 1, 1));
	Grows(TEXT("hit_bones/keep"), TEXT("The hip's box has Skip Scale from Animation on, and keeps its size."), true, V(1, 1, 1));
	Grows(TEXT("hit_bones/scaled"), TEXT("The mesh is half as large again, and the hip's box grows from there."), false, V(1.5, 1.5, 1.5));
	Grows(TEXT("hit_bones/stretched"), TEXT("The mesh is as large in no two ways, and its boxes then never grow."), false, V(1, 1.2, 1.5));

	// Root motion, of a character
	const auto Strides = [](const TCHAR* Name, const FString& Says, UAnimSequence* (*Which)(), double Up)
	{
		Scene(Name, 2, Says, [=]
		{
			Floor(nullptr, 6000);
			if (Up) Block(TEXT("Cube"), V(300, 0, -50), V(600, 500, 100), FRotator(Up, 0, 0));
			UClass* Class = Of(Name, [=](FPlays& On)
			{
				UAnimGraphNode_StateMachine* Its = On.Machine();
				UAnimStateNode* Rests = On.State(TEXT("Idle"), Idle());
				UAnimStateNode* Moves = On.State(TEXT("Moves"), Which());
				On.Starts(Rests);
				On.When(Rests, Moves, 0.2f, Over, TEXT("10"));
				On.When(Moves, Rests, 0.2f, Under, TEXT("10"));
				On.Gives(Its);
				On.Compile();
				On.Blueprint->GeneratedClass->GetDefaultObject<UAnimInstance>()->RootMotionMode = ERootMotionMode::RootMotionFromEverything;
			});
			AStrides* One = Put<AStrides>(V(0, 0, 92.15), [&](AStrides& Is)
			{
				Is.Skin->SetSkeletalMeshAsset(Body());
				Is.Skin->SetAnimInstanceClass(Class);
			});
			Watch(TEXT("walker"), One, TEXT("place turn Hand*"));
			Allow(TEXT("place"), 3, 2);
			Allow(TEXT("turn"), 2, 2);
		});
	};
	Strides(TEXT("root/ahead"), TEXT("Its animation moves it 2 m a second."), [] { return Goes(TEXT("Against_Ahead"), V(0, 200, 0), 0); }, 0);
	Strides(TEXT("root/turns"), TEXT("Its animation moves it and turns it."), [] { return Goes(TEXT("Against_Turns"), V(0, 200, 0), 90); }, 0);
	Strides(TEXT("root/up_a_slope"), TEXT("Its animation moves it up a slope of 20 degrees."), [] { return Goes(TEXT("Against_Ahead"), V(0, 200, 0), 0); }, 20);
}
