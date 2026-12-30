// A struct and an enum made in the editor in a simulated graph: what a level's Actor starts with, every node that makes, reads
// and changes one, a state machine over one, and a command that takes one. What only Unreal has of it stays this machine's

#include "BlueprintActionDatabase.h"
#include "BlueprintNodeSpawner.h"
#include "Engine/Texture2D.h"
#include "HAL/FileManager.h"
#include "K2Node_BreakStruct.h"
#include "K2Node_GetEnumeratorName.h"
#include "K2Node_GetEnumeratorNameAsString.h"
#include "K2Node_MakeStruct.h"
#include "K2Node_MatchCommand.h"
#include "K2Node_MatchEvent.h"
#include "K2Node_Select.h"
#include "K2Node_SetFieldsInStruct.h"
#include "K2Node_StateMachine.h"
#include "K2Node_SwitchEnum.h"
#include "Kismet2/EnumEditorUtils.h"
#include "Misc/Paths.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrNodes.h"
#include "PurrTestCheck.h"
#include "UObject/StructOnScope.h"

namespace
{
	UUserDefinedEnum* DrawEnum(const TCHAR* Name, TConstArrayView<const TCHAR*> Has)
	{
		UUserDefinedEnum* Enum = CastChecked<UUserDefinedEnum>(FEnumEditorUtils::CreateUserDefinedEnum(CreatePackage(*(FString(TEXT("/Temp/")) + Name)), Name, RF_Public | RF_Standalone));
		for (int32 i = 0; i < Has.Num(); i++)
		{
			FEnumEditorUtils::AddNewEnumeratorForUserDefinedEnum(Enum);
			FEnumEditorUtils::SetEnumeratorDisplayName(Enum, i, FText::FromString(Has[i]));
		}
		return Enum;
	}

	/** A member of the struct an Actor has in a variable, as text. */
	FString MemberText(const UObject* Actor, const TCHAR* Variable, const TCHAR* Member)
	{
		const FStructProperty* Struct = CastFieldChecked<FStructProperty>(Actor->GetClass()->FindPropertyByName(Variable));
		const FProperty* Its = Struct->Struct->FindPropertyByName(*KeptName(Struct->Struct, Member));
		FString Out;
		Its->ExportTextItem_Direct(Out, Its->ContainerPtrToValuePtr<void>(Struct->ContainerPtrToValuePtr<void>(Actor)), nullptr, nullptr, PPF_None);
		return Out;
	}

	void FillFrom(UObject* Actor, const TCHAR* Variable, const FString& With)
	{
		const FProperty* Its = Actor->GetClass()->FindPropertyByName(Variable);
		if (!Its->ImportText_Direct(*With, Its->ContainerPtrToValuePtr<void>(Actor), Actor, PPF_None))
		{
			UE_LOG(LogTemp, Display, TEXT("PURR_TEST FAIL %s doesn't take %s"), Variable, *With);
		}
	}

