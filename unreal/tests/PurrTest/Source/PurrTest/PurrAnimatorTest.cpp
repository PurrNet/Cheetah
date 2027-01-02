// An Animation Blueprint drawn here as the editor would, played by the match and by Unreal itself: the same variables set
// at the same ticks give the same poses

#include "PurrAnimatorTest.h"

#include "AnimGraphNode_BlendListByBool.h"
#include "AnimGraphNode_BlendSpacePlayer.h"
#include "AnimGraphNode_LayeredBoneBlend.h"
#include "AnimGraphNode_Slot.h"
#include "AnimGraphNode_TwoWayBlend.h"
#include "Animation/BlendSpace1D.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PurrAnimDrawing.h"
#include "PurrBuild.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"

namespace
{
	void Says(UAnimSequence* Of, const TCHAR* Name, float At)
	{
		FAnimNotifyEvent& One = Of->Notifies.AddDefaulted_GetRef();
		One.NotifyName = Name;
		One.Link(Of, At);
		One.TriggerTimeOffset = 0;
		One.TrackIndex = 0;
		Of->RefreshCacheData();
	}

	// What a Fencer's sets, and no more
	void Variables(FAnimDrawing& Draw)
	{
		const FEdGraphPinType Real = FDrawing::Type(S::PC_Real), Bool = FDrawing::Type(S::PC_Boolean);
		FBlueprintEditorUtils::AddMemberVariable(Draw.Blueprint, TEXT("Speed"), Real);
		FBlueprintEditorUtils::AddMemberVariable(Draw.Blueprint, TEXT("Raise"), Real);
		FBlueprintEditorUtils::AddMemberVariable(Draw.Blueprint, TEXT("Strike"), Bool);
		Draw.Compile();
	}

	// One state that goes around every sixth of a second, whose time is under so many of them by a hair where they end
	UAnimBlueprint* Tapping(USkeletalMesh* On)
	{
		UAnimSequence* Taps = Turning(TEXT("Fencer_Taps"), On, 5, { { TEXT("upperarm_r"), FRotator(0, 20, 0) } });
		Says(Taps, TEXT("Tapped"), 0.1f);
		FAnimDrawing Draw(TEXT("ABP_Tapper"), On->GetSkeleton());
		Variables(Draw);
		UEdGraph* Whole = Draw.Graph;
		UAnimGraphNode_StateMachine* Machine = nullptr;
		UAnimationStateMachineGraph* States = Draw.Machine(TEXT("Moves"), Machine);
		States->EntryNode->Pins[0]->MakeLinkTo(Draw.State(States, TEXT("Tap"), Taps, true)->GetInputPin());
		Draw.Gives(Whole, Machine);
		Draw.Compile();
		return CastChecked<UAnimBlueprint>(Draw.Blueprint);
	}

	// A machine of three states under an arm that's raised over it
	UAnimBlueprint* Drawn(USkeletalMesh* On)
	{
		UAnimSequence* Strike = Turning(TEXT("Fencer_Strike"), On, 18, { { TEXT("spine_02"), FRotator(0, 40, 20) }, { TEXT("upperarm_r"), FRotator(50, 0, 60) } });
		Says(Strike, TEXT("Struck"), 0.25f);
		UAnimSequence* Raise = Turning(TEXT("Fencer_Raise"), On, 60, { { TEXT("upperarm_r"), FRotator(0, 70, 30) }, { TEXT("lowerarm_r"), FRotator(0, 0, 45) } });

		FAnimDrawing Draw(TEXT("ABP_Fencer"), On->GetSkeleton());
		Variables(Draw);
		UEdGraph* Whole = Draw.Graph;
		UAnimGraphNode_StateMachine* Machine = nullptr;
		UAnimationStateMachineGraph* States = Draw.Machine(TEXT("Moves"), Machine);
		UAnimStateNode* Idle = Draw.State(States, TEXT("Idle"), Known(TEXT("Tutorial_Idle")), true);
		UAnimStateNode* Run = Draw.State(States, TEXT("Run"), Known(TEXT("Tutorial_Walk_Fwd")), true);
		UAnimStateNode* Swing = Draw.State(States, TEXT("Swing"), Strike, false);
		Swing->StateLeft.NotifyName = TEXT("Rested");
		States->EntryNode->Pins[0]->MakeLinkTo(Idle->GetInputPin());
		auto Faster = [&](const TCHAR* How, const TCHAR* Than)
		{
			return [&Draw, How, Than] { return Draw.Compares(TEXT("Speed"), How, Than); };
		};
		auto Strikes = [&Draw] { return Draw.Get(TEXT("Strike")); };
		Draw.Way(States, Idle, Run, 0.2f, Faster(TEXT("Greater_DoubleDouble"), TEXT("10")));
		Draw.Way(States, Run, Idle, 0.3f, Faster(TEXT("LessEqual_DoubleDouble"), TEXT("10")));
		Draw.Way(States, Idle, Swing, 0.1f, Strikes, TEXT("Strike"));
		Draw.Way(States, Run, Swing, 0.1f, Strikes, TEXT("Strike"));
		Draw.Way(States, Swing, Idle, 0.2f, nullptr);

		Draw.Graph = Whole;
		UAnimGraphNode_Slot* Slot = Draw.Add<UAnimGraphNode_Slot>([](UAnimGraphNode_Slot* Node) { Node->Node.SlotName = TEXT("DefaultSlot"); });
		Draw.Wire(Machine, TEXT("Pose"), Slot, TEXT("Source"));
		UAnimGraphNode_LayeredBoneBlend* Over = Draw.Add<UAnimGraphNode_LayeredBoneBlend>([](UAnimGraphNode_LayeredBoneBlend*) {});
		Over->Node.LayerSetup[0].BranchFilters.AddDefaulted();
		Over->Node.LayerSetup[0].BranchFilters[0].BoneName = TEXT("clavicle_r");
		Draw.Wire(Slot, TEXT("Pose"), Over, TEXT("BasePose"));
		Draw.Wire(Draw.Plays(Raise, true), TEXT("Pose"), Over, TEXT("BlendPoses_0"));
		Draw.Wire(Draw.Get(TEXT("Raise")), TEXT("Raise"), Over, TEXT("BlendWeights_0"));
		Draw.Gives(Whole, Over);
		Draw.Compile();
		return CastChecked<UAnimBlueprint>(Draw.Blueprint);
	}

