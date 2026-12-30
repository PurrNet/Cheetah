// Interfaces drawn in Blueprints: a Blueprint Interface's event, its functions with one output and with two, an event that's a
// view call, what a child Blueprint overrides of its parent's, and a C++ interface a Blueprint answers. Held to what Unreal's
// own run of the same graphs does

#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "K2Node_CallParentFunction.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_FunctionResult.h"
#include "K2Node_GetArrayItem.h"
#include "K2Node_MatchViewCall.h"
#include "K2Node_MakeArray.h"
#include "K2Node_Message.h"
#include "K2Node_Self.h"
#include "K2Node_VariableSetRef.h"
#include "Kismet/GameplayStatics.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"
#include "interfaces/Damageable.h"

namespace
{
	using FPins = TArray<TPair<const TCHAR*, FEdGraphPinType>>;

	template <typename T>
	T* NodeIn(const UEdGraph* Graph)
	{
		TArray<T*> Has;
		Graph->GetNodesOfClass(Has);
		check(Has.Num());
		return Has[0];
	}

	// A function of an interface's, or of a class's own
	UEdGraph* Declare(FDrawing& In, const TCHAR* Name, const FPins& Takes, const FPins& Gives)
	{
		UEdGraph* Graph = FBlueprintEditorUtils::CreateNewGraph(In.Blueprint, Name, UEdGraph::StaticClass(), S::StaticClass());
		FBlueprintEditorUtils::AddFunctionGraph<UFunction>(In.Blueprint, Graph, true, nullptr);
		UK2Node_FunctionEntry* Entry = NodeIn<UK2Node_FunctionEntry>(Graph);
		for (const auto& One : Takes) Entry->CreateUserDefinedPin(One.Key, One.Value, EGPD_Output);
		UK2Node_FunctionResult* Result = Gives.Num() ? FBlueprintEditorUtils::FindOrCreateFunctionResultNode(Entry) : nullptr;
		for (const auto& One : Gives) Result->CreateUserDefinedPin(One.Key, One.Value, EGPD_Input);
		return Graph;
	}

	/** A Blueprint that answers to interfaces. */
	struct FAnswering : FFlowDrawing
	{
		UEdGraph* const Events;

		FAnswering(const TCHAR* Name, UClass* Of, UClass* Face = nullptr) : FFlowDrawing(Name, Of), Events(Graph)
		{
			if (Face)
			{
				FBlueprintEditorUtils::ImplementNewInterface(Blueprint, Face->GetClassPathName());
			}
		}

		// An interface's event, drawn from there
		UEdGraphNode* Answer(const TCHAR* Name, UClass* Of)
		{
			Graph = Events;
			UK2Node_Event* Event = Add<UK2Node_Event>([Name, Of](UK2Node_Event* Node)
			{
				Node->EventReference.SetExternalMember(Name, Of);
				Node->bOverrideFunction = true;
			});
			From(Event);
			return Event;
		}

		// A function of its own, of its interface's or, with a parent, the parent's, drawn from where it begins
		UK2Node_FunctionEntry* Function(const TCHAR* Name, UClass* Parent = nullptr)
		{
			if (Parent)
			{
				Graph = FBlueprintEditorUtils::CreateNewGraph(Blueprint, Name, UEdGraph::StaticClass(), S::StaticClass());
				FBlueprintEditorUtils::AddFunctionGraph<UClass>(Blueprint, Graph, false, Parent);
			}
			else
			{
				TArray<UEdGraph*> All;
				Blueprint->GetAllGraphs(All);
				UEdGraph** Its = All.FindByPredicate([Name](const UEdGraph* One) { return One->GetName() == Name; });
				check(Its);
				Graph = *Its;
			}
			UK2Node_FunctionEntry* Entry = NodeIn<UK2Node_FunctionEntry>(Graph);
			Entry->FindPinChecked(S::PN_Then)->BreakAllPinLinks();
			From(Entry);
			return Entry;
		}

		void Returns(UEdGraphNode* Of, const TCHAR* Pin, const TCHAR* As)
		{
			Wire(Of, Pin, NodeIn<UK2Node_FunctionResult>(Graph), As);
		}
		void Return() { Then(Last, NodeIn<UK2Node_FunctionResult>(Graph), Out); }

		UEdGraphNode* Super(const TCHAR* Name)
		{
			const UFunction* Its = Blueprint->ParentClass->FindFunctionByName(Name);
			return Do(this->Add<UK2Node_CallParentFunction>([Its](UK2Node_CallParentFunction* Node) { Node->SetFromFunction(Its); }));
		}

		UEdGraphNode* Message(const TCHAR* Name, UClass* Face)
		{
			return Do(this->Add<UK2Node_Message>([Name, Face](UK2Node_Message* Node) { Node->SetFromFunction(Face->FindFunctionByName(Name)); }));
		}

		UEdGraphNode* Op(const TCHAR* Name, UEdGraphNode* A, const TCHAR* Of, UEdGraphNode* B, const TCHAR* By)
		{
			UEdGraphNode* Node = Call(UKismetMathLibrary::StaticClass(), Name);
			Wire(A, Of, Node, TEXT("A"));
			Wire(B, By, Node, TEXT("B"));
			return Node;
		}
		UEdGraphNode* Op(const TCHAR* Name, UEdGraphNode* A, const TCHAR* Of, const TCHAR* B)
		{
			UEdGraphNode* Node = Call(UKismetMathLibrary::StaticClass(), Name);
			Wire(A, Of, Node, TEXT("A"));
			Say(Node, TEXT("B"), B);
			return Node;
		}