	/** Numbers as Details has them: a Float with every digit it has, and whole ones at their lowest. */
	void CheckNumbers(UPurrMatch* Match, UWorld* World)
	{
		using D = FDrawing;
		using M = UKismetMathLibrary;
		FFlowDrawing Sheet(TEXT("BP_Numbers"), ASimulatedActor::StaticClass());
		auto Has = [&Sheet](const TCHAR* Name, const FEdGraphPinType& Type, const TCHAR* Value) { FBlueprintEditorUtils::AddMemberVariable(Sheet.Blueprint, Name, Type, Value); };
		Has(TEXT("Tenth"), D::Type(S::PC_Real), TEXT("0.1"));
		Has(TEXT("Lowest"), D::Type(S::PC_Int), TEXT("-2147483648"));
		Has(TEXT("Longest"), D::Type(S::PC_Int64), TEXT("-9223372036854775808"));
		Has(TEXT("Pair"), D::Type(S::PC_Struct, TBaseStructure<FIntPoint>::Get()), TEXT("(X=-2147483648,Y=7)"));
		Has(TEXT("Same"), D::Type(S::PC_Boolean), TEXT("false"));
		Has(TEXT("Next"), D::Type(S::PC_Int), TEXT("0"));
		Sheet.Compile();
		Sheet.From(Sheet.Event(TEXT("OnSpawned")));
		UEdGraphNode* Equals = Sheet.Call(M::StaticClass(), TEXT("EqualEqual_DoubleDouble"));
		Sheet.Wire(Sheet.Get(TEXT("Tenth")), TEXT("Tenth"), Equals, TEXT("A"));
		D::Say(Equals, TEXT("B"), TEXT("0.1"));
		Sheet.Keep(TEXT("Same"), Equals);
		UEdGraphNode* Adds = Sheet.Call(M::StaticClass(), TEXT("Add_IntInt"));
		Sheet.Wire(Sheet.Get(TEXT("Lowest")), TEXT("Lowest"), Adds, TEXT("A"));
		D::Say(Adds, TEXT("B"), TEXT("1"));
		Sheet.Keep(TEXT("Next"), Adds);
		AActor* Actor = World->SpawnActor<AActor>(Sheet.Compile());
		Check(Read<int32>(Actor, TEXT("Lowest")) == MIN_int32 && Read<int64>(Actor, TEXT("Longest")) == MIN_int64 && Read<FIntPoint>(Actor, TEXT("Pair")).X == MIN_int32, TEXT("an Actor has the lowest int32 and int64 in Details"));
		Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("and a level with them builds"));
		for (int32 Frame = 0; Frame < 60 && Match->GetTick() < 3; Frame++)
		{
			Match->Advance(1 / 60.0f);
		}
		Check(Read<int32>(Actor, TEXT("Next")) == MIN_int32 + 1 && Read<int64>(Actor, TEXT("Longest")) == MIN_int64 && Read<FIntPoint>(Actor, TEXT("Pair")) == FIntPoint(MIN_int32, 7), TEXT("the match has them as they are"));
		Check(Read<bool>(Actor, TEXT("Same")), TEXT("and a Float of 0.1 is 0.1 there"));
		Match->Stop();
		Actor->Destroy();
	}
}