	// Two states of a sync group, and a third that blends the same two sequences by where they're marked
	UAnimBlueprint* InStep(USkeletalMesh* On)
	{
		UAnimSequence* Walk = Stride(TEXT("Strider_Walk"), On, 36, 30, 0.1f, 0.5f);
		UAnimSequence* Jog = Stride(TEXT("Strider_Jog"), On, 21, 60, 0.2f, 0.6f);
		UBlendSpace1D* Both = NewObject<UBlendSpace1D>(CreatePackage(TEXT("/Temp/Strider_Both")), TEXT("Strider_Both"), RF_Public | RF_Standalone);
		Both->SetSkeleton(On->GetSkeleton());
		Both->AddSample(Walk, FVector::ZeroVector);
		Both->AddSample(Jog, FVector(100, 0, 0));
		Both->ValidateSampleData();
		Both->ResampleData();

		FAnimDrawing Draw(TEXT("ABP_Strider"), On->GetSkeleton());
		FBlueprintEditorUtils::AddMemberVariable(Draw.Blueprint, TEXT("Pace"), FDrawing::Type(S::PC_Real));
		FBlueprintEditorUtils::AddMemberVariable(Draw.Blueprint, TEXT("Mix"), FDrawing::Type(S::PC_Real));
		Draw.Compile();
		UEdGraph* Whole = Draw.Graph;
		UAnimGraphNode_StateMachine* Machine = nullptr;
		UAnimationStateMachineGraph* States = Draw.Machine(TEXT("Strides"), Machine);
		const auto Grouped = [&Draw](UAnimSequence* Sequence)
		{
			return [&Draw, Sequence]
			{
				UAnimGraphNode_SequencePlayer* Node = Draw.Plays(Sequence, true);
				Node->Node.SetGroupName(TEXT("Feet"));
				Node->Node.SetGroupMethod(EAnimSyncMethod::SyncGroup);
				return Node;
			};
		};
		UAnimStateNode* Walks = Draw.State(States, TEXT("Walk"), Grouped(Walk));
		UAnimStateNode* Jogs = Draw.State(States, TEXT("Jog"), Grouped(Jog));
		UAnimStateNode* Mixes = Draw.State(States, TEXT("Mixed"), [&]
		{
			UAnimGraphNode_BlendSpacePlayer* Node = Draw.Add<UAnimGraphNode_BlendSpacePlayer>([](UAnimGraphNode_BlendSpacePlayer*) {});
			Node->Node.SetBlendSpace(Both);
			Draw.Wire(Draw.Get(TEXT("Mix")), TEXT("Mix"), Node, TEXT("X"));
			return Node;
		});
		States->EntryNode->Pins[0]->MakeLinkTo(Walks->GetInputPin());
		Draw.Way(States, Walks, Jogs, 0.4f, [&] { return Draw.Compares(TEXT("Pace"), TEXT("Greater_DoubleDouble"), TEXT("1.5")); });
		Draw.Way(States, Jogs, Walks, 0.4f, [&] { return Draw.Compares(TEXT("Pace"), TEXT("Less_DoubleDouble"), TEXT("1.5")); });
		Draw.Way(States, Jogs, Mixes, 0.2f, [&] { return Draw.Compares(TEXT("Pace"), TEXT("Greater_DoubleDouble"), TEXT("2.5")); });
		Draw.Gives(Whole, Machine);
		Draw.Compile();
		return CastChecked<UAnimBlueprint>(Draw.Blueprint);
	}

