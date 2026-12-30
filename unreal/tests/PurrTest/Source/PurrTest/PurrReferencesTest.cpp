// Functions of a Blueprint with inputs by reference: what they set is the caller's own variable, an array's item, another
// Actor's, both of two that are one. Held to what Unreal's own run of the same graphs does

#include "Engine/World.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_FunctionResult.h"
#include "K2Node_GetArrayItem.h"
#include "K2Node_VariableSetRef.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"

namespace
{
	struct FLending : FFlowDrawing
	{
		UK2Node_FunctionEntry* Entry = nullptr;
		UEdGraph* const Events;

		FLending() : FFlowDrawing(TEXT("BP_Lending"), ASimulatedActor::StaticClass()), Events(Graph) {}

		// A function of its own, of ints and arrays of them by reference, drawn from where it begins
		void Function(const TCHAR* Name, TConstArrayView<TPair<const TCHAR*, FEdGraphPinType>> Takes, const TCHAR* Gives = nullptr)
		{
			Graph = FBlueprintEditorUtils::CreateNewGraph(Blueprint, Name, UEdGraph::StaticClass(), S::StaticClass());
			FBlueprintEditorUtils::AddFunctionGraph<UFunction>(Blueprint, Graph, true, nullptr);
			TArray<UK2Node_FunctionEntry*> Entries;
			Graph->GetNodesOfClass(Entries);
			Entry = Entries[0];
			for (const auto& One : Takes) Entry->CreateUserDefinedPin(One.Key, One.Value, EGPD_Output);
			if (Gives) FBlueprintEditorUtils::FindOrCreateFunctionResultNode(Entry)->CreateUserDefinedPin(Gives, FDrawing::Type(S::PC_Int), EGPD_Input);
			Entry->FindPinChecked(S::PN_Then)->BreakAllPinLinks();
			From(Entry);
		}
		void Returns(UEdGraphNode* Of, const TCHAR* Pin, const TCHAR* As)
		{
			UK2Node_FunctionResult* Result = FBlueprintEditorUtils::FindOrCreateFunctionResultNode(Entry);
			Wire(Of, Pin, Result, As);
			Then(Last, Result, Out);
		}

		UEdGraphNode* Sum(UEdGraphNode* A, const TCHAR* Of, const TCHAR* B)
		{
			UEdGraphNode* Node = Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
			Wire(A, Of, Node, TEXT("A"));
			Say(Node, TEXT("B"), B);
			return Node;
		}
		void SetsBy(const TCHAR* Input, UEdGraphNode* Gives, const TCHAR* Pin) // Set by-ref var, of an input of the function's
		{
			UEdGraphNode* Sets = this->Add<UK2Node_VariableSetRef>([](UK2Node_VariableSetRef*) {});
			Wire(Entry, Input, Sets, TEXT("Target"));
			Wire(Gives, Pin, Sets, TEXT("Value"));
			Do(Sets);
		}
		UEdGraphNode* Does(const TCHAR* Name, UEdGraphNode* On = nullptr, const TCHAR* Pin = nullptr)
		{
			UEdGraphNode* Node = this->Add<UK2Node_CallFunction>([this, Name](UK2Node_CallFunction* Is) { Is->SetFromFunction(Blueprint->SkeletonGeneratedClass->FindFunctionByName(Name)); });
			if (On) Wire(On, Pin, Node, TEXT("self"));
			return Do(Node);
		}
		UEdGraphNode* Item(const TCHAR* Index)
		{
			UEdGraphNode* Node = this->Add<UK2Node_GetArrayItem>([](UK2Node_GetArrayItem*) {});
			Wire(Get(TEXT("Ages")), TEXT("Ages"), Node, TEXT("Array"));
			Say(Node, TEXT("Dimension 1"), Index);
			return Node;
		}
		void Note(UEdGraphNode* Of, const TCHAR* Pin) // At the end of Said
		{
			UEdGraphNode* Adds = Array(TEXT("Array_Add"));
			Wire(Get(TEXT("Said")), TEXT("Said"), Adds, TEXT("TargetArray"));
			Wire(Of, Pin, Adds, TEXT("NewItem"));
			Do(Adds);
		}
		void NoteAll()
		{
			for (const TCHAR* Name : { TEXT("Hp"), TEXT("Mp") }) Note(Get(Name), Name);
			for (const TCHAR* Index : { TEXT("0"), TEXT("1") }) Note(Item(Index), TEXT("Output"));
			UEdGraphNode* Length = Array(TEXT("Array_Length"));
			Wire(Get(TEXT("Ages")), TEXT("Ages"), Length, TEXT("TargetArray"));
			Note(Length, TEXT("ReturnValue"));
		}
	};

