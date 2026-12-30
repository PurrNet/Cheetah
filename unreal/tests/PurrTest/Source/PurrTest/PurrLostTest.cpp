// No node of a simulated graph, and no wire that runs one, is left out of the match without a word: those here are ones that what writes a graph
// (PurrGraphWriter.cpp) loses, as nothing of its own nodes should be

#include "PurrLostTest.h"

#include "Engine/World.h"
#include "K2Node_ExecutionSequence.h"
#include "K2Node_MultiGate.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrTestCheck.h"
#include "result/Race.h"

void UPurrTestSilent::AllocateDefaultPins()
{
	CreatePin(EGPD_Input, S::PC_Exec, S::PN_Execute);
	CreatePin(EGPD_Output, S::PC_Exec, S::PN_Then);
	UK2Node::AllocateDefaultPins();
}

void UPurrTestSilent::ExpandNode(FKismetCompilerContext&, UEdGraph*)
{
	BreakAllNodeLinks();
}

void CheckLostNodes(UWorld* World)
{
	FDrawing Way(TEXT("BP_Lost"), ASimulatedActor::StaticClass());
	for (const TCHAR* Name : { TEXT("One"), TEXT("Two"), TEXT("Three") })
	{
		FBlueprintEditorUtils::AddMemberVariable(Way.Blueprint, Name, FDrawing::Type(S::PC_Int));
	}
	Way.Compile();
	auto Sets = [&Way](const TCHAR* Name)
	{
		UEdGraphNode* Node = Way.Set(Name);
		Way.Say(Node, Name, TEXT("1"));
		return Node;
	};
	auto Lost = [](const UEdGraphNode* Node) { return Node->bHasCompilerMessage && Node->ErrorType == EMessageSeverity::Error && Node->ErrorMsg.Contains(TEXT("PUR0001: Unexpected line: it can't go in the match")); };

	// A Sequence writes no line of its own, which is no mistake
	UEdGraphNode* Tick = Way.Event(TEXT("SimulatedTick"));
	UEdGraphNode* Both = Way.Add<UK2Node_ExecutionSequence>([](UK2Node_ExecutionSequence*) {});
	UEdGraphNode* Fork = Way.Add<UK2Node_IfThenElse>([](UK2Node_IfThenElse*) {});
	Fork->CreatePin(EGPD_Output, S::PC_Exec, TEXT("Maybe")); // A Branch's third way on, which what writes a graph knows nothing of
	UEdGraphNode* One = Sets(TEXT("One")), *Two = Sets(TEXT("Two")), *Three = Sets(TEXT("Three"));
	Way.Then(Tick, Both);
	Way.Then(Both, One, TEXT("Then_0"));
	Way.Then(Both, Fork, TEXT("Then_1"));
	Way.Then(Fork, Two);
	AActor* Actor = World->SpawnActor<AActor>(Way.Compile());
	Check(FPurrBuild::Build(World) && !Both->bHasCompilerMessage && !Fork->bHasCompilerMessage, TEXT("a graph whose nodes are all in the match has no error of one left out"));

	Way.Then(Fork, Three, TEXT("Maybe"));
	Way.Compile();
	Check(!FPurrBuild::Build(World) && Lost(Three) && !Lost(Two) && !Lost(Fork), TEXT("a node wired to a pin that nothing follows stops the build, and says it isn't in the match"));
	Three->BreakAllNodeLinks();

	Way.Then(Fork, One, TEXT("Maybe"));
	Way.Compile();
	Check(!FPurrBuild::Build(World) && Lost(Fork) && !Lost(One) && !Lost(Two), TEXT("a wire that nothing follows does too, where the node it comes to is in the match by another: on the node it comes from"));
	FDrawing::Pin(Fork, TEXT("Maybe"), EGPD_Output)->BreakAllPinLinks();

	// A MultiGate that an event only sets back runs none of its own pins there
	UEdGraphNode* Gate = Way.Add<UK2Node_MultiGate>([](UK2Node_MultiGate*) {});
	Way.Then(One, Gate, TEXT("then"), TEXT("Reset"));
	Way.Then(Gate, Three, TEXT("Out 0"));
	Way.Compile();
	Check(FPurrBuild::Build(World) && !Gate->bHasCompilerMessage && !Three->bHasCompilerMessage, TEXT("what's wired to a MultiGate that is only reset isn't one that's left out"));
	Gate->BreakAllNodeLinks();

	UPurrTestSilent* Silent = Way.Add<UPurrTestSilent>([](UPurrTestSilent* Node) { Node->Struct = FRaceResult::StaticStruct(); Node->bSets = true; });
	Way.Then(One, Silent);
	Way.Compile();
	Check(!FPurrBuild::Build(World) && Lost(Silent) && !Lost(One) && !Lost(Both), TEXT("a node that's written as nothing, with no reason, does too"));
	Silent->BreakAllNodeLinks();

	UEdGraphNode* Ways = Way.Call(UPurrTestWays::StaticClass(), TEXT("ChooseWay"));
	Way.Then(One, Ways);
	Way.Then(Ways, Three, TEXT("Right"));
	Way.Compile();
	Check(!FPurrBuild::Build(World) && Ways->bHasCompilerMessage && Ways->ErrorMsg.Contains(TEXT("ExpandEnumAsExecs")), TEXT("a function whose white pins are what it gives says what to do instead"));
	Ways->BreakAllNodeLinks();
	Way.Compile();
	Check(FPurrBuild::Build(World) && !Ways->bHasCompilerMessage && !Silent->bHasCompilerMessage && !Three->bHasCompilerMessage, TEXT("and all of it is taken back once it's mended"));
	Actor->Destroy();
}
