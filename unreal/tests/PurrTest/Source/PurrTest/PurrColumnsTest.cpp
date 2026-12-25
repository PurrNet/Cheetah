// The Blueprint node Copy Match Field: a variable of every Actor of a class, its component's, and where each is, beside what
// the Actors themselves have

#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "K2Node_CopyMatchField.h"
#include "parts/Parts.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"

namespace
{
	template <typename T>
	const T& Has(const UObject* Of, const TCHAR* Name)
	{
		const FProperty* Is = Of->GetClass()->FindPropertyByName(Name);
		check(Is && Is->GetElementSize() == sizeof(T));
		return *Is->ContainerPtrToValuePtr<T>(Of);
	}

	struct FColumn
	{
		const TCHAR* Field;
		FEdGraphPinType Holds;
		UClass* Part = nullptr;
	};

	// Each Actor of the class once, by the text of all it has: a row of the arrays is one Actor's
	template <typename T>
	void AddWords(TArray<FString>& Rows, const TArray<T>& Column, TFunctionRef<FString(const T&)> Say)
	{
		for (int32 k = 0; k < Rows.Num(); k++) Rows[k] += TEXT(" ") + (Column.IsValidIndex(k) ? Say(Column[k]) : FString(TEXT("none")));
	}
}

void CheckColumns(UPurrMatch* Match, UWorld* World)
{
	const FEdGraphPinType Int = FDrawing::Type(S::PC_Int), Text = FDrawing::Type(S::PC_String), Vector = FDrawing::Type(S::PC_Struct, TBaseStructure<FVector>::Get()), Real = FDrawing::Type(S::PC_Real);
	FFlowDrawing Grunt(TEXT("BP_Grunt"), ASimulatedActor::StaticClass());
	Grunt.Variable(TEXT("Hits"), Int);
	Grunt.Variable(TEXT("Called"), Text);
	Grunt.Variable(TEXT("Aims"), Vector);
	Grunt.Variable(TEXT("Heat"), Real);
	Grunt.Variable(TEXT("Boss"), FDrawing::Type(S::PC_Object, ASimulatedActor::StaticClass()));
	Grunt.Variable(TEXT("Many"), FDrawing::Type(S::PC_Int, nullptr, EPinContainerType::Array));
	Grunt.Variable(TEXT("Shown Here"), Int);
	Grunt.Blueprint->NewVariables[FBlueprintEditorUtils::FindNewVariableIndex(Grunt.Blueprint, TEXT("Shown Here"))].PropertyFlags |= CPF_Transient;
	USCS_Node* Health = Grunt.Blueprint->SimpleConstructionScript->CreateNode(UHealth::StaticClass(), TEXT("Health"));
	Grunt.Blueprint->SimpleConstructionScript->AddNode(Health);
	Grunt.Compile();
	Grunt.From(Grunt.Event(TEXT("SimulatedTick")));
	Grunt.Grow(TEXT("Hits"));
	UClass* Base = Grunt.Compile();
	FFlowDrawing Captain(TEXT("BP_Captain"), Base);
	Captain.Variable(TEXT("Rank"), Int);
	UClass* Leads = Captain.Compile();

	// An Actor that isn't simulated, whose Look copies each
	const TArray<FColumn> Columns = { { TEXT("Hits"), Int }, { TEXT("Called"), Text }, { TEXT("Aims"), Vector }, { TEXT("Heat"), Real }, { TEXT("Boss"), FDrawing::Type(S::PC_Object, ASimulatedActor::StaticClass()) },
		{ TEXT("Rank"), Int }, { TEXT("Actor Location"), Vector }, { TEXT("Hp"), Int, UHealth::StaticClass() } };
	FFlowDrawing Board(TEXT("BP_Board"), AActor::StaticClass());
	auto Named = [](const FColumn& One) { return FString(One.Field).Replace(TEXT(" "), TEXT("")) + TEXT("s"); };
	for (const FColumn& One : Columns)
	{
		FEdGraphPinType Many = One.Holds;
		Many.ContainerType = EPinContainerType::Array;
		Board.Variable(*Named(One), Many);
	}
	Board.Compile();
	Board.Custom(TEXT("Look"));
	for (const FColumn& One : Columns)
	{
		UK2Node_CopyMatchField* Copy = Board.Add<UK2Node_CopyMatchField>([&](UK2Node_CopyMatchField* Node) { Node->Class = Leads; Node->Component = One.Part; Node->Field = One.Field; });
		Board.Do(Copy);
		Board.Wire(Copy, TEXT("Values"), Board.Do(Board.Set(*Named(One))), *Named(One));
	}
	UClass* Looks = Board.Compile();
	const UK2Node_CopyMatchField* Any = nullptr;
	for (const UEdGraphNode* Node : Board.Graph->Nodes) Any = Any ? Any : Cast<UK2Node_CopyMatchField>(Node);
	const TArray<FString> Offers = Any->GetFields();
	Check(Offers.Contains(TEXT("Actor Location")) && Offers.Contains(TEXT("Rank")) && Offers.Contains(TEXT("Hits")) && !Offers.Contains(TEXT("Shown Here")) && !Offers.Contains(TEXT("Health")),
		TEXT("Copy Match Field offers what the match has of a class, and where its Actors are"));

	TArray<AActor*> Made;
	for (int32 k = 0; k < 60; k++) // Every other a captain, so a captain's variables aren't beside each other in the match
	{
		ASimulatedActor* One = World->SpawnActor<ASimulatedActor>(k % 2 ? Leads : Base, FVector(k * 10, 5, 0), FRotator::ZeroRotator);
		const_cast<int32&>(Has<int32>(One, TEXT("Hits"))) = k * 100;
		const_cast<FString&>(Has<FString>(One, TEXT("Called"))) = FString::Printf(TEXT("n%d"), k);
		const_cast<FVector&>(Has<FVector>(One, TEXT("Aims"))) = FVector(k, 0.5, -k);
		const_cast<double&>(Has<double>(One, TEXT("Heat"))) = k * 0.25;
		const_cast<TObjectPtr<ASimulatedActor>&>(Has<TObjectPtr<ASimulatedActor>>(One, TEXT("Boss"))) = Made.Num() ? CastChecked<ASimulatedActor>(Made[0]) : nullptr;
		if (k % 2) const_cast<int32&>(Has<int32>(One, TEXT("Rank"))) = 1000 + k;
		One->FindComponentByClass<UHealth>()->Hp = k + 7;
		Made.Add(One);
	}
	AActor* Reads = World->SpawnActor<AActor>(Looks);
	const auto Look = [Reads] { Reads->ProcessEvent(Reads->FindFunctionChecked(TEXT("Look")), nullptr); };
	Look();
	Check(Has<TArray<int32>>(Reads, TEXT("Hitss")).IsEmpty(), TEXT("with no match it gives none"));
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level of soldiers builds"));
	for (int32 Frame = 0; Frame < 60 && Match->GetTick() < 5; Frame++) Match->Advance(1 / 60.0f);
	Look();

	TArray<FString> Copied, Shown;
	Copied.SetNum(Has<TArray<int32>>(Reads, TEXT("Hitss")).Num());
	const auto Number = [](const int32& One) { return FString::FromInt(One); };
	const auto Place = [](const FVector& One) { return One.ToCompactString(); };
	const auto Of = [](const TObjectPtr<ASimulatedActor>& One) { return GetNameSafe(One); };
	AddWords<int32>(Copied, Has<TArray<int32>>(Reads, TEXT("Hitss")), Number);
	AddWords<FString>(Copied, Has<TArray<FString>>(Reads, TEXT("Calleds")), [](const FString& One) { return One; });
	AddWords<FVector>(Copied, Has<TArray<FVector>>(Reads, TEXT("Aimss")), Place);
	AddWords<double>(Copied, Has<TArray<double>>(Reads, TEXT("Heats")), [](const double& One) { return FString::SanitizeFloat(One); });
	AddWords<TObjectPtr<ASimulatedActor>>(Copied, Has<TArray<TObjectPtr<ASimulatedActor>>>(Reads, TEXT("Bosss")), Of);
	AddWords<int32>(Copied, Has<TArray<int32>>(Reads, TEXT("Ranks")), Number);
	AddWords<FVector>(Copied, Has<TArray<FVector>>(Reads, TEXT("ActorLocations")), Place);
	AddWords<int32>(Copied, Has<TArray<int32>>(Reads, TEXT("Hps")), Number);
	for (TActorIterator<ASimulatedActor> It(World, Leads); It; ++It)
	{
		Shown.Add(FString::Printf(TEXT(" %d %s %s %s %s %d %s %d"), Has<int32>(*It, TEXT("Hits")), *Has<FString>(*It, TEXT("Called")), *Place(Has<FVector>(*It, TEXT("Aims"))), *FString::SanitizeFloat(Has<double>(*It, TEXT("Heat"))),
			*Of(Has<TObjectPtr<ASimulatedActor>>(*It, TEXT("Boss"))), Has<int32>(*It, TEXT("Rank")), *Place(It->GetActorLocation()), It->FindComponentByClass<UHealth>()->Hp));
	}
	Copied.Sort();
	Shown.Sort();
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %d copied, the first%s, of%s"), Copied.Num(), Copied.Num() ? *Copied[0] : TEXT(" none"), Shown.Num() ? *Shown[0] : TEXT(" none"));
	Check(Shown.Num() == 30 && Copied == Shown, TEXT("a graph copies each variable of every Actor of a class, one of the class above it, its component's and its place, in one order"));

	// How long a value takes, of all 60
	const FArrayProperty* Holds = CastFieldChecked<FArrayProperty>(Looks->FindPropertyByName(TEXT("Hitss"))), *Places = CastFieldChecked<FArrayProperty>(Looks->FindPropertyByName(TEXT("ActorLocations")));
	FString Why;
	const auto Time = [&](FName Field, const FArrayProperty& Into)
	{
		const double Began = FPlatformTime::Seconds();
		for (int32 k = 0; k < 2000; k++) Match->CopyField(*Base, nullptr, Field, Into, Into.ContainerPtrToValuePtr<void>(Reads), Why);
		return (FPlatformTime::Seconds() - Began) * 1e9 / (2000 * 60);
	};
	const double Whole = Time(TEXT("Hits"), *Holds), Where = Time(TEXT("Actor Location"), *Places);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      a whole number takes %.1f ns an Actor and a place %.1f"), Whole, Where);
	Check(Has<TArray<int32>>(Reads, TEXT("Hitss")).Num() == 60, TEXT("and a class's are its own and those of what derives from it"));
	Check(Match->CopyField(*Base, nullptr, TEXT("Shown Here"), *Holds, Holds->ContainerPtrToValuePtr<void>(Reads), Why) == INDEX_NONE && Why.Contains(TEXT("isn't the match's")), TEXT("one of this machine's own is said"));
	Match->Stop();
	Made.Add(Reads);
	for (AActor* One : Made) One->Destroy();

	FFlowDrawing Wrong(TEXT("BP_Miscounts"), ASimulatedActor::StaticClass());
	Wrong.From(Wrong.Event(TEXT("SimulatedTick")));
	Wrong.Do(Wrong.Add<UK2Node_CopyMatchField>([Base](UK2Node_CopyMatchField* Node) { Node->Class = Base; Node->Field = TEXT("Hits"); }));
	AActor* Miscounts = World->SpawnActor<AActor>(Wrong.Compile());
	const FListens Hears;
	Check(!FPurrBuild::Build(World) && Hears.Said.Contains(TEXT("BP_Miscounts, EventGraph, node 'Copy Hits of every BP Grunt': It copies what this machine shows")), TEXT("in a simulated graph it's refused, by its node"));
	Miscounts->Destroy();
}
