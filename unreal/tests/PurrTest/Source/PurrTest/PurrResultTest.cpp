// What the match comes to: set and changed by the nodes and by the C++ purr's own tests lower, read by
// both and by graphs of this machine's while it runs and once it's over, and what can't be one

#include "BlueprintActionDatabase.h"
#include "BlueprintNodeSpawner.h"
#include "EngineUtils.h"
#include "K2Node_MakeStruct.h"
#include "K2Node_MatchResult.h"
#include "K2Node_SetFieldsInStruct.h"
#include "Misc/Paths.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrNodes.h"
#include "PurrTestCheck.h"
#include "result/Race.h"

namespace
{
	using D = FDrawing;

	UK2Node_MatchResult* Result(FDrawing& On, UScriptStruct* Struct, bool bSets)
	{
		return On.Add<UK2Node_MatchResult>([=](UK2Node_MatchResult* Node)
		{
			Node->Struct = Struct;
			Node->bSets = bSets;
		});
	}

	/** Set Match Result, with one of its members as it's said. */
	UK2Node_MatchResult* Sets(FDrawing& On, UScriptStruct* Struct, const TCHAR* Member, const TCHAR* Value)
	{
		UK2Node_MatchResult* Node = Result(On, Struct, true);
		GetDefault<S>()->SplitPin(D::Pin(Node, TEXT("Result"), EGPD_Input));
		D::Say(Node, *(TEXT("Result_") + KeptName(Struct, Member)), Value);
		return Node;
	}

	/** Set members in what Get Match Result gives: one of them. */
	UEdGraphNode* Changes(FDrawing& On, UScriptStruct* Struct, const TCHAR* Member)
	{
		const FString Its = KeptName(Struct, Member);
		UK2Node_SetFieldsInStruct* Node = On.Add<UK2Node_SetFieldsInStruct>([Struct](UK2Node_SetFieldsInStruct* Is) { Is->StructType = Struct; });
		for (FOptionalPinFromProperty& Pin : Node->ShowPinForProperties) Pin.bShowPin = Pin.PropertyName == FName(*Its);
		Node->ReconstructNode();
		On.Wire(Result(On, Struct, false), TEXT("Result"), Node, TEXT("StructRef"));
		return Node;
	}

	/** Name = the result's Member. */
	void Reads(FFlowDrawing& On, UScriptStruct* Struct, const TCHAR* Member, const TCHAR* Name)
	{
		UK2Node_MatchResult* Node = Result(On, Struct, false);
		GetDefault<S>()->SplitPin(D::Pin(Node, TEXT("Result"), EGPD_Output));
		On.Wire(Node, *(TEXT("Result_") + KeptName(Struct, Member)), On.Do(On.Set(Name)), Name);
	}

	void Mine(FDrawing& Of, const TCHAR* Name) // A variable of this machine's
	{
		Of.Blueprint->NewVariables[FBlueprintEditorUtils::FindNewVariableIndex(Of.Blueprint, Name)].PropertyFlags |= CPF_Transient;
	}

	TArray<FString> MenuOf(const UObject* Kept, const UScriptStruct* Struct, UEdGraph* Graph)
	{
		TArray<FString> Menu;
		if (const FBlueprintActionDatabase::FActionList* Actions = FBlueprintActionDatabase::Get().GetAllActions().Find(FObjectKey(Kept)))
		{
			for (const UBlueprintNodeSpawner* Action : *Actions)
			{
				if (Action->NodeClass != UK2Node_MatchResult::StaticClass()) continue;
				const FString Name = Action->PrimeDefaultUiSpec(Graph).MenuName.ToString();
				if (Name.Contains(Struct->GetName()) || Name.Contains(Struct->GetDisplayNameText().ToString())) Menu.Add(Name);
			}
		}
		return Menu;
	}

	FString Text(const UObject* Actor, const TCHAR* Name)
	{
		return *Actor->GetClass()->FindPropertyByName(Name)->ContainerPtrToValuePtr<FString>(Actor);
	}

	void Tell(AActor* Actor, const TCHAR* Event)
	{
		Actor->ProcessEvent(Actor->FindFunctionChecked(Event), nullptr);
	}

	/** Builds it, which it should, and starts the match. */
	bool Plays(UPurrMatch* Match, UWorld* World)
	{
		const FListens Log;
		const bool bRuns = FPurrBuild::Build(World) && Match->Start(FString());
		if (!bRuns) UE_LOG(LogTemp, Display, TEXT("PURR_TEST      said: %s"), *Log.Said);
		return bRuns;
	}