	// The Third Person template's blend space: an idle with no sync markers, a walk of two strides and a run of three. And one
	// of animations with none
	UAnimBlueprint* Gaits(USkeletalMesh* On)
	{
		UAnimSequence* Idle = Turning(TEXT("Gaiter_Idle"), On, 60, { { TEXT("spine_02"), FRotator(0, 0, 20) } });
		UBlendSpace1D* Marked = Blends(TEXT("Gaiter_Marked"), On, { Idle, Stride(TEXT("Gaiter_Walk"), On, 48, 30, 0.1f, 0.5f, 2), Stride(TEXT("Gaiter_Run"), On, 45, 60, 0.1f, 0.35f, 3) });
		UBlendSpace1D* Loose = Blends(TEXT("Gaiter_Loose"), On, { Idle, Turning(TEXT("Gaiter_Step"), On, 24, { { TEXT("thigh_l"), FRotator(0, 40, 0) } }) });

		FAnimDrawing Draw(TEXT("ABP_Gaiter"), On->GetSkeleton());
		FBlueprintEditorUtils::AddMemberVariable(Draw.Blueprint, TEXT("Speed"), FDrawing::Type(S::PC_Real));
		FBlueprintEditorUtils::AddMemberVariable(Draw.Blueprint, TEXT("Loose"), FDrawing::Type(S::PC_Boolean));
		Draw.Compile();
		UEdGraph* Whole = Draw.Graph;
		UAnimGraphNode_StateMachine* Machine = nullptr;
		UAnimationStateMachineGraph* States = Draw.Machine(TEXT("Gaits"), Machine);
		const auto Goes = [&Draw](UBlendSpace1D* By)
		{
			return [&Draw, By]
			{
				UAnimGraphNode_BlendSpacePlayer* Node = Draw.Add<UAnimGraphNode_BlendSpacePlayer>([](UAnimGraphNode_BlendSpacePlayer*) {});
				Node->Node.SetBlendSpace(By);
				Draw.Wire(Draw.Get(TEXT("Speed")), TEXT("Speed"), Node, TEXT("X"));
				return Node;
			};
		};
		UAnimStateNode* First = Draw.State(States, TEXT("Marked"), Goes(Marked));
		UAnimStateNode* Then = Draw.State(States, TEXT("Loose"), Goes(Loose));
		States->EntryNode->Pins[0]->MakeLinkTo(First->GetInputPin());
		Draw.Way(States, First, Then, 0.2f, [&Draw] { return Draw.Get(TEXT("Loose")); }, TEXT("Loose"));
		Draw.Gives(Whole, Machine);
		Draw.Compile();
		return CastChecked<UAnimBlueprint>(Draw.Blueprint);
	}

	// A Blend Poses by Bool, under a state machine that another bool fades in. One of its states always starts over
	UAnimBlueprint* Fading(USkeletalMesh* On)
	{
		UAnimSequence* Wave = Turning(TEXT("Waver_Wave"), On, 40, { { TEXT("upperarm_r"), FRotator(0, 70, 30) }, { TEXT("thigh_l"), FRotator(0, 30, 0) } });
		UAnimSequence* Bow = Turning(TEXT("Waver_Bow"), On, 24, { { TEXT("spine_02"), FRotator(0, 40, 0) }, { TEXT("calf_l"), FRotator(0, 40, 0) } });

		FAnimDrawing Draw(TEXT("ABP_Waver"), On->GetSkeleton());
		FBlueprintEditorUtils::AddMemberVariable(Draw.Blueprint, TEXT("Walks"), FDrawing::Type(S::PC_Boolean));
		FBlueprintEditorUtils::AddMemberVariable(Draw.Blueprint, TEXT("Waves"), FDrawing::Type(S::PC_Boolean));
		FBlueprintEditorUtils::AddMemberVariable(Draw.Blueprint, TEXT("Pace"), FDrawing::Type(S::PC_Real));
		Draw.Compile();
		UEdGraph* Whole = Draw.Graph;
		UAnimGraphNode_BlendListByBool* Gait = Draw.Add<UAnimGraphNode_BlendListByBool>([](UAnimGraphNode_BlendListByBool*) {});
		Draw.Wire(Draw.Plays(Known(TEXT("Tutorial_Walk_Fwd")), true), TEXT("Pose"), Gait, TEXT("BlendPose_0"));
		Draw.Wire(Draw.Plays(Known(TEXT("Tutorial_Idle")), true), TEXT("Pose"), Gait, TEXT("BlendPose_1"));
		Draw.Wire(Draw.Get(TEXT("Walks")), TEXT("Walks"), Gait, TEXT("bActiveValue"));
		Draw.Say(Gait, TEXT("BlendTime_0"), TEXT("0.2"));
		Draw.Say(Gait, TEXT("BlendTime_1"), TEXT("0.3"));

		UAnimGraphNode_StateMachine* Machine = nullptr;
		UAnimationStateMachineGraph* States = Draw.Machine(TEXT("Waving"), Machine);
		UAnimStateNode* Waves = Draw.State(States, TEXT("Wave"), Wave, true);
		UAnimStateNode* Bows = Draw.State(States, TEXT("Bow"), Bow, true);
		Bows->bAlwaysResetOnEntry = true;
		States->EntryNode->Pins[0]->MakeLinkTo(Waves->GetInputPin());
		Draw.Way(States, Waves, Bows, 0.25f, [&] { return Draw.Compares(TEXT("Pace"), TEXT("Greater_DoubleDouble"), TEXT("1")); });
		Draw.Way(States, Bows, Waves, 0.2f, [&] { return Draw.Compares(TEXT("Pace"), TEXT("Less_DoubleDouble"), TEXT("1")); });

		Draw.Graph = Whole;
		UAnimGraphNode_TwoWayBlend* Over = Draw.Add<UAnimGraphNode_TwoWayBlend>([](UAnimGraphNode_TwoWayBlend* Node)
		{
			Node->BlendNode.AlphaInputType = EAnimAlphaInputType::Bool;
			Node->BlendNode.AlphaBoolBlend.BlendInTime = 0.2f;
			Node->BlendNode.AlphaBoolBlend.BlendOutTime = 0.3f;
			Node->BlendNode.AlphaBoolBlend.BlendOption = EAlphaBlendOption::Cubic;
		});
		Draw.Wire(Gait, TEXT("Pose"), Over, TEXT("A"));
		Draw.Wire(Machine, TEXT("Pose"), Over, TEXT("B"));
		Draw.Wire(Draw.Get(TEXT("Waves")), TEXT("Waves"), Over, TEXT("bAlphaBoolEnabled"));
		Draw.Gives(Whole, Over);
		Draw.Compile();
		return CastChecked<UAnimBlueprint>(Draw.Blueprint);
	}

