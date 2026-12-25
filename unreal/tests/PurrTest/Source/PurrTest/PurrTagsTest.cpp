// tags/Tagged.cpp in a level: the tags a match gives and takes are its Actors' in Unreal, whose own finds then find them, an
// FName goes there and back, and a graph asks and finds by the same nodes as Unreal's

#include "EngineUtils.h"
#include "K2Node_SwitchName.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetStringLibrary.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"
#include "tags/Tagged.h"

namespace
{
	FString Shows(const AActor* Actor)
	{
		TArray<FString> All;
		for (const FName& Tag : Actor->Tags) All.Add(Tag.ToString());
		All.Sort();
		return FString::Join(All, TEXT(", "));
	}

	// What a graph finds each tick, and whom it's told of: by the nodes Unreal's own graph has
	UClass* DrawMarks()
	{
		FFlowDrawing Sheet(TEXT("BP_Marks"), ASimulatedActor::StaticClass());
		const FEdGraphPinType Int = FDrawing::Type(S::PC_Int), Name = FDrawing::Type(S::PC_Name), Bool = FDrawing::Type(S::PC_Boolean);
		for (const TCHAR* One : { TEXT("Foes"), TEXT("Bosses"), TEXT("Big"), TEXT("Way") }) Sheet.Variable(One, Int);
		for (const TCHAR* One : { TEXT("Marked"), TEXT("Lost"), TEXT("Same") }) Sheet.Variable(One, Bool);
		Sheet.Variable(TEXT("Side"), Name);
		Sheet.Variable(TEXT("Sides"), FDrawing::Type(S::PC_Name, nullptr, EPinContainerType::Array));
		Sheet.Variable(TEXT("Line"), FDrawing::Type(S::PC_String));
		Sheet.Compile();
		Sheet.From(Sheet.Event(TEXT("SimulatedTick")));
		auto Count = [&Sheet](const TCHAR* Node, UClass* Of, const TCHAR* Tag, const TCHAR* Into)
		{
			UEdGraphNode* Finds = Sheet.Do(Sheet.Call(UGameplayStatics::StaticClass(), Node));
			if (Of) FDrawing::Choose(Finds, TEXT("ActorClass"), Of);
			if (Tag) FDrawing::Say(Finds, TEXT("Tag"), Tag);
			UEdGraphNode* Length = Sheet.Array(TEXT("Array_Length"));
			Sheet.Wire(Finds, TEXT("OutActors"), Length, TEXT("TargetArray"));
			Sheet.Keep(Into, Length);
		};
		Count(TEXT("GetAllActorsOfClass"), AFoe::StaticClass(), nullptr, TEXT("Foes"));
		Count(TEXT("GetAllActorsWithTag"), nullptr, TEXT("boss"), TEXT("Bosses"));
		Count(TEXT("GetAllActorsOfClassWithTag"), AFoeBig::StaticClass(), TEXT("Boss"), TEXT("Big"));

		// Tags: Add Unique, and then Actor Has Tag of itself and of one that Get Actor Of Class gives
		UEdGraphNode* Adds = Sheet.Array(TEXT("Array_AddUnique"));
		Sheet.Wire(Sheet.Get(TEXT("Tags")), TEXT("Tags"), Adds, TEXT("TargetArray"));
		FDrawing::Say(Adds, TEXT("NewItem"), TEXT("Marked"));
		Sheet.Do(Adds);
		UEdGraphNode* Has = Sheet.Call(AActor::StaticClass(), TEXT("ActorHasTag"));
		FDrawing::Say(Has, TEXT("Tag"), TEXT("marked"));
		Sheet.Keep(TEXT("Marked"), Has);
		UEdGraphNode* Any = Sheet.Do(Sheet.Call(UGameplayStatics::StaticClass(), TEXT("GetActorOfClass")));
		FDrawing::Choose(Any, TEXT("ActorClass"), ATorch::StaticClass());
		UEdGraphNode* Its = Sheet.Call(AActor::StaticClass(), TEXT("ActorHasTag"));
		Sheet.Wire(Any, TEXT("ReturnValue"), Its, TEXT("self"));
		FDrawing::Say(Its, TEXT("Tag"), TEXT("On fire"));
		Sheet.Keep(TEXT("Lost"), Its);

		// A name made of text, and text of it, Switch on Name, and what's sorted by its letters
		UEdGraphNode* Joined = Sheet.Call(UKismetStringLibrary::StaticClass(), TEXT("Concat_StrStr"));
		FDrawing::Say(Joined, TEXT("A"), TEXT("Re"));
		FDrawing::Say(Joined, TEXT("B"), TEXT("D"));
		UEdGraphNode* Named = Sheet.Call(UKismetStringLibrary::StaticClass(), TEXT("Conv_StringToName"));
		Sheet.Wire(Joined, TEXT("ReturnValue"), Named, TEXT("InString"));
		Sheet.Keep(TEXT("Side"), Named);
		UEdGraphNode* Written = Sheet.Call(UKismetStringLibrary::StaticClass(), TEXT("Conv_NameToString"));
		Sheet.Wire(Sheet.Get(TEXT("Side")), TEXT("Side"), Written, TEXT("InName"));
		Sheet.Keep(TEXT("Line"), Written);
		UEdGraphNode* Same = Sheet.Call(UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_NameName"));
		Sheet.Wire(Sheet.Get(TEXT("Side")), TEXT("Side"), Same, TEXT("A"));
		FDrawing::Say(Same, TEXT("B"), TEXT("red"));
		Sheet.Keep(TEXT("Same"), Same);
		auto Side = [&Sheet](const TCHAR* Is)
		{
			UEdGraphNode* Adds = Sheet.Array(TEXT("Array_AddUnique"));
			Sheet.Wire(Sheet.Get(TEXT("Sides")), TEXT("Sides"), Adds, TEXT("TargetArray"));
			FDrawing::Say(Adds, TEXT("NewItem"), Is);
			Sheet.Do(Adds);
		};
		for (const TCHAR* One : { TEXT("Red"), TEXT("blue"), TEXT("RED"), TEXT("Amber") }) Side(One);
		UEdGraphNode* Sorts = Sheet.Do(Sheet.Call(UKismetArrayLibrary::StaticClass(), TEXT("SortNameArray")));
		Sheet.Wire(Sheet.Get(TEXT("Sides")), TEXT("Sides"), Sorts, TEXT("TargetArray"));
		UEdGraphNode* Ways = Sheet.Do(Sheet.Add<UK2Node_SwitchName>([](UK2Node_SwitchName* Node) { Node->PinNames = { TEXT("Blue"), TEXT("RED") }; }));
		Sheet.Wire(Sheet.Get(TEXT("Side")), TEXT("Side"), Ways, TEXT("Selection"));
		for (const TPair<const TCHAR*, const TCHAR*>& Way : { TPair<const TCHAR*, const TCHAR*>(TEXT("Blue"), TEXT("1")), { TEXT("RED"), TEXT("2") }, { TEXT("Default"), TEXT("3") } })
		{
			UEdGraphNode* Sets = Sheet.Set(TEXT("Way"));
			FDrawing::Say(Sets, TEXT("Way"), Way.Value);
			Sheet.Then(Ways, Sets, Way.Key);
		}
		return Sheet.Compile();
	}
}

void CheckTags(UPurrMatch* Match, UWorld* World)
{
	AFoe* Foes[] = { World->SpawnActor<AFoe>(), World->SpawnActor<AFoe>(), World->SpawnActor<AFoeBig>() };
	for (int32 k = 0; k < 3; k++) Foes[k]->Number = k + 1;
	Foes[0]->Tags = { TEXT("Boss") };
	Foes[1]->Tags = { TEXT("Glows"), TEXT("on fire") }; // The match's code has nothing of Glows: this machine's own
	Foes[2]->Tags = { TEXT("BOSS") };
	Foes[1]->Clan = TEXT("Marsh");
	Foes[1]->Likes = { { TEXT("Den"), 4 }, { TEXT("Marsh"), 1 } };
	ATorch* Torch = World->SpawnActor<ATorch>();
	ASimulatedActor* Drawn = World->SpawnActor<ASimulatedActor>(DrawMarks());
	AActor* Plain = World->SpawnActor<AActor>(); // Tagged, and none of the match's
	Plain->Tags = { TEXT("Boss"), TEXT("Scenery") };
	{
		const FListens Log;
		Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level whose code asks for tags builds"));
		const FString Warned = FString::Printf(TEXT("%s has the tag Boss, which simulated code asks for, but isn't in the match"), *Plain->GetActorNameOrLabel());
		if (!Log.Said.Contains(Warned) || Log.Said.Contains(TEXT("Scenery"))) UE_LOG(LogTemp, Display, TEXT("PURR_TEST      said: %s"), *Log.Said);
		Check(Log.Said.Contains(Warned) && !Log.Said.Contains(TEXT("Scenery")), TEXT("and an Actor outside the match with a tag its code asks for is said, once built"));
	}
	bool bAsked = false;
	for (int32 Frame = 0; Frame < 120 && Match->GetTick() < 10; Frame++)
	{
		Match->Advance(1 / 60.0f);
		if (!bAsked && Match->GetTick() >= 4) // Once the torch has counted those tagged in the level
		{
			Foes[1]->SendCommand<&AFoe::Join>(TEXT("den"));
			bAsked = true;
		}
	}
	const AFoe* Summoned = nullptr;
	for (TActorIterator<AFoe> Foe(World); Foe; ++Foe)
	{
		if (Foe->Number == 9) Summoned = *Foe;
	}
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      tick %lld: 1 [%s], 2 [%s], 3 [%s], 9 [%s], the torch [%s], the drawn [%s]"), Match->GetTick(), *Shows(Foes[0]), *Shows(Foes[1]), *Shows(Foes[2]),
		Summoned ? *Shows(Summoned) : TEXT("not there"), *Shows(Torch), *Shows(Drawn));
	Check(Foes[1]->Burned == 3 && Foes[2]->Burned == 3 && Shows(Foes[0]) == TEXT("Boss") && Shows(Foes[1]) == TEXT("Boss, Glows") && Shows(Foes[2]) == TEXT("BOSS") && Shows(Torch) == TEXT("Boss"),
		TEXT("a tag the match gives or takes is its Actor's in Unreal, beside this machine's own"));
	Check(Summoned && Shows(Summoned) == TEXT("Boss, Summoned"), TEXT("one it spawns has those it was spawned with"));
	TArray<AActor*> Bosses, Big;
	UGameplayStatics::GetAllActorsWithTag(World, TEXT("Boss"), Bosses);
	UGameplayStatics::GetAllActorsOfClassWithTag(World, AFoeBig::StaticClass(), TEXT("Boss"), Big);
	Check(Bosses.Num() == 6 && Big.Num() == 1, TEXT("and Unreal's own finds find them by it"));
	Check(Torch->Kept == 2 && Torch->Watched == Foes[2], *FString::Printf(TEXT("the match's finds found the level's (%d bosses, and %s)"), Torch->Kept, *GetNameSafe(Torch->Watched)));