		void Note(UEdGraphNode* From, const TCHAR* Pin) // At the end of Said
		{
			UEdGraphNode* Adds = Array(TEXT("Array_Add"));
			Wire(Get(TEXT("Said")), TEXT("Said"), Adds, TEXT("TargetArray"));
			Wire(From, Pin, Adds, TEXT("NewItem"));
			Do(Adds);
		}
		void NoteWhether(UEdGraphNode* From, const TCHAR* Pin)
		{
			UEdGraphNode* Is = Call(UKismetMathLibrary::StaticClass(), TEXT("Conv_BoolToInt"));
			Wire(From, Pin, Is, TEXT("InBool"));
			Note(Is, TEXT("ReturnValue"));
		}
	};

	struct FAnswered
	{
		AActor *Till, *Small, *Soldier, *Plain, *Caller;

		FAnswered(UWorld* World, UClass* TillIs, UClass* SmallIs, UClass* SoldierIs, UClass* CallerIs)
			: Till(World->SpawnActor<AActor>(TillIs)), Small(World->SpawnActor<AActor>(SmallIs)), Soldier(World->SpawnActor<AActor>(SoldierIs))
			, Plain(World->SpawnActor<ABrawler>()), Caller(World->SpawnActor<AActor>(CallerIs))
		{
			const FArrayProperty* Things = CastFieldChecked<FArrayProperty>(CallerIs->FindPropertyByName(TEXT("Things")));
			*Things->ContainerPtrToValuePtr<TArray<TObjectPtr<AActor>>>(Caller) = { Till, Small, Soldier, Plain, nullptr };
			const FObjectProperty* Known = CastFieldChecked<FObjectProperty>(CallerIs->FindPropertyByName(TEXT("Known")));
			Known->SetObjectPropertyValue_InContainer(Caller, Small);
		}
		FString Its() const
		{
			const FArrayProperty* Said = CastFieldChecked<FArrayProperty>(Caller->GetClass()->FindPropertyByName(TEXT("Said")));
			return FString::JoinBy(*Said->ContainerPtrToValuePtr<TArray<int32>>(Caller), TEXT(" "), [](int32 One) { return FString::FromInt(One); })
				+ FString::Printf(TEXT(" and %d %d %d, shown %d %d"), Read<int32>(Till, TEXT("Hits")), Read<int32>(Small, TEXT("Hits")), Read<int32>(Soldier, TEXT("Healed")), Read<int32>(Till, TEXT("Shown")), Read<int32>(Small, TEXT("Shown")));
		}
		void Leave()
		{
			for (AActor* One : { Till, Small, Soldier, Plain, Caller }) One->Destroy();
		}
	};
}

