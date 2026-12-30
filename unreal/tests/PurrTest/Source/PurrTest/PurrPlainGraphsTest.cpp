// What a Blueprint that isn't simulated, a Player Controller's here, may not do to the match: each node that would is refused,
// with what to do, whether the simulated Blueprint's function it calls is one the match calls or one that only it does

#include "runs/Counter.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_InputKey.h"
#include "K2Node_MatchCommand.h"
#include "Misc/PackageName.h"
#include "PackageTools.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrTestCheck.h"
#include "UObject/SavePackage.h"

namespace
{
	FString Kept(const UObject* Asset)
	{
		return FPackageName::LongPackageNameToFilename(Asset->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension());
	}

	// A function that takes an array called Bag, drawn from its entry, which it gives
	UEdGraphNode* TakesBag(FFlowDrawing& In, const TCHAR* Name, bool bTicked)
	{
		In.Graph = FBlueprintEditorUtils::CreateNewGraph(In.Blueprint, Name, UEdGraph::StaticClass(), S::StaticClass());
		FBlueprintEditorUtils::AddFunctionGraph<UFunction>(In.Blueprint, In.Graph, true, nullptr);
		TArray<UK2Node_FunctionEntry*> Entry;
		In.Graph->GetNodesOfClass(Entry);
		FEdGraphPinType Bag = FDrawing::Type(S::PC_Int, nullptr, EPinContainerType::Array);
		Bag.bIsReference = bTicked;
		Entry[0]->CreateUserDefinedPin(TEXT("Bag"), Bag, EGPD_Output);
		In.From(Entry[0]);
		return Entry[0];
	}
}

