// The project's Data Tables in the match: what simulated C++ asks of each, held to Unreal's own run of the same methods, a row
// a player sends, one changed while Play runs, and tables made in the editor read by a graph

#include "AssetRegistry/AssetRegistryModule.h"
#include "DataTableEditorUtils.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "K2Node_BreakStruct.h"
#include "K2Node_CallFunction.h"
#include "K2Node_GetDataTableRow.h"
#include "Kismet/DataTableFunctionLibrary.h"
#include "Kismet/KismetStringLibrary.h"
#include "Kismet2/StructureEditorUtils.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"
#include "StructUtils/UserDefinedStruct.h"
#include "UserDefinedStructure/UserDefinedStructEditorData.h"
#include "data-tables/Smith.h"

namespace
{
	UDataTable* NewTable(const TCHAR* Name, UScriptStruct* Row)
	{
		UDataTable* Made = NewObject<UDataTable>(CreatePackage(*(FString(TEXT("/Game/Smithy/")) + Name)), Name, RF_Public | RF_Standalone);
		Made->RowStruct = Row;
		FAssetRegistryModule::AssetCreated(Made);
		return Made;
	}

	FWeaponRow Weapon(const TCHAR* Label, int32 Damage, EHands Hands, const TArray<int32>& Levels = {})
	{
		FWeaponRow Row;
		Row.Label = Label;
		Row.Damage = Damage;
		Row.Hands = Hands;
		Row.Levels = Levels;
		return Row;
	}

	void TicksTo(UPurrMatch* Match, int32 Ticks)
	{
		for (int32 Frame = 0; Frame < 90 && Match->GetTick() < Ticks; Frame++)
		{
			Match->Advance(1 / 60.0f);
		}
	}

	struct FSmithy
	{
		UDataTable *Weapons = NewTable(TEXT("DT_Weapons"), FWeaponRow::StaticStruct()), *Bows = NewTable(TEXT("DT_Bows"), FBowRow::StaticStruct()), *Stages = NewTable(TEXT("DT_Stages"), FStageRow::StaticStruct());

		FSmithy()
		{
			FWeaponRow Rifle = Weapon(TEXT("a \"rifle\""), 30, EHands::Two, { 2, 5 }), Axe = Weapon(TEXT("an axe"), 17, EHands::Two);
			Rifle.Next.DataTable = Axe.Next.DataTable = Weapons;
			Rifle.Next.RowName = TEXT("SWORD");
			Axe.Next.RowName = TEXT("Hammer");
			Weapons->AddRow(TEXT("Sword"), Weapon(TEXT("a sword"), 12, EHands::One, { 1, 4, 90 }));
			Weapons->AddRow(TEXT("Rifle"), Rifle);
			Weapons->AddRow(TEXT("Axe"), Axe);
			FBowRow Short, Long;
			static_cast<FWeaponRow&>(Short) = Weapon(TEXT("a short bow"), 6, EHands::Two);
			static_cast<FWeaponRow&>(Long) = Weapon(TEXT("a longbow"), 33, EHands::Two);
			Short.Draw = 0.25f;
			Long.Draw = 1.5f;
			Bows->AddRow(TEXT("Short"), Short);
			Bows->AddRow(TEXT("Long"), Long);
			FStageRow Cave;
			Cave.Waves = 4;
			Stages->AddRow(TEXT("Cave"), Cave);
		}

		void Give(ASmith* To) const
		{
			To->Weapons = Weapons;
			To->Bows = Bows;
			To->Stages = Stages;
			To->First.DataTable = Weapons;
			To->First.RowName = TEXT("Rifle");
		}
	};

