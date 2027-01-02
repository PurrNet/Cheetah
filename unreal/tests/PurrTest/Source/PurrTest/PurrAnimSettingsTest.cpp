// What Unreal's Details have for an Animation Blueprint, its animations and the mesh that plays them: each setting changed by
// itself has to change the match or be said

#include "AnimGraphNode_ApplyAdditive.h"
#include "AnimGraphNode_BlendListByBool.h"
#include "AnimGraphNode_BlendSpaceEvaluator.h"
#include "AnimGraphNode_BlendSpacePlayer.h"
#include "AnimGraphNode_LayeredBoneBlend.h"
#include "AnimGraphNode_SequenceEvaluator.h"
#include "AnimGraphNode_Slot.h"
#include "AnimGraphNode_TwoWayBlend.h"
#include "Animation/BlendProfile.h"
#include "Curves/CurveFloat.h"
#include "Engine/World.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "PurrAnimDrawing.h"
#include "PurrAnimatorTest.h"
#include "PurrIgnored.h"
#include "PurrProbe.h"
#include "PurrTestCheck.h"

namespace
{
	const TCHAR* const PlayedHarmless[] = {
		// What a node is wired to, called and bound by: its wires are what counts
		TEXT("AnimGraphNode_Base.Binding"), TEXT("AnimGraphNode_Base.Tag"), TEXT("AnimGraphNode_*.Source"), TEXT("AnimGraphNode_*.BasePose"), TEXT("AnimGraphNode_*.Base"), TEXT("AnimGraphNode_*.Additive"), TEXT("AnimGraphNode_*.Result"),
		TEXT("AnimGraphNode_TwoWayBlend.BlendNode.A"), TEXT("AnimGraphNode_TwoWayBlend.BlendNode.B"),
		// How much Unreal works out of it, and when. The match does all of it
		TEXT("AnimGraphNode_*.LODThreshold"), TEXT("AnimGraphNode_StateMachine.Node.MaxTransitionsRequests"), TEXT("AnimGraphNode_StateMachine.Node.bCreateNotifyMetaData"), TEXT("AnimGraphNode_Slot.Node.bAlwaysUpdateSourcePose"),
		TEXT("AnimGraphNode_LayeredBoneBlend.Node.bUpdateBasePoseFirst"), TEXT("SkinnedMeshComponent.VisibilityBasedAnimTickOption"), TEXT("SkinnedMeshComponent.*UpdateRateOptimizations"), TEXT("SkinnedMeshComponent.bUseScreenRenderStateForUpdate"),
		TEXT("SkeletalMeshComponent.bUseRefPoseOnInitAnim"), TEXT("SkeletalMeshComponent.bSkip*WhenInterpolating"), TEXT("SkeletalMeshComponent.bDeferKinematicBoneUpdate"), TEXT("SkeletalMeshComponent.bUpdateOverlapsOnAnimationFinalize"),
		// Curves, whose Blend Option counts where code asks for one (PurrAnimCurvesTest.cpp), and which a rule and an Alpha are refused for
		TEXT("AnimGraphNode_LayeredBoneBlend.Node.CurveBlendOption"), TEXT("SkeletalMeshComponent.bAllowAnimCurveEvaluation"), TEXT("SkeletalMeshComponent.bPropagateCurvesToFollowers"), TEXT("AnimGraphNode_*.AlphaCurveName"),
		// Nothing without what it goes with: a sync group's name, another kind of alpha, smoothing, a conduit that's entered first
		TEXT("AnimGraphNode_*Player.Node.Method=SyncGroup"), TEXT("AnimGraphNode_*.bAlphaBoolEnabled"), TEXT("AnimGraphNode_*.CustomCurve"), TEXT("AnimGraphNode_BlendListByBool.Node.CustomBlendCurve"),
		TEXT("AnimGraphNode_StateMachine.Node.bAllowConduitEntryStates"), TEXT("BlendSpace.bTargetWeightInterpolationEaseInOut"), TEXT("BlendSpace.bAllowMeshSpaceBlending"), TEXT("AnimSequenceBase.Notifies.NotifyFilterLOD"),
		TEXT("AnimGraphNode_BlendSpacePlayer.Node.bResetPlayTimeWhenBlendSpaceChanges"),
		// An evaluator is at its time, and goes there from one only where it doesn't teleport
		TEXT("AnimGraphNode_BlendSpaceEvaluator.Node.PlayRate"), TEXT("AnimGraphNode_BlendSpaceEvaluator.Node.StartPosition"), TEXT("AnimGraphNode_BlendSpaceEvaluator.Node.bResetPlayTimeWhenBlendSpaceChanges"),
		TEXT("AnimGraphNode_SequenceEvaluator.Node.ReinitializationBehavior=StartPosition"),
		// ...and by a Sync node where its Method is Graph, which the match hasn't got
		TEXT("AnimGraphNode_*Evaluator.Node.Method=*"), TEXT("AnimGraphNode_BlendSpaceEvaluator.Node.GroupName"), TEXT("AnimGraphNode_*Evaluator.Node.GroupRole"), TEXT("AnimGraphNode_*Evaluator.Node.bOverridePositionWhenJoiningSyncGroupAsLeader"),
		// Nothing by itself, and said with what it goes with, as the checks after these have it
		TEXT("AnimGraphNode_BlendListByBool.Node.bUseSeperateBlendProfileForFalse"), TEXT("BlendSpace.PerBoneBlendMode"), TEXT("BlendSpace.PerBoneBlendProfile.*"), TEXT("AnimStateTransitionNode.BlendProfileWrapper"),
		// An Alpha that's a number comes to the same one, and one that's a variable is refused with any of them
		TEXT("AnimGraphNode_TwoWayBlend.BlendNode.AlphaScaleBiasClamp.bMapRange"), TEXT("AnimGraphNode_TwoWayBlend.BlendNode.AlphaScaleBiasClamp.bClampResult"), TEXT("AnimGraphNode_TwoWayBlend.BlendNode.AlphaScaleBiasClamp.InterpSpeedDecreasing"),
		// An Apply Additive's is read as a Blend's, which is here as a number
		TEXT("AnimGraphNode_ApplyAdditive.Node.Alpha"),
		// The same turns, curves and places by another name: a root that rests at 0, and the two that ease in and out alike
		TEXT("AnimGraphNode_LayeredBoneBlend.Node.bRootSpaceRotationBlend"), TEXT("AnimGraphNode_*.BlendOption=Cubic"), TEXT("AnimGraphNode_BlendListByBool.Node.BlendType=Cubic"), TEXT("AnimSequence.RootMotionRootLock=Zero"),
		TEXT("AnimSequence.RefPoseType=ABPT_AnimFrame"),
		// How a sequence is kept and made, and how a skeleton's animations go on another: what it plays is Unreal's own say
		TEXT("AnimSequence.*Compression*"), TEXT("AnimSequence.*FrameStripping*"), TEXT("AnimSequence.StripAnimDataOnDedicatedServer"), TEXT("AnimSequence.Retarget*"), TEXT("AnimSequenceBase.Notifies.SlotIndex"),
		TEXT("AnimSequenceBase.Notifies.LinkMethod"), TEXT("AnimSequenceBase.Notifies.MontageTickType"), TEXT("AnimSequenceBase.Notifies.bCanBeFilteredViaRequest"),
		// What a notify is, as its track is drawn. The name the test gives it is the one it's set to
		TEXT("AnimSequenceBase.Notifies.Notify"), TEXT("AnimSequenceBase.Notifies.NotifyStateClass"), TEXT("AnimSequenceBase.Notifies.NotifyName"),
		// What it starts with where it's put in a graph, whose node says how it plays there
		TEXT("AnimSequenceBase.bLoop"), TEXT("BlendSpace.bLoop"),
		// The editor's own: previews, grids, names and what fills them in
		TEXT("*.Preview*"), TEXT("BlendSpace.AnalysisProperties"), TEXT("BlendSpace.SampleData.bIncludeInAnalyseAll"), TEXT("BlendSpace.BlendParameters.DisplayName"), TEXT("BlendSpace.BlendParameters.GridNum"),
		TEXT("BlendSpace.BlendParameters.bSnapToGrid"), TEXT("BlendSpace.MirrorDataTable"),
		// Linked Animation Blueprints, which the match says it doesn't have, and montages, which it has as their slots play
		TEXT("AnimInstance.b*LinkedInstances"), TEXT("AnimInstance.bUseMainInstanceMontageEvaluationData"),
		// An asset that's played in place of an Animation Blueprint, and the class that Unreal's own Animation Mode sets
		TEXT("SkeletalMeshComponent.AnimationData.*"), TEXT("SkeletalMeshComponent.AnimClass"), TEXT("SkeletalMeshComponent.DefaultAnimatingRigOverride"),
		// Cloth, ragdolls and what Unreal's own physics does with a mesh's bodies, none of it the match's
		TEXT("SkeletalMeshComponent.*Cloth*"), TEXT("SkeletalMeshComponent.Teleport*Threshold"), TEXT("SkeletalMeshComponent.bResetAfterTeleport"), TEXT("SkeletalMeshComponent.bCollideWithEnvironment"), TEXT("SkeletalMeshComponent.bForceCollisionUpdate"),
		TEXT("SkeletalMeshComponent.bDisableRigidBodyAnimNode"), TEXT("SkeletalMeshComponent.bDisableAnimDynamicsAnimNode"), TEXT("SkeletalMeshComponent.bEnablePhysicsOnDedicatedServer"), TEXT("SkeletalMeshComponent.bUpdateMeshWhenKinematic"),
		TEXT("SkeletalMeshComponent.bUpdateJointsFromAnimation"), TEXT("SkeletalMeshComponent.PhysicsTransformUpdateMode"),
		// A Post Process Anim Blueprint goes over the pose the match plays, and is looks
		TEXT("SkeletalMeshComponent.bDisablePostProcessBlueprint"), TEXT("SkeletalMeshComponent.PostProcessAnimBPLODThreshold"),
		// Looks: skinning, bounds, blur and streaming
		TEXT("SkinnedMeshComponent.*MeshDeformer"), TEXT("SkinnedMeshComponent.StreamingDistanceMultiplier"), TEXT("SkinnedMeshComponent.*Bounds*"), TEXT("SkinnedMeshComponent.bDisableMorphTarget"), TEXT("SkinnedMeshComponent.bPerBoneMotionBlur"),
		TEXT("SkinnedMeshComponent.bRenderStatic"), TEXT("SkinnedMeshComponent.bSkinWeightProfileOnRenderThread"),
		// A level picks a component by its name. An Actor of its own is refused, as the component's Details say
		TEXT("PurrAnimatorComponent.Mesh.OtherActor"),
	};

