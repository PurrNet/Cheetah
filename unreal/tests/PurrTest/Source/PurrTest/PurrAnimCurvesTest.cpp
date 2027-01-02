// Animations' curves and Notify States, in the match and in Unreal itself: the same variables set at the same ticks give the
// same values, beginnings and ends, however an AnimGraph puts its poses together

#include "PurrAnimCurvesTest.h"

#include "AnimGraphNode_ApplyAdditive.h"
#include "AnimGraphNode_BlendListByBool.h"
#include "AnimGraphNode_LayeredBoneBlend.h"
#include "AnimGraphNode_SaveCachedPose.h"
#include "AnimGraphNode_TwoWayBlend.h"
#include "AnimGraphNode_UseCachedPose.h"
#include "Animation/AnimCurveMetadata.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "PurrAnimDrawing.h"
#include "PurrBuild.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"

namespace
{
	const TCHAR* const Curves[] = { TEXT("Reach"), TEXT("Fist"), TEXT("Lean"), TEXT("Grip"), TEXT("Twist") };

	struct FPoint
	{
		float Time;
		float Value;
	};

	void AddCurve(UAnimSequence* To, const TCHAR* Name, ERichCurveInterpMode By, TArrayView<const FPoint> Points)
	{
		IAnimationDataController& On = To->GetController();
		const FAnimationCurveIdentifier Its(Name, ERawCurveTrackTypes::RCT_Float);
		On.AddCurve(Its, AACF_Editable, false);
		FRichCurve Made;
		for (const FPoint& One : Points)
		{
			Made.SetKeyInterpMode(Made.AddKey(One.Time, One.Value), By);
		}
		Made.AutoSetTangents();
		On.SetCurveKeys(Its, Made.GetCopyOfKeys(), false);
	}

	void AddState(UAnimSequence* To, const TCHAR* Name, float Power, float From, float Until)
	{
		USaysItLasts* State = NewObject<USaysItLasts>(To);
		State->Called = Name;
		State->Power = Power;
		FAnimNotifyEvent& Its = To->Notifies.AddDefaulted_GetRef();
		Its.NotifyStateClass = State;
		Its.NotifyName = Name;
		Its.Link(To, From);
		Its.TriggerTimeOffset = GetTriggerTimeOffsetForType(To->CalculateOffsetForNotify(From));
		Its.SetDuration(Until - From);
		Its.EndLink.Link(To, Until);
		Its.EndTriggerTimeOffset = GetTriggerTimeOffsetForType(To->CalculateOffsetForNotify(Until));
		Its.TrackIndex = 0;
		To->RefreshCacheData();
	}

	struct FMoves
	{
		UAnimSequence* Stand;
		UAnimSequence* Stroll;
		UAnimSequence* Jab;
		UAnimSequence* Wave;
		UAnimSequence* Nod;
		UAnimSequence* More; // Differences

