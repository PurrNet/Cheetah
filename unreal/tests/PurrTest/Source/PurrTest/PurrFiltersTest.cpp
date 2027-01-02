#include "PurrFiltersTest.h"

#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/World.h"
#include "Internationalization/Regex.h"
#include "K2Node_CallParentFunction.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_FunctionResult.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrJoinTest.h"
#include "PurrMatch.h"
#include "PurrNodes.h"
#include "PurrTestCheck.h"

namespace
{
	// A Blueprint that overrides Should Predict, with Graph the function's
	struct FFilterDrawing : FDrawing
	{
		UEdGraphNode* Entry = nullptr;
		UEdGraphNode* Result = nullptr;

		FFilterDrawing(const TCHAR* Name, UClass* Of) : FDrawing(Name, Of)
		{
			Compile();
			UClass* const Declares = Of->IsChildOf(USimulatedComponent::StaticClass()) ? USimulatedComponent::StaticClass() : ASimulatedActor::StaticClass();
			Graph = FBlueprintEditorUtils::CreateNewGraph(Blueprint, TEXT("ShouldPredict"), UEdGraph::StaticClass(), S::StaticClass());
			FBlueprintEditorUtils::AddFunctionGraph<UClass>(Blueprint, Graph, false, Declares); // As the Override menu does
			TArray<UK2Node_FunctionEntry*> Entries;
			TArray<UK2Node_FunctionResult*> Results;
			Graph->GetNodesOfClass(Entries);
			Graph->GetNodesOfClass(Results);
			if (Entries.Num() == 1 && Results.Num() == 1)
			{
				Entry = Entries[0];
				Result = Results[0];
			}
			Check(Entry && Result && Entry->FindPin(TEXT("Player")) && Result->FindPin(TEXT("ReturnValue")), TEXT("Should Predict is in the Override menu, with a Player and a Return Node"));
		}

		// Target == Player
		UEdGraphNode* Chases()
		{
			UEdGraphNode* Same = Call(UPurrMatchNodes::StaticClass(), TEXT("EqualEqual_PlayerID"));
			Wire(Get(TEXT("Target")), TEXT("Target"), Same, TEXT("A"));
			Wire(Entry, TEXT("Player"), Same, TEXT("B"));
			return Same;
		}
	};

	// Whether the Purr the build wrote has a line of this form
	bool Wrote(const FString& Form)
	{
		FString Text;
		FFileHelper::LoadFileToString(Text, *(FPaths::ProjectIntermediateDir() / TEXT("PurrSource/game.purr")));
		return FRegexMatcher(FRegexPattern(Form), Text).FindNext();
	}

	template <typename T>
	T* Put(UWorld* World, const TCHAR* Name, UClass* Class = T::StaticClass())
	{
		FActorSpawnParameters How;
		How.Name = Name; // The same on both, as a level's Actors are
		T* Made = World->SpawnActor<T>(Class, FVector(0, 0, 5000), FRotator::ZeroRotator, How);
		Made->DispatchBeginPlay();
		return Made;
	}
}

FTrackers PutTrackers(UWorld* World)
{
	FFilterDrawing Tracker(TEXT("BP_Tracker"), ATracker::StaticClass());
	Tracker.Wire(Tracker.Chases(), TEXT("ReturnValue"), Tracker.Result, TEXT("ReturnValue"));
	return { Put<ATracker>(World, TEXT("TracksFree")), Put<AStalker>(World, TEXT("TracksMine")), Put<AStalker>(World, TEXT("TracksOther")), Put<ATracker>(World, TEXT("TracksDrawn"), Tracker.Compile()) };
}

void CheckFilters(UPurrMatch* Match, const FTrackers& Has)
{
	const auto Predicts = [&Has](const ATracker* One) { return One->Ticks == Has.Free->Ticks; }; // As far as the one with no filter
	const auto Waits = [&Has](const ATracker* One) { return One->Ticks < Has.Free->Ticks; };     // As the server last had it
	// For two seconds, but for a frame after this machine stood still
	const auto Stays = [Match, &Has](TFunctionRef<bool()> Is)
	{
		int32 Frames = 0, Held = 0;
		Until(Match, 2, [&] { Frames++; Held += Is(); return false; });
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %d of %d frames: free %d, mine %d, other %d, drawn %d"), Held, Frames, Has.Free->Ticks, Has.Mine->Ticks, Has.Other->Ticks, Has.Drawn->Ticks);
		return Frames > 20 && Held * 10 >= Frames * 9;
	};
	Check(Stays([&] { return Waits(Has.Mine) && Waits(Has.Other) && Waits(Has.Drawn); }), TEXT("an Actor whose filter says no isn't predicted, where one with no filter is"));
	Has.Mine->SendCommand<&ATracker::Chase>(true);
	Has.Drawn->SendCommand<&ATracker::Chase>(true);
	Check(Until(Match, 20, [&] { return Predicts(Has.Mine) && Predicts(Has.Drawn); }) && Stays([&] { return Predicts(Has.Mine) && Predicts(Has.Drawn) && Waits(Has.Other); }),
		TEXT("those whose filter says yes are, by C++ and by a Blueprint's Should Predict, and the other still isn't"));
	Has.Mine->SendCommand<&ATracker::Chase>(false);
	Check(Until(Match, 20, [&] { return Waits(Has.Mine); }) && Stays([&] { return Waits(Has.Mine) && Predicts(Has.Drawn); }), TEXT("and one that says no again isn't any more"));
}

void CheckFiltered(const FTrackers& Has)
{
	Check(Has.Free->Ticks > 0 && Has.Mine->Ticks == Has.Free->Ticks && Has.Other->Ticks == Has.Free->Ticks && Has.Drawn->Ticks == Has.Free->Ticks,
		TEXT("a filter changes nothing of the match: the one who hosts has every Actor at the same tick"));
}

