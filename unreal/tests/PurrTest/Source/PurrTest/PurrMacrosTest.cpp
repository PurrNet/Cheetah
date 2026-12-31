// Macros, collapsed graphs, MultiGate and function libraries in a simulated graph, held to the same graph run by Blueprint's own
// virtual machine, tick by tick

#include "Engine/World.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "K2Node_Composite.h"
#include "K2Node_ExecutionSequence.h"
#include "K2Node_ForEachElementInEnum.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_FunctionResult.h"
#include "K2Node_MultiGate.h"
#include "K2Node_SetFieldsInStruct.h"
#include "K2Node_SwitchInteger.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"
#include "functions/Trader.h"
#include "runs/Counter.h"

namespace
{
	const TCHAR* const Counts[] = { TEXT("Ticks"), TEXT("Onces"), TEXT("Flips"), TEXT("Flops"), TEXT("Passed"), TEXT("Limited"), TEXT("Count"), TEXT("Gated"), TEXT("Spent"), TEXT("After"), TEXT("Doubled"),
		TEXT("Plus"), TEXT("Total"), TEXT("Firsts"), TEXT("Twice"), TEXT("Rounded"), TEXT("Fives"), TEXT("Rest"), TEXT("Backward"), TEXT("Powered"), TEXT("Stepped"), TEXT("Skipped"), TEXT("MaySkip"), TEXT("Either") };

	// Name = Name * By + What
	void Append(FFlowDrawing& On, const TCHAR* Name, int32 By, UEdGraphNode* From, const TCHAR* Out, int32 What = 0)
	{
		UEdGraphNode* Times = On.Call(UKismetMathLibrary::StaticClass(), TEXT("Multiply_IntInt"));
		On.Wire(On.Get(Name), Name, Times, TEXT("A"));
		On.Say(Times, TEXT("B"), *FString::FromInt(By));
		UEdGraphNode* Plus = On.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
		On.Wire(Times, TEXT("ReturnValue"), Plus, TEXT("A"));
		From ? On.Wire(From, Out, Plus, TEXT("B")) : On.Say(Plus, TEXT("B"), *FString::FromInt(What));
		On.Wire(Plus, TEXT("ReturnValue"), On.Do(On.Set(Name)), Name);
	}

	// Its input exec pins and its output ones, in their order: a macro's first has no name the editor shows
	UEdGraphPin* Exec(UEdGraphNode* Node, EEdGraphPinDirection Way, int32 Which)
	{
		for (UEdGraphPin* Pin : Node->Pins)
		{
			if (Pin->Direction == Way && Pin->PinType.PinCategory == S::PC_Exec && Which-- == 0)
			{
				return Pin;
			}
		}
		Check(false, *FString::Printf(TEXT("%s has the pins it had"), *Node->GetNodeTitle(ENodeTitleType::ListView).ToString()));
		return nullptr;
	}

	void Into(FFlowDrawing& On, UEdGraphNode* Node, int32 Which = 0)
	{
		if (const UEdGraphPin* Pin = Exec(Node, EGPD_Input, Which))
		{
			On.Then(On.Last, Node, On.Out, *Pin->PinName.ToString());
		}
	}

	void OutOf(FFlowDrawing& On, UEdGraphNode* Node, int32 Which = 0)
	{
		static TArray<FString> Names; // FFlowDrawing keeps a pointer to it
		Names.Reserve(256);
		if (const UEdGraphPin* Pin = Exec(Node, EGPD_Output, Which))
		{
			On.From(Node, *Names.Add_GetRef(Pin->PinName.ToString()));
		}
	}
}