	struct FLent
	{
		AActor *One, *Two;

		FLent(UWorld* World, UClass* Is) : One(World->SpawnActor<AActor>(Is)), Two(World->SpawnActor<AActor>(Is))
		{
			CastFieldChecked<FObjectProperty>(Is->FindPropertyByName(TEXT("Other")))->SetObjectPropertyValue_InContainer(One, Two);
		}
		FString Its() const
		{
			const FArrayProperty* Said = CastFieldChecked<FArrayProperty>(One->GetClass()->FindPropertyByName(TEXT("Said")));
			return FString::JoinBy(*Said->ContainerPtrToValuePtr<TArray<int32>>(One), TEXT(" "), [](int32 Is) { return FString::FromInt(Is); }) + FString::Printf(TEXT(" and %d"), Read<int32>(Two, TEXT("Hp")));
		}
		void Leave()
		{
			One->Destroy();
			Two->Destroy();
		}
	};
}

void CheckReferences(UPurrMatch* Match, UWorld* World)
{
	using D = FDrawing;
	const FEdGraphPinType Int = D::Type(S::PC_Int), Ints = D::Type(S::PC_Int, nullptr, EPinContainerType::Array);
	FEdGraphPinType Ref = Int, Refs = Ints;
	Ref.bIsReference = Refs.bIsReference = true;
	FLending On;
	for (const TCHAR* Name : { TEXT("Ticks"), TEXT("Hp"), TEXT("Mp") }) On.Variable(Name, Int);
	for (const TCHAR* Name : { TEXT("Ages"), TEXT("Said") }) On.Variable(Name, Ints);
	On.Variable(TEXT("Other"), D::Type(S::PC_Object, On.Compile()));

	On.Function(TEXT("Raise"), { { TEXT("Of"), Ref }, { TEXT("By"), Int } });
	UEdGraphNode* Sum = On.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
	On.Wire(On.Entry, TEXT("Of"), Sum, TEXT("A"));
	On.Wire(On.Entry, TEXT("By"), Sum, TEXT("B"));
	On.SetsBy(TEXT("Of"), Sum, TEXT("ReturnValue"));

	On.Function(TEXT("Both"), { { TEXT("A"), Ref }, { TEXT("B"), Ref } });
	On.SetsBy(TEXT("A"), On.Sum(On.Entry, TEXT("A"), TEXT("1")), TEXT("ReturnValue"));
	On.SetsBy(TEXT("B"), On.Sum(On.Entry, TEXT("B"), TEXT("10")), TEXT("ReturnValue"));
	On.Keep(TEXT("Mp"), On.Sum(On.Entry, TEXT("A"), TEXT("100")));

	On.Function(TEXT("Fill"), { { TEXT("List"), Refs }, { TEXT("With"), Int } });
	UEdGraphNode* Adds = On.Array(TEXT("Array_Add"));
	On.Wire(On.Entry, TEXT("List"), Adds, TEXT("TargetArray"));
	On.Wire(On.Entry, TEXT("With"), Adds, TEXT("NewItem"));
	On.Do(Adds);

	On.Function(TEXT("Take"), { { TEXT("Out Of"), Ref } }, TEXT("Left"));
	On.SetsBy(TEXT("Out Of"), On.Sum(On.Entry, TEXT("Out Of"), TEXT("-3")), TEXT("ReturnValue"));
	On.Keep(TEXT("Mp"), On.Sum(On.Get(TEXT("Hp")), TEXT("Hp"), TEXT("0"))); // Which may be the one it's handed
	On.Returns(On.Entry, TEXT("Out Of"), TEXT("Left"));

	On.Graph = On.Events;
	On.Compile();
	On.From(On.Event(TEXT("SimulatedTick")));
	On.Grow(TEXT("Ticks"));
	constexpr int32 Ticks = 3;
	UEdGraphNode* Early = On.Call(UKismetMathLibrary::StaticClass(), TEXT("LessEqual_IntInt"));
	On.Wire(On.Get(TEXT("Ticks")), TEXT("Ticks"), Early, TEXT("A"));
	D::Say(Early, TEXT("B"), *FString::FromInt(Ticks));
	UEdGraphNode* Knows = On.Call(UKismetSystemLibrary::StaticClass(), TEXT("IsValid"));
	On.Wire(On.Get(TEXT("Other")), TEXT("Other"), Knows, TEXT("Object"));
	UEdGraphNode* And = On.Call(UKismetMathLibrary::StaticClass(), TEXT("BooleanAND"));
	On.Wire(Early, TEXT("ReturnValue"), And, TEXT("A"));
	On.Wire(Knows, TEXT("ReturnValue"), And, TEXT("B"));
	UEdGraphNode* If = On.Add<UK2Node_IfThenElse>([](UK2Node_IfThenElse*) {});
	On.Wire(And, TEXT("ReturnValue"), If, TEXT("Condition"));
	On.Do(If);

	auto Raise = [&On](UEdGraphNode* Of, const TCHAR* Pin, const TCHAR* By)
	{
		UEdGraphNode* Node = On.Does(TEXT("Raise"));
		On.Wire(Of, Pin, Node, TEXT("Of"));
		D::Say(Node, TEXT("By"), By);
	};
	for (const TCHAR* With : { TEXT("20"), TEXT("30") })
	{
		UEdGraphNode* Fills = On.Does(TEXT("Fill"));
		On.Wire(On.Get(TEXT("Ages")), TEXT("Ages"), Fills, TEXT("List"));
		D::Say(Fills, TEXT("With"), With);
	}
	On.NoteAll();
	Raise(On.Get(TEXT("Hp")), TEXT("Hp"), TEXT("7"));
	Raise(On.Item(TEXT("1")), TEXT("Output"), TEXT("5"));
	On.NoteAll();
	Raise(On.Sum(On.Get(TEXT("Hp")), TEXT("Hp"), TEXT("1")), TEXT("ReturnValue"), TEXT("50")); // Nobody's
	On.NoteAll();
	UEdGraphNode* Two = On.Does(TEXT("Both"));
	for (const TCHAR* Pin : { TEXT("A"), TEXT("B") }) On.Wire(On.Get(TEXT("Hp")), TEXT("Hp"), Two, Pin);
	On.NoteAll();
	Two = On.Does(TEXT("Both"));
	for (const TCHAR* Pin : { TEXT("A"), TEXT("B") }) On.Wire(On.Item(TEXT("0")), TEXT("Output"), Two, Pin);
	On.NoteAll();
	UEdGraphNode* Takes = On.Does(TEXT("Take"));
	On.Wire(On.Get(TEXT("Hp")), TEXT("Hp"), Takes, TEXT("Out Of"));
	On.Note(Takes, TEXT("Left"));
	On.NoteAll();
	UEdGraphNode* Its = On.Add<UK2Node_VariableGet>([&On](UK2Node_VariableGet* Node) { Node->VariableReference.SetExternalMember(TEXT("Hp"), On.Blueprint->SkeletonGeneratedClass); });
	On.Wire(On.Get(TEXT("Other")), TEXT("Other"), Its, TEXT("self"));
	Raise(Its, TEXT("Hp"), TEXT("4")); // Another's variable, by this one's function
	Takes = On.Does(TEXT("Take"), On.Get(TEXT("Other")), TEXT("Other")); // This one's, by another's
	On.Wire(On.Get(TEXT("Hp")), TEXT("Hp"), Takes, TEXT("Out Of"));
	On.Note(Takes, TEXT("Left"));
	On.NoteAll();
	UClass* const Is = On.Compile();

	FLent Own(World, Is);
	for (int32 Tick = 0; Tick <= Ticks; Tick++)
	{
		for (AActor* Actor : { Own.One, Own.Two }) Actor->ProcessEvent(Actor->FindFunctionChecked(TEXT("SimulatedTick")), nullptr);
	}
	const FString Unreals = Own.Its();
	Own.Leave();
	FLent In(World, Is);
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a Blueprint whose functions take by reference builds"));
	for (int32 Frame = 0; Frame < 60; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	const FString Said = In.Its();
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s"), *Said);
	if (Said != Unreals)
	{
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      and Unreal's %s"), *Unreals);
	}
	Check(Said == Unreals && Said.Len() > 100, TEXT("what a function sets by reference is the caller's own, in the match as in Unreal"));
	Match->Stop();
	In.Leave();
}
