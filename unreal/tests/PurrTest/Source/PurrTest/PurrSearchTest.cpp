// What a graph reads of a loop after its Completed, and a function whose path comes to no Return Node, held to the same graph run
// by Blueprint's own virtual machine

#include "Engine/World.h"
#include "K2Node_ExecutionSequence.h"
#include "K2Node_ForEachElementInEnum.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_FunctionResult.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_SetForEach.h"
#include "Kismet/KismetStringLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"
#include "runs/Counter.h"

namespace
{
	const TCHAR* const Finds[] = { TEXT("Ticks"), TEXT("Rounds"), TEXT("BrokeAt"), TEXT("BrokeOn"), TEXT("LastAt"), TEXT("LastOn"), TEXT("NoneAt"), TEXT("PastAll"), TEXT("StoppedAt"), TEXT("BackAt"), TEXT("BackOn"),
		TEXT("NextPin"), TEXT("Outer"), TEXT("Kind"), TEXT("Good"), TEXT("Bad"), TEXT("Named") };

	/** Draws loops one after another. */
	struct FSearching : FFlowDrawing
	{
		using FFlowDrawing::FFlowDrawing;

		// A loop, and what's drawn next is its body's
		UEdGraphNode* Loop(const TCHAR* Name, const TCHAR* Over = nullptr)
		{
			UEdGraphNode* Node = Macro(Name);
			if (Over)
			{
				Wire(Get(Over), Over, Node, TEXT("Array"));
			}
			return Begin(Node);
		}
		UEdGraphNode* Begin(UEdGraphNode* Node)
		{
			UEdGraphPin* const* In = Node->Pins.FindByPredicate([](const UEdGraphPin* One) { return One->Direction == EGPD_Input && One->PinType.PinCategory == S::PC_Exec; });
			check(In);
			Then(Last, Node, Out, *Names.Add_GetRef((*In)->PinName.ToString()));
			From(Node, TEXT("LoopBody"));
			return Node;
		}
		// The rest of the body where `Gives` is over `Than`, and else the loop's Break
		void BreakOver(UEdGraphNode* Node, const TCHAR* Gives, const TCHAR* Than)
		{
			UEdGraphNode* More = Call(UKismetMathLibrary::StaticClass(), TEXT("Greater_IntInt"));
			Wire(Node, Gives, More, TEXT("A"));
			Say(More, TEXT("B"), Than);
			UEdGraphNode* If = Add<UK2Node_IfThenElse>([](UK2Node_IfThenElse*) {});
			Wire(More, TEXT("ReturnValue"), If, TEXT("Condition"));
			Do(If);
			Then(If, Node, TEXT("then"), TEXT("Break"));
		}
		void Put(const TCHAR* Name, UEdGraphNode* Node, const TCHAR* Gives)
		{
			Wire(Node, Gives, Do(Set(Name)), Name);
		}

		TArray<FString> Names = [] { TArray<FString> All; All.Reserve(64); return All; }(); // Out keeps a pointer to one
	};

	// `Of > 3 ? Of * 10`, and nothing wired where it isn't
	void GradeOf(FFlowDrawing& Draw, const TCHAR* Name, const FEdGraphPinType& Gives, const TCHAR* Says)
	{
		UEdGraph* const Events = Draw.Graph;
		Draw.Graph = FBlueprintEditorUtils::CreateNewGraph(Draw.Blueprint, Name, UEdGraph::StaticClass(), S::StaticClass());
		FBlueprintEditorUtils::AddFunctionGraph<UFunction>(Draw.Blueprint, Draw.Graph, true, nullptr);
		TArray<UK2Node_FunctionEntry*> Entry;
		Draw.Graph->GetNodesOfClass(Entry);
		Entry[0]->CreateUserDefinedPin(TEXT("Of"), FDrawing::Type(S::PC_Int), EGPD_Output);
		UK2Node_FunctionResult* Result = Draw.Add<UK2Node_FunctionResult>([](UK2Node_FunctionResult*) {});
		Result->CreateUserDefinedPin(TEXT("Points"), Gives, EGPD_Input);
		UEdGraphNode* More = Draw.Call(UKismetMathLibrary::StaticClass(), TEXT("Greater_IntInt"));
		Draw.Wire(Entry[0], TEXT("Of"), More, TEXT("A"));
		Draw.Say(More, TEXT("B"), TEXT("3"));
		UEdGraphNode* If = Draw.Add<UK2Node_IfThenElse>([](UK2Node_IfThenElse*) {});
		Draw.Wire(More, TEXT("ReturnValue"), If, TEXT("Condition"));
		Draw.Then(Entry[0], If);
		Draw.Then(If, Result);
		if (Says)
		{
			Draw.Say(Result, TEXT("Points"), Says);
		}
		else
		{
			UEdGraphNode* Times = Draw.Call(UKismetMathLibrary::StaticClass(), TEXT("Multiply_IntInt"));
			Draw.Wire(Entry[0], TEXT("Of"), Times, TEXT("A"));
			Draw.Say(Times, TEXT("B"), TEXT("10"));
			Draw.Wire(Times, TEXT("ReturnValue"), Result, TEXT("Points"));
		}
		Draw.Graph = Events;
	}
}