	UCurveFloat* Curved(const TCHAR* Name, float Middle)
	{
		UCurveFloat* Made = NewObject<UCurveFloat>(CreatePackage(*(FString(TEXT("/Temp/")) + Name)), Name, RF_Public | RF_Standalone);
		Made->FloatCurve.AddKey(0, 0);
		Made->FloatCurve.AddKey(0.3f, Middle);
		Made->FloatCurve.AddKey(1, 1);
		return Made;
	}

	// Its root goes forward from a place, a turn and a size that aren't its rest's. (Unreal finds a root's track only where it's the first)
	void Going(UAnimSequence* Sequence, USkeletalMesh* On, const TCHAR* Root)
	{
		const FTransform& Rest = On->GetRefSkeleton().GetRefBonePose()[0];
		const int32 Frames = Sequence->GetDataModel()->GetNumberOfFrames();
		IAnimationDataController& To = Sequence->GetController();
		To.OpenBracket(FText::FromString(Root), false);
		TArray<FVector3f> Places, Scales;
		TArray<FQuat4f> Turns;
		for (int32 i = 0; i <= Frames; i++)
		{
			Places.Add(FVector3f(Rest.GetLocation()) + FVector3f(10 + i, 0, 5));
			Scales.Add(FVector3f(1.5f));
			Turns.Add(FQuat4f(Rest.GetRotation() * FRotator(0, 15 + i, 0).Quaternion()));
		}
		To.SetBoneTrackKeys(Root, Places, Turns, Scales, false);
		To.CloseBracket(false);
	}

