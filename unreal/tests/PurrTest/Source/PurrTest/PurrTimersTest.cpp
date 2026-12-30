// A Blueprint's timers and life spans in the match. Its timers are held to Unreal's own FTimerManager, told the same things
// at the same ticks

#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "K2Node_CreateDelegate.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_ExecutionSequence.h"
#include "K2Node_IfThenElse.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/ScopeExit.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrNodes.h"
#include "PurrTestCheck.h"
#include "TimerManager.h"

namespace
{
	constexpr float Dt = 1.0f / 60.0f;
	const TCHAR* const Counts[] = { TEXT("Beats"), TEXT("Fasts"), TEXT("Slows"), TEXT("Tolds"), TEXT("Soons") };

	struct FState // What each timer's event has counted, and what the timers say of themselves
	{
		int32 Count[5] = {};
		double Left = 0, Gone = 0;
		bool bActive = false, bPaused = false, bExists = false;
	};

	// What Unreal's own timers do of what the Blueprint below does, after each tick
	TArray<FState> Unreals(int32 Ticks)
	{
		TArray<FState> Out = { FState() };
		FTimerManager Timers;
		FTimerHandle Beat, Fast, Slow, Told;
		FState Now;
		const TGuardValue<uint64> Frame(GFrameCounter, GFrameCounter); // A manager ticks once a frame
		// The match's next tick is always the next one. Unreal's is with this, and else this frame still, set by an Actor's Tick
		IConsoleVariable* Next = IConsoleManager::Get().FindConsoleVariable(TEXT("TimerManager.GuaranteeEngineTickDelay"));
		const int32 Had = Next->GetInt();
		Next->Set(1);
		ON_SCOPE_EXIT { Next->Set(Had); };
		auto Grows = [&Now](int32 Which) { return [&Now, Which] { Now.Count[Which]++; }; };
		for (int32 Tick = 1; Tick <= Ticks; Tick++)
		{
			GFrameCounter++;
			if (Tick == 1)
			{
				Timers.SetTimer(Beat, Grows(0), 0.1f, true);
				Timers.SetTimer(Fast, Grows(1), 0.007f, FTimerManagerTimerParameters{ .bLoop = true, .FirstDelay = 0.05f });
				Timers.SetTimer(Slow, Grows(2), 0.005f, FTimerManagerTimerParameters{ .bLoop = true, .bMaxOncePerFrame = true });
				Timers.SetTimer(Told, Grows(3), 0.3f, false);
				Timers.SetTimerForNextTick(Grows(4));
			}
			if (Tick == 10) Timers.SetTimer(Told, Grows(3), 0.25f, false);
			if (Tick == 20) Timers.PauseTimer(Beat);
			if (Tick == 33) Timers.UnPauseTimer(Beat);
			if (Tick == 40) Timers.ClearTimer(Fast);
			if (Tick == 50) Timers.ClearTimer(Beat);
			Now.Left = Timers.GetTimerRemaining(Told);
			Now.Gone = Timers.GetTimerElapsed(Beat);
			Now.bActive = Timers.IsTimerActive(Beat);
			Now.bPaused = Timers.IsTimerPaused(Beat);
			Now.bExists = Timers.TimerExists(Told);
			Timers.Tick(Dt);
			Out.Add(Now);
		}
		return Out;
	}