	/** Frames till the match is over, or it takes too long. */
	bool Ends(UPurrMatch* Match)
	{
		for (int32 i = 0; i < 240 && Match->GetState() != EPurrSessionState::Offline; i++) Match->Advance(1.0f / 60.0f);
		return Match->GetState() == EPurrSessionState::Offline;
	}

	/** What building a graph that begins as `Draws` has it says, which `Says` is part of. */
	void Refuses(UWorld* World, const TCHAR* Name, TFunctionRef<UEdGraphNode*(FDrawing&)> Draws, const TCHAR* Says, const TCHAR* What)
	{
		FFlowDrawing Wrong(Name, ASimulatedActor::StaticClass());
		Wrong.From(Wrong.Event(TEXT("SimulatedTick")));
		Wrong.Do(Draws(Wrong));
		AActor* const Actor = World->SpawnActor<AActor>(Wrong.Compile(), FVector::ZeroVector, FRotator::ZeroRotator);
		FString Said;
		{
			const FListens Log;
			Said = FPurrBuild::Build(World) ? TEXT("nothing, it was built") : Log.Said;
		}
		Check(Said.Contains(Says), What);
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      said: %s"), *Said);
		Actor->Destroy();
	}
}

void CheckResult(UPurrMatch* Match, UWorld* World)
{
	UScriptStruct* const Race = FRaceResult::StaticStruct();
	Check(Match::Result<FRaceResult>().Track == TEXT("Harbour"), TEXT("with no match, the result is as its struct starts"));

	// A racer whose laps C++ counts, and whose graph names the track, then another
	FFlowDrawing Sheet(TEXT("BP_Racer"), ARacer::StaticClass());
	FBlueprintActionDatabase::Get().RefreshAll();
	const TArray<FString> Menu = MenuOf(UK2Node_MatchResult::StaticClass(), Race, Sheet.Graph);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      menu: %s"), *FString::Join(Menu, TEXT(", ")));
	Check(Menu.Num() == 2, TEXT("a graph's menu has Get and Set Match Result of the C++ struct"));
	Sheet.Variable(TEXT("Ticks"), D::Type(S::PC_Int));
	Sheet.Variable(TEXT("Read"), D::Type(S::PC_String));
	Sheet.Variable(TEXT("Shown"), D::Type(S::PC_String));
	Mine(Sheet, TEXT("Shown"));
	Sheet.Compile();
	UEdGraphNode* const Joined = Sheet.Event(TEXT("OnPlayerJoined"));
	Sheet.From(Joined);
	Sheet.Wire(Joined, TEXT("Player"), Sheet.Do(Sheet.Call(ASimulatedActor::StaticClass(), TEXT("GiveOwnership"))), TEXT("Player"));
	Sheet.From(Sheet.Event(TEXT("SimulatedTick")));
	Sheet.Grow(TEXT("Ticks"));
	UEdGraphNode* const First = Sheet.When(TEXT("Ticks"), 1);
	Sheet.Do(Sets(Sheet, Race, TEXT("Track"), TEXT("Dunes")));
	Reads(Sheet, Race, TEXT("Track"), TEXT("Read"));
	Sheet.From(First, TEXT("else"));
	Sheet.When(TEXT("Ticks"), 4);
	UEdGraphNode* const Coast = Sheet.Do(Changes(Sheet, Race, TEXT("Track")));
	D::Say(Coast, TEXT("Track"), TEXT("Coast"));
	// This machine's: read, and changed, which it can't be
	Sheet.Custom(TEXT("Look"));
	Reads(Sheet, Race, TEXT("Track"), TEXT("Shown"));
	Sheet.Custom(TEXT("Rename"));
	Sheet.Do(Sets(Sheet, Race, TEXT("Track"), TEXT("Mine")));
	Sheet.Custom(TEXT("Patch"));
	D::Say(Sheet.Do(Changes(Sheet, Race, TEXT("Track"))), TEXT("Track"), TEXT("Mine"));

	AActor* const A = World->SpawnActor<AActor>(Sheet.Compile(), FVector::ZeroVector, FRotator::ZeroRotator);
	Check(Plays(Match, World), TEXT("a Blueprint that sets the match's result builds"));
	for (int32 i = 0; i < 60 && Read<int32>(A, TEXT("Ticks")) < 2; i++) Match->Advance(1.0f / 60.0f);
	Tell(A, TEXT("Look"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      tick %d: read %s, shown %s, C++ %s"), Read<int32>(A, TEXT("Ticks")), *Text(A, TEXT("Read")), *Text(A, TEXT("Shown")), *Match::Result<FRaceResult>().Track);
	Check(Text(A, TEXT("Read")) == TEXT("Dunes") && Text(A, TEXT("Shown")) == TEXT("Dunes") && Match::Result<FRaceResult>().Track == TEXT("Dunes"), TEXT("Set Match Result reaches the match's graph, this machine's and C++, as the match goes on"));
	FString Said[3];
	for (int32 i = 0; i < 3; i++)
	{
		const FListens Log;
		if (i == 2) Match::Result<FRaceResult>().Track = TEXT("Mine");
		else Tell(A, i ? TEXT("Patch") : TEXT("Rename"));
		Match->Advance(0);
		Said[i] = Log.Said;
	}
	Check(Said[0].Contains(TEXT("Set Match Result is for simulated code")) && Said[1].Contains(TEXT("Set Match Result is for simulated code")), TEXT("a graph of this machine's that sets it, or changes a member of it, says where that goes"));
	Check(Said[2].Contains(TEXT("Match::Result<FRaceResult>()")) && Match::Result<FRaceResult>().Track == TEXT("Dunes"), TEXT("and so does its C++, which has the match's again"));

	Check(Ends(Match), TEXT("Match::Finish ends it"));
	Tell(A, TEXT("Look"));
	const FRaceResult& Last = Match::Result<FRaceResult>();
	const bool bPlaced = Last.Placements.Num() == 1;
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      winner %d on %s, shown %s, in %.3f, %d placed, %d counted"), Last.Winner.Number, *Last.Track, *Text(A, TEXT("Shown")), Last.Longest, Last.Placements.Num(), Last.Laps.Num());
	Check(Last.Track == TEXT("Coast") && Text(A, TEXT("Shown")) == TEXT("Coast"), TEXT("a member that Set Members changed is what it ends with, in a graph too"));
	Check(Last.Winner.Number == 1 && Last.Laps.FindRef(Last.Winner) == 3 && Last.Longest > 0, TEXT("what the last tick set is there once it's over"));
	Check(bPlaced && Last.Placements[0].Player == Last.Winner && FMath::IsNearlyEqual(Last.Placements[0].Time, Last.Longest + 0.5f, 1e-3f), TEXT("with what its array holds"));
	for (int32 i = 0; i < 30; i++) Match->Advance(1.0f / 60.0f);
	Check(Match::Result<FRaceResult>().Track == TEXT("Coast"), TEXT("and stays while its screen is up"));

	// Played again: another match begins with none of it
	Check(Match->Start(FString()), TEXT("another match starts after it"));
	for (int32 i = 0; i < 240 && Match->GetState() != EPurrSessionState::Connected; i++) Match->Advance(1.0f / 60.0f);
	const FRaceResult& Next = Match::Result<FRaceResult>();
	Check(Match->GetState() == EPurrSessionState::Connected && Next.Winner == FPlayerID() && Next.Track != TEXT("Coast") && Next.Placements.IsEmpty(), TEXT("and its result is as one starts"));
	Match->Stop();
	Check(Match::Result<FRaceResult>().Track == TEXT("Harbour"), TEXT("and with the match put away it's as its struct starts again"));
	A->Destroy();

	UUserDefinedStruct* const Cup = DrawStruct(TEXT("S_Cup"), { { TEXT("Cups"), D::Type(S::PC_Int) } });
	Refuses(World, TEXT("BP_Cups"), [&](FDrawing& On) { return Sets(On, Cup, TEXT("Cups"), TEXT("1")); }, TEXT("a match has one result"), TEXT("a second result, made in the editor beside the C++ one, says the match has one"));
}

// ...and in a project with no C++, a structure made in the editor
void CheckMadeResult(UPurrMatch* Match, UWorld* World)
{
	const FString None = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("NoSource")); // Which isn't there
	const TGuardValue<FString> Source(FPurrBuild::OtherSource, None);
	UUserDefinedStruct* const Score = DrawStruct(TEXT("S_Score"), { { TEXT("Best"), D::Type(S::PC_Int) }, { TEXT("Won By"), D::Type(S::PC_Struct, FPlayerID::StaticStruct()) }, { TEXT("Map"), D::Type(S::PC_String), TEXT("Quay") } });
	UUserDefinedStruct* const Cup = DrawStruct(TEXT("S_Cups"), { { TEXT("Cups"), D::Type(S::PC_Int) } });
	UUserDefinedStruct* const Held = DrawStruct(TEXT("S_Held"), { { TEXT("Count"), D::Type(S::PC_Int) }, { TEXT("Holder"), D::Type(S::PC_Object, ASimulatedActor::StaticClass()) } });

	FFlowDrawing Sheet(TEXT("BP_Scores"), ASimulatedActor::StaticClass());
	FBlueprintActionDatabase::Get().RefreshAll();
	const TArray<FString> Menu = MenuOf(Score, Score, Sheet.Graph);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      menu: %s"), *FString::Join(Menu, TEXT(", ")));
	Check(Menu.Contains(TEXT("Get Match Result (S Score)")) && Menu.Contains(TEXT("Set Match Result (S Score)")), TEXT("the graph's menu has the result a structure made in the editor can be"));
	Sheet.Variable(TEXT("Ticks"), D::Type(S::PC_Int));
	Sheet.Variable(TEXT("Best"), D::Type(S::PC_Int));
	Sheet.Variable(TEXT("Map"), D::Type(S::PC_String));
	Mine(Sheet, TEXT("Best"));
	Mine(Sheet, TEXT("Map"));
	Sheet.Compile();
	UEdGraphNode* const Joined = Sheet.Event(TEXT("OnPlayerJoined"));
	Sheet.From(Joined);
	Sheet.Wire(Joined, TEXT("Player"), Sheet.Do(Changes(Sheet, Score, TEXT("Won By"))), *KeptName(Score, TEXT("Won By")));
	Sheet.From(Sheet.Event(TEXT("SimulatedTick")));
	Sheet.Grow(TEXT("Ticks"));
	Sheet.When(TEXT("Ticks"), 5);
	D::Say(Sheet.Do(Changes(Sheet, Score, TEXT("Best"))), *KeptName(Score, TEXT("Best")), TEXT("70"));
	Sheet.Do(Sheet.Call(UPurrMatchNodes::StaticClass(), TEXT("MatchFinish")));
	Sheet.Custom(TEXT("Look"));
	Reads(Sheet, Score, TEXT("Best"), TEXT("Best"));
	Reads(Sheet, Score, TEXT("Map"), TEXT("Map"));

	AActor* const A = World->SpawnActor<AActor>(Sheet.Compile(), FVector::ZeroVector, FRotator::ZeroRotator);
	Check(Plays(Match, World), TEXT("a Blueprint whose result is a structure made in the editor builds"));
	Check(Match->GetState() == EPurrSessionState::Connecting, TEXT("and its match is Connecting from the moment it's asked for, in a project with commands too"));
	Tell(A, TEXT("Look"));
	Check(Text(A, TEXT("Map")) == TEXT("Quay"), TEXT("one nothing has set yet is as its structure starts"));
	Check(Ends(Match), TEXT("Match Finish ends it"));
	Tell(A, TEXT("Look"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      best %d on %s"), Read<int32>(A, TEXT("Best")), *Text(A, TEXT("Map")));
	Check(Read<int32>(A, TEXT("Best")) == 70 && Text(A, TEXT("Map")) == TEXT("Quay"), TEXT("and a graph reads what its last tick set"));
	int32 Won = 0;
	{
		FStructOnScope Its(Score);
		FString Why;
		if (Match->CopyResult(*Score, Its.GetStructMemory(), Why)) Won = Score->FindPropertyByName(*KeptName(Score, TEXT("Won By")))->ContainerPtrToValuePtr<FPlayerID>(Its.GetStructMemory())->Number;
	}
	Check(Won == 1, TEXT("with the player that won"));
	Match->Stop();

	Refuses(World, TEXT("BP_Cupped"), [&](FDrawing& On) { return Sets(On, Cup, TEXT("Cups"), TEXT("1")); }, TEXT("one result, and another graph has"), TEXT("a second result says the match has one, and which"));
	A->Destroy();
	Refuses(World, TEXT("BP_Holds"), [&](FDrawing& On) { return Sets(On, Held, TEXT("Count"), TEXT("1")); }, TEXT("Holder, an Actor, which is gone when the match is over"), TEXT("and one that has an Actor says what to keep in its place"));
}