// What the build makes of a Blueprint's Should Predict, and what it says of one that does more than read
void CheckFilterGraphs(UPurrMatch* Match, UWorld* World)
{
	FFilterDrawing Lone(TEXT("BP_LoneTracker"), ATracker::StaticClass());
	FBlueprintEditorUtils::AddMemberVariable(Lone.Blueprint, TEXT("Asked"), FDrawing::Type(S::PC_Int));
	Lone.Compile();
	UEdGraphNode* const Same = Lone.Chases();
	Lone.Wire(Same, TEXT("ReturnValue"), Lone.Result, TEXT("ReturnValue"));
	UClass* const Class = Lone.Compile();

	// Under it, its own answer beside the parent's
	FFilterDrawing Under(TEXT("BP_TrackerUnder"), Class);
	UEdGraphNode* const Parent = Under.Add<UK2Node_CallParentFunction>([Class](UK2Node_CallParentFunction* Node) { Node->SetFromFunction(Class->FindFunctionByName(TEXT("ShouldPredict"))); });
	UEdGraphNode* const Either = Under.Call(UKismetMathLibrary::StaticClass(), TEXT("BooleanOR"));
	UEdGraphNode* const Nobodys = Under.Call(UPurrMatchNodes::StaticClass(), TEXT("NotEqual_PlayerID"));
	Under.Wire(Under.Entry, TEXT("Player"), Parent, TEXT("Player"));
	Under.Wire(Under.Get(TEXT("OwnerId")), TEXT("OwnerId"), Nobodys, TEXT("A"));
	Under.Wire(Parent, TEXT("ReturnValue"), Either, TEXT("A"));
	Under.Wire(Nobodys, TEXT("ReturnValue"), Either, TEXT("B"));
	Under.Wire(Either, TEXT("ReturnValue"), Under.Result, TEXT("ReturnValue"));
	Under.Then(Under.Entry, Parent);
	Under.Then(Parent, Under.Result);

	// A component's, by what the player's camera sees
	FFilterDrawing Sight(TEXT("BP_InView"), USimulatedComponent::StaticClass());
	UEdGraphNode* const Camera = Sight.Call(UPurrInputNodes::StaticClass(), TEXT("MatchGetPlayerCamera"));
	Sight.Wire(Sight.Entry, TEXT("Player"), Camera, TEXT("Player"));
	GetDefault<S>()->SplitPin(FDrawing::Pin(Camera, TEXT("ReturnValue"), EGPD_Output));
	UEdGraphNode* const Wide = Sight.Call(UKismetMathLibrary::StaticClass(), TEXT("Greater_DoubleDouble"));
	Sight.Wire(Camera, TEXT("ReturnValue_FOV"), Wide, TEXT("A"));
	Sight.Say(Wide, TEXT("B"), TEXT("80"));
	Sight.Wire(Wide, TEXT("ReturnValue"), Sight.Result, TEXT("ReturnValue"));
	FDrawing Watched(TEXT("BP_Watched"), ASimulatedActor::StaticClass());
	USimpleConstructionScript* const Parts = Watched.Blueprint->SimpleConstructionScript;
	Parts->AddNode(Parts->CreateNode(Sight.Compile(), TEXT("Sight")));

	TArray<AActor*> Placed = { World->SpawnActor<AActor>(Class), World->SpawnActor<AActor>(Under.Compile()), World->SpawnActor<AActor>(Watched.Compile()) };
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("Blueprints with a Should Predict build"));
	FString Text;
	FFileHelper::LoadFileToString(Text, *(FPaths::ProjectIntermediateDir() / TEXT("PurrSource/game.purr")));
	for (FRegexMatcher Each(FRegexPattern(TEXT("predict [^\n]*ShouldPredict[^\n]*")), Text); Each.FindNext();)
	{
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s"), *Each.GetCaptureGroup(0));
	}
	Check(Wrote(TEXT("predict BP_LoneTracker\\w*_ShouldPredict\\(PlayerID Player, .*without BP_TrackerUnder")) && Wrote(TEXT("predict BP_TrackerUnder\\w*_ShouldPredict\\(PlayerID Player")) && Wrote(TEXT("predict BP_InView\\w*_ShouldPredict\\(PlayerID Player")),
		TEXT("and each is asked in the match, a Blueprint's under another in place of that one's"));
	Match->Stop();

	// It only reads
	UEdGraphNode* const Sets = Lone.Set(TEXT("Asked"));
	Lone.Say(Sets, TEXT("Asked"), TEXT("1"));
	Lone.Then(Lone.Entry, Sets);
	Lone.Then(Sets, Lone.Result);
	Lone.Compile();
	Check(!FPurrBuild::Build(World) && Sets->bHasCompilerMessage && Sets->ErrorMsg.Contains(TEXT("Should Predict changes the match, and it can only read the match")) && Sets->ErrorMsg.Contains(TEXT("do it in Simulated Tick")),
		TEXT("one that sets a variable of the match is refused on the node, with where to do it"));
	UEdGraphNode* const Prints = Lone.Call(UKismetSystemLibrary::StaticClass(), TEXT("PrintString"));
	Lone.Then(Lone.Entry, Prints);
	Lone.Then(Prints, Lone.Result);
	Lone.Compile();
	Check(FPurrBuild::Build(World) && !Prints->bHasCompilerMessage, TEXT("one that prints builds, as a line in the log changes nothing"));
	Check(Wrote(TEXT("BP_LoneTracker\\w*_ShouldPredict_Each\\(PlayerID Player\\)[^}]*Debug\\.Log\\(")), TEXT("and prints as it's asked, by the one under it too"));
	for (AActor* One : Placed)
	{
		One->Destroy();
	}
}