		explicit FMoves(USkeletalMesh* On)
		{
			const TPair<const TCHAR*, FRotator> Spine[] = { { TEXT("spine_02"), FRotator(0, 0, 20) } }, Arm[] = { { TEXT("upperarm_r"), FRotator(0, 70, 30) } };
			Stand = Turning(TEXT("Curver_Stand"), On, 60, Spine);
			AddCurve(Stand, TEXT("Reach"), RCIM_Cubic, { { 0, 1 }, { 0.7f, 3 }, { 1.4f, -2 }, { 2, 1 } });
			AddCurve(Stand, TEXT("Grip"), RCIM_Linear, { { 0, 1 }, { 1, 5 }, { 2, 1 } });
			AddState(Stand, TEXT("Flick"), 3, 0.705f, 0.71f); // (On a tick, Unreal's summed times may fall short of it)
			AddState(Stand, TEXT("Hum"), 4, 0, 2);
			Stroll = Turning(TEXT("Curver_Stroll"), On, 36, Spine);
			AddCurve(Stroll, TEXT("Reach"), RCIM_Linear, { { 0, 10 }, { 0.5f, 20 }, { 1.2f, 10 } });
			AddCurve(Stroll, TEXT("Lean"), RCIM_Cubic, { { 0, 0 }, { 0.6f, 8 }, { 1.2f, 0 } });
			AddState(Stroll, TEXT("Whirl"), 5, 0.905f, 1.2f);
			Jab = Turning(TEXT("Curver_Jab"), On, 18, Arm);
			AddCurve(Jab, TEXT("Reach"), RCIM_Cubic, { { 0, 0 }, { 0.25f, 90 }, { 0.6f, 0 } });
			AddCurve(Jab, TEXT("Fist"), RCIM_Constant, { { 0, 0 }, { 0.2f, 1 }, { 0.41f, 0 } });
			AddCurve(Jab, TEXT("Lean"), RCIM_Linear, { { 0, -4 }, { 0.6f, 6 } });
			AddState(Jab, TEXT("Slash"), 2.5f, 0.205f, 0.405f);
			Wave = Turning(TEXT("Curver_Wave"), On, 40, Arm);
			AddCurve(Wave, TEXT("Reach"), RCIM_Linear, { { 0, -10 }, { 0.6f, 40 }, { 1.3333f, -10 } });
			AddCurve(Wave, TEXT("Twist"), RCIM_Cubic, { { 0, 0 }, { 0.5f, 7 }, { 1.3333f, 0 } });
			AddCurve(Wave, TEXT("Grip"), RCIM_Linear, { { 0, 20 }, { 0.5f, 30 }, { 1.3333f, 20 } });
			Nod = Turning(TEXT("Curver_Nod"), On, 30, Spine);
			AddCurve(Nod, TEXT("Lean"), RCIM_Linear, { { 0, 15 }, { 0.5f, 25 }, { 1, 15 } });
			AddCurve(Nod, TEXT("Twist"), RCIM_Linear, { { 0, -5 }, { 0.3f, 2 }, { 1, -5 } });
			More = Turning(TEXT("Curver_More"), On, 30, Spine);
			AddCurve(More, TEXT("Reach"), RCIM_Linear, { { 0, 0 }, { 0.5f, 12 }, { 1, 0 } });
			AddCurve(More, TEXT("Twist"), RCIM_Linear, { { 0, 1 }, { 1, 1 } });
			More->AdditiveAnimType = AAT_LocalSpaceBase;
			More->RefPoseType = ABPT_RefPose;
		}
	};

	enum class EDrawn { Alone, Layered, Number, Variable, Bool, Differences, Cached, Two, Poses, Inside, Anew, Deep };

	struct FKind
	{
		const TCHAR* Name;
		EDrawn Is;
		ECurveBlendOption::Type By = ECurveBlendOption::Override;
	};

	const FKind Kinds[] = {
		{ TEXT("states"), EDrawn::Alone },
		{ TEXT("a layer's Override"), EDrawn::Layered, ECurveBlendOption::Override },
		{ TEXT("a layer's Do Not Override"), EDrawn::Layered, ECurveBlendOption::DoNotOverride },
		{ TEXT("a layer's Normalize By Weight"), EDrawn::Layered, ECurveBlendOption::NormalizeByWeight },
		{ TEXT("a layer's Blend By Weight"), EDrawn::Layered, ECurveBlendOption::BlendByWeight },
		{ TEXT("a layer's Use Base Pose"), EDrawn::Layered, ECurveBlendOption::UseBasePose },
		{ TEXT("a layer's Use Max Value"), EDrawn::Layered, ECurveBlendOption::UseMaxValue },
		{ TEXT("a layer's Use Min Value"), EDrawn::Layered, ECurveBlendOption::UseMinValue },
		{ TEXT("a Blend by a number"), EDrawn::Number },
		{ TEXT("a Blend by a variable"), EDrawn::Variable },
		{ TEXT("a Blend by a bool, over layers"), EDrawn::Bool },
		{ TEXT("an Apply Additive"), EDrawn::Differences },
		{ TEXT("a cached pose"), EDrawn::Cached },
		{ TEXT("two layers"), EDrawn::Two },
		{ TEXT("Blend Poses"), EDrawn::Poses },
		{ TEXT("states in a state"), EDrawn::Inside },
		{ TEXT("states in a state that's reset"), EDrawn::Anew },
		{ TEXT("states in Blend Poses in a state"), EDrawn::Deep },
	};

