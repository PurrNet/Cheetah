// A Blueprint's Timelines in the match, and what one part of an event graph reads of another. One graph is drawn twice, in a
// simulated Actor and in one of Unreal's own, which Unreal runs a tick at a time: all either says happened, and in what order,
// is the same

#include "Components/TimelineComponent.h"
#include "Curves/CurveFloat.h"
#include "Curves/CurveLinearColor.h"
#include "Curves/CurveVector.h"
#include "Engine/TimelineTemplate.h"
#include "K2Node_ExecutionSequence.h"
#include "K2Node_SwitchEnum.h"
#include "K2Node_Timeline.h"
#include "Misc/App.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"

namespace
{
	constexpr float Dt = 1.0f / 60.0f;
	const TCHAR* const Names[] = { TEXT("Go Round"), TEXT("Slide") }; // In the order they play

	struct FKey
	{
		float Time, Value;
	};

	void Bend(FRichCurve& Curve, TConstArrayView<FKey> Keys, bool bSmooth)
	{
		for (const FKey& Key : Keys)
		{
			Curve.SetKeyInterpMode(Curve.AddKey(Key.Time, Key.Value), bSmooth ? RCIM_Cubic : RCIM_Linear);
		}
		Curve.AutoSetTangents();
	}

	// A track's curve as the Timeline's own editor makes it: a part of the Blueprint
	template <typename C, typename T>
	C* Track(FFlowDrawing& On, UTimelineTemplate* Its, TArray<T>& Tracks, TObjectPtr<C> T::* Curve, const TCHAR* Name)
	{
		C* Made = NewObject<C>(On.Blueprint->GeneratedClass, NAME_None, RF_Public);
		T One;
		One.SetTrackName(Name, Its);
		One.*Curve = Made;
		constexpr FTTTrackBase::ETrackType Is = std::is_same_v<T, FTTEventTrack> ? FTTTrackBase::TT_Event : std::is_same_v<T, FTTFloatTrack> ? FTTTrackBase::TT_FloatInterp
			: std::is_same_v<T, FTTVectorTrack> ? FTTTrackBase::TT_VectorInterp : FTTTrackBase::TT_LinearColorInterp;
		Its->AddDisplayTrack(FTTTrackId(Is, Tracks.Add(One))); // Whose pins its node has
		return Made;
	}

	UTimelineTemplate* Timeline(FFlowDrawing& On, const TCHAR* Name)
	{
		UTimelineTemplate* Its = FBlueprintEditorUtils::AddNewTimeline(On.Blueprint, Name);
		check(Its);
		return Its;
	}

	UEdGraphNode* Plays(FFlowDrawing& On, const TCHAR* Name) // Its node, once its tracks are there for its pins
	{
		return On.Add<UK2Node_Timeline>([Name](UK2Node_Timeline* Node) { Node->TimelineName = Name; });
	}

	UEdGraphNode* EventOf(FFlowDrawing& On, FName Name, UClass* Of)
	{
		for (UEdGraphNode* Node : On.Graph->Nodes)
		{
			const UK2Node_Event* Event = Cast<UK2Node_Event>(Node);
			if (Event && Event->GetFunctionName() == Name)
			{
				Node->SetEnabledState(ENodeEnabledState::Enabled);
				return Node;
			}
		}
		int32 Y = 0;
		return FKismetEditorUtilities::AddDefaultEventNode(On.Blueprint, On.Graph, Name, Of, Y);
	}

	// What its component is told: Get Slide, then one of its functions
	UEdGraphNode* Tell(FFlowDrawing& On, const TCHAR* Name, const TCHAR* Does)
	{
		UEdGraphNode* Node = On.Call(UTimelineComponent::StaticClass(), Does);
		On.Wire(On.Get(Name), Name, Node, TEXT("self"));
		return Node->FindPin(S::PN_Execute) ? On.Do(Node) : Node;
	}