	void Timers(UPurrMatch* Match, UWorld* World)
	{
		FFlowDrawing On(TEXT("BP_Timed"), ASimulatedActor::StaticClass());
		On.Variable(TEXT("Ticks"), FDrawing::Type(S::PC_Int));
		for (const TCHAR* Name : Counts) On.Variable(Name, FDrawing::Type(S::PC_Int));
		for (const TCHAR* Name : { TEXT("Left"), TEXT("Gone") }) On.Variable(Name, FDrawing::Type(S::PC_Real));
		for (const TCHAR* Name : { TEXT("Active"), TEXT("Paused"), TEXT("Exists") }) On.Variable(Name, FDrawing::Type(S::PC_Boolean));
		On.Variable(TEXT("Beating"), FDrawing::Type(S::PC_Struct, FTimerHandle::StaticStruct()));
		On.Compile();
		UK2Node_CustomEvent* Beat = On.Custom(TEXT("Beat"));
		On.Grow(TEXT("Beats"));
		UK2Node_CustomEvent* Fast = On.Custom(TEXT("Go Fast"));
		On.Grow(TEXT("Fasts"));
		On.Custom(TEXT("Go Slow"));
		On.Grow(TEXT("Slows"));
		On.Custom(TEXT("Tell"));
		On.Grow(TEXT("Tolds"));
		UK2Node_CustomEvent* Soon = On.Custom(TEXT("Soon"));
		On.Grow(TEXT("Soons"));
		On.Compile();

		UEdGraphNode* Steps = On.Add<UK2Node_ExecutionSequence>([](UK2Node_ExecutionSequence*) {});
		for (int32 i = 0; i < 6; i++) CastChecked<UK2Node_ExecutionSequence>(Steps)->AddInputPin();
		On.From(On.Event(TEXT("SimulatedTick")));
		On.Grow(TEXT("Ticks"));
		On.Do(Steps);
		auto Kept = [&On](const TCHAR* Does) { On.Wire(On.Get(TEXT("Beating")), TEXT("Beating"), On.Do(Does), TEXT("Handle")); };
		auto Of = [&On](const TCHAR* Function) // A pure one, of the timer kept or of the one that calls Tell
		{
			UEdGraphNode* Node = On.Call(UKismetSystemLibrary::StaticClass(), Function);
			Node->FindPin(TEXT("Handle")) ? On.Wire(On.Get(TEXT("Beating")), TEXT("Beating"), Node, TEXT("Handle")) : On.Say(Node, TEXT("FunctionName"), TEXT("Tell"));
			return Node;
		};

		On.From(Steps, TEXT("then_0"));
		On.When(TEXT("Ticks"), 1);
		UEdGraphNode* Set = On.Do(TEXT("K2_SetTimerDelegate"));
		On.Wire(Beat, TEXT("OutputDelegate"), Set, TEXT("Delegate"));
		On.Say(Set, TEXT("Time"), TEXT("0.1"));
		On.Say(Set, TEXT("bLooping"), TEXT("true"));
		On.Keep(TEXT("Beating"), Set);
		Set = On.Do(TEXT("K2_SetTimerDelegate"));
		On.Wire(Fast, TEXT("OutputDelegate"), Set, TEXT("Delegate"));
		On.Say(Set, TEXT("Time"), TEXT("0.007"));
		On.Say(Set, TEXT("bLooping"), TEXT("true"));
		On.Say(Set, TEXT("InitialStartDelay"), TEXT("0.043"));
		UK2Node_CreateDelegate* Made = On.Add<UK2Node_CreateDelegate>([](UK2Node_CreateDelegate*) {});
		Set = On.Do(TEXT("K2_SetTimerDelegate"));
		On.Wire(Made, TEXT("OutputDelegate"), Set, TEXT("Delegate"));
		Made->SetFunction(TEXT("Go Slow"));
		On.Say(Set, TEXT("Time"), TEXT("0.005"));
		On.Say(Set, TEXT("bLooping"), TEXT("true"));
		On.Say(Set, TEXT("bMaxOncePerFrame"), TEXT("true"));
		Set = On.Do(TEXT("K2_SetTimer"));
		On.Say(Set, TEXT("FunctionName"), TEXT("Tell"));
		On.Say(Set, TEXT("Time"), TEXT("0.3"));
		Set = On.Do(TEXT("K2_SetTimerForNextTickDelegate"));
		On.Wire(Soon, TEXT("OutputDelegate"), Set, TEXT("Delegate"));

		On.From(Steps, TEXT("then_1"));
		On.When(TEXT("Ticks"), 10);
		Set = On.Do(TEXT("K2_SetTimer")); // The same function's again: it starts over
		On.Say(Set, TEXT("FunctionName"), TEXT("Tell"));
		On.Say(Set, TEXT("Time"), TEXT("0.25"));
		On.From(Steps, TEXT("then_2"));
		On.When(TEXT("Ticks"), 20);
		Kept(TEXT("K2_PauseTimerHandle"));
		On.From(Steps, TEXT("then_3"));
		On.When(TEXT("Ticks"), 33);
		Kept(TEXT("K2_UnPauseTimerHandle"));
		On.From(Steps, TEXT("then_4"));
		On.When(TEXT("Ticks"), 40);
		On.Say(On.Do(TEXT("K2_ClearTimer")), TEXT("FunctionName"), TEXT("Go Fast"));
		On.From(Steps, TEXT("then_5"));
		On.When(TEXT("Ticks"), 50);
		Kept(TEXT("K2_ClearAndInvalidateTimerHandle"));
		On.From(Steps, TEXT("then_6"));
		On.Keep(TEXT("Left"), Of(TEXT("K2_GetTimerRemainingTime")));
		On.Keep(TEXT("Gone"), Of(TEXT("K2_GetTimerElapsedTimeHandle")));
		On.Keep(TEXT("Active"), Of(TEXT("K2_IsTimerActiveHandle")));
		On.Keep(TEXT("Paused"), Of(TEXT("K2_IsTimerPausedHandle")));
		On.Keep(TEXT("Exists"), Of(TEXT("K2_TimerExists")));

		AActor* Actor = World->SpawnActor<AActor>(On.Compile());
		Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a graph with timers builds"));
		const TArray<FState> Its = Unreals(80);
		int32 Compared = 0, Wrong = 0;
		for (int32 Frame = 0; Frame < 75; Frame++)
		{
			Match->Advance(Dt);
			const int32 Tick = Read<int32>(Actor, TEXT("Ticks"));
			if (!Its.IsValidIndex(Tick))
			{
				continue;
			}
			const FState &Is = Its[Tick], &Was = Its[FMath::Max(Tick - 1, 0)];
			// A frame shows a number that isn't whole on its way from the tick before's
			auto Shows = [Actor](const TCHAR* Name, double From, double To) { const double Has = Read<double>(Actor, Name); return Has > FMath::Min(From, To) - 1e-3 && Has < FMath::Max(From, To) + 1e-3; };
			bool bSame = Read<bool>(Actor, TEXT("Active")) == Is.bActive && Read<bool>(Actor, TEXT("Paused")) == Is.bPaused && Read<bool>(Actor, TEXT("Exists")) == Is.bExists
				&& Shows(TEXT("Left"), Was.Left, Is.Left) && Shows(TEXT("Gone"), Was.Gone, Is.Gone);
			FString Said;
			for (int32 i = 0; i < UE_ARRAY_COUNT(Counts); i++)
			{
				const int32 Has = Read<int32>(Actor, Counts[i]);
				bSame &= Has == Is.Count[i];
				Said += FString::Printf(TEXT(" %s %d (%d)"), Counts[i], Has, Is.Count[i]);
			}
			Compared++;
			if (!bSame && !Wrong++)
			{
				UE_LOG(LogTemp, Display, TEXT("PURR_TEST      tick %d, and Unreal's own:%s, left %.4f (%.4f), gone %.4f (%.4f), active %d (%d), paused %d (%d), exists %d (%d)"), Tick, *Said, Read<double>(Actor, TEXT("Left")), Is.Left,
					Read<double>(Actor, TEXT("Gone")), Is.Gone, Read<bool>(Actor, TEXT("Active")), Is.bActive, Read<bool>(Actor, TEXT("Paused")), Is.bPaused, Read<bool>(Actor, TEXT("Exists")), Is.bExists);
			}
		}
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %d ticks compared, %d apart, beats %d fasts %d slows %d"), Compared, Wrong, Read<int32>(Actor, TEXT("Beats")), Read<int32>(Actor, TEXT("Fasts")), Read<int32>(Actor, TEXT("Slows")));
		Check(Compared > 70 && !Wrong && Read<int32>(Actor, TEXT("Beats")) > 4, TEXT("a graph's timers are as Unreal's own are, tick by tick"));
		Match->Stop();
		Actor->Destroy();
	}