	// Every kind of node the match plays, each on the way to the pose
	struct FPlayedBy
	{
		UAnimBlueprint* Drawing = nullptr;
		UAnimSequence* Other = nullptr;
		UBlendSpace1D *Both = nullptr, *Others = nullptr;
		UAnimStateTransitionNode* Way = nullptr;
		UAnimGraphNode_BlendSpaceEvaluator* Mixes = nullptr;
		UAnimGraphNode_SequencePlayer* Half = nullptr; // One of the two that a state plays
		TArray<TPair<const TCHAR*, UObject*>> All;

		explicit FPlayedBy(USkeletalMesh* On)
		{
			UAnimSequence* Walk = Stride(TEXT("Settings_Walk"), On, 36, 30, 0.1f, 0.5f);
			UAnimSequence* Jog = Stride(TEXT("Settings_Jog"), On, 21, 60, 0.2f, 0.6f);
			const FString First = On->GetRefSkeleton().GetBoneName(0).ToString();
			UAnimSequence* Strike = Turning(TEXT("Settings_Strike"), On, 18, { { *First, FRotator::ZeroRotator }, { TEXT("spine_02"), FRotator(0, 40, 20) }, { TEXT("upperarm_r"), FRotator(50, 0, 60) } });
			Going(Strike, On, *First);
			Strike->bEnableRootMotion = true;
			FAnimNotifyEvent& Hits = Strike->Notifies.AddDefaulted_GetRef(); // (Named as what names are set to, so that it's heard)
			Hits.NotifyName = TEXT("Other");
			Hits.Link(Strike, 0.3f);
			Strike->RefreshCacheData();
			UAnimSequence* Raise = Turning(TEXT("Settings_Raise"), On, 60, { { *First, FRotator::ZeroRotator }, { TEXT("upperarm_r"), FRotator(0, 70, 30) } });
			Going(Raise, On, *First);
			Other = Turning(TEXT("Settings_Other"), On, 24, { { TEXT("spine_02"), FRotator(10, 0, 0) } });
			UAnimSequence* Lean = Turning(TEXT("Settings_Lean"), On, 30, { { TEXT("spine_02"), FRotator(0, 20, 0) } });
			Lean->AdditiveAnimType = AAT_LocalSpaceBase;
			Lean->RefPoseType = ABPT_AnimFrame;
			Lean->RefPoseSeq = Raise;
			Lean->RefFrameIndex = 20;
			Lean->PostEditChange();
			Both = Blends(TEXT("Settings_Both"), On, { Walk, Jog });
			Others = Blends(TEXT("Settings_Others"), On, { Jog, Walk });
			UBlendSpace* Around = NewObject<UBlendSpace>(CreatePackage(TEXT("/Temp/Settings_Around")), TEXT("Settings_Around"), RF_Public | RF_Standalone);
			Around->SetSkeleton(On->GetSkeleton());
			for (const TPair<UAnimSequence*, FVector>& One : { TPair<UAnimSequence*, FVector>(Walk, FVector(0, 0, 0)), TPair<UAnimSequence*, FVector>(Jog, FVector(100, 0, 0)), TPair<UAnimSequence*, FVector>(Raise, FVector(0, 100, 0)) }) Around->AddSample(One.Key, One.Value);
			Around->ValidateSampleData();
			Around->ResampleData();

			FAnimDrawing Draw(TEXT("ABP_Settings"), On->GetSkeleton());
			for (const TCHAR* Name : { TEXT("Speed"), TEXT("Time"), TEXT("Raise"), TEXT("Lean") }) FBlueprintEditorUtils::AddMemberVariable(Draw.Blueprint, Name, FDrawing::Type(S::PC_Real));
			for (const TCHAR* Name : { TEXT("Strikes"), TEXT("Waves") }) FBlueprintEditorUtils::AddMemberVariable(Draw.Blueprint, Name, FDrawing::Type(S::PC_Boolean));
			Draw.Compile();
			UEdGraph* const Whole = Draw.Graph;
			UAnimGraphNode_StateMachine* Machine = nullptr;
			UAnimationStateMachineGraph* States = Draw.Machine(TEXT("Moves"), Machine);
			const auto Grouped = [&](const TCHAR* What, UAnimSequence* Sequence)
			{
				return [&, What, Sequence]
				{
					UAnimGraphNode_SequencePlayer* Node = Draw.Plays(Sequence, true);
					Node->Node.SetGroupName(TEXT("Feet"));
					Node->Node.SetGroupMethod(EAnimSyncMethod::SyncGroup);
					All.Emplace(What, Node);
					return Node;
				};
			};
			UAnimStateNode* Walks = Draw.State(States, TEXT("Walks"), Grouped(TEXT("a state's sequence"), Walk));
			UAnimStateNode* Jogs = Draw.State(States, TEXT("Jogs"), Grouped(TEXT("another's"), Jog));
			UAnimStateNode* Blended = Draw.State(States, TEXT("Blended"), [&]
			{
				UAnimGraphNode_BlendSpacePlayer* Node = Draw.Add<UAnimGraphNode_BlendSpacePlayer>([](UAnimGraphNode_BlendSpacePlayer*) {});
				Node->Node.SetBlendSpace(Both);
				Node->Node.SetGroupName(TEXT("Feet"));
				Node->Node.SetGroupMethod(EAnimSyncMethod::SyncGroup);
				Draw.Wire(Draw.Get(TEXT("Speed")), TEXT("Speed"), Node, TEXT("X"));
				All.Emplace(TEXT("a blend space's player"), Node);
				return Node;
			});
			UAnimStateNode* Timed = Draw.State(States, TEXT("Timed"), [&]
			{
				UAnimGraphNode_SequenceEvaluator* Node = Draw.Add<UAnimGraphNode_SequenceEvaluator>([](UAnimGraphNode_SequenceEvaluator*) {});
				Node->Node.SetSequence(Raise);
				Draw.Wire(Draw.Get(TEXT("Time")), TEXT("Time"), Node, TEXT("ExplicitTime"));
				All.Emplace(TEXT("a sequence by its time"), Node);
				return Node;
			});
			UAnimStateNode* Circles = Draw.State(States, TEXT("Circles"), [&]
			{
				UAnimGraphNode_BlendSpacePlayer* Node = Draw.Add<UAnimGraphNode_BlendSpacePlayer>([](UAnimGraphNode_BlendSpacePlayer*) {});
				Node->Node.SetBlendSpace(Around);
				All.Emplace(TEXT("a player of one of two"), Node);
				return Node;
			});
			// Two that go to their time, and don't just show it
			UAnimStateNode* Goes = Draw.State(States, TEXT("Goes"), [&]
			{
				UAnimGraphNode_SequenceEvaluator* Node = Draw.Add<UAnimGraphNode_SequenceEvaluator>([](UAnimGraphNode_SequenceEvaluator*) {});
				Node->Node.SetSequence(Raise);
				CastFieldChecked<FBoolProperty>(FAnimNode_SequenceEvaluator::StaticStruct()->FindPropertyByName(TEXT("bTeleportToExplicitTime")))->SetPropertyValue_InContainer(&Node->Node, false);
				*CastFieldChecked<FByteProperty>(FAnimNode_SequenceEvaluator::StaticStruct()->FindPropertyByName(TEXT("ReinitializationBehavior")))->ContainerPtrToValuePtr<uint8>(&Node->Node) = ESequenceEvalReinit::StartPosition;
				Draw.Wire(Draw.Get(TEXT("Time")), TEXT("Time"), Node, TEXT("ExplicitTime"));
				All.Emplace(TEXT("a sequence that goes to its time"), Node);
				return Node;
			});
			UAnimStateNode* Mixed = Draw.State(States, TEXT("Mixed"), [&]
			{
				UAnimGraphNode_BlendSpaceEvaluator* Node = Draw.Add<UAnimGraphNode_BlendSpaceEvaluator>([](UAnimGraphNode_BlendSpaceEvaluator*) {});
				Node->Node.SetBlendSpace(Around);
				Mixes = Node;
				Draw.Wire(Draw.Get(TEXT("Time")), TEXT("Time"), Node, TEXT("NormalizedTime"));
				All.Emplace(TEXT("a blend space by its time"), Node);
				return Node;
			});
			UAnimStateNode* Halves = Draw.State(States, TEXT("Halves"), [&]
			{
				UAnimGraphNode_TwoWayBlend* Node = Draw.Add<UAnimGraphNode_TwoWayBlend>([](UAnimGraphNode_TwoWayBlend* Is) { Is->BlendNode.Alpha = 0.5f; });
				Half = Draw.Plays(Walk, true);
				Draw.Wire(Half, TEXT("Pose"), Node, TEXT("A"));
				Draw.Wire(Draw.Plays(Jog, true), TEXT("Pose"), Node, TEXT("B"));
				return Node;
			});
			UAnimStateNode* Swings = Draw.State(States, TEXT("Swings"), [&]
			{
				UAnimGraphNode_SequencePlayer* Node = Draw.Plays(Strike, false);
				All.Emplace(TEXT("a sequence that ends"), Node);
				return Node;
			});
			States->EntryNode->Pins[0]->MakeLinkTo(Walks->GetInputPin());
			const auto Faster = [&](const TCHAR* Than) { return [&Draw, Than] { return Draw.Compares(TEXT("Speed"), TEXT("Greater_DoubleDouble"), Than); }; };
			Way = Draw.Way(States, Walks, Jogs, 0.2f, Faster(TEXT("10")));
			All.Emplace(TEXT("a transition"), Way);
			Draw.Way(States, Jogs, Blended, 0.2f, Faster(TEXT("20")));
			Draw.Way(States, Blended, Timed, 0.2f, Faster(TEXT("30")));
			Draw.Way(States, Timed, Circles, 0.2f, Faster(TEXT("40")));
			Draw.Way(States, Circles, Goes, 0.2f, Faster(TEXT("60")));
			Draw.Way(States, Goes, Mixed, 0.2f, Faster(TEXT("70")));
			Draw.Way(States, Mixed, Halves, 0.2f, Faster(TEXT("80")));
			for (UAnimStateNode* One : { Blended, Timed, Circles, Goes, Mixed, Halves }) Draw.Way(States, One, Walks, 0.2f, nullptr); // ...as it ends
			UAnimStateTransitionNode* Bends = Draw.Way(States, Circles, Walks, 0.2f, Faster(TEXT("50")));
			Bends->BlendMode = EAlphaBlendOption::Custom;
			Bends->CustomBlendCurve = Curved(TEXT("Settings_Bends"), 0.6f);
			All.Emplace(TEXT("a transition by a curve"), Bends);
			Draw.Way(States, Walks, Swings, 0.1f, [&Draw] { return Draw.Get(TEXT("Strikes")); }, TEXT("Strikes"));
			All.Emplace(TEXT("a transition as its animation ends"), Draw.Way(States, Swings, Walks, 0.2f, nullptr));
			All.Emplace(TEXT("a transition to itself"), Draw.Way(States, Jogs, Jogs, 0.2f, [&Draw] { return Draw.Get(TEXT("Waves")); }, TEXT("Waves")));
			All.Emplace(TEXT("a state"), Swings);
			All.Emplace(TEXT("what a state shows"), Swings->GetPoseSinkPinInsideState()->GetOwningNode());
			All.Emplace(TEXT("a state machine"), Machine);

			Draw.Graph = Whole;
			UAnimGraphNode_Slot* Slot = Draw.Add<UAnimGraphNode_Slot>([](UAnimGraphNode_Slot* Node) { Node->Node.SlotName = TEXT("DefaultSlot"); });
			Draw.Wire(Machine, TEXT("Pose"), Slot, TEXT("Source"));
			UAnimGraphNode_LayeredBoneBlend* Over = Draw.Add<UAnimGraphNode_LayeredBoneBlend>([](UAnimGraphNode_LayeredBoneBlend*) {});
			Over->Node.LayerSetup[0].BranchFilters.AddDefaulted();
			Over->Node.LayerSetup[0].BranchFilters[0].BoneName = TEXT("clavicle_r");
			Over->Node.LayerSetup[0].BranchFilters[0].BlendDepth = 2;
			Draw.Wire(Slot, TEXT("Pose"), Over, TEXT("BasePose"));
			Draw.Wire(Draw.Plays(Raise, true), TEXT("Pose"), Over, TEXT("BlendPoses_0"));
			Draw.Wire(Draw.Get(TEXT("Raise")), TEXT("Raise"), Over, TEXT("BlendWeights_0"));
			UAnimGraphNode_ApplyAdditive* Adds = Draw.Add<UAnimGraphNode_ApplyAdditive>([](UAnimGraphNode_ApplyAdditive*) {});
			Draw.Wire(Over, TEXT("Pose"), Adds, TEXT("Base"));
			Draw.Wire(Draw.Plays(Lean, true), TEXT("Pose"), Adds, TEXT("Additive"));
			Draw.Wire(Draw.Get(TEXT("Lean")), TEXT("Lean"), Adds, TEXT("Alpha"));
			UAnimGraphNode_TwoWayBlend* Fades = Draw.Add<UAnimGraphNode_TwoWayBlend>([](UAnimGraphNode_TwoWayBlend* Node) { Node->BlendNode.AlphaInputType = EAnimAlphaInputType::Bool; });
			Draw.Wire(Adds, TEXT("Pose"), Fades, TEXT("A"));
			UAnimGraphNode_BlendListByBool* Either = Draw.Add<UAnimGraphNode_BlendListByBool>([](UAnimGraphNode_BlendListByBool*) {});
			Draw.Wire(Draw.Plays(Walk, true), TEXT("Pose"), Either, TEXT("BlendPose_0"));
			Draw.Wire(Draw.Plays(Jog, true), TEXT("Pose"), Either, TEXT("BlendPose_1"));
			Draw.Wire(Draw.Get(TEXT("Strikes")), TEXT("Strikes"), Either, TEXT("bActiveValue"));
			Draw.Wire(Either, TEXT("Pose"), Fades, TEXT("B"));
			Draw.Wire(Draw.Get(TEXT("Waves")), TEXT("Waves"), Fades, TEXT("bAlphaBoolEnabled"));
			UAnimGraphNode_TwoWayBlend* Quarter = Draw.Add<UAnimGraphNode_TwoWayBlend>([](UAnimGraphNode_TwoWayBlend* Node) { Node->BlendNode.Alpha = 0.25f; });
			Draw.Wire(Fades, TEXT("Pose"), Quarter, TEXT("A"));
			Draw.Wire(Draw.Plays(Raise, true), TEXT("Pose"), Quarter, TEXT("B"));
			UAnimGraphNode_ApplyAdditive* Leans = Draw.Add<UAnimGraphNode_ApplyAdditive>([](UAnimGraphNode_ApplyAdditive* Node) { Node->Node.AlphaInputType = EAnimAlphaInputType::Bool; });
			Draw.Wire(Quarter, TEXT("Pose"), Leans, TEXT("Base"));
			Draw.Wire(Draw.Plays(Lean, true), TEXT("Pose"), Leans, TEXT("Additive"));
			Draw.Wire(Draw.Get(TEXT("Waves")), TEXT("Waves"), Leans, TEXT("bAlphaBoolEnabled"));
			Draw.Gives(Whole, Leans);
			Draw.Compile();
			Drawing = CastChecked<UAnimBlueprint>(Draw.Blueprint);
			CastChecked<UAnimInstance>(Drawing->GeneratedClass->GetDefaultObject())->RootMotionMode = ERootMotionMode::RootMotionFromEverything;
			All.Append({ { TEXT("a slot"), Slot }, { TEXT("a blend by bones"), Over }, { TEXT("what's added"), Adds }, { TEXT("what fades in"), Fades }, { TEXT("what's mixed in"), Quarter }, { TEXT("what's added or not"), Leans }, { TEXT("one of two"), Either } });
			All.Append({ { TEXT("a sequence"), Strike }, { TEXT("one with markers"), Walk }, { TEXT("one whose root moves"), Raise }, { TEXT("one that's added"), Lean }, { TEXT("a blend space"), Both }, { TEXT("one of two"), Around }, { TEXT("the Animation Blueprint"), Drawing->GeneratedClass->GetDefaultObject() } });
		}
	};
}