	// Stands, strolls and jabs, which may be cut short. bActive: it jabs only where the machine isn't on its way out
	UAnimGraphNode_StateMachine* Moving(FAnimDrawing& Draw, const FMoves& Of, bool bActive = false)
	{
		UEdGraph* Whole = Draw.Graph;
		UAnimGraphNode_StateMachine* Machine = nullptr;
		UAnimationStateMachineGraph* States = Draw.Machine(TEXT("Moves"), Machine);
		UAnimStateNode* Stands = Draw.State(States, TEXT("Stand"), Of.Stand, true);
		UAnimStateNode* Strolls = Draw.State(States, TEXT("Stroll"), Of.Stroll, true);
		UAnimStateNode* Jabs = Draw.State(States, TEXT("Jab"), Of.Jab, false);
		States->EntryNode->Pins[0]->MakeLinkTo(Stands->GetInputPin());
		Stands->StateLeft.NotifyName = TEXT("StoodUp");
		Jabs->StateEntered.NotifyName = TEXT("Jabbed");
		const auto When = [&Draw](const TCHAR* Bool) { return [&Draw, Bool] { return Draw.Get(Bool); }; };
		Draw.Way(States, Stands, Strolls, 0.2f, [&Draw] { return Draw.Compares(TEXT("Pace"), TEXT("Greater_DoubleDouble"), TEXT("1")); });
		Draw.Way(States, Strolls, Stands, 0.3f, [&Draw] { return Draw.Compares(TEXT("Pace"), TEXT("LessEqual_DoubleDouble"), TEXT("1")); });
		const FBoolProperty* Active = FindFProperty<FBoolProperty>(UAnimStateTransitionNode::StaticClass(), TEXT("bOnlyEvaluateWhenActive")); // (Unreal's since 5.8)
		for (UAnimStateNode* From : { Stands, Strolls })
		{
			UAnimStateTransitionNode* Its = Draw.Way(States, From, Jabs, 0.1f, When(TEXT("Jabs")), TEXT("Jabs"));
			if (Active) Active->SetPropertyValue_InContainer(Its, bActive);
		}
		Draw.Way(States, Jabs, Stands, 0.05f, When(TEXT("Cancels")), TEXT("Cancels"));
		Draw.Way(States, Jabs, Stands, 0.2f, nullptr);
		Draw.Graph = Whole;
		return Machine;
	}

	UAnimGraphNode_LayeredBoneBlend* Layers(FAnimDrawing& Draw, ECurveBlendOption::Type By, TArrayView<const TCHAR* const> Bones)
	{
		UAnimGraphNode_LayeredBoneBlend* Made = Draw.Add<UAnimGraphNode_LayeredBoneBlend>([&](UAnimGraphNode_LayeredBoneBlend* Node)
		{
			Node->Node.CurveBlendOption = By;
			while (Node->Node.BlendPoses.Num() < Bones.Num()) Node->Node.AddPose();
		});
		for (int32 i = 0; i < Bones.Num(); i++)
		{
			Made->Node.LayerSetup[i].BranchFilters.AddDefaulted_GetRef().BoneName = Bones[i];
		}
		return Made;
	}