	void Refused(UWorld* World)
	{
		FFlowDrawing On(TEXT("BP_TimedWrong"), ASimulatedActor::StaticClass());
		UK2Node_CustomEvent* Takes = On.Custom(TEXT("Take"));
		Takes->CreateUserDefinedPin(TEXT("How Many"), FDrawing::Type(S::PC_Int), EGPD_Output);
		On.Custom(TEXT("Idle"));
		On.Compile();
		On.From(On.Event(TEXT("OnSpawned")));
		TArray<TPair<UEdGraphNode*, const TCHAR*>> Said;
		for (const TPair<const TCHAR*, const TCHAR*>& One : { TPair<const TCHAR*, const TCHAR*>(TEXT("Take"), TEXT("takes nothing")), TPair<const TCHAR*, const TCHAR*>(TEXT("Idle"), TEXT("nothing wired")),
			TPair<const TCHAR*, const TCHAR*>(TEXT("Nobody"), TEXT("no simulated event")) })
		{
			UEdGraphNode* Set = On.Do(TEXT("K2_SetTimer"));
			On.Say(Set, TEXT("FunctionName"), One.Key);
			On.Say(Set, TEXT("Time"), TEXT("1"));
			Said.Emplace(Set, One.Value);
		}
		AActor* Actor = World->SpawnActor<AActor>(On.Compile());
		Check(!FPurrBuild::Build(World), TEXT("timers that would call nothing are refused"));
		for (const TPair<UEdGraphNode*, const TCHAR*>& One : Said)
		{
			Check(One.Key->bHasCompilerMessage && One.Key->ErrorMsg.Contains(One.Value), *FString::Printf(TEXT("...with why: %s"), *One.Key->ErrorMsg));
		}
		Actor->Destroy();
	}