void CheckPlainGraphs(UWorld* World)
{
	const FEdGraphPinType Int = FDrawing::Type(S::PC_Int);
	FFlowDrawing Till(TEXT("BP_Till"), ABase::StaticClass(), TEXT("/Game/PurrPlain/"));
	for (const TCHAR* Name : { TEXT("Coins"), TEXT("Uses"), TEXT("Drawn") }) Till.Variable(Name, Int);
	Till.Blueprint->NewVariables[FBlueprintEditorUtils::FindNewVariableIndex(Till.Blueprint, TEXT("Drawn"))].PropertyFlags |= CPF_Transient;
	const FEdGraphPinType Ints = FDrawing::Type(S::PC_Int, nullptr, EPinContainerType::Array);
	Till.Variable(TEXT("Bag"), Ints);
	Till.Compile();
	UEdGraph* const Events = Till.Graph;
	UEdGraphNode* Takes = TakesBag(Till, TEXT("Fill"), false); // Unreal gives it every array by reference
	UEdGraphNode* Adds = Till.Do(Till.Array(TEXT("Array_Add")));
	Till.Wire(Takes, TEXT("Bag"), Adds, TEXT("TargetArray"));
	Takes = TakesBag(Till, TEXT("Weigh"), true); // Ticked, and only read
	UEdGraphNode* Length = Till.Array(TEXT("Array_Length"));
	Till.Wire(Takes, TEXT("Bag"), Length, TEXT("TargetArray"));
	Till.Keep(TEXT("Drawn"), Length);
	Till.Graph = Events;
	Till.Compile();
	Till.Custom(TEXT("Refill")); // Changes two of the match's, and nothing calls it but the graph below
	UEdGraphNode* Inside = Till.Do(Till.Set(TEXT("Coins")));
	Till.Do(Till.Set(TEXT("Uses")));
	Till.Custom(TEXT("Glow"));
	Till.Do(Till.Set(TEXT("Drawn")));
	Till.Custom(TEXT("Close"));
	Till.Grow(TEXT("Uses"));
	Till.Custom(TEXT("Buy"));
	Till.Do(Till.Add<UK2Node_MatchCommand>([](UK2Node_MatchCommand*) {}));
	Till.Grow(TEXT("Coins"));
	Till.Compile();
	auto Own = [](FFlowDrawing& On, const TCHAR* Name) { return On.Add<UK2Node_CallFunction>([Name](UK2Node_CallFunction* Node) { Node->FunctionReference.SetSelfMember(Name); }); };
	Till.Custom(TEXT("Ring")); // Only by what it calls
	Till.Do(Own(Till, TEXT("Refill")));
	Till.From(Till.Event(TEXT("OnSpawned")));
	Till.Do(Own(Till, TEXT("Close")));
	UClass* Is = Till.Compile();

	FFlowDrawing Clerk(TEXT("BP_Clerk"), APlayerController::StaticClass(), TEXT("/Game/PurrPlain/"));
	Clerk.Variable(TEXT("Till"), FDrawing::Type(S::PC_Object, Is));
	Clerk.Variable(TEXT("Seen"), Int);
	Clerk.Variable(TEXT("Mine"), Ints);
	Clerk.Compile();
	TArray<TPair<UEdGraphNode*, const TCHAR*>> Wrong;
	TArray<UEdGraphNode*> Fine = { Inside };
	auto Of = [&Clerk](UEdGraphNode* Node)
	{
		Clerk.Do(Node);
		Clerk.Wire(Clerk.Get(TEXT("Till")), TEXT("Till"), Node, TEXT("self"));
		return Node;
	};
	auto Calls = [&](const TCHAR* Name) { return Of(Clerk.Call(Is, Name)); };
	Clerk.From(Clerk.EventTick());
	Fine.Add(Clerk.Do(Clerk.Set(TEXT("Seen"))));
	Fine.Add(Clerk.Do(Clerk.Call(AActor::StaticClass(), TEXT("K2_SetActorLocation")))); // Its own place
	Fine.Add(Calls(TEXT("Glow")));
	Fine.Add(Calls(TEXT("Buy"))); // A command, which this sends
	Wrong.Emplace(Calls(TEXT("Refill")), TEXT("BP_Clerk's Event Tick is this machine's, and what Refill changes is the match's: the next frame undoes this. Call it in its own class, after a Match Command node"));
	Wrong.Emplace(Calls(TEXT("Ring")), TEXT("what Ring changes is the match's"));
	Wrong.Emplace(Of(Clerk.Set(TEXT("Coins"), Is)), TEXT("Coins is the match's"));
	auto Gives = [&](const TCHAR* Name, bool bMine) // Its own array, or the match's
	{
		UEdGraphNode* Node = Calls(Name);
		UEdGraphNode* Bag = bMine ? Clerk.Get(TEXT("Mine")) : Clerk.Add<UK2Node_VariableGet>([Is](UK2Node_VariableGet* Get) { Get->VariableReference.SetExternalMember(TEXT("Bag"), Is); });
		if (!bMine) Clerk.Wire(Clerk.Get(TEXT("Till")), TEXT("Till"), Bag, TEXT("self"));
		Clerk.Wire(Bag, bMine ? TEXT("Mine") : TEXT("Bag"), Node, TEXT("Bag"));
		return Node;
	};
	Wrong.Emplace(Gives(TEXT("Fill"), false), TEXT("Bag is the match's"));
	Fine.Add(Gives(TEXT("Fill"), true));
	Fine.Add(Gives(TEXT("Weigh"), false));
	Clerk.From(Clerk.Add<UK2Node_InputKey>([](UK2Node_InputKey* Node) { Node->InputKey = EKeys::E; }), TEXT("Pressed")); // A key, which is no event's node
	Wrong.Emplace(Calls(TEXT("Close")), TEXT("what Close changes is the match's"));
	Wrong.Emplace(Of(Clerk.Call(ABase::StaticClass(), TEXT("Skip"))), TEXT("what Skip changes is the match's"));
	Wrong.Emplace(Of(Clerk.Call(AActor::StaticClass(), TEXT("K2_DestroyActor"))), TEXT("is the match's to say"));
	UEdGraphNode* Loose = Clerk.Call(Is, TEXT("Refill")); // Nothing runs it
	Clerk.Wire(Clerk.Get(TEXT("Till")), TEXT("Till"), Loose, TEXT("self"));
	Fine.Add(Loose);
	Clerk.Compile();

	AActor* Actor = World->SpawnActor<AActor>(Is);
	Check(!FPurrBuild::Build(World), TEXT("a Player Controller's Blueprint that changes the match is refused"));
	for (const TPair<UEdGraphNode*, const TCHAR*>& One : Wrong)
	{
		Check(One.Key->bHasCompilerMessage && One.Key->ErrorMsg.Contains(One.Value), *FString::Printf(TEXT("...with why (%s): %s"), One.Value, *One.Key->ErrorMsg));
	}
	for (const UEdGraphNode* One : Fine)
	{
		Check(!One->bHasCompilerMessage, *FString::Printf(TEXT("...and not %s %s"), *One->GetNodeTitle(ENodeTitleType::ListView).ToString(), *One->ErrorMsg));
	}

	// Saved, and not open: found by what it names
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	TArray<FString> Files;
	for (UBlueprint* One : { Till.Blueprint, Clerk.Blueprint })
	{
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Files.Add(Kept(One));
		Check(UPackage::SavePackage(One->GetOutermost(), One, *Files.Last(), Args), TEXT("...it is saved"));
	}
	Registry.ScanModifiedAssetFiles(Files);
	const FString Name = Clerk.Blueprint->GetOutermost()->GetName();
	Wrong.Empty();
	Fine.Empty();
	UPackageTools::UnloadPackages({ Clerk.Blueprint->GetOutermost() });
	Check(!FindPackage(nullptr, *Name), TEXT("...and closed"));
	{
		FListens Heard;
		Check(!FPurrBuild::Build(World), TEXT("...one that isn't open is refused too"));
		GLog->Flush();
		Check(Heard.Said.Contains(TEXT("BP_Clerk, EventGraph, node 'Refill'")), *FString::Printf(TEXT("...by its name: %s"), *Heard.Said));
	}

	// With it gone, the match builds
	UPackageTools::UnloadPackages({ FindPackage(nullptr, *Name) });
	for (const FString& File : Files) IFileManager::Get().Delete(*File, false, true);
	Registry.ScanModifiedAssetFiles(Files);
	Check(FPurrBuild::Build(World), TEXT("without it the match builds"));
	Actor->Destroy();
}