void CheckSearches(UPurrMatch* Match, UWorld* World)
{
	const FEdGraphPinType Int = FDrawing::Type(S::PC_Int);
	FSearching Draw(TEXT("BP_LoopsAfter"), ASimulatedActor::StaticClass());
	for (const TCHAR* Name : Finds)
	{
		Draw.Variable(Name, Int);
	}
	for (const TCHAR* Name : { TEXT("Items"), TEXT("Nothing") })
	{
		Draw.Variable(Name, FDrawing::Type(S::PC_Int, nullptr, EPinContainerType::Array));
	}
	Draw.Blueprint->NewVariables[FBlueprintEditorUtils::FindNewVariableIndex(Draw.Blueprint, TEXT("Items"))].DefaultValue = TEXT("(3,8,12,5)");
	Draw.Compile();
	GradeOf(Draw, TEXT("Grade"), Int, nullptr);
	GradeOf(Draw, TEXT("Name"), FDrawing::Type(S::PC_String), TEXT("good"));
	UClass* Class = Draw.Compile();

	Draw.From(Draw.Event(TEXT("SimulatedTick")));
	Draw.Grow(TEXT("Ticks"));
	// The first over 10, and what it is
	UEdGraphNode* Node = Draw.Loop(TEXT("ForEachLoopWithBreak"), TEXT("Items"));
	Draw.BreakOver(Node, TEXT("Array Element"), TEXT("10"));
	Draw.From(Node, TEXT("Completed"));
	Draw.Put(TEXT("BrokeAt"), Node, TEXT("Array Index"));
	Draw.Put(TEXT("BrokeOn"), Node, TEXT("Array Element"));
	// One that goes on to its end, its Index read in its body too
	Node = Draw.Loop(TEXT("ForEachLoop"), TEXT("Items"));
	Draw.Put(TEXT("Rounds"), Node, TEXT("Array Index"));
	Draw.From(Node, TEXT("Completed"));
	Draw.Put(TEXT("LastOn"), Node, TEXT("Array Element"));
	Draw.Put(TEXT("LastAt"), Node, TEXT("Array Index"));
	Node = Draw.Loop(TEXT("ForEachLoop"), TEXT("Nothing"));
	Draw.Grow(TEXT("Rounds"));
	Draw.From(Node, TEXT("Completed"));
	Draw.Put(TEXT("NoneAt"), Node, TEXT("Array Index"));
	Node = Draw.Loop(TEXT("ForLoop"));
	Draw.Say(Node, TEXT("FirstIndex"), TEXT("2"));
	Draw.Say(Node, TEXT("LastIndex"), TEXT("5"));
	Draw.Grow(TEXT("Rounds"));
	Draw.From(Node, TEXT("Completed"));
	Draw.Put(TEXT("PastAll"), Node, TEXT("Index"));
	Node = Draw.Loop(TEXT("ForLoopWithBreak"));
	Draw.Say(Node, TEXT("FirstIndex"), TEXT("0"));
	Draw.Say(Node, TEXT("LastIndex"), TEXT("9"));
	Draw.BreakOver(Node, TEXT("Index"), TEXT("6"));
	Draw.From(Node, TEXT("Completed"));
	Draw.Put(TEXT("StoppedAt"), Node, TEXT("Index"));
	Node = Draw.Loop(TEXT("ReverseForEachLoop"), TEXT("Items"));
	Draw.Grow(TEXT("Rounds"));
	Draw.From(Node, TEXT("Completed"));
	Draw.Put(TEXT("BackAt"), Node, TEXT("ArrayIndex"));
	Draw.Put(TEXT("BackOn"), Node, TEXT("ArrayElement"));
	// By a Sequence's next pin, with nothing at Completed, in the body of another loop that reads its own there
	UEdGraphNode* Outer = Draw.Loop(TEXT("ForLoop"));
	Draw.Say(Outer, TEXT("FirstIndex"), TEXT("1"));
	Draw.Say(Outer, TEXT("LastIndex"), TEXT("3"));
	UEdGraphNode* Both = Draw.Do(Draw.Add<UK2Node_ExecutionSequence>([](UK2Node_ExecutionSequence*) {}));
	Draw.From(Both, TEXT("then_0"));
	Node = Draw.Loop(TEXT("ForLoop"));
	Draw.Say(Node, TEXT("FirstIndex"), TEXT("0"));
	Draw.Wire(Outer, TEXT("Index"), Node, TEXT("LastIndex"));
	Draw.Put(TEXT("Rounds"), Node, TEXT("Index"));
	Draw.From(Both, TEXT("then_1"));
	Draw.Put(TEXT("NextPin"), Node, TEXT("Index"));
	Draw.From(Outer, TEXT("Completed"));
	Draw.Put(TEXT("Outer"), Outer, TEXT("Index"));
	// An enum's last entry
	Node = Draw.Begin(Draw.Add<UK2Node_ForEachElementInEnum>([](UK2Node_ForEachElementInEnum* Is) { Is->Enum = StaticEnum<EStep>(); }));
	Draw.Grow(TEXT("Rounds"));
	Draw.From(Node);
	UEdGraphNode* Number = Draw.Call(UKismetMathLibrary::StaticClass(), TEXT("Conv_ByteToInt"));
	Draw.Wire(Node, TEXT("EnumValue"), Number, TEXT("InByte"));
	Draw.Keep(TEXT("Kind"), Number);
	// A path with no Return Node gives the output's default
	for (const TCHAR* Of : { TEXT("5"), TEXT("1") })
	{
		Node = Draw.Do(Draw.Call(Class, TEXT("Grade")));
		Draw.Say(Node, TEXT("Of"), Of);
		Draw.Put(Of[0] == '5' ? TEXT("Good") : TEXT("Bad"), Node, TEXT("Points"));
	}
	Node = Draw.Do(Draw.Call(Class, TEXT("Name")));
	Draw.Say(Node, TEXT("Of"), TEXT("2"));
	UEdGraphNode* Long = Draw.Call(UKismetStringLibrary::StaticClass(), TEXT("Len"));
	Draw.Wire(Node, TEXT("Points"), Long, TEXT("S"));
	Draw.Keep(TEXT("Named"), Long);
	Class = Draw.Compile();

	const auto Values = [](const AActor* Actor)
	{
		FString Said;
		for (const TCHAR* Name : Finds)
		{
			Said += FString::Printf(TEXT("%s%s %d"), Said.IsEmpty() ? TEXT("") : TEXT(", "), Name, Name == Finds[0] ? 0 : Read<int32>(Actor, Name));
		}
		return Said;
	};
	AActor* Own = World->SpawnActor<AActor>(Class);
	Own->ProcessEvent(Own->FindFunctionChecked(TEXT("SimulatedTick")), nullptr);
	const FString Unreals = Values(Own);
	const bool bFound = Read<int32>(Own, TEXT("BrokeAt")) == 2 && Read<int32>(Own, TEXT("BrokeOn")) == 12 && Read<int32>(Own, TEXT("PastAll")) == 6 && Read<int32>(Own, TEXT("Good")) == 50 && Read<int32>(Own, TEXT("Bad")) == 0;
	Own->Destroy();
	AActor* Actor = World->SpawnActor<AActor>(Class);
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a graph that reads loops after their Completed, and calls functions with a path to no Return Node, builds"));
	for (int32 Frame = 0; Frame < 60 && Read<int32>(Actor, TEXT("Ticks")) < 3; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      the match has %s"), *Values(Actor));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      and Unreal    %s"), *Unreals);
	Check(bFound && Read<int32>(Actor, TEXT("Ticks")) >= 3 && Values(Actor) == Unreals, TEXT("...and has what Blueprint's own virtual machine gives"));
	Match->Stop();
	Actor->Destroy();

	// A set's loop has nothing there in Unreal either: the node says what to do
	FSearching Sets(TEXT("BP_LoopsAfterSet"), ASimulatedActor::StaticClass());
	Sets.Variable(TEXT("Found"), Int);
	Sets.Variable(TEXT("Marks"), FDrawing::Type(S::PC_Int, nullptr, EPinContainerType::Set));
	Sets.Compile();
	Sets.From(Sets.Event(TEXT("SimulatedTick")));
	UK2Node_SetForEach* Each = Sets.Add<UK2Node_SetForEach>([](UK2Node_SetForEach*) {});
	Sets.Wire(Sets.Get(TEXT("Marks")), TEXT("Marks"), Each, *Each->GetSetPin()->PinName.ToString());
	Sets.Then(Sets.Last, Each);
	Sets.From(Each, *Sets.Names.Add_GetRef(Each->GetCompletedPin()->PinName.ToString()));
	Sets.Put(TEXT("Found"), Each, *Each->GetValuePin()->PinName.ToString());
	Actor = World->SpawnActor<AActor>(Sets.Compile());
	Check(!FPurrBuild::Build(World) && Each->bHasCompilerMessage && Each->ErrorMsg.Contains(TEXT("is there while this loop's own body runs. Set a variable to it in the loop")),
		*FString::Printf(TEXT("a set's value read after its loop is refused on the loop, with what to do: %s"), *Each->ErrorMsg));
	Actor->Destroy();
}