	void Draw(FFlowDrawing& On, FName TickName, UClass* TickOf)
	{
		const FEdGraphPinType Int = FDrawing::Type(S::PC_Int);
		On.Variable(TEXT("Ticks"), Int);
		On.Variable(TEXT("Codes"), FDrawing::Type(S::PC_Int, nullptr, EPinContainerType::Array));
		On.Variable(TEXT("Values"), FDrawing::Type(S::PC_Real, nullptr, EPinContainerType::Array));
		On.Compile();

		UTimelineTemplate* Slide = Timeline(On, TEXT("Slide"));
		Slide->TimelineLength = 0.5f;
		Bend(Track<UCurveFloat>(On, Slide, Slide->FloatTracks, &FTTFloatTrack::CurveFloat, TEXT("Alpha"))->FloatCurve, { { 0, 0 }, { 0.2f, 50 }, { 0.5f, 90 } }, true);
		UCurveVector* Way = Track<UCurveVector>(On, Slide, Slide->VectorTracks, &FTTVectorTrack::CurveVector, TEXT("Way"));
		Bend(Way->FloatCurves[0], { { 0, 3 }, { 0.5f, 100 } }, false);
		Bend(Way->FloatCurves[2], { { 0, 0 }, { 0.25f, 30 }, { 0.5f, 0 } }, true);
		UCurveLinearColor* Glow = Track<UCurveLinearColor>(On, Slide, Slide->LinearColorTracks, &FTTLinearColorTrack::CurveLinearColor, TEXT("Glow"));
		Bend(Glow->FloatCurves[0], { { 0, 0.2f }, { 0.5f, 1 } }, false);
		Bend(Glow->FloatCurves[1], { { 0, 0.9f }, { 0.25f, 0.1f }, { 0.5f, 0.6f } }, true);
		UCurveFloat* Creak = Track<UCurveFloat>(On, Slide, Slide->EventTracks, &FTTEventTrack::CurveKeys, TEXT("Creak"));
		Creak->bIsEventCurve = true;
		Bend(Creak->FloatCurve, { { 0, 0 }, { 0.1f, 0 }, { 0.5f, 0 } }, false);
		UTimelineTemplate* Round = Timeline(On, TEXT("Go Round"));
		Round->LengthMode = TL_LastKeyFrame;
		Round->bLoop = Round->bIgnoreTimeDilation = true;
		Bend(Track<UCurveFloat>(On, Round, Round->FloatTracks, &FTTFloatTrack::CurveFloat, TEXT("Beat"))->FloatCurve, { { 0, 0 }, { 0.13f, 1 } }, false);
		UCurveFloat* Turns = Track<UCurveFloat>(On, Round, Round->EventTracks, &FTTEventTrack::CurveKeys, TEXT("Turn Over"));
		Turns->bIsEventCurve = true;
		Bend(Turns->FloatCurve, { { 0, 0 } }, false);
		UEdGraphNode *Slides = Plays(On, TEXT("Slide")), *Rounds = Plays(On, TEXT("Go Round"));
		UK2Node_CustomEvent* Hit = On.Custom(TEXT("Take Hit"));
		Hit->CreateUserDefinedPin(TEXT("Amount"), Int, EGPD_Output);
		On.Compile();

		auto Pure = [&On](const TCHAR* Function, UEdGraphNode* Of, const TCHAR* Pin, const TCHAR* To)
		{
			UEdGraphNode* Node = On.Call(UKismetMathLibrary::StaticClass(), Function);
			On.Wire(Of, Pin, Node, To);
			return Node;
		};
		auto Add = [&On](const TCHAR* Array)
		{
			UEdGraphNode* Node = On.Do(On.Array(TEXT("Array_Add")));
			On.Wire(On.Get(Array), Array, Node, TEXT("TargetArray"));
			return Node;
		};
		// Happened, with a number
		auto Note = [&](const TCHAR* Code, UEdGraphNode* Gives, const TCHAR* Pin)
		{
			UEdGraphNode* Said = Add(TEXT("Codes"));
			On.Say(Said, TEXT("NewItem"), Code);
			On.Wire(Gives, Pin, Add(TEXT("Values")), TEXT("NewItem"));
			return Said;
		};
		auto Where = [&](const TCHAR* Name) { return Tell(On, Name, TEXT("GetPlaybackPosition")); };
		auto Real = [&](UEdGraphNode* Of, const TCHAR* Pin) { return Pure(TEXT("Conv_IntToDouble"), Of, Pin, TEXT("InInt")); };
		auto Truth = [&](UEdGraphNode* Of, const TCHAR* Pin) { return Pure(TEXT("Conv_BoolToDouble"), Of, Pin, TEXT("InBool")); };

		On.From(Hit); // What it's handed is read later, by a Timeline's Update
		UEdGraphNode* Struck = Note(TEXT("1"), Real(Hit, TEXT("Amount")), TEXT("ReturnValue"));

		On.From(Slides, TEXT("Update"));
		Note(TEXT("10"), Slides, TEXT("Alpha"));
		Note(TEXT("11"), Pure(TEXT("VSize"), Slides, TEXT("Way"), TEXT("A")), TEXT("ReturnValue"));
		Note(TEXT("17"), Pure(TEXT("VSize"), Pure(TEXT("Conv_LinearColorToVector"), Slides, TEXT("Glow"), TEXT("InLinearColor")), TEXT("ReturnValue"), TEXT("A")), TEXT("ReturnValue"));
		Note(TEXT("12"), Where(TEXT("Slide")), TEXT("ReturnValue"));
		Note(TEXT("13"), Real(Hit, TEXT("Amount")), TEXT("ReturnValue"));
		UEdGraphNode* Way2 = On.Do(On.Add<UK2Node_SwitchEnum>([](UK2Node_SwitchEnum* Node) { Node->SetEnum(FTimeline::GetTimelineDirectionEnum()); }));
		On.Wire(Slides, TEXT("Direction"), Way2, TEXT("Selection"));
		On.From(Way2, TEXT("Backward"));
		Note(TEXT("14"), Slides, TEXT("Alpha"));
		On.From(Slides, TEXT("Finished"));
		Note(TEXT("15"), Truth(Tell(On, TEXT("Slide"), TEXT("IsPlaying")), TEXT("ReturnValue")), TEXT("ReturnValue"));
		On.From(Slides, TEXT("Creak"));
		Note(TEXT("16"), Where(TEXT("Slide")), TEXT("ReturnValue"));

		On.From(Rounds, TEXT("Update"));
		Note(TEXT("20"), Rounds, TEXT("Beat"));
		Note(TEXT("21"), Real(Struck, TEXT("ReturnValue")), TEXT("ReturnValue")); // Which item that was, that a node of another event gave
		On.From(Rounds, TEXT("Turn Over"));
		Note(TEXT("22"), Where(TEXT("Go Round")), TEXT("ReturnValue"));

		UK2Node_ExecutionSequence* Steps = On.Add<UK2Node_ExecutionSequence>([](UK2Node_ExecutionSequence*) {});
		On.From(EventOf(On, TickName, TickOf));
		On.Grow(TEXT("Ticks"));
		On.Do(Steps);
		int32 Step = 0;
		TArray<FString> Pins;
		Pins.Reserve(32);
		auto At = [&](int32 Tick)
		{
			if (Step > 1) Steps->AddInputPin();
			On.From(Steps, *Pins.Add_GetRef(FString::Printf(TEXT("then_%d"), Step++)));
			On.When(TEXT("Ticks"), Tick);
		};
		auto Go = [&](UEdGraphNode* Node, const TCHAR* Pin) { On.Then(On.Last, Node, On.Out, Pin); };
		auto Hits = [&](const TCHAR* Amount)
		{
			UEdGraphNode* Call = On.Add<UK2Node_CallFunction>([](UK2Node_CallFunction* Node) { Node->FunctionReference.SetSelfMember(TEXT("Take Hit")); });
			On.Say(On.Do(Call), TEXT("Amount"), Amount);
		};
		At(2); Go(Slides, TEXT("Play"));
		At(3); Hits(TEXT("7")); Go(Rounds, TEXT("Play"));
		At(12); Go(Slides, TEXT("Reverse"));
		At(20); Hits(TEXT("9")); Go(Slides, TEXT("PlayFromStart"));
		At(60); Go(Slides, TEXT("ReverseFromEnd"));
		At(70); Go(Slides, TEXT("Stop"));
		At(72); Go(Slides, TEXT("SetNewTime"));
		On.Say(Slides, TEXT("NewTime"), TEXT("0.3"));
		At(75); Go(Slides, TEXT("Play"));
		At(80); On.Say(Tell(On, TEXT("Go Round"), TEXT("SetPlayRate")), TEXT("NewRate"), TEXT("1.7"));
		At(85);
		UEdGraphNode* Put = Tell(On, TEXT("Go Round"), TEXT("SetPlaybackPosition"));
		On.Say(Put, TEXT("NewPosition"), TEXT("0.05"));
		On.Say(Put, TEXT("bFireEvents"), TEXT("true"));
		At(90); On.Say(Tell(On, TEXT("Slide"), TEXT("SetTimelineLength")), TEXT("NewLength"), TEXT("0.4"));
		At(92); On.Say(Tell(On, TEXT("Slide"), TEXT("SetLooping")), TEXT("bNewLooping"), TEXT("true")); Tell(On, TEXT("Slide"), TEXT("Reverse"));
		At(115); Tell(On, TEXT("Slide"), TEXT("PlayFromStart"));
		At(120); On.Say(Tell(On, TEXT("Go Round"), TEXT("SetNewTime")), TEXT("NewTime"), TEXT("0.02"));
		At(123); Tell(On, TEXT("Go Round"), TEXT("ReverseFromEnd"));
		At(130); Tell(On, TEXT("Go Round"), TEXT("Stop")); Tell(On, TEXT("Slide"), TEXT("Stop"));
		At(134);
		Note(TEXT("30"), Tell(On, TEXT("Slide"), TEXT("GetTimelineLength")), TEXT("ReturnValue"));
		Note(TEXT("31"), Tell(On, TEXT("Go Round"), TEXT("GetPlayRate")), TEXT("ReturnValue"));
		Note(TEXT("32"), Tell(On, TEXT("Go Round"), TEXT("GetScaledTimelineLength")), TEXT("ReturnValue"));
		Note(TEXT("33"), Truth(Tell(On, TEXT("Slide"), TEXT("IsLooping")), TEXT("ReturnValue")), TEXT("ReturnValue"));
		Note(TEXT("34"), Truth(Tell(On, TEXT("Go Round"), TEXT("IsReversing")), TEXT("ReturnValue")), TEXT("ReturnValue"));
		Note(TEXT("35"), Where(TEXT("Slide")), TEXT("ReturnValue"));
	}