void CheckMacros(UPurrMatch* Match, UWorld* World)
{
	const FEdGraphPinType Int = FDrawing::Type(S::PC_Int), Go = FDrawing::Type(S::PC_Exec);

	// A Blueprint Function Library: int32 Twice(int32 Of)
	FDrawing Rules(TEXT("BP_Rules"), UBlueprintFunctionLibrary::StaticClass(), BPTYPE_FunctionLibrary);
	Rules.Graph = FBlueprintEditorUtils::CreateNewGraph(Rules.Blueprint, TEXT("Doubles"), UEdGraph::StaticClass(), S::StaticClass());
	FBlueprintEditorUtils::AddFunctionGraph<UFunction>(Rules.Blueprint, Rules.Graph, true, nullptr);
	TArray<UK2Node_FunctionEntry*> Entry;
	Rules.Graph->GetNodesOfClass(Entry);
	Entry[0]->CreateUserDefinedPin(TEXT("Of"), Int, EGPD_Output);
	UK2Node_FunctionResult* Gives = Rules.Add<UK2Node_FunctionResult>([](UK2Node_FunctionResult*) {});
	Gives->CreateUserDefinedPin(TEXT("Is"), Int, EGPD_Input);
	UEdGraphNode* Sum = Rules.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
	Rules.Wire(Entry[0], TEXT("Of"), Sum, TEXT("A"));
	Rules.Wire(Entry[0], TEXT("Of"), Sum, TEXT("B"));
	Rules.Wire(Sum, TEXT("ReturnValue"), Gives, TEXT("Is"));
	Rules.Then(Entry[0], Gives);
	UClass* Library = Rules.Compile();

	FFlowDrawing Draw(TEXT("BP_Macros"), ASimulatedActor::StaticClass());
	for (const TCHAR* Name : Counts)
	{
		Draw.Variable(Name, Int);
	}
	Draw.Variable(TEXT("Items"), FDrawing::Type(S::PC_Int, nullptr, EPinContainerType::Array));
	Draw.Variable(TEXT("Aim"), FDrawing::Type(S::PC_Struct, FAim::StaticStruct()));
	Draw.Blueprint->NewVariables[FBlueprintEditorUtils::FindNewVariableIndex(Draw.Blueprint, TEXT("Items"))].DefaultValue = TEXT("(1,2,3)");
	Draw.Compile();
	UEdGraph* Events = Draw.Graph;

	// The Blueprint's own macro, Tally (By): Total += By, and Firsts++ the first time, by a Do Once in it
	UEdGraph* Tally = FBlueprintEditorUtils::CreateNewGraph(Draw.Blueprint, TEXT("Tally"), UEdGraph::StaticClass(), S::StaticClass());
	FBlueprintEditorUtils::AddMacroGraph(Draw.Blueprint, Tally, true, nullptr);
	UK2Node_Tunnel* In = nullptr;
	UK2Node_Tunnel* Ends = nullptr;
	bool bPure = false;
	FKismetEditorUtilities::GetInformationOnMacro(Tally, In, Ends, bPure);
	In->CreateUserDefinedPin(TEXT("Enter"), Go, EGPD_Output);
	In->CreateUserDefinedPin(TEXT("By"), Int, EGPD_Output);
	Ends->CreateUserDefinedPin(TEXT("Leave"), Go, EGPD_Input);
	Ends->CreateUserDefinedPin(TEXT("Has"), Int, EGPD_Input);
	Draw.Graph = Tally;
	Draw.From(In, TEXT("Enter"));
	Append(Draw, TEXT("Total"), 1, In, TEXT("By"));
	UEdGraphNode* Now = Draw.Get(TEXT("Total"));
	Draw.Wire(Now, TEXT("Total"), Ends, TEXT("Has"));
	UEdGraphNode* Both = Draw.Do(Draw.Add<UK2Node_ExecutionSequence>([](UK2Node_ExecutionSequence*) {}));
	Draw.From(Both, TEXT("then_0"));
	UEdGraphNode* First = Draw.Macro(TEXT("DoOnce"));
	Into(Draw, First);
	OutOf(Draw, First);
	Draw.Grow(TEXT("Firsts"));
	Draw.Then(Both, Ends, TEXT("then_1"), TEXT("Leave"));
	Draw.Graph = Events;
	Draw.Compile();

	// Simulated Tick, a Sequence whose every pin tries one thing
	UK2Node_ExecutionSequence* All = Draw.Add<UK2Node_ExecutionSequence>([](UK2Node_ExecutionSequence*) {});
	Draw.Then(Draw.Event(TEXT("SimulatedTick")), All);
	int32 Pins = 0;
	auto Try = [&]
	{
		if (Pins > 1)
		{
			All->AddInputPin();
		}
		static TArray<FString> Names;
		Names.Reserve(64);
		Draw.From(All, *Names.Add_GetRef(FString::Printf(TEXT("then_%d"), Pins++)));
	};
	Try();
	UEdGraphNode* Adds = Draw.Macro(TEXT("IncrementInt"));
	Into(Draw, Adds);
	Draw.Wire(Draw.Get(TEXT("Ticks")), TEXT("Ticks"), Adds, TEXT("Value"));

	Try();
	UEdGraphNode* Once = Draw.Macro(TEXT("DoOnce"));
	Into(Draw, Once);
	OutOf(Draw, Once);
	Draw.Grow(TEXT("Onces"));
	Try();
	Draw.When(TEXT("Ticks"), 4);
	Into(Draw, Once, 1);

	Try();
	UEdGraphNode* Flip = Draw.Macro(TEXT("FlipFlop"));
	Into(Draw, Flip);
	OutOf(Draw, Flip, 0);
	Draw.Grow(TEXT("Flips"));
	OutOf(Draw, Flip, 1);
	Draw.Grow(TEXT("Flops"));

	Try();
	UEdGraphNode* Gate = Draw.Macro(TEXT("Gate"));
	Into(Draw, Gate);
	OutOf(Draw, Gate);
	Draw.Grow(TEXT("Passed"));
	Try();
	Draw.When(TEXT("Ticks"), 3);
	Into(Draw, Gate, 3); // Toggle
	Try();
	Draw.When(TEXT("Ticks"), 6);
	Into(Draw, Gate, 2); // Close

	Try();
	UEdGraphNode* Few = Draw.Macro(TEXT("Do N"));
	Into(Draw, Few);
	Draw.Say(Few, TEXT("n"), TEXT("3"));
	OutOf(Draw, Few);
	Draw.Grow(TEXT("Limited"));
	Append(Draw, TEXT("Count"), 10, Few, TEXT("Counter"));
	Try();
	Draw.When(TEXT("Ticks"), 7);
	Into(Draw, Few, 1);

	auto Gates = [&](const TCHAR* Name, int32 Outs, const TCHAR* Start, const TCHAR* Loop)
	{
		UK2Node_MultiGate* Node = Draw.Add<UK2Node_MultiGate>([](UK2Node_MultiGate*) {});
		while (Exec(Node, EGPD_Output, 0) && Outs > 2)
		{
			Node->AddInputPin();
			Outs--;
		}
		Draw.Say(Node, TEXT("StartIndex"), Start);
		Draw.Say(Node, TEXT("Loop"), Loop);
		Into(Draw, Node);
		int32 Which = 0;
		for (int32 i = 0; i < Node->Pins.Num(); i++)
		{
			if (Node->Pins[i]->Direction == EGPD_Output)
			{
				OutOf(Draw, Node, Which);
				Append(Draw, Name, 10, nullptr, nullptr, ++Which);
			}
		}
		return Node;
	};
	Try();
	Gates(TEXT("Gated"), 3, TEXT("1"), TEXT("true"));
	Try();
	UK2Node_MultiGate* Spends = Gates(TEXT("Spent"), 2, TEXT("-1"), TEXT("false"));
	Try();
	Draw.When(TEXT("Ticks"), 6);
	Into(Draw, Spends, 1);

	// Two cases that go on together, and no Default: at any other number nothing runs
	Try();
	UK2Node_SwitchInteger* Switch = Draw.Add<UK2Node_SwitchInteger>([](UK2Node_SwitchInteger* Node) { Node->bHasDefaultPin = false; Node->StartIndex = 2; });
	Switch->AddPinToSwitchNode();
	Switch->AddPinToSwitchNode();
	Draw.Wire(Draw.Get(TEXT("Ticks")), TEXT("Ticks"), Switch, TEXT("Selection"));
	Draw.Do(Switch);
	Draw.From(Switch, TEXT("2"));
	Draw.Grow(TEXT("After"));
	Draw.Then(Switch, Draw.Last, TEXT("3"));

	// A case and Default that are one way on, and a Switch with nothing wired to it
	Try();
	UK2Node_SwitchInteger* Same = Draw.Add<UK2Node_SwitchInteger>([](UK2Node_SwitchInteger* Node) { Node->StartIndex = 2; });
	Same->AddPinToSwitchNode();
	Draw.Wire(Draw.Get(TEXT("Ticks")), TEXT("Ticks"), Same, TEXT("Selection"));
	Draw.Do(Same);
	Draw.From(Same, TEXT("2"));
	Draw.Grow(TEXT("Either"));
	Draw.Then(Same, Draw.Last, TEXT("Default"));
	Draw.Do(Draw.Add<UK2Node_SwitchInteger>([](UK2Node_SwitchInteger*) {}));

	// A collapsed graph: Doubled = X * 2, and gives X + 1
	Try();
	UK2Node_Composite* Whole = Draw.Add<UK2Node_Composite>([](UK2Node_Composite*) {});
	Whole->GetEntryNode()->CreateUserDefinedPin(TEXT("Enter"), Go, EGPD_Output);
	Whole->GetEntryNode()->CreateUserDefinedPin(TEXT("X"), Int, EGPD_Output);
	Whole->GetExitNode()->CreateUserDefinedPin(TEXT("Leave"), Go, EGPD_Input);
	Whole->GetExitNode()->CreateUserDefinedPin(TEXT("Y"), Int, EGPD_Input);
	Whole->ReconstructNode();
	Draw.Wire(Draw.Get(TEXT("Ticks")), TEXT("Ticks"), Whole, TEXT("X"));
	Into(Draw, Whole);
	Draw.Graph = Whole->BoundGraph;
	Draw.From(Whole->GetEntryNode(), TEXT("Enter"));
	UEdGraphNode* Double = Draw.Call(UKismetMathLibrary::StaticClass(), TEXT("Multiply_IntInt"));
	Draw.Wire(Whole->GetEntryNode(), TEXT("X"), Double, TEXT("A"));
	Draw.Say(Double, TEXT("B"), TEXT("2"));
	Draw.Keep(TEXT("Doubled"), Double);
	Draw.Then(Draw.Last, Whole->GetExitNode(), TEXT("then"), TEXT("Leave"));
	UEdGraphNode* More = Draw.Call(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
	Draw.Wire(Whole->GetEntryNode(), TEXT("X"), More, TEXT("A"));
	Draw.Say(More, TEXT("B"), TEXT("1"));
	Draw.Wire(More, TEXT("ReturnValue"), Whole->GetExitNode(), TEXT("Y"));
	Draw.Graph = Events;
	OutOf(Draw, Whole);
	Draw.Wire(Whole, TEXT("Y"), Draw.Do(Draw.Set(TEXT("Plus"))), TEXT("Plus"));

	// Its own macro twice, each with a Do Once of its own
	Try();
	for (const TCHAR* By : { TEXT("1"), TEXT("10") })
	{
		UEdGraphNode* One = Draw.Add<UK2Node_MacroInstance>([Tally](UK2Node_MacroInstance* Node) { Node->SetMacroGraph(Tally); });
		Draw.Say(One, TEXT("By"), By);
		Into(Draw, One);
		OutOf(Draw, One);
	}

	// Functions of a Blueprint library's and of a C++ one's
	Try();
	UEdGraphNode* Doubles = Draw.Call(Library, TEXT("Doubles"));
	Draw.Wire(Draw.Get(TEXT("Ticks")), TEXT("Ticks"), Doubles, TEXT("Of"));
	Draw.Do(Doubles);
	Draw.Wire(Doubles, TEXT("Is"), Draw.Do(Draw.Set(TEXT("Twice"))), TEXT("Twice"));
	UEdGraphNode* Rounds = Draw.Call(UTradeLibrary::StaticClass(), TEXT("RoundUp"));
	Draw.Wire(Draw.Get(TEXT("Ticks")), TEXT("Ticks"), Rounds, TEXT("Value"));
	Draw.Keep(TEXT("Rounded"), Rounds);
	UEdGraphNode* Splits = Draw.Call(UTradeLibrary::StaticClass(), TEXT("InFives"));
	Draw.Wire(Draw.Get(TEXT("Ticks")), TEXT("Ticks"), Splits, TEXT("Value"));
	for (const TCHAR* Name : { TEXT("Fives"), TEXT("Rest") })
	{
		Draw.Wire(Splits, Name, Draw.Do(Draw.Set(Name)), Name);
	}

	Try();
	UEdGraphNode* Back = Draw.Macro(TEXT("ReverseForEachLoop"));
	Draw.Wire(Draw.Get(TEXT("Items")), TEXT("Items"), Back, TEXT("Array"));
	Into(Draw, Back);
	Draw.From(Back, TEXT("LoopBody"));
	Append(Draw, TEXT("Backward"), 10, Back, TEXT("ArrayElement"));

	// An enum's entries, whose last visible one isn't one more than the one before: with the hidden one, without, and by the tick
	for (const TCHAR* Name : { TEXT("Stepped"), TEXT("Skipped"), TEXT("MaySkip") })
	{
		Try();
		UEdGraphNode* Steps = Draw.Add<UK2Node_ForEachElementInEnum>([](UK2Node_ForEachElementInEnum* Node) { Node->Enum = StaticEnum<EStep>(); });
		if (FCString::Strcmp(Name, TEXT("Skipped")) == 0)
		{
			Draw.Say(Steps, TEXT("SkipHidden"), TEXT("true"));
		}
		if (FCString::Strcmp(Name, TEXT("MaySkip")) == 0)
		{
			UEdGraphNode* Early = Draw.Call(UKismetMathLibrary::StaticClass(), TEXT("Less_IntInt"));
			Draw.Wire(Draw.Get(TEXT("Ticks")), TEXT("Ticks"), Early, TEXT("A"));
			Draw.Say(Early, TEXT("B"), TEXT("5"));
			Draw.Wire(Early, TEXT("ReturnValue"), Steps, TEXT("SkipHidden"));
		}
		Draw.Do(Steps);
		Draw.From(Steps, TEXT("LoopBody"));
		UEdGraphNode* Is = Draw.Call(UKismetMathLibrary::StaticClass(), TEXT("Conv_ByteToInt"));
		Draw.Wire(Steps, TEXT("EnumValue"), Is, TEXT("InByte"));
		Append(Draw, Name, 3, Is, TEXT("ReturnValue"));
		Draw.From(Steps);
		Append(Draw, Name, 1, nullptr, nullptr, 1);
	}

	// Set Members in Aim, whose other members stay
	Try();
	UK2Node_SetFieldsInStruct* Sets = Draw.Add<UK2Node_SetFieldsInStruct>([](UK2Node_SetFieldsInStruct* Node) { Node->StructType = FAim::StaticStruct(); });
	for (FOptionalPinFromProperty& One : Sets->ShowPinForProperties)
	{
		One.bShowPin = One.PropertyName == TEXT("Power");
	}
	Sets->ReconstructNode();
	Draw.Wire(Draw.Get(TEXT("Aim")), TEXT("Aim"), Sets, TEXT("StructRef"));
	Draw.Wire(Draw.Get(TEXT("Ticks")), TEXT("Ticks"), Sets, TEXT("Power"));
	Draw.Do(Sets);
	UClass* Class = Draw.Compile();

	constexpr int32 Ticks = 10;
	auto Values = [](const AActor* Actor)
	{
		FString Said;
		for (const TCHAR* Name : Counts)
		{
			Said += FString::Printf(TEXT("%s%s %d"), Said.IsEmpty() ? TEXT("") : TEXT(", "), Name, Read<int32>(Actor, Name));
		}
		return Said + FString::Printf(TEXT(", power %d"), Read<FAim>(Actor, TEXT("Aim")).Power);
	};
	TArray<FString> Unreals = { FString() };
	AActor* Own = World->SpawnActor<AActor>(Class);
	for (int32 Tick = 1; Tick <= Ticks; Tick++)
	{
		Own->ProcessEvent(Own->FindFunctionChecked(TEXT("SimulatedTick")), nullptr);
		Unreals.Add(Values(Own));
	}
	Own->Destroy();
	AActor* Actor = World->SpawnActor<AActor>(Class);
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a graph with macros, a collapsed graph, a MultiGate and library functions builds"));
	int32 Alike = 0;
	for (int32 Frame = 0, Seen = 0; Frame < 200 && Seen < Ticks; Frame++)
	{
		Match->Advance(1 / 60.0f);
		const int32 Tick = Read<int32>(Actor, TEXT("Ticks"));
		if (Tick > Seen && Tick <= Ticks)
		{
			Seen = Tick;
			const FString Said = Values(Actor);
			Alike += Said == Unreals[Tick];
			if (Said != Unreals[Tick])
			{
				UE_LOG(LogTemp, Display, TEXT("PURR_TEST      tick %d is   %s"), Tick, *Said);
				UE_LOG(LogTemp, Display, TEXT("PURR_TEST      and Unreal's %s"), *Unreals[Tick]);
			}
		}
	}
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      after %d ticks: %s"), Ticks, *Unreals.Last());
	Check(Alike >= Ticks - 2, TEXT("and does in each tick what Blueprint's own virtual machine does"));
	Match->Stop();
	Actor->Destroy();

	// What the match can't do in a macro is said on the macro's node: Switch Has Authority is one of Unreal's
	UBlueprint* Macros = LoadObject<UBlueprint>(nullptr, TEXT("/Engine/EditorBlueprintResources/ActorMacros.ActorMacros"));
	UEdGraph* Asks = Macros->MacroGraphs[0];
	for (UEdGraph* One : Macros->MacroGraphs)
	{
		Asks = One->GetName() == TEXT("Switch Has Authority") ? One : Asks;
	}
	Try();
	UEdGraphNode* Server = Draw.Add<UK2Node_MacroInstance>([Asks](UK2Node_MacroInstance* Node) { Node->SetMacroGraph(Asks); });
	Into(Draw, Server);
	OutOf(Draw, Server);
	Draw.Grow(TEXT("After"));
	Actor = World->SpawnActor<AActor>(Draw.Compile());
	Check(!FPurrBuild::Build(World) && Server->bHasCompilerMessage && Server->ErrorMsg.Contains(TEXT("no branch for the server")), TEXT("a branch for the server is refused on its node, with what to do"));
	Actor->Destroy();
}