void CheckTypes(UPurrMatch* Match, UWorld* World)
{
	CheckNumbers(Match, World);
	using D = FDrawing;
	UUserDefinedEnum* Element = DrawEnum(TEXT("E_Element"), { TEXT("Fire"), TEXT("Frost"), TEXT("Storm") });
	UUserDefinedStruct* Item = DrawStruct(TEXT("S_Item"), {
		{ TEXT("Label"), D::Type(S::PC_String), TEXT("Fist") }, { TEXT("Damage"), D::Type(S::PC_Int), TEXT("5") }, { TEXT("Element"), D::Type(S::PC_Byte, Element), TEXT("NewEnumerator1") },
		{ TEXT("Icon"), D::Type(S::PC_Object, UTexture2D::StaticClass()) }, { TEXT("Tint"), D::Type(S::PC_Struct, TBaseStructure<FLinearColor>::Get()) },
		{ TEXT("Offset"), D::Type(S::PC_Struct, TBaseStructure<FVector>::Get()), TEXT("1,0,2.5") }, { TEXT("Ammo Left"), D::Type(S::PC_Int) } });
	UUserDefinedStruct* Pack = DrawStruct(TEXT("S_Pack"), { { TEXT("Items"), D::Type(S::PC_Struct, Item, EPinContainerType::Array) }, { TEXT("Worn"), D::Type(S::PC_Struct, Item) } });
	auto Of = [Item](const TCHAR* Name) { return KeptName(Item, Name); };

	FFlowDrawing Sheet(TEXT("BP_Chest"), ASimulatedActor::StaticClass());
	const FEdGraphPinType Int = D::Type(S::PC_Int), One = D::Type(S::PC_Struct, Item);
	for (const TCHAR* Name : { TEXT("Ticks"), TEXT("Damage"), TEXT("Where"), TEXT("Way"), TEXT("Storms"), TEXT("Packed") }) Sheet.Variable(Name, Int);
	for (const TCHAR* Name : { TEXT("Held"), TEXT("Picked"), TEXT("Got"), TEXT("Apart") }) Sheet.Variable(Name, One);
	Sheet.Variable(TEXT("Bag"), D::Type(S::PC_Struct, Item, EPinContainerType::Array));
	Sheet.Variable(TEXT("Pack"), D::Type(S::PC_Struct, Pack));
	Sheet.Variable(TEXT("Now"), D::Type(S::PC_Byte, Element));
	Sheet.Variable(TEXT("First"), D::Type(S::PC_String));
	Sheet.Variable(TEXT("Called"), D::Type(S::PC_String));
	Sheet.Variable(TEXT("Known"), D::Type(S::PC_Name));
	Sheet.Compile();

	auto Break = [&Sheet, Item](const TCHAR* Variable)
	{
		UEdGraphNode* Parts = Sheet.Add<UK2Node_BreakStruct>([Item](UK2Node_BreakStruct* Node) { Node->StructType = Item; });
		Sheet.Wire(Sheet.Get(Variable), Variable, Parts, TEXT("S_Item"));
		return Parts;
	};
	auto Keep = [&Sheet](UEdGraphNode* From, const FString& Pin, const TCHAR* Into) { Sheet.Wire(From, *Pin, Sheet.Do(Sheet.Set(Into)), Into); };
	auto Make = [&Sheet, Item]() { return Sheet.Add<UK2Node_MakeStruct>([Item](UK2Node_MakeStruct* Node) { Node->StructType = Item; }); };

	// The state machine runs each tick, and the rest in the second
	Sheet.From(Sheet.Event(TEXT("SimulatedTick")));
	Sheet.Grow(TEXT("Ticks"));
	UK2Node_StateMachine* Machine = Sheet.Add<UK2Node_StateMachine>([Element](UK2Node_StateMachine* Node) { Node->Enum = Element; });
	Sheet.Do(Machine);
	Sheet.Wire(Sheet.Get(TEXT("Now")), TEXT("Now"), Machine, TEXT("State"));
	Sheet.When(TEXT("Ticks"), 2);
	// What it has in Details, by a Break node and by a split pin
	Keep(Break(TEXT("Held")), Of(TEXT("Damage")), TEXT("Damage"));
	UEdGraphNode* Split = Sheet.Get(TEXT("Held"));
	GetDefault<S>()->SplitPin(D::Pin(Split, TEXT("Held"), EGPD_Output));
	Keep(Split, TEXT("Held_") + Of(TEXT("Label")), TEXT("First"));
	// Made with two of its members, and then one of them set. Its pins that stay as they are say nothing of what only Unreal has
	UEdGraphNode* Sword = Make();
	D::Say(Sword, *Of(TEXT("Label")), TEXT("Sword"));
	D::Say(Sword, *Of(TEXT("Element")), TEXT("NewEnumerator2"));
	Keep(Sword, TEXT("S_Item"), TEXT("Held"));
	UK2Node_SetFieldsInStruct* Sets = Sheet.Add<UK2Node_SetFieldsInStruct>([Item](UK2Node_SetFieldsInStruct* Node) { Node->StructType = Item; });
	for (FOptionalPinFromProperty& Pin : Sets->ShowPinForProperties) Pin.bShowPin = Pin.PropertyName == FName(*Of(TEXT("Ammo Left")));
	Sets->ReconstructNode();
	Sheet.Wire(Sheet.Get(TEXT("Held")), TEXT("Held"), Sets, TEXT("StructRef"));
	D::Say(Sets, *Of(TEXT("Ammo Left")), TEXT("3"));
	Sheet.Do(Sets);
	// Arrays of them, and one within another's
	UEdGraphNode* Adds = Sheet.Array(TEXT("Array_Add"));
	Sheet.Wire(Sheet.Get(TEXT("Bag")), TEXT("Bag"), Adds, TEXT("TargetArray"));
	Sheet.Wire(Sheet.Get(TEXT("Held")), TEXT("Held"), Adds, TEXT("NewItem"));
	Sheet.Do(Adds);
	UEdGraphNode* Finds = Sheet.Array(TEXT("Array_Find"));
	Sheet.Wire(Sheet.Get(TEXT("Bag")), TEXT("Bag"), Finds, TEXT("TargetArray"));
	Sheet.Wire(Sheet.Get(TEXT("Held")), TEXT("Held"), Finds, TEXT("ItemToFind"));
	Sheet.Keep(TEXT("Where"), Finds);
	UEdGraphNode* Packs = Sheet.Add<UK2Node_MakeStruct>([Pack](UK2Node_MakeStruct* Node) { Node->StructType = Pack; });
	Sheet.Wire(Sheet.Get(TEXT("Bag")), TEXT("Bag"), Packs, *KeptName(Pack, TEXT("Items")));
	Sheet.Wire(Sheet.Get(TEXT("Held")), TEXT("Held"), Packs, *KeptName(Pack, TEXT("Worn")));
	Keep(Packs, TEXT("S_Pack"), TEXT("Pack"));
	UEdGraphNode* Opens = Sheet.Add<UK2Node_BreakStruct>([Pack](UK2Node_BreakStruct* Node) { Node->StructType = Pack; });
	Sheet.Wire(Sheet.Get(TEXT("Pack")), TEXT("Pack"), Opens, TEXT("S_Pack"));
	UEdGraphNode* Length = Sheet.Array(TEXT("Array_Length"));
	Sheet.Wire(Opens, *KeptName(Pack, TEXT("Items")), Length, TEXT("TargetArray"));
	Sheet.Keep(TEXT("Packed"), Length);
	// A Set's own pin split
	UEdGraphNode* Apart = Sheet.Set(TEXT("Apart"));
	GetDefault<S>()->SplitPin(D::Pin(Apart, TEXT("Apart"), EGPD_Input));
	D::Say(Apart, *(TEXT("Apart_") + Of(TEXT("Damage"))), TEXT("41"));
	Sheet.Do(Apart);
	// The enum: kept, picked by, and switched on
	Keep(Break(TEXT("Held")), Of(TEXT("Element")), TEXT("Now"));
	UEdGraphNode* Calls = Sheet.Add<UK2Node_GetEnumeratorNameAsString>([](UK2Node_GetEnumeratorNameAsString*) {});
	Sheet.Wire(Sheet.Get(TEXT("Now")), TEXT("Now"), Calls, TEXT("Enumerator"));
	Sheet.Keep(TEXT("Called"), Calls);
	UEdGraphNode* Knows = Sheet.Add<UK2Node_GetEnumeratorName>([](UK2Node_GetEnumeratorName*) {});
	Sheet.Wire(Sheet.Get(TEXT("Now")), TEXT("Now"), Knows, TEXT("Enumerator"));
	Sheet.Keep(TEXT("Known"), Knows);
	UK2Node_Select* Select = Sheet.Add<UK2Node_Select>([](UK2Node_Select*) {});
	UEdGraphNode* Picked = Sheet.Do(Sheet.Set(TEXT("Picked")));
	Sheet.Wire(Select, TEXT("ReturnValue"), Picked, TEXT("Picked"));
	Sheet.Wire(Sheet.Get(TEXT("Now")), TEXT("Now"), Select, TEXT("Index"));
	Select->SetEnum(Element, true);
	Select->ReconstructNode();
	Sheet.Wire(Sheet.Get(TEXT("Held")), TEXT("Held"), Select, TEXT("NewEnumerator2"));
	UEdGraphNode* Ways = Sheet.Do(Sheet.Add<UK2Node_SwitchEnum>([Element](UK2Node_SwitchEnum* Node) { Node->SetEnum(Element); }));
	Sheet.Wire(Sheet.Get(TEXT("Now")), TEXT("Now"), Ways, TEXT("Selection"));
	for (int32 i = 0; i < 3; i++)
	{
		UEdGraphNode* Way = Sheet.Set(TEXT("Way"));
		D::Say(Way, TEXT("Way"), *FString::FromInt(i + 1));
		Sheet.Then(Ways, Way, *FString::Printf(TEXT("NewEnumerator%d"), i));
	}
	Sheet.From(Machine, TEXT("Simulate_NewEnumerator2"));
	Sheet.Grow(TEXT("Storms"));
	// Take(One), a command
	UK2Node_CustomEvent* Take = Sheet.Custom(TEXT("Take"));
	Take->CreateUserDefinedPin(TEXT("One"), One, EGPD_Output);
	Take->CreateUserDefinedPin(TEXT("Times"), Int, EGPD_Output);
	Sheet.Do(Sheet.Add<UK2Node_MatchCommand>([](UK2Node_MatchCommand*) {}));
	Keep(Take, TEXT("One"), TEXT("Got"));
	Keep(Take, TEXT("Times"), TEXT("Damage"));
	UClass* Class = Sheet.Compile();

	ASimulatedActor* Chest = World->SpawnActor<ASimulatedActor>(Class);
	const FString Icon = TEXT("/Engine/EngineResources/DefaultTexture.DefaultTexture");
	FillFrom(Chest, TEXT("Held"), FString::Printf(TEXT("(%s=\"Club\",%s=7,%s=\"%s\")"), *Of(TEXT("Label")), *Of(TEXT("Damage")), *Of(TEXT("Icon")), *Icon));
	FillFrom(Chest, TEXT("Bag"), FString::Printf(TEXT("((%s=\"Stick\",%s=NewEnumerator0),())"), *Of(TEXT("Label")), *Of(TEXT("Element"))));
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a Blueprint of a struct and an enum made in the editor builds"));
	auto Frames = [Match](int32 Count) { for (int32 i = 0; i < Count; i++) Match->Advance(1 / 60.0f); };
	Frames(8);
	auto Is = [Chest](const TCHAR* Name) { return Read<int32>(Chest, Name); };
	auto Line = [Chest](const TCHAR* Variable)
	{
		return FString::JoinBy(TArray<const TCHAR*>{ TEXT("Label"), TEXT("Damage"), TEXT("Element"), TEXT("Offset"), TEXT("Ammo Left") }, TEXT(" "), [&](const TCHAR* Member) { return MemberText(Chest, Variable, Member); });
	};
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      began as %s %d; held %s, picked %s, apart %s; found at %d, packed %d, way %d, %d storms"), *Read<FString>(Chest, TEXT("First")), Is(TEXT("Damage")), *Line(TEXT("Held")), *Line(TEXT("Picked")), *Line(TEXT("Apart")),
		Is(TEXT("Where")), Is(TEXT("Packed")), Is(TEXT("Way")), Is(TEXT("Storms")));
	const FString Held = TEXT("Sword 5 NewEnumerator2 (X=1.000000,Y=0.000000,Z=2.500000) 3");
	Check(Is(TEXT("Damage")) == 7 && Read<FString>(Chest, TEXT("First")) == TEXT("Club"), TEXT("one starts as its Actor's Details have it, read by Break and by a split pin"));
	Check(Line(TEXT("Held")) == Held, TEXT("one made has the values its struct starts with, but for those given and set"));
	Check(Is(TEXT("Where")) == 2 && Is(TEXT("Packed")) == 3, TEXT("an array has them, and one struct another"));
	Check(MemberText(Chest, TEXT("Apart"), TEXT("Damage")) == TEXT("41") && MemberText(Chest, TEXT("Apart"), TEXT("Label")) == TEXT("Fist"), TEXT("a Set's split pin gives a member, and the rest as they start"));
	Check(Line(TEXT("Picked")) == Held && Is(TEXT("Way")) == 3 && Is(TEXT("Storms")) > 2, TEXT("its enum is picked by, switched on, and a state machine's"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      called %s, %s"), *Read<FString>(Chest, TEXT("Called")), *Read<FName>(Chest, TEXT("Known")).ToString());
	Check(Read<FString>(Chest, TEXT("Called")) == TEXT("Storm") && Read<FName>(Chest, TEXT("Known")) == Element->GetNameByIndex(2), TEXT("and said by the names it has in the editor"));
	Check(MemberText(Chest, TEXT("Held"), TEXT("Icon")).Contains(TEXT("DefaultTexture")), TEXT("and what only Unreal has of it is as this machine left it"));

	UFunction* Sends = Chest->FindFunctionChecked(TEXT("Take"));
	const FStructOnScope Given(Sends);
	const FProperty* Its = Sends->FindPropertyByName(TEXT("One"));
	const FString Axe = FString::Printf(TEXT("(%s=\"Axe\",%s=30,%s=\"%s\",%s=(R=1,G=0,B=0,A=1),%s=(X=9,Y=8,Z=7),%s=2)"), *Of(TEXT("Label")), *Of(TEXT("Damage")), *Of(TEXT("Icon")), *Icon, *Of(TEXT("Tint")), *Of(TEXT("Offset")), *Of(TEXT("Ammo Left")));
	Check(Its->ImportText_Direct(*Axe, Its->ContainerPtrToValuePtr<void>(const_cast<uint8*>(Given.GetStructMemory())), nullptr, PPF_None) != nullptr, TEXT("(an axe is read)"));
	*Sends->FindPropertyByName(TEXT("Times"))->ContainerPtrToValuePtr<int32>(const_cast<uint8*>(Given.GetStructMemory())) = 77;
	Chest->ProcessEvent(Sends, const_cast<uint8*>(Given.GetStructMemory()));
	Frames(8);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      got %s, %d"), *Line(TEXT("Got")), Is(TEXT("Damage")));
	Check(Line(TEXT("Got")) == TEXT("Axe 30 NewEnumerator1 (X=9.000000,Y=8.000000,Z=7.000000) 2") && Is(TEXT("Damage")) == 77, TEXT("a command takes one, without what only Unreal has"));
	Match->Stop();

	// The match reading what it has none of
	Sheet.From(Take);
	UEdGraphNode* Reads = Break(TEXT("Held"));
	Sheet.Variable(TEXT("Shown"), D::Type(S::PC_Object, UTexture2D::StaticClass()));
	Sheet.Compile();
	UEdGraphNode* Shown = Sheet.Set(TEXT("Shown"));
	Sheet.Wire(Reads, *Of(TEXT("Icon")), Shown, TEXT("Shown"));
	Sheet.Then(Machine, Shown, TEXT("Simulate_NewEnumerator0"));
	Sheet.Compile();
	{
		const FListens Log;
		const bool bBuilt = FPurrBuild::Build(World);
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      said: %s"), *Log.Said);
		Check(!bBuilt && Log.Said.Contains(TEXT("Icon")), TEXT("a graph that reads what only Unreal has is refused, by its name"));
	}
	Chest->Destroy();
}

// An event and the player's input that are Structures made in the editor, as a project with no C++ has them
void CheckMadeEvents(UPurrMatch* Match, UWorld* World)
{
	using D = FDrawing;
	// A project with no C++, as this one's has an input of its own
	const FString None = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("NoSource")); // Which isn't there
	const TGuardValue<FString> Source(FPurrBuild::OtherSource, None);
	UUserDefinedStruct* Damage = DrawStruct(TEXT("S_Damage"), { { TEXT("Amount"), D::Type(S::PC_Int), TEXT("5") }, { TEXT("Why"), D::Type(S::PC_String), TEXT("fell") } });
	UUserDefinedStruct* Aim = DrawStruct(TEXT("S_Aim"), { { TEXT("Yaw"), D::Type(S::PC_Real), TEXT("45") } });
	UUserDefinedStruct* Look = DrawStruct(TEXT("S_Look"), { { TEXT("Pitch"), D::Type(S::PC_Real) } });
	UUserDefinedStruct* Loot = DrawStruct(TEXT("S_Loot"), { { TEXT("Count"), D::Type(S::PC_Int) }, { TEXT("Icon"), D::Type(S::PC_Object, UTexture2D::StaticClass()) } });

	FFlowDrawing Sheet(TEXT("BP_Struck"), ASimulatedActor::StaticClass());
	FBlueprintActionDatabase::Get().RefreshAll(); // The editor does it for each as it's made, and a commandlet doesn't
	TArray<FString> Menu;
	for (const UUserDefinedStruct* One : { Damage, Aim })
	{
		if (const FBlueprintActionDatabase::FActionList* Actions = FBlueprintActionDatabase::Get().GetAllActions().Find(FObjectKey(One)))
		{
			for (const UBlueprintNodeSpawner* Action : *Actions)
			{
				if (Action->NodeClass == UK2Node_MatchEvent::StaticClass()) Menu.Add(Action->PrimeDefaultUiSpec(Sheet.Graph).MenuName.ToString());
			}
		}
	}
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      menu: %s"), *FString::Join(Menu, TEXT(", ")));
	Check(Menu.Contains(TEXT("On S_Damage (Simulated)")) && Menu.Contains(TEXT("On S_Damage (Local)")) && Menu.Contains(TEXT("Simulated Tick (S_Aim)")), TEXT("the graph's menu has a structure's events and its input, by its name"));

	for (const TCHAR* Name : { TEXT("Ticks"), TEXT("Hurt"), TEXT("Here") }) Sheet.Variable(Name, D::Type(S::PC_Int));
	Sheet.Variable(TEXT("Reason"), D::Type(S::PC_String));
	Sheet.Variable(TEXT("Turned"), D::Type(S::PC_Real));
	Sheet.Blueprint->NewVariables[FBlueprintEditorUtils::FindNewVariableIndex(Sheet.Blueprint, TEXT("Here"))].PropertyFlags |= CPF_Transient;
	Sheet.Compile();
	const auto Make = [](FDrawing& On, UUserDefinedStruct* Struct) { return On.Add<UK2Node_MakeStruct>([Struct](UK2Node_MakeStruct* Node) { Node->StructType = Struct; }); };
	const auto Hear = [](FDrawing& On, UUserDefinedStruct* Struct, EMatchHeard Hears, bool bLocal)
	{
		UK2Node_MatchEvent* Node = On.Add<UK2Node_MatchEvent>([=](UK2Node_MatchEvent* Is)
		{
			Is->Hears = Hears;
			Is->Event = Struct;
			Is->bLocal = bLocal;
			Is->bWithOwner = Hears == EMatchHeard::Input;
		});
		GetDefault<S>()->SplitPin(FDrawing::Pin(Node, Hears == EMatchHeard::Input ? TEXT("Input") : TEXT("Event"), EGPD_Output));
		return Node;
	};
	const auto Adds = [&](const TCHAR* Name, UEdGraphNode* From) // Name += its Amount
	{
		UEdGraphNode* Sum = Sheet.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
		Sheet.Wire(Sheet.Get(Name), Name, Sum, TEXT("A"));
		Sheet.Wire(From, *(TEXT("Event_") + KeptName(Damage, TEXT("Amount"))), Sum, TEXT("B"));
		Sheet.From(From);
		Sheet.Wire(Sum, TEXT("ReturnValue"), Sheet.Do(Sheet.Set(Name)), Name);
	};

	// Two sent to itself: one filled in, then one as the structure starts
	Sheet.From(Sheet.Event(TEXT("SimulatedTick")));
	Sheet.Grow(TEXT("Ticks"));
	UEdGraphNode* const First = Sheet.When(TEXT("Ticks"), 2);
	UEdGraphNode* const Filled = Make(Sheet, Damage);
	Sheet.Say(Filled, *KeptName(Damage, TEXT("Amount")), TEXT("7"));
	Sheet.Say(Filled, *KeptName(Damage, TEXT("Why")), TEXT("sword"));
	Sheet.Wire(Filled, TEXT("S_Damage"), Sheet.Do(Sheet.Call(UPurrMatchNodes::StaticClass(), TEXT("MatchSendTo"))), TEXT("Event"));
	Sheet.From(First, TEXT("else"));
	Sheet.When(TEXT("Ticks"), 4);
	Sheet.Wire(Make(Sheet, Damage), TEXT("S_Damage"), Sheet.Do(Sheet.Call(UPurrMatchNodes::StaticClass(), TEXT("MatchSendTo"))), TEXT("Event"));
	UEdGraphNode* const InMatch = Hear(Sheet, Damage, EMatchHeard::Event, false);
	Adds(TEXT("Hurt"), InMatch);
	Sheet.Wire(InMatch, *(TEXT("Event_") + KeptName(Damage, TEXT("Why"))), Sheet.Do(Sheet.Set(TEXT("Reason"))), TEXT("Reason"));
	Adds(TEXT("Here"), Hear(Sheet, Damage, EMatchHeard::Event, true));
	// The input: the event graph sets it, and the tick that has it reads it
	UEdGraphNode* const Joined = Sheet.Event(TEXT("OnPlayerJoined")); // Whose it is, or no tick has an input
	Sheet.From(Joined);
	Sheet.Wire(Joined, TEXT("Player"), Sheet.Do(Sheet.Call(ASimulatedActor::StaticClass(), TEXT("GiveOwnership"))), TEXT("Player"));
	UEdGraphNode* const Tick = Hear(Sheet, Aim, EMatchHeard::Input, false);
	Sheet.From(Tick);
	Sheet.Wire(Tick, *(TEXT("Input_") + KeptName(Aim, TEXT("Yaw"))), Sheet.Do(Sheet.Set(TEXT("Turned"))), TEXT("Turned"));
	Sheet.Custom(TEXT("Press"));
	UEdGraphNode* const Aims = Make(Sheet, Aim);
	Sheet.Say(Aims, *KeptName(Aim, TEXT("Yaw")), TEXT("3"));
	Sheet.Wire(Aims, TEXT("S_Aim"), Sheet.Do(Sheet.Call(UPurrInputNodes::StaticClass(), TEXT("SetInput"))), TEXT("Input"));

	AActor* const A = World->SpawnActor<AActor>(Sheet.Compile(), FVector::ZeroVector, FRotator::ZeroRotator);
	bool bRuns;
	{
		const FListens Log;
		bRuns = FPurrBuild::Build(World) && Match->Start(FString());
		if (!bRuns) UE_LOG(LogTemp, Display, TEXT("PURR_TEST      said: %s"), *Log.Said);
	}
	Check(bRuns, TEXT("a Blueprint whose events and input are structures made in the editor builds"));
	const auto Frames = [Match](int32 Count)
	{
		for (int32 i = 0; i < Count; i++) Match->Advance(1.0f / 60.0f);
	};
	Frames(20);
	const FString Reason = *A->GetClass()->FindPropertyByName(TEXT("Reason"))->ContainerPtrToValuePtr<FString>(A);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      hurt %d by '%s', %d here, turned %f"), Read<int32>(A, TEXT("Hurt")), *Reason, Read<int32>(A, TEXT("Here")), Read<double>(A, TEXT("Turned")));
	Check(Read<int32>(A, TEXT("Hurt")) == 12 && Reason == TEXT("fell"), TEXT("the match hears them, the second as the structure starts"));
	Check(Read<int32>(A, TEXT("Here")) == 12, TEXT("and so does this machine"));
	Check(Read<double>(A, TEXT("Turned")) == 45, TEXT("an input that isn't set is as its structure starts"));
	A->ProcessEvent(A->FindFunctionChecked(TEXT("Press")), nullptr);
	Frames(10);
	Check(Read<double>(A, TEXT("Turned")) == 3, TEXT("and Set Input reaches the Simulated Tick that has it"));
	Match->Stop();
	A->Destroy();

	// Another graph's input, beside the first: each is set on its own
	FFlowDrawing Zoom(TEXT("BP_Zoomer"), ASimulatedActor::StaticClass());
	Zoom.Variable(TEXT("Tilted"), D::Type(S::PC_Real));
	Zoom.Compile();
	UEdGraphNode* const Came = Zoom.Event(TEXT("OnPlayerJoined"));
	Zoom.From(Came);
	Zoom.Wire(Came, TEXT("Player"), Zoom.Do(Zoom.Call(ASimulatedActor::StaticClass(), TEXT("GiveOwnership"))), TEXT("Player"));
	UEdGraphNode* const Looks = Hear(Zoom, Look, EMatchHeard::Input, false);
	Zoom.From(Looks);
	Zoom.Wire(Looks, *(TEXT("Input_") + KeptName(Look, TEXT("Pitch"))), Zoom.Do(Zoom.Set(TEXT("Tilted"))), TEXT("Tilted"));
	Zoom.Custom(TEXT("Press"));
	UEdGraphNode* const Up = Make(Zoom, Look);
	Zoom.Say(Up, *KeptName(Look, TEXT("Pitch")), TEXT("8"));
	Zoom.Wire(Up, TEXT("S_Look"), Zoom.Do(Zoom.Call(UPurrInputNodes::StaticClass(), TEXT("SetInput"))), TEXT("Input"));
	AActor* const Turner = World->SpawnActor<AActor>(Sheet.Blueprint->GeneratedClass, FVector::ZeroVector, FRotator::ZeroRotator);
	AActor* const Zoomer = World->SpawnActor<AActor>(Zoom.Compile(), FVector::ZeroVector, FRotator::ZeroRotator);
	{
		const FListens Log;
		bRuns = FPurrBuild::Build(World) && Match->Start(FString());
		if (!bRuns) UE_LOG(LogTemp, Display, TEXT("PURR_TEST      said: %s"), *Log.Said);
	}
	Check(bRuns, TEXT("a game whose graphs take an input each builds"));
	Frames(10);
	Turner->ProcessEvent(Turner->FindFunctionChecked(TEXT("Press")), nullptr);
	Frames(10);
	Check(Read<double>(Turner, TEXT("Turned")) == 3 && Read<double>(Zoomer, TEXT("Tilted")) == 0, TEXT("the first is set, and the second is as it starts"));
	Zoomer->ProcessEvent(Zoomer->FindFunctionChecked(TEXT("Press")), nullptr);
	Frames(10);
	Check(Read<double>(Zoomer, TEXT("Tilted")) == 8 && Read<double>(Turner, TEXT("Turned")) == 3, TEXT("then the second, and the first stays as it was set"));
	Match->Stop();
	Zoomer->Destroy();
	Turner->Destroy();

	// What the match can't have of one: said on the node
	const auto Refuses = [&](const TCHAR* Name, UUserDefinedStruct* Struct, EMatchHeard Hears, const TCHAR* Says, const TCHAR* What)
	{
		FDrawing Wrong(Name, ASimulatedActor::StaticClass());
		FBlueprintEditorUtils::AddMemberVariable(Wrong.Blueprint, TEXT("Heard"), D::Type(S::PC_Boolean));
		Wrong.Compile();
		UK2Node_MatchEvent* const Node = Hear(Wrong, Struct, Hears, false);
		Wrong.Then(Node, Wrong.Set(TEXT("Heard"))); // One with nothing wired is no event of the match's
		AActor* const B = World->SpawnActor<AActor>(Wrong.Compile(), FVector::ZeroVector, FRotator::ZeroRotator);
		FString Said;
		{
			const FListens Log;
			Said = FPurrBuild::Build(World) ? TEXT("nothing, it was built") : Log.Said;
		}
		Check(Said.Contains(Says) && Node->bHasCompilerMessage && Node->ErrorMsg.Contains(Says), What);
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      said: %s"), *Said);
		B->Destroy();
	};
	Refuses(TEXT("BP_Looter"), Loot, EMatchHeard::Event, TEXT("Icon"), TEXT("an event with what only Unreal has says which member it is"));
}