	UTimelineComponent* Its(const AActor* Actor, const TCHAR* Name)
	{
		return Read<TObjectPtr<UTimelineComponent>>(Actor, Name);
	}

	double Number(const AActor* Actor, FName Name)
	{
		const FProperty* Property = Actor->GetClass()->FindPropertyByName(Name);
		check(Property);
		return CastFieldChecked<FNumericProperty>(Property)->GetFloatingPointPropertyValue(Property->ContainerPtrToValuePtr<void>(Actor));
	}

	struct FState // One of them after a tick
	{
		float Position = 0, Length = 0;
		bool bPlaying = false, bBack = false;
	};
	struct FRun // Unreal's own
	{
		TArray<TStaticArray<FState, 2>> Ticks;
		TArray<int32> Codes;
		TArray<double> Values;
	};

	FRun Unreals(UWorld* World, int32 Count)
	{
		FFlowDrawing On(TEXT("BP_SlidesInUnreal"), AActor::StaticClass());
		Draw(On, TEXT("ReceiveTick"), AActor::StaticClass());
		AActor* Actor = World->SpawnActor<AActor>(On.Compile());
		UFunction* Tick = Actor->FindFunction(TEXT("ReceiveTick"));
		check(Tick);
		FRun Out;
		const FEditorScriptExecutionGuard Runs;
		const double Frame = FApp::GetDeltaTime();
		FApp::SetDeltaTime(Dt); // What one that ignores time dilation goes by
		for (int32 i = 0; i <= Count; i++)
		{
			if (i)
			{
				float Seconds = Dt;
				Actor->ProcessEvent(Tick, &Seconds);
			}
			TStaticArray<FState, 2>& Now = Out.Ticks.AddDefaulted_GetRef();
			for (int32 k = 0; k < 2; k++)
			{
				UTimelineComponent* Timeline = Its(Actor, Names[k]);
				if (i && Timeline->IsPlaying()) // Nothing ticks one that doesn't
				{
					Timeline->TickComponent(Dt, LEVELTICK_All, nullptr);
				}
				Now[k] = { Timeline->GetPlaybackPosition(), Timeline->GetTimelineLength(), Timeline->IsPlaying(), Timeline->IsReversing() };
			}
		}
		FApp::SetDeltaTime(Frame);
		Out.Codes = Read<TArray<int32>>(Actor, TEXT("Codes"));
		Out.Values = Read<TArray<double>>(Actor, TEXT("Values"));
		Actor->Destroy();
		return Out;
	}