	void Forged(UPurrMatch* Match, UWorld* World, const FSmithy& Has)
	{
		ASmith *Shown = World->SpawnActor<ASmith>(), *Own = NewObject<ASmith>();
		Has.Give(Shown);
		Has.Give(Own);
		Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level whose Actors hold Data Tables builds"));
		TicksTo(Match, 8);
		Own->Work();
		int32 Off = 0;
		for (int32 k = 0; k < FMath::Max(Own->Said.Num(), Shown->Said.Num()); k++)
		{
			const FString Got = Shown->Said.IsValidIndex(k) ? Shown->Said[k] : TEXT("nothing"), Want = Own->Said.IsValidIndex(k) ? Own->Said[k] : TEXT("nothing");
			if (!Got.Equals(Want, ESearchCase::CaseSensitive))
			{
				Off++;
				UE_LOG(LogTemp, Display, TEXT("PURR_TEST      line %d is '%s', and Unreal's '%s'"), k, *Got, *Want);
			}
		}
		Check(!Off && Own->Said.Num() == 12, TEXT("what the match reads of its tables is what Unreal does"));
		Check(Shown->Held.Label == TEXT("a sword") && Shown->Held.Damage == 15 && Shown->First == Own->First && Shown->Weapons == Has.Weapons && Shown->Known == Own->Known, TEXT("and a row, a handle, a table and a name are the project's own on the Actor"));

		FDataTableRowHandle Sent;
		Sent.DataTable = Has.Bows;
		Sent.RowName = TEXT("Short");
		Shown->SendCommand<&ASmith::Take>(Sent, Has.Weapons);
		TicksTo(Match, 16);
		Check(Shown->Said.Last() == TEXT("took a short bow, 0 of its own, DT_Weapons"), *FString::Printf(TEXT("a player sends a row and a table: %s"), *Shown->Said.Last()));
		Match->Stop();

		// As its editor would, not saved yet: a row changed, one moved and one more
		reinterpret_cast<FWeaponRow*>(Has.Weapons->GetRowMap()[TEXT("Sword")])->Label = TEXT("a longsword");
		Has.Weapons->AddRow(TEXT("Spoon"), Weapon(TEXT("a spoon"), 1, EHands::One));
		FDataTableEditorUtils::MoveRow(Has.Weapons, TEXT("Axe"), FDataTableEditorUtils::ERowMoveDirection::Up, 1);
		Shown->Said.Reset();
		Shown->Known.Reset();
		Own = NewObject<ASmith>();
		Has.Give(Own);
		Own->Work();
		Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a changed table builds again"));
		TicksTo(Match, 8);
		Check(Shown->Said == Own->Said && Own->Said.Contains(TEXT("spoon 1, sword 1")) && Shown->Known == Own->Known && Own->Known.Num() == 4, TEXT("and the match has what changed, in the table's order"));
		Match->Stop();
		Shown->Destroy();
	}

	/** Get Data Table Row of what a pin is set to, or of a variable. */
	UK2Node_GetDataTableRow* RowOf(FFlowDrawing& Sheet, UDataTable* Table, const TCHAR* Row)
	{
		UK2Node_GetDataTableRow* Node = Sheet.Add<UK2Node_GetDataTableRow>([](UK2Node_GetDataTableRow*) {});
		if (Table)
		{
			GetDefault<S>()->TrySetDefaultObject(*Node->GetDataTablePin(), Table);
		}
		if (Row)
		{
			GetDefault<S>()->TrySetDefaultValue(*Node->GetRowNamePin(), Row);
		}
		return Node;
	}