	UAnimBlueprint* Drawn(USkeletalMesh* On, const FMoves& Of, int32 Which)
	{
		const FKind& Kind = Kinds[Which];
		FAnimDrawing Draw(*FString::Printf(TEXT("ABP_Curver%d"), Which), On->GetSkeleton());
		for (const TCHAR* Real : { TEXT("Pace"), TEXT("Raise") }) FBlueprintEditorUtils::AddMemberVariable(Draw.Blueprint, Real, FDrawing::Type(S::PC_Real));
		for (const TCHAR* Bool : { TEXT("Jabs"), TEXT("Cancels"), TEXT("Waves") }) FBlueprintEditorUtils::AddMemberVariable(Draw.Blueprint, Bool, FDrawing::Type(S::PC_Boolean));
		Draw.Compile();
		UEdGraph* Whole = Draw.Graph;
		const bool bInside = Kind.Is == EDrawn::Inside || Kind.Is == EDrawn::Anew || Kind.Is == EDrawn::Deep;
		UAnimGraphNode_StateMachine* Moves = bInside ? nullptr : Moving(Draw, Of);
		const auto Wave = [&] { return Draw.Plays(Of.Wave, true); };
		const auto Raise = [&](UEdGraphNode* To, const TCHAR* Pin) { Draw.Wire(Draw.Get(TEXT("Raise")), TEXT("Raise"), To, Pin); };
		const auto Poses = [&](UEdGraphNode* Other)
		{
			UEdGraphNode* Made = Draw.Add<UAnimGraphNode_BlendListByBool>([](UAnimGraphNode_BlendListByBool*) {});
			Draw.Wire(Wave(), TEXT("Pose"), Made, TEXT("BlendPose_0"));
			Draw.Wire(Other, TEXT("Pose"), Made, TEXT("BlendPose_1"));
			Draw.Wire(Draw.Get(TEXT("Waves")), TEXT("Waves"), Made, TEXT("bActiveValue"));
			Draw.Say(Made, TEXT("BlendTime_0"), TEXT("0.2"));
			Draw.Say(Made, TEXT("BlendTime_1"), TEXT("0.3"));
			return Made;
		};
		UEdGraphNode* Out = Moves;
		switch (Kind.Is)
		{
		case EDrawn::Alone:
			break;
		case EDrawn::Layered:
			Out = Layers(Draw, Kind.By, { TEXT("clavicle_r") });
			Draw.Wire(Moves, TEXT("Pose"), Out, TEXT("BasePose"));
			Draw.Wire(Wave(), TEXT("Pose"), Out, TEXT("BlendPoses_0"));
			Raise(Out, TEXT("BlendWeights_0"));
			break;
		case EDrawn::Number:
		case EDrawn::Variable:
			Out = Draw.Add<UAnimGraphNode_TwoWayBlend>([](UAnimGraphNode_TwoWayBlend*) {});
			Draw.Wire(Moves, TEXT("Pose"), Out, TEXT("A"));
			Draw.Wire(Wave(), TEXT("Pose"), Out, TEXT("B"));
			if (Kind.Is == EDrawn::Number) Draw.Say(Out, TEXT("Alpha"), TEXT("0.3"));
			else Raise(Out, TEXT("Alpha"));
			break;
		case EDrawn::Bool:
		{
			UEdGraphNode* Over = Layers(Draw, ECurveBlendOption::BlendByWeight, { TEXT("clavicle_r") });
			Draw.Wire(Draw.Plays(Of.Nod, true), TEXT("Pose"), Over, TEXT("BasePose"));
			Draw.Wire(Wave(), TEXT("Pose"), Over, TEXT("BlendPoses_0"));
			Draw.Say(Over, TEXT("BlendWeights_0"), TEXT("1"));
			Out = Draw.Add<UAnimGraphNode_TwoWayBlend>([](UAnimGraphNode_TwoWayBlend* Node)
			{
				Node->BlendNode.AlphaInputType = EAnimAlphaInputType::Bool;
				Node->BlendNode.AlphaBoolBlend.BlendInTime = 0.2f;
				Node->BlendNode.AlphaBoolBlend.BlendOutTime = 0.3f;
			});
			Draw.Wire(Moves, TEXT("Pose"), Out, TEXT("A"));
			Draw.Wire(Over, TEXT("Pose"), Out, TEXT("B"));
			Draw.Wire(Draw.Get(TEXT("Waves")), TEXT("Waves"), Out, TEXT("bAlphaBoolEnabled"));
			break;
		}
		case EDrawn::Differences:
			Out = Draw.Add<UAnimGraphNode_ApplyAdditive>([](UAnimGraphNode_ApplyAdditive*) {});
			Draw.Wire(Moves, TEXT("Pose"), Out, TEXT("Base"));
			Draw.Wire(Draw.Plays(Of.More, true), TEXT("Pose"), Out, TEXT("Additive"));
			Raise(Out, TEXT("Alpha"));
			break;
		case EDrawn::Cached: // Arms of their own, whose state with none is the legs'
		{
			UAnimGraphNode_SaveCachedPose* Kept = Draw.Add<UAnimGraphNode_SaveCachedPose>([](UAnimGraphNode_SaveCachedPose* Node) { Node->CacheName = TEXT("Legs"); });
			Draw.Wire(Moves, TEXT("Pose"), Kept, TEXT("Pose"));
			const auto Legs = [&Draw, Kept] { return Draw.Add<UAnimGraphNode_UseCachedPose>([Kept](UAnimGraphNode_UseCachedPose* Node) { Node->SaveCachedPoseNode = Kept; }); };
			UAnimGraphNode_StateMachine* Arms = nullptr;
			UAnimationStateMachineGraph* States = Draw.Machine(TEXT("Arms"), Arms);
			UAnimStateNode* Rests = Draw.State(States, TEXT("Rests"), Legs);
			UAnimStateNode* Waves = Draw.State(States, TEXT("Waves"), Of.Wave, true);
			States->EntryNode->Pins[0]->MakeLinkTo(Rests->GetInputPin());
			Draw.Way(States, Rests, Waves, 0.25f, [&Draw] { return Draw.Compares(TEXT("Raise"), TEXT("Greater_DoubleDouble"), TEXT("0.42")); });
			Draw.Way(States, Waves, Rests, 0.25f, [&Draw] { return Draw.Compares(TEXT("Raise"), TEXT("LessEqual_DoubleDouble"), TEXT("0.42")); });
			Draw.Graph = Whole;
			Out = Layers(Draw, ECurveBlendOption::Override, { TEXT("clavicle_r") });
			Draw.Wire(Legs(), TEXT("Pose"), Out, TEXT("BasePose"));
			Draw.Wire(Arms, TEXT("Pose"), Out, TEXT("BlendPoses_0"));
			break;
		}
		case EDrawn::Two:
			Out = Layers(Draw, ECurveBlendOption::NormalizeByWeight, { TEXT("clavicle_r"), TEXT("spine_02") });
			Draw.Wire(Moves, TEXT("Pose"), Out, TEXT("BasePose"));
			Draw.Wire(Wave(), TEXT("Pose"), Out, TEXT("BlendPoses_0"));
			Draw.Wire(Draw.Plays(Of.Nod, true), TEXT("Pose"), Out, TEXT("BlendPoses_1"));
			Raise(Out, TEXT("BlendWeights_0"));
			Draw.Say(Out, TEXT("BlendWeights_1"), TEXT("0.5"));
			break;
		case EDrawn::Poses:
			Out = Poses(Moves);
			break;
		case EDrawn::Inside: // Machines go on in states that fade out
		case EDrawn::Anew:
		case EDrawn::Deep:
		{
			UAnimGraphNode_StateMachine* Goes = nullptr;
			UAnimationStateMachineGraph* States = Draw.Machine(TEXT("Goes"), Goes);
			const bool bDeep = Kind.Is == EDrawn::Deep;
			UAnimStateNode* Main = Draw.State(States, TEXT("Main"), [&]() -> UEdGraphNode*
			{
				UAnimGraphNode_StateMachine* Its = Moving(Draw, Of, Kind.Is == EDrawn::Anew);
				return bDeep ? Poses(Its) : Its;
			});
			UAnimStateNode* Other = Draw.State(States, TEXT("Other"), bDeep ? Of.Nod : Of.Wave, true);
			Main->bAlwaysResetOnEntry = Kind.Is == EDrawn::Anew;
			States->EntryNode->Pins[0]->MakeLinkTo(Main->GetInputPin());
			if (bDeep)
			{
				Draw.Way(States, Main, Other, 0.4f, [&] { return Draw.Compares(TEXT("Raise"), TEXT("Greater_DoubleDouble"), TEXT("0.32")); });
				Draw.Way(States, Other, Main, 0.5f, [&] { return Draw.Compares(TEXT("Raise"), TEXT("LessEqual_DoubleDouble"), TEXT("0.32")); });
			}
			else // Longer than the variable stays, so most are cut short
			{
				Draw.Way(States, Main, Other, 0.4f, [&] { return Draw.Get(TEXT("Waves")); }, TEXT("Waves"));
				Draw.Way(States, Other, Main, 0.5f, [&]
				{
					UEdGraphNode* Not = Draw.Call(UKismetMathLibrary::StaticClass(), TEXT("Not_PreBool"));
					Draw.Wire(Draw.Get(TEXT("Waves")), TEXT("Waves"), Not, TEXT("A"));
					return Not;
				});
			}
			Draw.Graph = Whole;
			Out = Goes;
			break;
		}
		}
		Draw.Gives(Whole, Out);
		Draw.Compile();
		return CastChecked<UAnimBlueprint>(Draw.Blueprint);
	}