	void Play(USkeletalMeshComponent* Mesh)
	{
		Mesh->TickAnimation(1 / 60.0f, false);
		Mesh->RefreshBoneTransforms();
	}

	void Set(UAnimInstance* On, const TCHAR* Name, double To)
	{
		const FProperty* Its = On->GetClass()->FindPropertyByName(Name);
		check(Its);
		if (const FBoolProperty* Bool = CastField<FBoolProperty>(Its))
		{
			Bool->SetPropertyValue_InContainer(On, To != 0);
			return;
		}
		CastFieldChecked<FDoubleProperty>(Its)->SetPropertyValue_InContainer(On, To);
	}

	// How far one is from the other at most, a tick of `Later` after it
	double Apart(const TArray<FVector>& A, const TArray<FVector>& B, int32 Later, int32& At)
	{
		double Most = 0;
		for (int32 i = 1; i < A.Num() - 1; i++)
		{
			const double Is = FVector::Dist(A[i], B[i + Later]);
			At = Is > Most ? i : At;
			Most = FMath::Max(Most, Is);
		}
		return Most;
	}

	bool Same(const TCHAR* What, const TArray<FVector>& Is, const TArray<FVector>& Was, int32 Least)
	{
		int32 At = 0, Other = 0;
		const double Most = Apart(Is, Was, 0, At), Next = Apart(Is, Was, -1, Other);
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s: %.3f cm from Unreal's at most, at step %d (%.3f a tick apart)"), What, Most, At + 1, Next);
		if (Most >= 1) // Each step's, to see where they part
		{
			FString All;
			for (int32 i = 0; i < Is.Num(); i++)
			{
				All += FString::Printf(TEXT("%d %.3f %s %s\n"), i + 1, FVector::Dist(Is[i], Was[i]), *Is[i].ToCompactString(), *Was[i].ToCompactString());
			}
			FFileHelper::SaveStringToFile(All, *(FPaths::ProjectSavedDir() / FString::Printf(TEXT("Apart %s.txt"), What)));
		}
		return Is.Num() >= Least && Most < 1;
	}

	// An Actor that Unreal's own animation plays an Animation Blueprint on
	USkeletalMeshComponent* Unreals(UWorld* World, USkeletalMesh* On, UClass* Class, const FTransform& Place)
	{
		AActor* Other = World->SpawnActor<AActor>();
		USkeletalMeshComponent* Mesh = NewObject<USkeletalMeshComponent>(Other);
		Other->SetRootComponent(Mesh);
		Mesh->SetSkeletalMeshAsset(On);
		Mesh->SetAnimInstanceClass(Class);
		Mesh->SetWorldTransform(Place);
		Mesh->RegisterComponent();
		return Mesh;
	}
}