	// A table of a struct made in the editor, and C++'s, in a graph
	void Drawn(UPurrMatch* Match, UWorld* World, const FSmithy& Has)
	{
		using D = FDrawing;
		const FEdGraphPinType Int = D::Type(S::PC_Int), Text = D::Type(S::PC_String);
		// A row that names a Blueprint of the match's, which nothing else does
		FFlowDrawing Chick(TEXT("BP_Chick"), ASimulatedActor::StaticClass());
		Chick.Variable(TEXT("Hops"), Int);
		Chick.Compile();
		Chick.From(Chick.Event(TEXT("SimulatedTick")));
		Chick.Grow(TEXT("Hops"));
		UClass* Hatches = Chick.Compile();
		UUserDefinedStruct* Egg = FStructureEditorUtils::CreateUserDefinedStruct(CreatePackage(TEXT("/Temp/S_Egg")), TEXT("S_Egg"), RF_Public | RF_Standalone);
		const FGuid First = FStructureEditorUtils::GetVarDesc(Egg)[0].VarGuid;
		const TPair<const TCHAR*, FEdGraphPinType> Members[] = { { TEXT("Weight"), Int }, { TEXT("Laid By"), Text }, { TEXT("Hatches"), D::Type(S::PC_Class, ASimulatedActor::StaticClass()) }, { TEXT("Note"), D::Type(S::PC_Text) } };
		for (const TPair<const TCHAR*, FEdGraphPinType>& One : Members)
		{
			FStructureEditorUtils::AddVariable(Egg, One.Value);
			FStructureEditorUtils::RenameVariable(Egg, FStructureEditorUtils::GetVarDesc(Egg).Last().VarGuid, One.Key);
		}
		FStructureEditorUtils::RemoveVariable(Egg, First);
		auto Of = [Egg](const TCHAR* Name)
		{
			for (TFieldIterator<FProperty> It(Egg); It; ++It)
			{
				if (Egg->GetAuthoredNameForField(*It) == Name) return It->GetName();
			}
			return FString(Name);
		};
		UDataTable* Eggs = NewTable(TEXT("DT_Eggs"), Egg);
		for (const TCHAR* Name : { TEXT("Goose"), TEXT("Hen") })
		{
			uint8* Row = FDataTableEditorUtils::AddRow(Eggs, Name);
			const bool bHen = FCString::Strcmp(Name, TEXT("Hen")) == 0;
			const FString With = FString::Printf(TEXT("(%s=%d,%s=\"%s\",%s=\"%s\")"), *Of(TEXT("Weight")), bHen ? 60 : 140, *Of(TEXT("Laid By")), bHen ? TEXT("Ada") : TEXT("Gus"), *Of(TEXT("Hatches")), bHen ? *Hatches->GetPathName() : TEXT("None"));
			Check(Row && Egg->ImportText(*With, Row, nullptr, PPF_None, nullptr, Egg->GetName()) != nullptr, *FString::Printf(TEXT("(%s is read)"), Name));
		}

		FFlowDrawing Sheet(TEXT("BP_Nest"), ASimulatedActor::StaticClass());
		for (const TCHAR* Name : { TEXT("Ticks"), TEXT("Weight"), TEXT("Damage"), TEXT("Rows"), TEXT("Misses"), TEXT("Later"), TEXT("Sum") }) Sheet.Variable(Name, Int);
		for (const TCHAR* Name : { TEXT("By"), TEXT("Label") }) Sheet.Variable(Name, Text);
		Sheet.Variable(TEXT("Has"), D::Type(S::PC_Boolean));
		Sheet.Variable(TEXT("Hatches"), D::Type(S::PC_Class, ASimulatedActor::StaticClass()));
		Sheet.Variable(TEXT("Whole"), D::Type(S::PC_Struct, FWeaponRow::StaticStruct()));
		Sheet.Variable(TEXT("Names"), D::Type(S::PC_Name, nullptr, EPinContainerType::Array));
		Sheet.Variable(TEXT("From"), D::Type(S::PC_Object, UDataTable::StaticClass()));
		Sheet.Compile();
		auto Break = [&Sheet](UEdGraphNode* From, const TCHAR* Pin, UScriptStruct* Is)
		{
			UEdGraphNode* Parts = Sheet.Add<UK2Node_BreakStruct>([Is](UK2Node_BreakStruct* Node) { Node->StructType = Is; });
			Sheet.Wire(From, Pin, Parts, *Is->GetName());
			return Parts;
		};
		auto Keep = [&Sheet](UEdGraphNode* From, const FString& Pin, const TCHAR* Into) { Sheet.Wire(From, *Pin, Sheet.Do(Sheet.Set(Into)), Into); };
		const TCHAR* Out = TEXT("ReturnValue");
		Sheet.From(Sheet.Event(TEXT("OnSpawned")));
		UK2Node_GetDataTableRow* Goose = RowOf(Sheet, Eggs, TEXT("Goose"));
		Sheet.Do(Goose);
		Sheet.From(Sheet.Event(TEXT("SimulatedTick")));
		Sheet.Grow(TEXT("Ticks"));
		Sheet.When(TEXT("Ticks"), 2);
		Keep(Break(Goose, Out, Egg), Of(TEXT("Weight")), TEXT("Later")); // What another event's node found
		// By a table chosen on the node, and a row by its name
		UK2Node_GetDataTableRow* Hen = RowOf(Sheet, Eggs, TEXT("Hen"));
		Sheet.Do(Hen);
		UEdGraphNode* Its = Break(Hen, Out, Egg);
		Keep(Its, Of(TEXT("Weight")), TEXT("Weight"));
		Keep(Its, Of(TEXT("Laid By")), TEXT("By"));
		Keep(Its, Of(TEXT("Hatches")), TEXT("Hatches"));
		// By a variable, whose Out Row says what its rows are, whole and by a split pin
		UK2Node_GetDataTableRow* Axe = RowOf(Sheet, nullptr, TEXT("Axe"));
		Sheet.Wire(Sheet.Get(TEXT("From")), TEXT("From"), Axe, TEXT("DataTable"));
		Sheet.Do(Axe);
		Keep(Axe, Out, TEXT("Whole"));
		Keep(Break(Axe, Out, FWeaponRow::StaticStruct()), TEXT("Damage"), TEXT("Damage"));
		// One that isn't there
		UK2Node_GetDataTableRow* None = RowOf(Sheet, Has.Weapons, nullptr);
		UEdGraphNode* AsName = Sheet.Call(UKismetStringLibrary::StaticClass(), TEXT("Conv_StringToName"));
		Sheet.Wire(Sheet.Get(TEXT("By")), TEXT("By"), AsName, TEXT("InString"));
		Sheet.Wire(AsName, Out, None, TEXT("RowName"));
		Sheet.Do(None);
		Sheet.From(None, TEXT("RowNotFound"));
		Sheet.Grow(TEXT("Misses"));
		UEdGraphNode* Exists = Sheet.Call(UDataTableFunctionLibrary::StaticClass(), TEXT("DoesDataTableRowExist"));
		GetDefault<S>()->TrySetDefaultObject(*D::Pin(Exists, TEXT("Table"), EGPD_Input), Eggs);
		D::Say(Exists, TEXT("RowName"), TEXT("goose"));
		Sheet.Do(Exists);
		Keep(Exists, Out, TEXT("Has"));
		UEdGraphNode* Names = Sheet.Call(UDataTableFunctionLibrary::StaticClass(), TEXT("GetDataTableRowNames"));
		GetDefault<S>()->TrySetDefaultObject(*D::Pin(Names, TEXT("Table"), EGPD_Input), Eggs);
		Sheet.Do(Names);
		Keep(Names, TEXT("OutRowNames"), TEXT("Names"));
		// Every row, by its name, in a loop
		UEdGraphNode* Each = Sheet.Macro(TEXT("ForEachLoop"));
		Sheet.Then(Sheet.Last, Each, Sheet.Out, TEXT("Exec"));
		Sheet.Wire(Names, TEXT("OutRowNames"), Each, TEXT("Array"));
		Sheet.From(Each, TEXT("LoopBody"));
		UK2Node_GetDataTableRow* One = RowOf(Sheet, Eggs, nullptr);
		Sheet.Wire(Each, TEXT("Array Element"), One, TEXT("RowName"));
		Sheet.Do(One);
		UEdGraphNode* Adds = Sheet.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
		Sheet.Wire(Sheet.Get(TEXT("Sum")), TEXT("Sum"), Adds, TEXT("A"));
		Sheet.Wire(Break(One, Out, Egg), *Of(TEXT("Weight")), Adds, TEXT("B"));
		Keep(Adds, Out, TEXT("Sum"));
		UClass* Class = Sheet.Compile();

		ASimulatedActor* Nest = World->SpawnActor<ASimulatedActor>(Class);
		const FObjectProperty* From = CastFieldChecked<FObjectProperty>(Class->FindPropertyByName(TEXT("From")));
		From->SetObjectPropertyValue_InContainer(Nest, Has.Weapons);
		const bool bBuilt = FPurrBuild::Build(World);
		for (const UEdGraphNode* Node : Sheet.Graph->Nodes)
		{
			if (Node->bHasCompilerMessage)
			{
				UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s: %s"), *Node->GetNodeTitle(ENodeTitleType::ListView).ToString(), *Node->ErrorMsg);
			}
		}
		Check(bBuilt && Match->Start(FString()), TEXT("a graph that reads tables builds, one of a struct made in the editor too"));
		TicksTo(Match, 8);
		auto Is = [Nest](const TCHAR* Name) { return Read<int32>(Nest, Name); };
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      weighs %d by %s, does %d, missed %d, %d names, sums %d, %d of another event's"), Is(TEXT("Weight")), *Read<FString>(Nest, TEXT("By")), Is(TEXT("Damage")), Is(TEXT("Misses")), Read<TArray<FName>>(Nest, TEXT("Names")).Num(), Is(TEXT("Sum")), Is(TEXT("Later")));
		Check(Is(TEXT("Weight")) == 60 && Read<FString>(Nest, TEXT("By")) == TEXT("Ada"), TEXT("a row of a table chosen on its node is found by its name"));
		Check(Read<TObjectPtr<UClass>>(Nest, TEXT("Hatches")) == Hatches, TEXT("and names a Blueprint that nothing else in the match does"));
		Check(Is(TEXT("Damage")) == 17 && Read<FWeaponRow>(Nest, TEXT("Whole")).Label == TEXT("an axe"), TEXT("one of a table in a variable is, by its members and whole"));
		Check(Is(TEXT("Misses")) == 1 && Read<bool>(Nest, TEXT("Has")), TEXT("Row Not Found runs where there's none, and Does Data Table Row Exist says so"));
		Check(Read<TArray<FName>>(Nest, TEXT("Names")) == TArray<FName>{ TEXT("Goose"), TEXT("Hen") } && Is(TEXT("Sum")) == 200, TEXT("and a loop goes through its rows by their names"));
		Check(Is(TEXT("Later")) == 140, TEXT("what one event found is there for another"));
		Match->Stop();
		Nest->Destroy();
	}