	void Set(UAnimInstance* On, const TCHAR* Name, double To)
	{
		const FProperty* Its = On->GetClass()->FindPropertyByName(Name);
		check(Its);
		if (const FBoolProperty* Bool = CastField<FBoolProperty>(Its)) Bool->SetPropertyValue_InContainer(On, To != 0);
		else CastFieldChecked<FDoubleProperty>(Its)->SetPropertyValue_InContainer(On, To);
	}

	// Unreal's own run of it, and how it compares
	void Compare(UWorld* World, USkeletalMesh* On, UClass* Class, const ACurver* Its, const TCHAR* Name)
	{
		AActor* Other = World->SpawnActor<AActor>();
		USkeletalMeshComponent* Mesh = NewObject<USkeletalMeshComponent>(Other);
		Other->SetRootComponent(Mesh);
		Mesh->SetSkeletalMeshAsset(On);
		Mesh->SetAnimInstanceClass(Class);
		Mesh->RegisterComponent();
		TArray<FString> Said, Went;
		USaysItLasts::Said = &Said;
		USaysItLasts::Of = Mesh;
		const TArray<float>* const Is[] = { &Its->Reach, &Its->Fist, &Its->Lean, &Its->Grip, &Its->Twist };
		double Most[UE_ARRAY_COUNT(Curves)] = {}, Off[UE_ARRAY_COUNT(Curves)] = {};
		int32 At[UE_ARRAY_COUNT(Curves)] = {};
		FString Parts;
		for (int32 Step = 1; Step <= Its->Steps; Step++)
		{
			USaysItLasts::Step = Step;
			UAnimInstance* Runs = Mesh->GetAnimInstance();
			Set(Runs, TEXT("Pace"), ACurver::PaceAt(Step));
			Set(Runs, TEXT("Jabs"), ACurver::JabsAt(Step));
			Set(Runs, TEXT("Cancels"), ACurver::CancelsAt(Step));
			Set(Runs, TEXT("Waves"), ACurver::WavesAt(Step));
			Set(Runs, TEXT("Raise"), ACurver::RaiseAt(Step));
			Mesh->TickAnimation(1 / 60.0f, false);
			Mesh->RefreshBoneTransforms();
			for (const FAnimNotifyEventReference& One : Runs->NotifyQueue.AnimNotifies)
			{
				const FAnimNotifyEvent* Event = One.GetNotify();
				if (Event && (Event->NotifyName == TEXT("Jabbed") || Event->NotifyName == TEXT("StoodUp"))) Went.Add(FString::Printf(TEXT("%d %s"), Step, *Event->NotifyName.ToString()));
			}
			Mesh->ConditionallyDispatchQueuedAnimEvents();
			for (int32 i = 0; i < UE_ARRAY_COUNT(Curves); i++)
			{
				const double Was = Runs->GetCurveValue(Curves[i]), By = FMath::Abs((*Is[i])[Step - 1] - Was);
				Most[i] = FMath::Max(Most[i], FMath::Abs(Was));
				if (By > 0.01 && Parts.Len() < 2000) Parts += FString::Printf(TEXT("\n%d %s %.3f, Unreal's %.3f"), Step, Curves[i], (*Is[i])[Step - 1], Was);
				At[i] = By > Off[i] ? Step : At[i];
				Off[i] = FMath::Max(Off[i], By);
			}
		}
		USaysItLasts::Said = nullptr;
		USaysItLasts::Of = nullptr;
		FString How;
		bool bSame = Its->Steps >= 600;
		for (int32 i = 0; i < UE_ARRAY_COUNT(Curves); i++)
		{
			How += FString::Printf(TEXT(" %s %.4f of %.1f at %d,"), Curves[i], Off[i], Most[i], At[i]);
			bSame &= Off[i] <= 0.002 * Most[i];
		}
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s: off by%s with %d begins and ends of %d"), Name, *How, Its->Heard.Num(), Said.Num());
		if (!bSame) UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s"), *Parts);
		Check(bSame, *FString::Printf(TEXT("the match has the value of each curve that Unreal has, through %s"), Name));
		int32 Same = 0;
		while (Same < FMath::Min(Said.Num(), Its->Heard.Num()) && Said[Same] == Its->Heard[Same]) Same++;
		if (Same < Said.Num() || Same < Its->Heard.Num())
		{
			const auto From = [Same](const TArray<FString>& All) { return FString::Join(TArrayView<const FString>(All).Slice(FMath::Max(0, Same - 2), FMath::Min(10, All.Num() - FMath::Max(0, Same - 2))), TEXT(", ")); };
			UE_LOG(LogTemp, Display, TEXT("PURR_TEST      the match: %s\nUnreal: %s"), *From(Its->Heard), *From(Said));
		}
		Check(Said.Num() > 10 && Same == Said.Num() && Same == Its->Heard.Num(), *FString::Printf(TEXT("and hears its Notify States begin and end when Unreal does, through %s"), Name));
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %d states entered and left, of %d"), Its->Went.Num(), Went.Num());
		if (Went != Its->Went) UE_LOG(LogTemp, Display, TEXT("PURR_TEST      the match: %s\nUnreal: %s"), *FString::Join(Its->Went, TEXT(", ")), *FString::Join(Went, TEXT(", ")));
		Check(Went.Num() > 5 && Went == Its->Went, *FString::Printf(TEXT("and its states say they're entered and left when Unreal's do, through %s"), Name));
		Other->Destroy();
	}