	const AFoe* Joined = Foes[1];
	const int32* Den = Joined->Likes.Find(TEXT("DEN"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      in %s, likes %d with DEN %d, was in %s, saw %d"), *Joined->Clan.ToString(), Joined->Likes.Num(), Den ? *Den : -1, Joined->Clans.Num() ? *Joined->Clans[0].ToString() : TEXT("none"), Joined->Seen.Num());
	Check(Joined->Clan == TEXT("Den") && Den && *Den == 5 && Joined->Likes.Num() == 2 && Joined->Clans == TArray<FName>{ TEXT("Marsh") } && Foes[0]->Clan == TEXT("Wild"),
		TEXT("an FName goes to the match in a command, and is found whatever its case"));
	Check(Joined->Seen == TArray<FName>{ TEXT("den"), TEXT("Marsh") }, TEXT("and comes back in a view call"));

	auto Counts = [Drawn](const TCHAR* Name) { return Read<int32>(Drawn, Name); };
	const TArray<FName> Sides = Read<TArray<FName>>(Drawn, TEXT("Sides"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      the graph: %d foes, %d bosses, %d big, way %d, %s, %s"), Counts(TEXT("Foes")), Counts(TEXT("Bosses")), Counts(TEXT("Big")), Counts(TEXT("Way")),
		*Read<FString>(Drawn, TEXT("Line")), *FString::JoinBy(Sides, TEXT(" "), [](FName One) { return One.ToString(); }));
	Check(Counts(TEXT("Foes")) == 4 && Counts(TEXT("Bosses")) == 5 && Counts(TEXT("Big")) == 1, TEXT("a graph finds Actors by Unreal's nodes"));
	Check(Read<bool>(Drawn, TEXT("Marked")) && !Read<bool>(Drawn, TEXT("Lost")) && Shows(Drawn) == TEXT("Marked"), TEXT("gives itself a tag, and asks for one"));
	Check(Read<FName>(Drawn, TEXT("Side")) == TEXT("red") && Read<FString>(Drawn, TEXT("Line")) == TEXT("ReD") && Read<bool>(Drawn, TEXT("Same")) && Counts(TEXT("Way")) == 2, TEXT("and switches on a name made of text"));
	Check(Sides == TArray<FName>{ TEXT("Amber"), TEXT("blue"), TEXT("Red") }, TEXT("sorting names by their letters"));
	Match->Stop();
	for (AFoe* Foe : Foes) Foe->Destroy();
	Torch->Destroy();
	Drawn->Destroy();
	Plain->Destroy();
}