AFencer::AFencer()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(GetRootComponent());
	Mesh->SetRelativeLocationAndRotation(FVector(0, 0, -90), FRotator(0, -90, 0)); // As a Character's
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Mesh->SetCollisionObjectType(ECC_Pawn);
	Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	Mesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Animator = CreateDefaultSubobject<UPurrAnimatorComponent>(TEXT("Animator"));
}

AStrider::AStrider()
{
	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Animator = CreateDefaultSubobject<UPurrAnimatorComponent>(TEXT("Animator"));
}

AGaiter::AGaiter()
{
	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Animator = CreateDefaultSubobject<UPurrAnimatorComponent>(TEXT("Animator"));
}

AWaver::AWaver()
{
	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Animator = CreateDefaultSubobject<UPurrAnimatorComponent>(TEXT("Animator"));
}

// What's faded out goes on, waits or starts over
static void CheckFades(UPurrMatch* Match, UWorld* World, USkeletalMesh* On)
{
	UAnimBlueprint* Drawing = Fading(On);
	AWaver* Waver = World->SpawnActor<AWaver>(AWaver::StaticClass(), FTransform(FVector(2500, 60000, 0)));
	Waver->Mesh->SetSkeletalMeshAsset(On);
	Waver->Mesh->SetAnimInstanceClass(Drawing->GeneratedClass);
	Waver->DispatchBeginPlay();
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("one that blends poses by bools too"));
	for (int32 Frame = 0; Frame < 320; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	USkeletalMeshComponent* Mesh = Unreals(World, On, Drawing->GeneratedClass, Waver->GetActorTransform());
	TArray<FVector> Feet, Hands;
	for (int32 Step = 1; Step <= Waver->Feet.Num(); Step++)
	{
		UAnimInstance* Runs = Mesh->GetAnimInstance();
		Set(Runs, TEXT("Walks"), AWaver::WalksAt(Step));
		Set(Runs, TEXT("Waves"), AWaver::WavesAt(Step));
		Set(Runs, TEXT("Pace"), AWaver::PaceAt(Step));
		Play(Mesh);
		Feet.Add(Mesh->GetSocketLocation(TEXT("foot_l")));
		Hands.Add(Mesh->GetSocketLocation(TEXT("hand_r")));
	}
	Check(Same(TEXT("fading foot"), Waver->Feet, Feet, 300), TEXT("and what's blended goes on, waits and starts over as Unreal's does"));
	Check(Same(TEXT("fading hand"), Waver->Hands, Hands, 300), TEXT("the whole body of it"));
	Match->Stop();
	Waver->Destroy();
	Mesh->GetOwner()->Destroy();
}

// Sync groups and sync markers
static void CheckInStep(UPurrMatch* Match, UWorld* World, USkeletalMesh* On)
{
	UAnimBlueprint* Drawing = InStep(On);
	AStrider* Strider = World->SpawnActor<AStrider>(AStrider::StaticClass(), FTransform(FVector(1500, 60000, 0)));
	Strider->Mesh->SetSkeletalMeshAsset(On);
	Strider->Mesh->SetAnimInstanceClass(Drawing->GeneratedClass);
	Strider->DispatchBeginPlay();
	{
		const FListens Log;
		Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("one whose states are in a sync group too"));
		GLog->Flush();
		Check(Log.Said.Contains(TEXT("AStrider hears Stumbled, and nothing sends it")) && !Log.Said.Contains(TEXT("FStruck")), TEXT("an event that none of its animations has a notify for is a warning, and not one of another level's Actors"));
	}
	for (int32 Frame = 0; Frame < 320; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	USkeletalMeshComponent* Mesh = Unreals(World, On, Drawing->GeneratedClass, Strider->GetActorTransform());
	TArray<FVector> Feet, Heads;
	for (int32 Step = 1; Step <= Strider->Feet.Num(); Step++)
	{
		UAnimInstance* Runs = Mesh->GetAnimInstance();
		Set(Runs, TEXT("Pace"), AStrider::PaceAt(Step));
		Set(Runs, TEXT("Mix"), AStrider::MixAt(Step));
		Play(Mesh);
		Feet.Add(Mesh->GetSocketLocation(TEXT("foot_l")));
		Heads.Add(Mesh->GetSocketLocation(TEXT("head")));
	}
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      states %s"), *FString::Join(Strider->States, TEXT(" ")));
	Check(FString::Join(Strider->States, TEXT(" ")) == TEXT("Walk Jog Walk Jog Mixed"), TEXT("goes through its states"));
	Check(Same(TEXT("striding foot"), Strider->Feet, Feet, 300), TEXT("and keeps the steps of a group and of a blend space together by their marks, as Unreal does"));
	Check(Same(TEXT("striding head"), Strider->Heads, Heads, 300), TEXT("the whole body of them"));
	Match->Stop();
	Strider->Destroy();
	Mesh->GetOwner()->Destroy();
}