	// What a large table costs a build
	void Large(UWorld* World, const FSmithy& Has)
	{
		ASmith* Shown = World->SpawnActor<ASmith>();
		Has.Give(Shown);
		auto Took = [World] { const double From = FPlatformTime::Seconds(); return FPurrBuild::Build(World) ? FPlatformTime::Seconds() - From : -1; };
		const double Small = Took();
		for (int32 i = 0; i < 5000; i++)
		{
			Has.Weapons->AddRow(FName(TEXT("Weapon"), i + 1), Weapon(*FString::Printf(TEXT("weapon %d"), i), i % 97, i % 2 ? EHands::One : EHands::Two, { i, i + 1, i + 2 }));
		}
		const double First = Took();
		Has.Weapons->FindRow<FWeaponRow>(TEXT("Weapon_7"), TEXT(""))->Damage++;
		const double Again = Took(), Same = Took();
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      a build takes %.2f s, %.2f with a table of 5,000 rows, %.2f as one of them changes, %.2f as nothing does"), Small, First, Again, Same);
		Check(Small >= 0 && First >= 0 && Again >= 0 && Same >= 0, TEXT("a table of 5,000 rows builds"));
		Shown->Destroy();
	}
}

void CheckTables(UPurrMatch* Match, UWorld* World)
{
	const FSmithy Has;
	Forged(Match, World, Has);
	Drawn(Match, World, Has);
	Large(World, Has);
}