	void Same(UPurrMatch* Match, UWorld* World)
	{
		constexpr int32 Ticks = 140;
		const FRun Own = Unreals(World, Ticks + 20);
		FFlowDrawing On(TEXT("BP_Slides"), ASimulatedActor::StaticClass());
		Draw(On, TEXT("SimulatedTick"), ASimulatedActor::StaticClass());
		AActor* Actor = World->SpawnActor<AActor>(On.Compile());
		const UTimelineTemplate* Slide = On.Blueprint->FindTimelineTemplateByVariableName(TEXT("Slide"));
		const FName Alpha = Slide->FloatTracks[0].GetPropertyName(); // What Event Tick reads
		const FRichCurve& Curve = Slide->FloatTracks[0].CurveFloat->FloatCurve;
		const bool bBuilt = FPurrBuild::Build(World);
		for (const UEdGraphNode* Node : On.Graph->Nodes)
		{
			if (Node->bHasCompilerMessage)
			{
				UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s: %s"), *Node->GetNodeTitle(ENodeTitleType::ListView).ToString(), *Node->ErrorMsg);
			}
		}
		Check(bBuilt && Match->Start(FString()), TEXT("a graph with Timelines builds"));
		int32 Compared = 0, Wrong = 0, Between = 0;
		for (int32 Frame = 0; Frame < 400 && Read<int32>(Actor, TEXT("Ticks")) < Ticks; Frame++)
		{
			Match->Advance(Dt * 0.7f);
			const int32 Tick = Read<int32>(Actor, TEXT("Ticks"));
			for (int32 k = 0; k < 2 && Tick > 0 && Own.Ticks.IsValidIndex(Tick); k++)
			{
				const UTimelineComponent* Shown = Its(Actor, Names[k]);
				const FState &Is = Own.Ticks[Tick][k], &Was = Own.Ticks[Tick - 1][k];
				// A frame between two ticks shows it between them, and one that went round, or was put at an end, where it is
				const float Has = Shown->GetPlaybackPosition(), Moves = Is.Position - Was.Position;
				const bool bSet = Tick == 72 || Tick == 85 || Tick == 90 || Tick == 120; // By a time, on its way to which it's shown
				const bool bJumps = !bSet && FMath::Abs(Moves) > 0.06f;
				bool bSame = bJumps ? FMath::IsNearlyEqual(Has, Is.Position, 1e-4f) : Has > FMath::Min(Was.Position, Is.Position) - 1e-4f && Has < FMath::Max(Was.Position, Is.Position) + 1e-4f;
				bSame &= Shown->IsPlaying() == Is.bPlaying && Shown->IsReversing() == Is.bBack && !Shown->IsComponentTickEnabled();
				if (k == 1 && Tick >= 2)
				{
					bSame &= FMath::IsNearlyEqual(Number(Actor, Alpha), double(Curve.Eval(Has)), 1e-3);
				}
				Between += Has != Is.Position;
				Compared++;
				if (!bSame && !Wrong++)
				{
					UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s at tick %d is shown at %.4f, %s%s with %.3f, and Unreal's own went from %.4f to %.4f, %s%s"), Names[k], Tick, Has, Shown->IsPlaying() ? TEXT("plays") : TEXT("stands"),
						Shown->IsReversing() ? TEXT(" back") : TEXT(""), k ? Number(Actor, Alpha) : 0.0, Was.Position, Is.Position, Is.bPlaying ? TEXT("plays") : TEXT("stands"), Is.bBack ? TEXT(" back") : TEXT(""));
				}
			}
		}
		const TArray<int32> Codes = Read<TArray<int32>>(Actor, TEXT("Codes"));
		const TArray<double> Values = Read<TArray<double>>(Actor, TEXT("Values"));
		int32 Apart = 0;
		while (Apart < FMath::Min(Codes.Num(), Own.Codes.Num()) && Codes[Apart] == Own.Codes[Apart] && FMath::IsNearlyEqual(Values[Apart], Own.Values[Apart], 1e-3))
		{
			Apart++;
		}
		TMap<int32, int32> Each;
		for (const int32 Code : Codes) Each.FindOrAdd(Code)++;
		FString Said;
		for (const TPair<int32, int32>& One : Each) Said += FString::Printf(TEXT(" %d:%d"), One.Key, One.Value);
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %d things happened, of%s, and %d in Unreal's own"), Codes.Num(), *Said, Own.Codes.Num());
		if (Apart < Codes.Num() || Codes.Num() != Own.Codes.Num())
		{
			const auto At = [Apart](const TArray<int32>& Of, const TArray<double>& With) { return Of.IsValidIndex(Apart) ? FString::Printf(TEXT("%d with %g"), Of[Apart], With[Apart]) : FString(TEXT("nothing")); };
			UE_LOG(LogTemp, Display, TEXT("PURR_TEST      the %dth is %s, and Unreal's %s"), Apart, *At(Codes, Values), *At(Own.Codes, Own.Values));
		}
		Check(Codes.Num() > 500 && Codes == Own.Codes && Apart == Codes.Num(), TEXT("a graph's Timelines run what Unreal's own run, in its order and with its values"));
		Check(Each.Num() == 18, TEXT("...each of their pins, and what other events' nodes gave"));
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %d looks at one, %d of them between two ticks, %d wrong"), Compared, Between, Wrong);
		Check(Compared > 200 && Between > 50 && !Wrong, TEXT("and this machine's own Timeline shows each where the match has it, with its tracks, and plays nothing"));
		Match->Stop();
		Actor->Destroy();
	}

	using FSaid = TArray<TPair<UEdGraphNode*, const TCHAR*>>;

	void Refuses(UWorld* World, FFlowDrawing& On, const FSaid& Said, const TCHAR* What)
	{
		AActor* Actor = World->SpawnActor<AActor>(On.Compile());
		Check(!FPurrBuild::Build(World), What);
		for (const TPair<UEdGraphNode*, const TCHAR*>& One : Said)
		{
			Check(One.Key->bHasCompilerMessage && One.Key->ErrorMsg.Contains(One.Value), *FString::Printf(TEXT("...%s: %s"), One.Value, *One.Key->ErrorMsg));
		}
		Actor->Destroy();
	}

	UEdGraphNode* Simple(FFlowDrawing& On, const TCHAR* Name, bool bAuto) // One with a track of numbers and one of colors
	{
		UTimelineTemplate* Its = Timeline(On, Name);
		Its->bAutoPlay = bAuto;
		Bend(Track<UCurveFloat>(On, Its, Its->FloatTracks, &FTTFloatTrack::CurveFloat, TEXT("Alpha"))->FloatCurve, { { 0, 0 }, { 1, 1 } }, false);
		Track<UCurveLinearColor>(On, Its, Its->LinearColorTracks, &FTTLinearColorTrack::CurveLinearColor, TEXT("Glow"));
		return Plays(On, Name);
	}

	void Variables(FFlowDrawing& On)
	{
		On.Variable(TEXT("Height"), FDrawing::Type(S::PC_Real));
		On.Variable(TEXT("Items"), FDrawing::Type(S::PC_Int, nullptr, EPinContainerType::Array));
		On.Variable(TEXT("Count"), FDrawing::Type(S::PC_Int));
		for (const TCHAR* Name : { TEXT("Drawn"), TEXT("Drawings") }) // This machine's
		{
			On.Variable(Name, FDrawing::Type(S::PC_Int, nullptr, Name == FString(TEXT("Drawn")) ? EPinContainerType::None : EPinContainerType::Array));
			On.Blueprint->NewVariables[FBlueprintEditorUtils::FindNewVariableIndex(On.Blueprint, Name)].PropertyFlags |= CPF_Transient;
		}
		On.Compile();
	}

	void Refused(UWorld* World)
	{
		FFlowDrawing On(TEXT("BP_SlidesWrong"), ASimulatedActor::StaticClass());
		Variables(On);
		UEdGraphNode *Early = Simple(On, TEXT("Early"), true), *Late = Simple(On, TEXT("Late"), false);
		On.Compile();
		const auto Adds = [&On](const TCHAR* Array)
		{
			UEdGraphNode* Node = On.Do(On.Array(TEXT("Array_Add")));
			On.Wire(On.Get(Array), Array, Node, TEXT("TargetArray"));
			On.Say(Node, TEXT("NewItem"), TEXT("3"));
			return Node;
		};
		FSaid Said;
		On.From(On.Event(TEXT("OnSpawned")));
		On.Then(On.Last, Early, On.Out, TEXT("Play"));
		Said.Emplace(Early, TEXT("Untick AutoPlay in the Timeline"));
		On.From(EventOf(On, TEXT("ReceiveTick"), AActor::StaticClass()));
		UEdGraphNode* Here = Adds(TEXT("Drawings"));
		On.From(On.Event(TEXT("SimulatedTick")));
		UEdGraphNode* There = Adds(TEXT("Items"));
		Said.Emplace(Tell(On, TEXT("Late"), TEXT("SetFloatCurve")), TEXT("by the curves it was built with"));
		On.Keep(TEXT("Count"), Here);
		Said.Emplace(Here, TEXT("nothing of the match's runs this node"));
		On.Then(On.Last, Late, On.Out, TEXT("Play"));
		On.From(Here);
		On.Keep(TEXT("Drawn"), There);
		Said.Emplace(There, TEXT("which the match's graphs alone run"));
		Said.Emplace(Tell(On, TEXT("Late"), TEXT("Stop")), TEXT("the match plays the Timeline Late"));
		Refuses(World, On, Said, TEXT("what the match can't have of Timelines and of other events' nodes is refused"));

		FFlowDrawing Own(TEXT("BP_SlidesHere"), ASimulatedActor::StaticClass());
		Variables(Own);
		Early = Simple(Own, TEXT("Early"), true);
		Late = Simple(Own, TEXT("Late"), false);
		Own.Compile();
		Said.Reset();
		const auto Sets = [&Own](UEdGraphNode* Plays)
		{
			Own.From(Plays, TEXT("Update"));
			Own.Do(Own.Set(TEXT("Drawn")));
			UEdGraphNode* Set = Own.Do(Own.Set(TEXT("Height")));
			Own.Wire(Plays, TEXT("Alpha"), Set, TEXT("Height"));
			return Set;
		};
		Own.From(Own.Event(TEXT("SimulatedTick")));
		Own.Do(Own.Set(TEXT("Count")));
		Said.Emplace(Sets(Early), TEXT("Untick AutoPlay in Early, and wire On Spawned (Simulated) to its Play."));
		Own.From(EventOf(Own, TEXT("ReceiveBeginPlay"), AActor::StaticClass()));
		Own.Then(Own.Last, Late, Own.Out, TEXT("Play"));
		Said.Emplace(Sets(Late), TEXT("Play Late in On Spawned (Simulated)."));
		Refuses(World, Own, Said, TEXT("a Timeline this machine plays changes nothing of the match's"));

		FFlowDrawing Never(TEXT("BP_SlidesNever"), ASimulatedActor::StaticClass());
		Variables(Never);
		UEdGraphNode *Idle = Simple(Never, TEXT("Idle"), false), *Endless = Simple(Never, TEXT("Endless"), false), *Told = Simple(Never, TEXT("Told"), false);
		Never.Compile();
		Said.Reset();
		Never.From(Never.Event(TEXT("SimulatedTick")));
		Never.Wire(Idle, TEXT("Alpha"), Never.Do(Never.Set(TEXT("Height"))), TEXT("Height"));
		Said.Emplace(Idle, TEXT("none plays it, so each would stay 0"));
		Never.From(Never.Event(TEXT("OnSpawned")));
		Never.Then(Never.Last, Endless, Never.Out, TEXT("Play"));
		Never.From(Endless, TEXT("Update"));
		Never.Do(Never.Set(TEXT("Count")));
		Never.Then(Never.Last, Endless, Never.Out, TEXT("PlayFromStart"));
		Said.Emplace(Endless, TEXT("This runs Endless's Update, which comes to it again, without end."));
		Never.From(Endless, TEXT("Finished"));
		Never.Then(Never.Last, Told, Never.Out, TEXT("Play"));
		Never.From(Told, TEXT("Update"));
		Never.Do(Never.Set(TEXT("Count")));
		Said.Emplace(Tell(Never, TEXT("Told"), TEXT("ReverseFromEnd")), TEXT("This runs Told's Update"));
		Refuses(World, Never, Said, TEXT("nor does one play that nothing plays, or whose Update never ends"));
	}
}

void CheckTimelines(UPurrMatch* Match, UWorld* World)
{
	Same(Match, World);
	Refused(World);
}