// A blend space's pace: that of the animation with sync markers it shows most, or with none, what its animations' blend to
static void CheckGaits(UPurrMatch* Match, UWorld* World, USkeletalMesh* On)
{
	UAnimBlueprint* Drawing = Gaits(On);
	AGaiter* Gaiter = World->SpawnActor<AGaiter>(AGaiter::StaticClass(), FTransform(FVector(3500, 60000, 0)));
	Gaiter->Mesh->SetSkeletalMeshAsset(On);
	Gaiter->Mesh->SetAnimInstanceClass(Drawing->GeneratedClass);
	Gaiter->DispatchBeginPlay();
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("one that walks by a blend space whose animations have other numbers of steps builds"));
	for (int32 Frame = 0; Frame < 420; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	USkeletalMeshComponent* Mesh = Unreals(World, On, Drawing->GeneratedClass, Gaiter->GetActorTransform());
	TArray<FVector> Feet, Heads;
	for (int32 Step = 1; Step <= Gaiter->Feet.Num(); Step++)
	{
		UAnimInstance* Runs = Mesh->GetAnimInstance();
		Set(Runs, TEXT("Speed"), AGaiter::SpeedAt(Step));
		Set(Runs, TEXT("Loose"), AGaiter::LooseAt(Step));
		Play(Mesh);
		Feet.Add(Mesh->GetSocketLocation(TEXT("foot_l")));
		Heads.Add(Mesh->GetSocketLocation(TEXT("head")));
	}
	Check(Same(TEXT("walking foot"), Gaiter->Feet, Feet, 400), TEXT("and its foot goes at the pace Unreal's does, at each speed"));
	Check(Same(TEXT("walking head"), Gaiter->Heads, Heads, 400), TEXT("the whole body of it"));
	Match->Stop();
	Gaiter->Destroy();
	Mesh->GetOwner()->Destroy();
}