	void LifeSpans(UPurrMatch* Match, UWorld* World)
	{
		FFlowDrawing Short(TEXT("BP_ShortLived"), ASimulatedActor::StaticClass());
		CastChecked<AActor>(Short.Compile()->GetDefaultObject())->InitialLifeSpan = 0.5f; // Its Class Defaults
		FFlowDrawing Long(TEXT("BP_Long"), ASimulatedActor::StaticClass());
		Long.Variable(TEXT("Ticks"), FDrawing::Type(S::PC_Int));
		Long.Variable(TEXT("Left"), FDrawing::Type(S::PC_Real));
		Long.Compile();
		auto Its = [&Long](const TCHAR* Name) { return Long.Call(AActor::StaticClass(), Name); };
		Long.From(Long.Event(TEXT("SimulatedTick")));
		Long.Grow(TEXT("Ticks"));
		Long.Keep(TEXT("Left"), Its(TEXT("GetLifeSpan")));
		UEdGraphNode* First = Long.When(TEXT("Ticks"), 1);
		Long.Say(Long.Do(Its(TEXT("SetLifeSpan"))), TEXT("InLifespan"), TEXT("1"));
		Long.From(First, TEXT("else"));
		Long.When(TEXT("Ticks"), 10);
		FDrawing::Choose(Long.Do(Long.Call(UPurrMatchNodes::StaticClass(), TEXT("MatchSpawn"))), TEXT("Class"), Short.Blueprint->GeneratedClass);

		AActor* Placed = World->SpawnActor<AActor>(Short.Blueprint->GeneratedClass);
		AActor* Lasts = World->SpawnActor<AActor>(Long.Compile());
		Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a graph that sets a life span builds"));
		UClass* Shorts = Short.Blueprint->GeneratedClass;
		auto Here = [World](UClass* Class)
		{
			int32 Count = 0;
			for (TActorIterator<AActor> It(World, Class); It; ++It) Count += !It->IsHidden();
			return Count;
		};
		TArray<int32> Shown; // How many of the short ones are here, at each of the long one's ticks
		int32 Last = 0;
		double Left = 0;
		for (int32 Frame = 0; Frame < 80; Frame++)
		{
			Match->Advance(Dt);
			const bool bThere = Here(Lasts->GetClass()) > 0;
			const int32 Tick = bThere ? Read<int32>(Lasts, TEXT("Ticks")) : 0;
			if (bThere)
			{
				Last = Tick;
				Left = Tick == 31 ? Read<double>(Lasts, TEXT("Left")) : Left;
				Shown.SetNumZeroed(Tick + 1);
				Shown[Tick] = Here(Shorts);
			}
		}
		const auto At = [&Shown](int32 Tick) { return Shown.IsValidIndex(Tick) ? Shown[Tick] : -1; };
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      the long one's last tick %d, left at 31 %.3f, short ones %d %d %d %d"), Last, Left, At(5), At(20), At(35), At(45));
		Check(At(5) == 1 && At(20) == 2 && At(35) == 1 && At(45) == 0, TEXT("a class's Initial Life Span ends the level's and one the match spawned, each in its time"));
		Check(FMath::Abs(Last - 60) <= 1 && FMath::IsNearlyEqual(Left, 31 / 60.0, 0.02), TEXT("Set Life Span ends its Actor in that time, and Get Life Span says what's left"));
		Match->Stop();
		for (AActor* One : { Placed, Lasts })
		{
			if (IsValid(One)) One->Destroy();
		}
	}
}

void CheckTimers(UPurrMatch* Match, UWorld* World)
{
	Timers(Match, World);
	Refused(World);
	LifeSpans(Match, World);
}