	// What this machine's mesh has of them, which is on its way from one tick's to the next's
	struct FShown
	{
		double Off[UE_ARRAY_COUNT(Curves)] = {}, Most[UE_ARRAY_COUNT(Curves)] = {};
		int32 At[UE_ARRAY_COUNT(Curves)] = {}, Seen = 0;
		FString Parts;

		void See(ACurver* Its)
		{
			if (Its->Steps < 3) return;
			Its->Mesh->TickAnimation(1 / 150.0f, false);
			Its->Mesh->RefreshBoneTransforms();
			const TArray<float>* const Is[] = { &Its->Reach, &Its->Fist, &Its->Lean, &Its->Grip, &Its->Twist };
			for (int32 i = 0; i < UE_ARRAY_COUNT(Curves); i++)
			{
				const double Has = Its->Animator->GetCurveValue(Curves[i]), A = Is[i]->Last(1), B = Is[i]->Last();
				const double By = FMath::Max3(FMath::Min(A, B) - Has, Has - FMath::Max(A, B), 0.0);
				At[i] = By > Off[i] ? Its->Steps : At[i];
				Off[i] = FMath::Max(Off[i], By);
				Most[i] = FMath::Max(Most[i], FMath::Abs(B));
				if (By > 0.03 * Most[i] && Parts.Len() < 1500) Parts += FString::Printf(TEXT("\n%d %s %.3f, not from %.3f to %.3f (before: %.3f)"), Its->Steps, Curves[i], Has, A, B, Is[i]->Last(2));
			}
			Seen++;
		}