void CheckAnimSettings(UWorld* World)
{
	const TGuardValue<TEnumAsByte<EWorldType::Type>> Edits(World->WorldType, EWorldType::Editor);
	USkeletalMesh* On = Body();
	FPlayedBy Plays(On);
	AStrider* Strider = World->SpawnActor<AStrider>(AStrider::StaticClass(), FTransform(FVector(1500, 60000, 0)));
	Strider->SetActorLabel(TEXT("Strider"));
	Strider->Mesh->SetSkeletalMeshAsset(On);
	Strider->Mesh->SetAnimInstanceClass(Plays.Drawing->GeneratedClass);
	Strider->Mesh->SetCollisionProfileName(TEXT("CharacterMesh"));
	// (A notify named Other is heard, as that's what the names of them are set to)
	FPurrProbe Probe(World, { TEXT("physics"), TEXT("animator"), TEXT("notify\tOther\tFOther\tyes\t\t\t\tAStrider\tx.h:1") }, PlayedHarmless);
	UBlendProfile* Profile = NewObject<UBlendProfile>(On->GetSkeleton(), TEXT("Settings_Profile"), RF_Public | RF_Standalone);
	Profile->SetSkeleton(On->GetSkeleton());
	UPhysicsAsset* Boned = DuplicateObject<UPhysicsAsset>(On->GetPhysicsAsset(), CreatePackage(TEXT("/Temp/Settings_Bodies")), TEXT("Settings_Bodies"));
	Boned->SetFlags(RF_Public | RF_Standalone);
	Boned->SkeletalBodySetups.SetNum(1);
	Boned->ConstraintSetup.Reset();
	Boned->UpdateBodySetupIndexMap();
	Boned->UpdateBoundsBodiesArray();
	Probe.Another = { { UCurveFloat::StaticClass(), Curved(TEXT("Settings_Curve"), 0.9f) }, { UAnimSequence::StaticClass(), Plays.Other }, { UBlendSpace::StaticClass(), Plays.Others }, { UBlendProfile::StaticClass(), Profile }, { UPhysicsAsset::StaticClass(), Boned } };
	for (const TPair<const TCHAR*, UObject*>& One : Plays.All)
	{
		Probe.Setup = One.Key;
		Probe.Each(One.Value);
	}
	Probe.Setup = TEXT("the mesh"); // (The settings of its collision are PurrSettingsTest.cpp's)
	Probe.From = USkinnedMeshComponent::StaticClass();
	Probe.Each(Strider->Mesh);
	Probe.From = nullptr;
	Probe.Setup = TEXT("the Purr Animator");
	Probe.Each(Strider->Animator);
	// What takes two settings, or Details set by ways of their own
	const auto Warns = [&Probe](TFunctionRef<void(bool)> Set, const TCHAR* Of)
	{
		Set(true);
		const FString Said = Probe.Said();
		Check(Said.Contains(Of), *FString::Printf(TEXT("the build says \"%s\": %s"), Of, *Said.Replace(TEXT("\n"), TEXT(" | "))));
		Set(false);
		Check(Probe.Said().IsEmpty(), TEXT("...and nothing once it's set back"));
	};
	Warns([&](bool bSet) { Plays.Way->BlendProfileWrapper.SetSkeletonBlendProfile(bSet ? Profile : nullptr); }, TEXT("leaves its Blend Profile out"));
	Warns([&](bool bSet) { Plays.Half->Node.SetIgnoreForRelevancyTest(bSet); }, TEXT("This has Ignore for Relevancy Test on"));
	Warns([&](bool bSet)
	{
		Plays.Mixes->Node.SetGroupMethod(bSet ? EAnimSyncMethod::SyncGroup : EAnimSyncMethod::DoNotSync);
		Plays.Mixes->Node.SetGroupName(bSet ? FName(TEXT("Feet")) : FName());
	}, TEXT("The match keeps no evaluator in step with a sync group"));
	const auto Smooths = [&](const TCHAR* Bones, const TCHAR* None)
	{
		Warns([&](bool bSet)
		{
			for (const TCHAR* Name : { TEXT("PerBoneBlendMode"), TEXT("PerBoneBlendProfile"), TEXT("ManualPerBoneOverrides") })
			{
				const FProperty* Its = UBlendSpace::StaticClass()->FindPropertyByName(Name);
				FString Value;
				if (FParse::Value(bSet ? Bones : None, *FString::Printf(TEXT("%s="), Name), Value)) Its->ImportText_InContainer(*Value, Plays.Both, Plays.Both, PPF_None);
			}
		}, TEXT("without the asset's Per Bone Overrides"));
	};
	Smooths(*FString::Printf(TEXT("PerBoneBlendMode=BlendProfile PerBoneBlendProfile=\"(BlendProfile=%s,TargetWeightInterpolationSpeedPerSec=3)\""), *Profile->GetPathName()), TEXT("PerBoneBlendMode=ManualPerBoneOverride PerBoneBlendProfile=\"(BlendProfile=None,TargetWeightInterpolationSpeedPerSec=0)\""));
	Smooths(TEXT("ManualPerBoneOverrides=\"((BoneReference=(BoneName=spine_02),InterpolationSpeedPerSec=6))\""), TEXT("ManualPerBoneOverrides=\"()\""));
	// A hit bone's own, which does something where an animation moves it
	Strider->Mesh->SetPhysicsAsset(Boned);
	const FString Grows = Probe.Told();
	Boned->SkeletalBodySetups[0]->bSkipScaleFromAnimation = true;
	Check(Probe.Told() != Grows && Probe.Said().IsEmpty(), TEXT("a hit bone that skips its animation's scale keeps its size in the match"));
	Strider->Destroy();
	Probe.Judge(FPurrIgnored::All(), 100);
}