void CheckAnswers(UPurrMatch* Match, UWorld* World)
{
	using D = FDrawing;
	const FEdGraphPinType Int = D::Type(S::PC_Int), Bool = D::Type(S::PC_Boolean);
	FDrawing Face(TEXT("BPI_Answers"), UInterface::StaticClass(), BPTYPE_Interface);
	Declare(Face, TEXT("Strike"), { { TEXT("Amount"), Int } }, {});
	Declare(Face, TEXT("Worth"), { { TEXT("bSold"), Bool } }, { { TEXT("Is"), Int } });
	Declare(Face, TEXT("Look Inside"), { { TEXT("Times"), Int } }, { { TEXT("Open"), Bool }, { TEXT("Width"), Int } });
	Declare(Face, TEXT("Flash"), { { TEXT("Times"), Int } }, {});
	Declare(Face, TEXT("Nudge"), { { TEXT("By"), Int } }, {});
	Declare(Face, TEXT("Wrap"), { { TEXT("Paper"), D::Type(S::PC_Object, UObject::StaticClass()) } }, {}); // Which the match can't take, and only its call is refused
	UClass* const Answers = Face.Compile();

	FAnswering Till(TEXT("BP_Till"), ASimulatedActor::StaticClass(), Answers);
	for (const TCHAR* Name : { TEXT("Hits"), TEXT("Shown"), TEXT("Nudges") }) Till.Variable(Name, Int);
	for (const TCHAR* Name : { TEXT("Shown"), TEXT("Nudges") })
	{
		Till.Blueprint->NewVariables[FBlueprintEditorUtils::FindNewVariableIndex(Till.Blueprint, Name)].PropertyFlags |= CPF_Transient;
	}
	Declare(Till, TEXT("Bump"), {}, {});
	Till.Compile();
	auto Adds = [](FAnswering& To, const TCHAR* Name, UEdGraphNode* By, const TCHAR* Pin) { To.Keep(Name, To.Op(TEXT("Add_IntInt"), To.Get(Name), Name, By, Pin)); };
	Till.Function(TEXT("Bump"));
	Till.Grow(TEXT("Hits"));
	UEdGraphNode* Begins = Till.Answer(TEXT("Strike"), Answers);
	Till.Do(Till.Add<UK2Node_CallFunction>([](UK2Node_CallFunction* Node) { Node->FunctionReference.SetSelfMember(TEXT("Bump")); }));
	Adds(Till, TEXT("Hits"), Begins, TEXT("Amount"));
	Begins = Till.Answer(TEXT("Flash"), Answers);
	Till.Do(Till.Add<UK2Node_MatchViewCall>([](UK2Node_MatchViewCall*) {}));
	Adds(Till, TEXT("Shown"), Begins, TEXT("Times"));
	Begins = Till.Answer(TEXT("Nudge"), Answers); // Only this machine's graph calls it
	Adds(Till, TEXT("Nudges"), Begins, TEXT("By"));
	Till.Function(TEXT("Worth"));
	Till.Returns(Till.Op(TEXT("Multiply_IntInt"), Till.Get(TEXT("Hits")), TEXT("Hits"), TEXT("2")), TEXT("ReturnValue"), TEXT("Is"));
	Till.Return();
	Begins = Till.Function(TEXT("Look Inside"));
	Till.Returns(Till.Op(TEXT("Greater_IntInt"), Till.Get(TEXT("Hits")), TEXT("Hits"), TEXT("9")), TEXT("ReturnValue"), TEXT("Open"));
	Till.Returns(Till.Op(TEXT("Add_IntInt"), Till.Get(TEXT("Hits")), TEXT("Hits"), Begins, TEXT("Times")), TEXT("ReturnValue"), TEXT("Width"));
	Till.Return();
	UClass* const TillIs = Till.Compile();

	// Its child does what it does, and more
	FAnswering Small(TEXT("BP_SmallTill"), TillIs);
	Begins = Small.Answer(TEXT("Strike"), TillIs);
	Small.Wire(Begins, TEXT("Amount"), Small.Super(TEXT("Strike")), TEXT("Amount"));
	Small.Keep(TEXT("Hits"), Small.Op(TEXT("Add_IntInt"), Small.Get(TEXT("Hits")), TEXT("Hits"), TEXT("10")));
	Small.Function(TEXT("Bump"), TillIs);
	Small.Super(TEXT("Bump"));
	Small.Keep(TEXT("Hits"), Small.Op(TEXT("Add_IntInt"), Small.Get(TEXT("Hits")), TEXT("Hits"), TEXT("5")));
	Begins = Small.Function(TEXT("Worth"), TillIs);
	UEdGraphNode* Its = Small.Super(TEXT("Worth"));
	Small.Wire(Begins, TEXT("bSold"), Its, TEXT("bSold"));
	Small.Returns(Small.Op(TEXT("Add_IntInt"), Its, TEXT("Is"), TEXT("1")), TEXT("ReturnValue"), TEXT("Is"));
	Small.Return();
	UClass* const SmallIs = Small.Compile();

	// C++'s interface, answered by a Blueprint of a class that hasn't it
	FAnswering Soldier(TEXT("BP_Soldier"), ABrawler::StaticClass(), UDamageable::StaticClass());
	Soldier.Variable(TEXT("Healed"), Int);
	Soldier.Compile();
	Begins = Soldier.Answer(TEXT("Mend"), UDamageable::StaticClass());
	Adds(Soldier, TEXT("Healed"), Begins, TEXT("By"));
	Soldier.Function(TEXT("Worth"));
	Soldier.Returns(Soldier.Get(TEXT("Healed")), TEXT("Healed"), TEXT("ReturnValue"));
	Soldier.Return();
	UClass* const SoldierIs = Soldier.Compile();

	FAnswering Caller(TEXT("BP_Teller"), ASimulatedActor::StaticClass());
	Caller.Variable(TEXT("Ticks"), Int);
	Caller.Variable(TEXT("Said"), D::Type(S::PC_Int, nullptr, EPinContainerType::Array));
	Caller.Variable(TEXT("Things"), D::Type(S::PC_Object, ASimulatedActor::StaticClass(), EPinContainerType::Array));
	Caller.Variable(TEXT("Known"), D::Type(S::PC_Object, TillIs));
	Caller.Variable(TEXT("Its"), D::Type(S::PC_Interface, Answers));
	Caller.Compile();
	Caller.From(Caller.Event(TEXT("SimulatedTick")));
	Caller.Grow(TEXT("Ticks"));
	constexpr int32 Ticks = 4;
	UEdGraphNode* If = Caller.Add<UK2Node_IfThenElse>([](UK2Node_IfThenElse*) {});
	Caller.Wire(Caller.Op(TEXT("LessEqual_IntInt"), Caller.Get(TEXT("Ticks")), TEXT("Ticks"), *FString::FromInt(Ticks)), TEXT("ReturnValue"), If, TEXT("Condition"));
	Caller.Do(If);

	// Each is asked all of it, whether or not it answers
	UEdGraphNode* Each = Caller.Macro(TEXT("ForEachLoop"));
	Caller.Wire(Caller.Get(TEXT("Things")), TEXT("Things"), Each, TEXT("Array"));
	Caller.Then(If, Each, TEXT("then"), TEXT("Exec"));
	Caller.From(Each, TEXT("LoopBody"));
	auto Ask = [&Caller](const TCHAR* Name, UClass* Of, UEdGraphNode* Whom, const TCHAR* Pin)
	{
		UEdGraphNode* Node = Caller.Message(Name, Of);
		Caller.Wire(Whom, Pin, Node, TEXT("self"));
		return Node;
	};
	const TCHAR* const Element = TEXT("Array Element");
	UEdGraphNode* Node = Ask(TEXT("Strike"), Answers, Each, Element);
	Caller.Wire(Caller.Get(TEXT("Ticks")), TEXT("Ticks"), Node, TEXT("Amount"));
	Caller.Note(Ask(TEXT("Worth"), Answers, Each, Element), TEXT("Is"));
	Node = Ask(TEXT("Look Inside"), Answers, Each, Element);
	Caller.Wire(Caller.Get(TEXT("Ticks")), TEXT("Ticks"), Node, TEXT("Times"));
	Caller.Note(Node, TEXT("Width"));
	Caller.NoteWhether(Node, TEXT("Open"));
	Node = Caller.Call(UKismetSystemLibrary::StaticClass(), TEXT("DoesImplementInterface"));
	Caller.Wire(Each, Element, Node, TEXT("TestObject"));
	D::Choose(Node, TEXT("Interface"), Answers);
	Caller.NoteWhether(Node, TEXT("ReturnValue"));
	D::Say(Ask(TEXT("Flash"), Answers, Each, Element), TEXT("Times"), TEXT("2"));
	Caller.Wire(Caller.Get(TEXT("Ticks")), TEXT("Ticks"), Ask(TEXT("Mend"), UDamageable::StaticClass(), Each, Element), TEXT("By"));
	Caller.Note(Ask(TEXT("Worth"), UDamageable::StaticClass(), Each, Element), TEXT("ReturnValue"));

	// Then one by what a cast gives, kept in a variable of the interface, all there are, and one by its own class
	Caller.From(Each, TEXT("Completed"));
	UEdGraphNode* First = Caller.Add<UK2Node_GetArrayItem>([](UK2Node_GetArrayItem*) {});
	Caller.Wire(Caller.Get(TEXT("Things")), TEXT("Things"), First, TEXT("Array"));
	UK2Node_DynamicCast* Cast = Caller.Add<UK2Node_DynamicCast>([Answers](UK2Node_DynamicCast* Is) { Is->TargetType = Answers; });
	Caller.Wire(First, TEXT("Output"), Cast, *Cast->GetCastSourcePin()->PinName.ToString());
	Caller.Do(Cast);
	Caller.Wire(Cast, *Cast->GetCastResultPin()->PinName.ToString(), Caller.Do(Caller.Set(TEXT("Its"))), TEXT("Its"));
	Node = Caller.Do(Caller.Call(Answers, TEXT("Strike")));
	Caller.Wire(Caller.Get(TEXT("Its")), TEXT("Its"), Node, TEXT("self"));
	D::Say(Node, TEXT("Amount"), TEXT("3"));
	Node = Caller.Do(Caller.Call(Answers, TEXT("Worth")));
	Caller.Wire(Caller.Get(TEXT("Its")), TEXT("Its"), Node, TEXT("self"));
	Caller.Note(Node, TEXT("Is"));
	Node = Caller.Do(Caller.Call(UGameplayStatics::StaticClass(), TEXT("GetAllActorsWithInterface")));
	D::Choose(Node, TEXT("Interface"), Answers);
	UEdGraphNode* Count = Caller.Array(TEXT("Array_Length"));
	Caller.Wire(Node, TEXT("OutActors"), Count, TEXT("TargetArray"));
	Caller.Note(Count, TEXT("ReturnValue"));
	Node = Caller.Do(Caller.Call(TillIs, TEXT("Strike")));
	Caller.Wire(Caller.Get(TEXT("Known")), TEXT("Known"), Node, TEXT("self"));
	D::Say(Node, TEXT("Amount"), TEXT("1"));
	UClass* const CallerIs = Caller.Compile();

	FAnswered Own(World, TillIs, SmallIs, SoldierIs, CallerIs);
	for (int32 Tick = 0; Tick <= Ticks; Tick++)
	{
		Own.Caller->ProcessEvent(Own.Caller->FindFunctionChecked(TEXT("SimulatedTick")), nullptr);
	}
	const FString Unreals = Own.Its();
	Own.Leave();
	FAnswered In(World, TillIs, SmallIs, SoldierIs, CallerIs);
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("Blueprints that answer to interfaces build"));
	for (int32 Frame = 0; Frame < 120; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	const FString Said = In.Its();
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s"), *Said);
	if (Said != Unreals)
	{
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      and Unreal's %s"), *Unreals);
	}
	Check(Said == Unreals && Said.Len() > 100, TEXT("and do in the match what they do in Unreal"));
	const FInterfaceProperty* Kept = CastFieldChecked<FInterfaceProperty>(CallerIs->FindPropertyByName(TEXT("Its")));
	Check(Kept->GetPropertyValuePtr_InContainer(In.Caller)->GetObject() == In.Till, TEXT("a variable of the interface shows the Actor the match has in it"));
	Match->Stop();
	In.Leave();

	// Two of one Actor that answer to the same one
	UClass* const PlateIs = FAnswering(TEXT("BP_Plate"), USimulatedComponent::StaticClass(), Answers).Compile();
	{
		AActor* Tells = World->SpawnActor<AActor>(CallerIs);
		AActor* Both = World->SpawnActor<AActor>(TillIs);
		UActorComponent* Plate = NewObject<UActorComponent>(Both, PlateIs, TEXT("Plate"));
		Plate->CreationMethod = EComponentCreationMethod::Instance;
		Both->AddInstanceComponent(Plate);
		Plate->RegisterComponent();
		const FListens Log;
		const bool bTwice = FPurrBuild::Build(World);
		if (bTwice || !Log.Said.Contains(TEXT("both implement BPI_Answers"))) UE_LOG(LogTemp, Display, TEXT("PURR_TEST      said: %s"), *Log.Said);
		Check(!bTwice && Log.Said.Contains(TEXT("both implement BPI_Answers")), TEXT("a Blueprint and a component of its that both answer to one Blueprint Interface are said"));
		Tells->Destroy();
		Both->Destroy();
	}

	// This machine's Event Tick may ask what changes nothing, and what is this machine's
	Caller.From(Caller.EventTick());
	auto AskFirst = [&Caller, &Ask, Answers](const TCHAR* Name)
	{
		UEdGraphNode* Item = Caller.Add<UK2Node_GetArrayItem>([](UK2Node_GetArrayItem*) {});
		Caller.Wire(Caller.Get(TEXT("Things")), TEXT("Things"), Item, TEXT("Array"));
		return Ask(Name, Answers, Item, TEXT("Output"));
	};
	UEdGraphNode* const Reads = AskFirst(TEXT("Worth"));
	UEdGraphNode* const Nudges = AskFirst(TEXT("Nudge"));
	UEdGraphNode* const Strikes = AskFirst(TEXT("Strike"));
	AActor* Asks = World->SpawnActor<AActor>(Caller.Compile());
	AActor* Asked = World->SpawnActor<AActor>(TillIs);
	bool bBuilt = FPurrBuild::Build(World);
	Check(!bBuilt && Strikes->ErrorMsg.Contains(TEXT("what Strike changes is the match's")), *FString::Printf(TEXT("a Message of this machine's that changes the match is refused: %s"), *Strikes->ErrorMsg));
	Check(!Reads->bHasCompilerMessage && !Nudges->bHasCompilerMessage, TEXT("...and not one that reads, or whose event is this machine's"));
	Asks->Destroy();
	Asked->Destroy();

	// What the match can't take is said on the node that asks it
	FAnswering Wrapper(TEXT("BP_Wrapper"), ASimulatedActor::StaticClass());
	Wrapper.Variable(TEXT("Mine"), Int);
	Wrapper.Blueprint->NewVariables[FBlueprintEditorUtils::FindNewVariableIndex(Wrapper.Blueprint, TEXT("Mine"))].PropertyFlags |= CPF_Transient;
	Wrapper.Variable(TEXT("Anyone"), D::Type(S::PC_Object, AActor::StaticClass()));
	Wrapper.Variable(TEXT("Picture"), D::Type(S::PC_Object, UTexture2D::StaticClass()));
	Wrapper.Compile();
	Wrapper.From(Wrapper.Event(TEXT("SimulatedTick")));
	UEdGraphNode* Wraps = Wrapper.Message(TEXT("Wrap"), Answers);
	Wrapper.Wire(Wrapper.Call(AActor::StaticClass(), TEXT("GetOwner")), TEXT("ReturnValue"), Wraps, TEXT("self"));
	UEdGraphNode* const Mine = Wrapper.Get(TEXT("Mine"));
	UEdGraphNode* const Anyone = Wrapper.Get(TEXT("Anyone"));
	UEdGraphNode* const Picture = Wrapper.Do(Wrapper.Set(TEXT("Picture")));
	Node = Wrapper.Message(TEXT("Strike"), Answers);
	Wrapper.Wire(Anyone, TEXT("Anyone"), Node, TEXT("self"));
	Wrapper.Wire(Mine, TEXT("Mine"), Node, TEXT("Amount"));
	AActor* Actor = World->SpawnActor<AActor>(Wrapper.Compile());
	bBuilt = FPurrBuild::Build(World);
	Check(!bBuilt && Wraps->ErrorMsg.Contains(TEXT("The match can't take its 'Paper'")), *FString::Printf(TEXT("an interface's function that takes what the match has none of is refused: %s"), *Wraps->ErrorMsg));
	Check(Mine->ErrorMsg.Contains(TEXT("untick Transient")), *FString::Printf(TEXT("a variable this machine keeps is said, by what makes it so: %s"), *Mine->ErrorMsg));
	Check(!Anyone->bHasCompilerMessage, *FString::Printf(TEXT("...and one of the type Actor isn't, as the match has what it points at: %s"), *Anyone->ErrorMsg));
	Check(Picture->ErrorMsg.Contains(TEXT("a type only Unreal has")), *FString::Printf(TEXT("...and one of a type the match has none of: %s"), *Picture->ErrorMsg));
	Actor->Destroy();
}