		void Say(const ACurver* Its, const TCHAR* Name) const
		{
			FString How;
			bool bSame = Seen > 1400;
			for (int32 i = 0; i < UE_ARRAY_COUNT(Curves); i++)
			{
				How += FString::Printf(TEXT(" %s %.3f of %.1f at %d,"), Curves[i], Off[i], Most[i], At[i]);
				bSame &= Off[i] <= 0.03 * Most[i];
			}
			UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s, shown: off by%s in %d frames%s"), Name, *How, Seen, *Parts);
			Check(bSame, *FString::Printf(TEXT("and this machine shows them so, between two ticks, through %s"), Name));
		}
	};

	void Skinned(USkeletalMeshComponent* Mesh, USkeletalMesh* On, UClass* Class)
	{
		Mesh->SetSkeletalMeshAsset(On);
		Mesh->SetAnimInstanceClass(Class);
	}

	// A graph that reads one, and a name no animation has
	void CheckGraph(UPurrMatch* Match, UWorld* World, USkeletalMesh* On, UClass* Class)
	{
		FDrawing Reader(TEXT("BP_Curver"), ASimulatedActor::StaticClass());
		FBlueprintEditorUtils::AddMemberVariable(Reader.Blueprint, TEXT("Most"), FDrawing::Type(S::PC_Real));
		USimpleConstructionScript* Has = Reader.Blueprint->SimpleConstructionScript;
		USCS_Node* Skin = Has->CreateNode(USkeletalMeshComponent::StaticClass(), TEXT("Skin"));
		Has->AddNode(Skin);
		Skinned(CastChecked<USkeletalMeshComponent>(Skin->ComponentTemplate), On, Class);
		Has->AddNode(Has->CreateNode(UPurrAnimatorComponent::StaticClass(), TEXT("Anim")));
		Reader.Compile();
		UEdGraphNode* Value = Reader.Call(UPurrAnimatorComponent::StaticClass(), TEXT("GetCurveValue"));
		Reader.Wire(Reader.Get(TEXT("Anim")), TEXT("Anim"), Value, TEXT("self"));
		Reader.Say(Value, TEXT("Curve"), TEXT("Reach"));
		UEdGraphNode* Greater = Reader.Call(UKismetMathLibrary::StaticClass(), TEXT("FMax"));
		Reader.Wire(Value, TEXT("ReturnValue"), Greater, TEXT("A"));
		Reader.Wire(Reader.Get(TEXT("Most")), TEXT("Most"), Greater, TEXT("B"));
		UEdGraphNode* Keeps = Reader.Set(TEXT("Most"));
		Reader.Wire(Greater, TEXT("ReturnValue"), Keeps, TEXT("Most"));
		Reader.Then(Reader.Event(TEXT("SimulatedTick")), Keeps);
		AActor* Reads = World->SpawnActor<AActor>(Reader.Compile());
		Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a graph asks for a curve's value"));
		for (int32 Frame = 0; Frame < 130; Frame++)
		{
			Match->Advance(1 / 60.0f);
		}
		const double Most = Read<double>(Reads, TEXT("Most"));
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      it had %.3f at most"), Most);
		Check(Most > 2.9 && Most < 3.3, TEXT("and has it"));
		Match->Stop();
		Reads->Destroy();
		Reader.Say(Value, TEXT("Curve"), TEXT("Reech"));
		Reads = World->SpawnActor<AActor>(Reader.Compile());
		const bool bBuilt = FPurrBuild::Build(World);
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s"), *Keeps->ErrorMsg);
		Check(!bBuilt && Keeps->bHasCompilerMessage && Keeps->ErrorMsg.Contains(TEXT("\"Reech\"")) && Keeps->ErrorMsg.Contains(TEXT("Reach")), TEXT("a curve that none of its animations has is an error on the node that asks for it"));
		Reads->Destroy();
	}
}