void CheckAnimators(UPurrMatch* Match, UWorld* World)
{
	USkeletalMesh* On = Body();
	UAnimBlueprint* Drawing = Drawn(On);
	const FTransform Place(FRotator(0, 30, 0), FVector(500, 60000, 90));
	AFencer* Fencer = World->SpawnActor<AOrderedFencer>(AOrderedFencer::StaticClass(), Place);
	Fencer->Mesh->SetSkeletalMeshAsset(On);
	Fencer->Mesh->SetAnimInstanceClass(Drawing->GeneratedClass);
	Fencer->DispatchBeginPlay();
	AFencer* Tapper = World->SpawnActor<AFencer>(AFencer::StaticClass(), FTransform(FVector(500, 62000, 90)));
	Tapper->Mesh->SetSkeletalMeshAsset(On);
	Tapper->Mesh->SetAnimInstanceClass(Tapping(On)->GeneratedClass);
	Tapper->DispatchBeginPlay();
	constexpr int32 Ticks = 320;
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("an Animation Blueprint is the match's animator"));

	// Two and a half frames a tick
	constexpr float Passed = 1 / 150.0f;
	const auto Hand = [Fencer] { return Fencer->Mesh->GetSocketLocation(TEXT("hand_r")); };
	const auto Went = [Fencer] { return Fencer->Hands.Num() > 1 ? FVector::Dist(Fencer->Hands.Last(1), Fencer->Hands.Last()) : 0; };
	Fencer->Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	double Off = 0;
	int32 Moving = 0, Still = 0, Heard = 0, Tapped = 0;
	FVector Was = FVector::ZeroVector;
	for (int32 i = 0; i < 3 * Ticks && Fencer->Hands.Num() < Ticks; i++)
	{
		Match->Advance(Passed);
		if (Fencer->Mesh->GetAnimInstance()->GetClass() == Drawing->GeneratedClass)
		{
			continue;
		}
		Play(Fencer->Mesh);
		for (const FAnimNotifyEventReference& One : Fencer->Mesh->GetAnimInstance()->NotifyQueue.AnimNotifies)
		{
			Heard += One.GetNotify() && One.GetNotify()->NotifyName == TEXT("Struck");
		}
		Play(Tapper->Mesh);
		for (const FAnimNotifyEventReference& One : Tapper->Mesh->GetAnimInstance()->NotifyQueue.AnimNotifies)
		{
			Tapped += One.GetNotify() && One.GetNotify()->NotifyName == TEXT("Tapped");
		}
		if (Went() > 0)
		{
			Off = FMath::Max(Off, FMath::PointDistToSegment(Hand(), Fencer->Hands.Last(1), Fencer->Hands.Last()));
			Moving += Went() > 0.5;
			Still += Went() > 0.5 && FVector::Dist(Hand(), Was) < Went() / 10;
		}
		Was = Hand();
	}
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      its hand is %.3f cm at most from the way between two ticks, and still in %d of %d frames"), Off, Still, Moving);
	Check(Off < 1, TEXT("it has the match's pose, between the last two ticks'"));
	Check(Moving > 200 && Still < Moving / 50, TEXT("so it moves in each frame"));
	Check(Heard == 2, *FString::Printf(TEXT("this machine hears a notify once too (%d of 2)"), Heard));
	Check(Tapped == 32, *FString::Printf(TEXT("and one of an animation that loops once a round (%d of 32)"), Tapped));

	// Shown anew, after its mesh ticked in that frame, as a game's has by then
	Fencer->Mesh->InitAnim(true);
	Match->Advance(Passed);
	const FVector First = Hand();
	Play(Fencer->Mesh);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      shown anew, its hand is %.3f cm from the match's, and %.3f from where it rests"), FVector::Dist(First, Hand()),
		FVector::Dist(Hand(), Fencer->Mesh->GetComponentTransform().TransformPosition(FVector(On->GetComposedRefPoseMatrix(FName(TEXT("hand_r"))).GetOrigin()))));
	Check(FVector::Dist(First, Hand()) < 0.01, TEXT("also in the frame it's shown first"));

	// As it's drawn no more, and then again
	Fencer->Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPose;
	Fencer->Mesh->bRecentlyRendered = false;
	Fencer->Mesh->SetLastRenderTime(float(World->TimeSeconds) - 100);
	double Moved = 0;
	for (int32 i = 0; i < 11; i++)
	{
		Match->Advance(Passed);
		Play(Fencer->Mesh);
		Moved = i ? FMath::Max(Moved, FVector::Dist(Hand(), Was)) : 0;
		Was = Hand();
	}
	Fencer->Mesh->SetLastRenderTime(float(World->TimeSeconds));
	Match->Advance(Passed);
	Play(Fencer->Mesh);
	const double Back = FVector::Dist(Hand(), Fencer->Hands.Last()), Far = FVector::Dist(Was, Hand());
	Match->Advance(Passed);
	Play(Fencer->Mesh);
	const double Again = FVector::Dist(Hand(), Fencer->Hands.Last());
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      not drawn, its hand moves %.3f cm; drawn again, it's %.3f from the tick's, %.3f from where it was, and then %.3f from the tick's, which went %.3f"), Moved, Back, Far, Again, Went());
	Check(Moved < 0.001 && Far > 1, TEXT("one that isn't drawn takes no pose"));
	Check(Back < 0.05 && Again > Went() / 20, TEXT("and the match makes none between ticks for it"));

	// ...and what Unreal's own animation does with it
	USkeletalMeshComponent* Mesh = Unreals(World, On, Drawing->GeneratedClass, Fencer->Mesh->GetComponentTransform());
	TArray<FVector> Hands, Heads, Feet;
	TArray<FString> States;
	int32 StruckAt = 0;
	for (int32 Step = 1; Step <= Fencer->Hands.Num(); Step++)
	{
		UAnimInstance* Runs = Mesh->GetAnimInstance();
		Set(Runs, TEXT("Speed"), AFencer::SpeedAt(Step));
		Set(Runs, TEXT("Raise"), AFencer::RaiseAt(Step));
		Set(Runs, TEXT("Strike"), AFencer::StrikesAt(Step));
		Play(Mesh);
		for (const FAnimNotifyEventReference& One : Runs->NotifyQueue.AnimNotifies)
		{
			StruckAt = One.GetNotify() && One.GetNotify()->NotifyName == TEXT("Struck") ? Step : StruckAt;
		}
		const FString Now = Runs->GetCurrentStateName(Runs->GetStateMachineIndex(TEXT("Moves"))).ToString();
		if (States.IsEmpty() || States.Last() != Now)
		{
			States.Add(Now);
		}
		Hands.Add(Mesh->GetSocketLocation(TEXT("hand_r")));
		Heads.Add(Mesh->GetSocketLocation(TEXT("head")));
		Feet.Add(Mesh->GetSocketLocation(TEXT("foot_l")));
	}
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %d steps, states %s, struck at %d (Unreal's %d) with %g, hit %s"), Fencer->Steps, *FString::Join(Fencer->States, TEXT(" ")), Fencer->StruckAt, StruckAt, Fencer->Force, *Fencer->Bone);
	Check(Same(TEXT("head"), Fencer->Heads, Heads, 300), TEXT("the match's head is where Unreal's own animation has it, every tick"));
	Check(Same(TEXT("hand"), Fencer->Hands, Hands, 300), TEXT("and its hand, under a layer over some bones"));
	Check(Same(TEXT("foot"), Fencer->Feet, Feet, 300), TEXT("and its foot"));
	Check(States.Num() > 6 && Fencer->States == States, *FString::Printf(TEXT("through the states Unreal goes through, %s"), *FString::Join(States, TEXT(" "))));
	Check(Fencer->Strikes == 2 && Fencer->Force == 2 && Fencer->StruckAt == StruckAt, TEXT("a notify is an event of the match, at the tick Unreal has it"));
	Check(Fencer->Rests == 2, TEXT("and so is a state's Left State Event"));
	Check(Fencer->Bone == TEXT("head"), TEXT("a trace meets the bone where the pose has it, and says which"));
	Check(!Cast<UAnimBlueprintGeneratedClass>(Fencer->Mesh->GetAnimInstance()->GetClass()) && Fencer->Animator->GetCurrentStateName() == Fencer->Playing, TEXT("and its animator reads on this machine too"));
	const int32 Before = Fencer->Steps;
	for (int32 i = 0; i < 1000 && Fencer->Steps < AOrderedFencer::PlaysAt + 10; i++)
	{
		Match->Advance(1 / 60.0f);
	}
	Check(Before < AOrderedFencer::PlaysAt && Fencer->Steps >= AOrderedFencer::PlaysAt + 10 && Fencer->Rests == 3, *FString::Printf(TEXT("a state that Play leaves tells of it once too (%d of 3)"), Fencer->Rests));
	Match->Stop();
	Fencer->Destroy();
	Tapper->Destroy();
	Mesh->GetOwner()->Destroy();
	CheckInStep(Match, World, On);
	CheckGaits(Match, World, On);
	CheckFades(Match, World, On);

	// The same from a graph, and a name the Animation Blueprint hasn't
	FDrawing Dancer(TEXT("BP_Dancer"), ASimulatedActor::StaticClass());
	FBlueprintEditorUtils::AddMemberVariable(Dancer.Blueprint, TEXT("Shown"), FDrawing::Type(S::PC_String));
	FBlueprintEditorUtils::AddMemberVariable(Dancer.Blueprint, TEXT("Runs"), FDrawing::Type(S::PC_Boolean));
	USimpleConstructionScript* Has = Dancer.Blueprint->SimpleConstructionScript;
	USCS_Node* Skin = Has->CreateNode(USkeletalMeshComponent::StaticClass(), TEXT("Skin"));
	Has->AddNode(Skin);
	USkeletalMeshComponent* As = CastChecked<USkeletalMeshComponent>(Skin->ComponentTemplate);
	As->SetSkeletalMeshAsset(On);
	As->SetAnimInstanceClass(Drawing->GeneratedClass);
	Has->AddNode(Has->CreateNode(UPurrAnimatorComponent::StaticClass(), TEXT("Anim")));
	Dancer.Compile();
	UClass* Nodes = UPurrAnimatorComponent::StaticClass();
	UEdGraphNode* Sets = Dancer.Call(Nodes, TEXT("SetFloat"));
	Dancer.Wire(Dancer.Get(TEXT("Anim")), TEXT("Anim"), Sets, TEXT("self"));
	Dancer.Say(Sets, TEXT("Parameter"), TEXT("Speed"));
	Dancer.Say(Sets, TEXT("Value"), TEXT("300"));
	Dancer.Then(Dancer.Event(TEXT("SimulatedTick")), Sets);
	UEdGraphNode* Shows = Dancer.Set(TEXT("Shown"));
	UEdGraphNode* Now = Dancer.Call(Nodes, TEXT("GetCurrentStateName"));
	Dancer.Wire(Dancer.Get(TEXT("Anim")), TEXT("Anim"), Now, TEXT("self"));
	Dancer.Wire(Now, TEXT("ReturnValue"), Shows, TEXT("Shown"));
	Dancer.Then(Sets, Shows);
	UEdGraphNode* Runs = Dancer.Set(TEXT("Runs"));
	UEdGraphNode* Info = Dancer.Call(Nodes, TEXT("GetCurrentAnimatorStateInfo"));
	Dancer.Wire(Dancer.Get(TEXT("Anim")), TEXT("Anim"), Info, TEXT("self"));
	UEdGraphNode* Named = Dancer.Call(Nodes, TEXT("IsStateName"));
	Dancer.Wire(Info, TEXT("ReturnValue"), Named, TEXT("Info"));
	Dancer.Say(Named, TEXT("State"), TEXT("Run"));
	Dancer.Wire(Named, TEXT("ReturnValue"), Runs, TEXT("Runs"));
	Dancer.Then(Shows, Runs);
	AActor* Dances = World->SpawnActor<AActor>(Dancer.Compile());
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a graph sets an animator"));
	for (int32 Frame = 0; Frame < 60; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	Check(Read<FString>(Dances, TEXT("Shown")) == TEXT("Run") && Read<bool>(Dances, TEXT("Runs")), TEXT("and reads what it plays"));
	Match->Stop();
	Dances->Destroy();
	Dancer.Say(Sets, TEXT("Parameter"), TEXT("Sped"));
	Dances = World->SpawnActor<AActor>(Dancer.Compile());
	Check(!FPurrBuild::Build(World) && Sets->bHasCompilerMessage && Sets->ErrorMsg.Contains(TEXT("uses the variable \"Sped\"")) && Sets->ErrorMsg.Contains(TEXT("Speed")),
		TEXT("a variable the Animation Blueprint hasn't is an error on the node that sets it"));
	Dances->Destroy();
}