// Functions with Pass-by-Reference inputs, given a variable, one of an array's items, a function's own local, what they were
// given themselves, and copies: called by a Blueprint, by its child's override, in a library and through an interface
void CheckReferences(UPurrMatch* Match, UWorld* World)
{
	using D = FDrawing;
	const FEdGraphPinType Int = D::Type(S::PC_Int), Ints = D::Type(S::PC_Int, nullptr, EPinContainerType::Array);
	FEdGraphPinType IntRef = Int, IntsRef = Ints;
	IntRef.bIsReference = IntsRef.bIsReference = true;

	// void Put(int32[]& Bag, int32 Item) adds it, in a library
	FDrawing Library(TEXT("BP_BagRules"), UBlueprintFunctionLibrary::StaticClass(), BPTYPE_FunctionLibrary);
	Library.Graph = Declare(Library, TEXT("Put"), { { TEXT("Bag"), IntsRef }, { TEXT("Item"), Int } }, {});
	auto Adds = [](FDrawing& To, UEdGraphNode* Bag, UEdGraphNode* Item)
	{
		UEdGraphNode* Node = To.Array(TEXT("Array_Add"));
		To.Wire(Bag, TEXT("Bag"), Node, TEXT("TargetArray"));
		if (Item) To.Wire(Item, TEXT("Item"), Node, TEXT("NewItem"));
		else To.Say(Node, TEXT("NewItem"), TEXT("50"));
		return Node;
	};
	UEdGraphNode* Begins = NodeIn<UK2Node_FunctionEntry>(Library.Graph);
	Library.Then(Begins, Adds(Library, Begins, Begins));
	UClass* const Rules = Library.Compile();

	FDrawing Face(TEXT("BPI_Bags"), UInterface::StaticClass(), BPTYPE_Interface);
	Declare(Face, TEXT("Stuff"), { { TEXT("Bag"), IntsRef } }, { { TEXT("Has"), Int } });
	Declare(Face, TEXT("Spill"), { { TEXT("Bag"), IntsRef } }, {}); // Answered by an event, which has a copy
	UClass* const Bags = Face.Compile();

	FAnswering Keeper(TEXT("BP_Keeper"), ASimulatedActor::StaticClass(), Bags);
	for (const TCHAR* Name : { TEXT("Ticks"), TEXT("Count"), TEXT("Shown") }) Keeper.Variable(Name, Int);
	for (const TCHAR* Name : { TEXT("Items"), TEXT("Said") }) Keeper.Variable(Name, Ints);
	Keeper.Compile();
	Declare(Keeper, TEXT("AddItem"), { { TEXT("Bag"), IntsRef }, { TEXT("Item"), Int } }, {});
	Declare(Keeper, TEXT("Raise"), { { TEXT("Of"), IntRef }, { TEXT("By"), Int } }, {});
	Declare(Keeper, TEXT("AddTwice"), { { TEXT("Bag"), IntsRef } }, {});
	Declare(Keeper, TEXT("Unticked"), { { TEXT("Bag"), Ints } }, { { TEXT("Has"), Int } }); // Which Unreal gives by reference too, as every array
	NodeIn<UK2Node_FunctionEntry>(Declare(Keeper, TEXT("Reads"), { { TEXT("Bag"), IntsRef }, { TEXT("Others"), Ints } }, { { TEXT("Has"), Int } }))->SetExtraFlags(FUNC_BlueprintPure);
	UEdGraph* const Tally = Declare(Keeper, TEXT("Tally"), {}, { { TEXT("Has"), Int } });
	FBlueprintEditorUtils::AddLocalVariable(Keeper.Blueprint, Tally, TEXT("Mine"), Ints);
	Keeper.Compile();
	auto Length = [](FDrawing& In, UEdGraphNode* Of, const TCHAR* Pin)
	{
		UEdGraphNode* Node = In.Array(TEXT("Array_Length"));
		In.Wire(Of, Pin, Node, TEXT("TargetArray"));
		return Node;
	};
	auto Own = [](FAnswering& In, const TCHAR* Name)
	{
		return In.Do(In.Add<UK2Node_CallFunction>([Name](UK2Node_CallFunction* Node) { Node->FunctionReference.SetSelfMember(Name); }));
	};
	auto Raises = [](FAnswering& In, const TCHAR* Name, UClass* Parent) // Of += By
	{
		UEdGraphNode* Entry = In.Function(Name, Parent);
		if (Parent)
		{
			UEdGraphNode* Super = In.Super(Name);
			In.Wire(Entry, TEXT("Of"), Super, TEXT("Of"));
			In.Wire(Entry, TEXT("By"), Super, TEXT("By"));
		}
		UK2Node_VariableSetRef* Sets = In.Add<UK2Node_VariableSetRef>([](UK2Node_VariableSetRef*) {});
		In.Wire(Entry, TEXT("Of"), Sets, *Sets->GetTargetPin()->PinName.ToString());
		In.Wire(In.Op(TEXT("Add_IntInt"), Entry, TEXT("Of"), Entry, TEXT("By")), TEXT("ReturnValue"), Sets, *Sets->GetValuePin()->PinName.ToString());
		In.Do(Sets);
	};
	Begins = Keeper.Function(TEXT("AddItem"));
	Keeper.Do(Adds(Keeper, Begins, Begins));
	Raises(Keeper, TEXT("Raise"), nullptr);
	Begins = Keeper.Function(TEXT("AddTwice"));
	for (const TCHAR* Item : { TEXT("7"), TEXT("8") })
	{
		UEdGraphNode* Node = Own(Keeper, TEXT("AddItem"));
		Keeper.Wire(Begins, TEXT("Bag"), Node, TEXT("Bag"));
		D::Say(Node, TEXT("Item"), Item);
	}
	Begins = Keeper.Function(TEXT("Reads"));
	UEdGraphNode* Lengths = Keeper.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
	Keeper.Wire(Length(Keeper, Begins, TEXT("Bag")), TEXT("ReturnValue"), Lengths, TEXT("A"));
	Keeper.Wire(Length(Keeper, Begins, TEXT("Others")), TEXT("ReturnValue"), Lengths, TEXT("B"));
	Keeper.Returns(Lengths, TEXT("ReturnValue"), TEXT("Has"));
	Keeper.Return();
	Begins = Keeper.Function(TEXT("Unticked"));
	Keeper.Wire(Begins, TEXT("Bag"), Own(Keeper, TEXT("AddTwice")), TEXT("Bag"));
	Keeper.Returns(Length(Keeper, Begins, TEXT("Bag")), TEXT("ReturnValue"), TEXT("Has"));
	Keeper.Return();
	Keeper.Function(TEXT("Tally"));
	auto Local = [&]
	{
		const FGuid Guid = FBlueprintEditorUtils::FindLocalVariableGuidByName(Keeper.Blueprint, Tally, TEXT("Mine"));
		return Keeper.Add<UK2Node_VariableGet>([&](UK2Node_VariableGet* Node) { Node->VariableReference.SetLocalMember(TEXT("Mine"), Tally->GetName(), Guid); });
	};
	for (int32 i = 0; i < 2; i++) Keeper.Wire(Local(), TEXT("Mine"), Own(Keeper, TEXT("AddTwice")), TEXT("Bag"));
	Keeper.Returns(Length(Keeper, Local(), TEXT("Mine")), TEXT("ReturnValue"), TEXT("Has"));
	Keeper.Return();
	Begins = Keeper.Function(TEXT("Stuff"));
	Keeper.Do(Adds(Keeper, Begins, nullptr));
	Keeper.Returns(Length(Keeper, Begins, TEXT("Bag")), TEXT("ReturnValue"), TEXT("Has"));
	Keeper.Return();
	Keeper.Graph = Keeper.Events;
	Keeper.Compile();

	Keeper.From(Keeper.Event(TEXT("SimulatedTick")));
	Keeper.Grow(TEXT("Ticks"));
	constexpr int32 Ticks = 3;
	UEdGraphNode* If = Keeper.Add<UK2Node_IfThenElse>([](UK2Node_IfThenElse*) {});
	Keeper.Wire(Keeper.Op(TEXT("LessEqual_IntInt"), Keeper.Get(TEXT("Ticks")), TEXT("Ticks"), *FString::FromInt(Ticks)), TEXT("ReturnValue"), If, TEXT("Condition"));
	Keeper.Do(If);
	auto Give = [&](UEdGraphNode* Node, const TCHAR* Name, const TCHAR* Pin) { Keeper.Wire(Keeper.Get(Name), Name, Node, Pin); return Node; };
	UEdGraphNode* Node = Give(Own(Keeper, TEXT("AddItem")), TEXT("Items"), TEXT("Bag"));
	Keeper.Wire(Keeper.Get(TEXT("Ticks")), TEXT("Ticks"), Node, TEXT("Item"));
	Give(Own(Keeper, TEXT("AddTwice")), TEXT("Items"), TEXT("Bag"));
	D::Say(Give(Own(Keeper, TEXT("Raise")), TEXT("Count"), TEXT("Of")), TEXT("By"), TEXT("5"));
	UEdGraphNode* Item = Keeper.Add<UK2Node_GetArrayItem>([](UK2Node_GetArrayItem*) {}); // By reference
	Give(Item, TEXT("Items"), TEXT("Array"));
	Node = Own(Keeper, TEXT("Raise"));
	Keeper.Wire(Item, TEXT("Output"), Node, TEXT("Of"));
	D::Say(Node, TEXT("By"), TEXT("100"));
	Keeper.Note(Give(Own(Keeper, TEXT("Unticked")), TEXT("Items"), TEXT("Bag")), TEXT("Has"));
	Keeper.Note(Own(Keeper, TEXT("Tally")), TEXT("Has"));
	D::Say(Give(Keeper.Do(Keeper.Call(Rules, TEXT("Put"))), TEXT("Items"), TEXT("Bag")), TEXT("Item"), TEXT("9"));
	Node = Keeper.Message(TEXT("Stuff"), Bags);
	Keeper.Wire(Keeper.Add<UK2Node_Self>([](UK2Node_Self*) {}), TEXT("self"), Node, TEXT("self"));
	Give(Node, TEXT("Items"), TEXT("Bag"));
	Keeper.Note(Node, TEXT("Has"));
	Node = Own(Keeper, TEXT("Raise")); // A copy, as nothing else has what a pure node gives
	Keeper.Wire(Length(Keeper, Keeper.Get(TEXT("Items")), TEXT("Items")), TEXT("ReturnValue"), Node, TEXT("Of"));
	Keeper.Wire(Keeper.Add<UK2Node_MakeArray>([](UK2Node_MakeArray*) {}), TEXT("Array"), Own(Keeper, TEXT("AddTwice")), TEXT("Bag"));
	Node = Keeper.Message(TEXT("Spill"), Bags);
	Keeper.Wire(Keeper.Add<UK2Node_Self>([](UK2Node_Self*) {}), TEXT("self"), Node, TEXT("self"));
	Give(Node, TEXT("Items"), TEXT("Bag"));
	Keeper.Do(Adds(Keeper, Keeper.Answer(TEXT("Spill"), Bags), nullptr));
	// One that only reads what it's given may be asked by this machine's Event Tick
	Keeper.Blueprint->NewVariables[FBlueprintEditorUtils::FindNewVariableIndex(Keeper.Blueprint, TEXT("Shown"))].PropertyFlags |= CPF_Transient;
	Keeper.From(Keeper.EventTick());
	Node = Give(Keeper.Add<UK2Node_CallFunction>([](UK2Node_CallFunction* One) { One->FunctionReference.SetSelfMember(TEXT("Reads")); }), TEXT("Items"), TEXT("Bag"));
	Keeper.Wire(Give(Node, TEXT("Said"), TEXT("Others")), TEXT("Has"), Keeper.Do(Keeper.Set(TEXT("Shown"))), TEXT("Shown"));
	UClass* const KeeperIs = Keeper.Compile();

	FAnswering Child(TEXT("BP_KeenKeeper"), KeeperIs);
	Raises(Child, TEXT("Raise"), KeeperIs); // Twice as much
	UClass* const ChildIs = Child.Compile();

	auto Its = [](const AActor* Of)
	{
		FString All = FString::FromInt(Read<int32>(Of, TEXT("Count")));
		for (const TCHAR* Name : { TEXT("Items"), TEXT("Said") })
		{
			const FArrayProperty* Has = CastFieldChecked<FArrayProperty>(Of->GetClass()->FindPropertyByName(Name));
			All += TEXT(" and ") + FString::JoinBy(*Has->ContainerPtrToValuePtr<TArray<int32>>(Of), TEXT(" "), [](int32 One) { return FString::FromInt(One); });
		}
		return All;
	};
	AActor* Actors[] = { World->SpawnActor<AActor>(KeeperIs), World->SpawnActor<AActor>(ChildIs) };
	FString Unreals[2];
	for (int32 i = 0; i < 2; i++)
	{
		for (int32 Tick = 0; Tick <= Ticks; Tick++) Actors[i]->ProcessEvent(Actors[i]->FindFunctionChecked(TEXT("SimulatedTick")), nullptr);
		Unreals[i] = Its(Actors[i]);
		Actors[i]->Destroy();
		Actors[i] = World->SpawnActor<AActor>(i ? ChildIs : KeeperIs);
	}
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("Blueprint functions with Pass-by-Reference inputs build"));
	for (int32 Frame = 0; Frame < 60; Frame++) Match->Advance(1 / 60.0f);
	for (int32 i = 0; i < 2; i++)
	{
		const FString Said = Its(Actors[i]);
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s"), *Said);
		if (Said != Unreals[i]) UE_LOG(LogTemp, Display, TEXT("PURR_TEST      and Unreal's %s"), *Unreals[i]);
		Check(Said == Unreals[i] && Said.StartsWith(i ? TEXT("30 and 601 7 8 7 8 9 50 ") : TEXT("15 and 301 7 8 7 8 9 50 ")), i ? TEXT("...and what a child's override changes") : TEXT("and change what they're given, as in Unreal"));
	}
	Match->Stop();
	for (AActor* One : Actors) One->Destroy();

	// An override that changes an array its parent only reads: said, as the caller's would stay as it was
	FAnswering Parent(TEXT("BP_Counter"), ASimulatedActor::StaticClass());
	Parent.Variable(TEXT("Items"), Ints);
	Parent.Compile();
	Declare(Parent, TEXT("Counts"), { { TEXT("Bag"), Ints } }, {});
	UClass* const ParentIs = Parent.Compile();
	FAnswering Changer(TEXT("BP_Changer"), ParentIs);
	Begins = Changer.Function(TEXT("Counts"), ParentIs);
	Changer.Do(Adds(Changer, Begins, nullptr));
	Changer.Graph = Changer.Events;
	Changer.From(Changer.Event(TEXT("SimulatedTick")));
	Node = Own(Changer, TEXT("Counts"));
	Changer.Wire(Changer.Get(TEXT("Items")), TEXT("Items"), Node, TEXT("Bag"));
	AActor* Wrong = World->SpawnActor<AActor>(Changer.Compile());
	const FListens Log;
	const bool bBuilt = FPurrBuild::Build(World);
	Check(!bBuilt && Log.Said.Contains(TEXT("tick Pass-by-Reference on 'Bag'")), *FString::Printf(TEXT("an override that changes an array its parent's doesn't is refused: %s"), *Log.Said));
	Wrong->Destroy();
}