ACurver::ACurver()
{
	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Animator = CreateDefaultSubobject<UPurrAnimatorComponent>(TEXT("Animator"));
}

AStabber::AStabber()
{
	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Animator = CreateDefaultSubobject<UPurrAnimatorComponent>(TEXT("Animator"));
}

void CheckAnimCurves(UPurrMatch* Match, UWorld* World)
{
	USkeletalMesh* On = Body();
	USkeleton* Skeleton = On->GetSkeleton();
	const bool bHad = Skeleton->GetCurveMetaData(TEXT("Grip")) != nullptr;
	Skeleton->AddCurveMetaData(TEXT("Grip"), false);
	FBoneReference Hand;
	Hand.BoneName = TEXT("hand_r");
	Hand.Initialize(Skeleton);
	Skeleton->GetCurveMetaData(TEXT("Grip"))->LinkedBones = { Hand };
	const FMoves Of(On);
	TArray<UClass*> Classes;
	TArray<ACurver*> All;
	for (int32 i = 0; i < UE_ARRAY_COUNT(Kinds); i++)
	{
		Classes.Add(Drawn(On, Of, i)->GeneratedClass);
		ACurver* One = World->SpawnActor<ACurver>(ACurver::StaticClass(), FTransform(FVector(500 * i, 70000, 0)));
		Skinned(One->Mesh, On, Classes[i]);
		One->DispatchBeginPlay();
		All.Add(One);
	}
	const bool bPlays = FPurrBuild::Build(World) && Match->Start(FString());
	Check(bPlays, TEXT("code asks for animations' curves, and hears their Notify States"));
	TArray<FShown> Shown;
	Shown.SetNum(All.Num());
	for (int32 Frame = 0; bPlays && Frame < 1510; Frame++) // Two and a half a tick
	{
		Match->Advance(1 / 150.0f);
		for (int32 i = 0; i < All.Num(); i++)
		{
			Shown[i].See(All[i]);
		}
	}
	for (int32 i = 0; bPlays && i < All.Num(); i++)
	{
		Compare(World, On, Classes[i], All[i], Kinds[i].Name);
		Shown[i].Say(All[i], Kinds[i].Name);
	}
	Match->Stop();
	for (ACurver* One : All)
	{
		One->Destroy();
	}
	CheckGraph(Match, World, On, Classes[0]);

	AddState(Of.Stand, TEXT("Stab"), 1, 0.2f, 0.5f);
	AStabber* Stabber = World->SpawnActor<AStabber>(AStabber::StaticClass(), FTransform(FVector(0, 71000, 0)));
	Skinned(Stabber->Mesh, On, Classes[0]);
	const FListens Log;
	const bool bBuilt = FPurrBuild::Build(World);
	GLog->Flush();
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s"), *Log.Said);
	Check(!bBuilt && Log.Said.Contains(TEXT("Stab is a Notify State")) && Log.Said.Contains(TEXT("FStabBegin and FStabEnd")), TEXT("an event by a Notify State's own name is an error that says the names of its two"));
	Stabber->Destroy();
	if (bHad) Skeleton->GetCurveMetaData(TEXT("Grip"))->LinkedBones.Empty();
	else Skeleton->RemoveCurveMetaData(TEXT("Grip"));
}
