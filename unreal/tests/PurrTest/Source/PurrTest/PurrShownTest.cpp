// What this machine's own events of a Blueprint may not do to the match: each node that would is refused, in a graph's words,
// and one that only touches what is this machine's is let be

#include "runs/Counter.h"
#include "Components/BoxComponent.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_MatchCommand.h"
#include "K2Node_MatchEvent.h"
#include "Kismet/BlueprintMapLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMathLibrary.h"
#include "PurrBody.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrTestCheck.h"

void CheckEventGraphs(UWorld* World)
{
	FFlowDrawing On(TEXT("BP_Idle"), ABase::StaticClass());
	USimpleConstructionScript* Parts = On.Blueprint->SimpleConstructionScript;
	Parts->AddNode(Parts->CreateNode(UPurrBodyComponent::StaticClass(), TEXT("Body")));
	for (const TCHAR* Name : { TEXT("Shield"), TEXT("Sash") }) Parts->AddNode(Parts->CreateNode(UBoxComponent::StaticClass(), Name));
	const FEdGraphPinType Int = FDrawing::Type(S::PC_Int);
	FEdGraphPinType Map = FDrawing::Type(S::PC_Int, nullptr, EPinContainerType::Map);
	Map.PinValueType.TerminalCategory = S::PC_Int;
	for (const TCHAR* Name : { TEXT("Health"), TEXT("Uses"), TEXT("Drawn") }) On.Variable(Name, Int);
	On.Variable(TEXT("Marks"), FDrawing::Type(S::PC_Int, nullptr, EPinContainerType::Array));
	On.Variable(TEXT("Keys"), Map);
	On.Variable(TEXT("Closing"), FDrawing::Type(S::PC_Struct, FTimerHandle::StaticStruct()));
	On.Variable(TEXT("Blinking"), FDrawing::Type(S::PC_Struct, FTimerHandle::StaticStruct()));
	for (const TCHAR* Name : { TEXT("Drawn"), TEXT("Blinking") })
	{
		On.Blueprint->NewVariables[FBlueprintEditorUtils::FindNewVariableIndex(On.Blueprint, Name)].PropertyFlags |= CPF_Transient;
	}
	UEdGraph* Events = On.Graph;
	UEdGraph* Patch = FBlueprintEditorUtils::CreateNewGraph(On.Blueprint, TEXT("Patch"), UEdGraph::StaticClass(), S::StaticClass());
	FBlueprintEditorUtils::AddFunctionGraph<UFunction>(On.Blueprint, Patch, true, nullptr);
	On.Compile();

	TArray<TPair<UEdGraphNode*, const TCHAR*>> Wrong;
	TArray<UEdGraphNode*> Fine;
	auto Bad = [&Wrong](UEdGraphNode* Node, const TCHAR* Says) { Wrong.Emplace(Node, Says); return Node; };
	auto Good = [&Fine](UEdGraphNode* Node) { Fine.Add(Node); return Node; };
	auto Own = [&On](const TCHAR* Name) { return On.Add<UK2Node_CallFunction>([Name](UK2Node_CallFunction* Node) { Node->FunctionReference.SetSelfMember(Name); }); };
	auto Sets = [&On](UClass* Of, const TCHAR* Function, const TCHAR* Variable, const TCHAR* Pin)
	{
		UEdGraphNode* Node = On.Do(Of == UKismetArrayLibrary::StaticClass() ? On.Array(Function) : On.Call(Of, Function));
		On.Wire(On.Get(Variable), Variable, Node, Pin);
		return Node;
	};

	auto Turns = [&On](const TCHAR* Component)
	{
		UEdGraphNode* Node = On.Do(On.Call(UPrimitiveComponent::StaticClass(), TEXT("SetCollisionEnabled")));
		On.Wire(On.Get(Component), Component, Node, TEXT("self"));
		return Node;
	};

	auto Hears = [&On](const TCHAR* Component)
	{
		UEdGraphNode* Node = On.Do(On.Set(TEXT("bGenerateOverlapEvents"), UPrimitiveComponent::StaticClass()));
		On.Wire(On.Get(Component), Component, Node, TEXT("self"));
		return Node;
	};

	// The match's: a timer that closes it, a command, and one component it turns off
	UK2Node_CustomEvent* Close = On.Custom(TEXT("Close"));
	On.Grow(TEXT("Uses"));
	On.Custom(TEXT("Ask Again"));
	On.Do(On.Add<UK2Node_MatchCommand>([](UK2Node_MatchCommand*) {}));
	On.Grow(TEXT("Health"));
	On.Compile(); // What calls them below asks the class for their pins
	On.From(On.Event(TEXT("OnSpawned")));
	UEdGraphNode* Timer = On.Do(TEXT("K2_SetTimerDelegate"));
	On.Wire(Close, TEXT("OutputDelegate"), Timer, TEXT("Delegate"));
	On.Say(Timer, TEXT("Time"), TEXT("1"));
	On.Keep(TEXT("Closing"), Timer);
	Turns(TEXT("Shield"));
	Hears(TEXT("Shield"));

	// A function nothing of the match's calls: it's right, and Event Tick's call of it below isn't
	On.Graph = Patch;
	TArray<UK2Node_FunctionEntry*> Entry;
	Patch->GetNodesOfClass(Entry);
	On.From(Entry[0]);
	Good(On.Do(On.Set(TEXT("Drawn"))));
	Good(On.Do(On.Set(TEXT("Uses"))));
	On.Graph = Events;

	UK2Node_CustomEvent* Blink = On.Custom(TEXT("Blink"));
	Good(On.Do(On.Set(TEXT("Drawn"))));
	Good(On.Do(On.Set(TEXT("Health"))));
	On.Custom(TEXT("Unused")); // Nothing calls it, and nothing is said of it
	Good(On.Do(On.Set(TEXT("Health"))));

	On.From(On.Add<UK2Node_MatchEvent>([](UK2Node_MatchEvent* Node) { Node->Hears = EMatchHeard::Shown; Node->bLocal = true; }));
	Good(On.Do(On.Set(TEXT("Drawn"))));
	Bad(On.Do(On.Set(TEXT("Uses"))), TEXT("is this machine's, and Uses is the match's"));
	Bad(On.Do(On.Call(UGameplayStatics::StaticClass(), TEXT("OpenLevel"))), TEXT("which levels the match is in is the match's"));

	On.Custom(TEXT("Set View")); // A command only this machine runs
	On.Do(On.Add<UK2Node_MatchCommand>([](UK2Node_MatchCommand* Node) { Node->bDev = Node->bLocal = true; }));
	Good(On.Do(On.Set(TEXT("Drawn"))));
	Bad(On.Do(On.Set(TEXT("Health"))), TEXT("Set View is this machine's, and Health is the match's"));

	On.From(On.EventTick());
	Good(On.Do(On.Set(TEXT("Drawn"))));
	Good(On.Do(Own(TEXT("Ask Again")))); // A command, which this sends
	Bad(On.Do(On.Set(TEXT("Health"))), TEXT("tick Transient in Health's Details"));
	Bad(Sets(UKismetArrayLibrary::StaticClass(), TEXT("Array_Add"), TEXT("Marks"), TEXT("TargetArray")), TEXT("Marks is the match's"));
	Bad(Sets(UBlueprintMapLibrary::StaticClass(), TEXT("Map_Clear"), TEXT("Keys"), TEXT("TargetMap")), TEXT("Keys is the match's"));
	Good(Sets(UBlueprintMapLibrary::StaticClass(), TEXT("Map_Keys"), TEXT("Keys"), TEXT("TargetMap"))); // Only reads it
	Bad(On.Do(On.Call(AActor::StaticClass(), TEXT("K2_SetActorLocation"))), TEXT("the Actor's place is the match's"));
	UEdGraphNode* Moves = On.Do(On.Call(AActor::StaticClass(), TEXT("K2_AddActorWorldTransform")));
	On.Wire(On.Call(UKismetMathLibrary::StaticClass(), TEXT("MakeTransform")), TEXT("ReturnValue"), Moves, TEXT("DeltaTransform"));
	Bad(Moves, TEXT("the Actor's place is the match's"));
	Bad(On.Do(On.Call(ABase::StaticClass(), TEXT("Skip"))), TEXT("what Skip changes is the match's"));
	Bad(On.Do(Own(TEXT("Close"))), TEXT("what Close changes is the match's"));
	Bad(On.Do(Own(TEXT("Patch"))), TEXT("Event Tick is this machine's, and what Patch changes is the match's"));
	UEdGraphNode* Push = On.Do(On.Call(UPurrBodyComponent::StaticClass(), TEXT("AddForce")));
	On.Wire(On.Get(TEXT("Body")), TEXT("Body"), Push, TEXT("self"));
	Bad(Push, TEXT("changes is the match's: it does nothing here"));
	Bad(Turns(TEXT("Shield")), TEXT("what the match meets of this component is the match's"));
	Good(Turns(TEXT("Sash"))); // Which the match has nothing of
	Bad(Hears(TEXT("Shield")), TEXT("what the match meets of this component is the match's"));
	Good(Hears(TEXT("Sash")));
	UEdGraphNode* Shut = On.Get(TEXT("Closing"));
	On.Wire(Shut, TEXT("Closing"), On.Do(TEXT("K2_PauseTimerHandle")), TEXT("Handle"));
	Bad(Shut, TEXT("Closing names a timer of the match's"));
	UEdGraphNode* Blinks = On.Do(TEXT("K2_SetTimerDelegate")); // Unreal's own timer, for this machine's own event
	On.Wire(Blink, TEXT("OutputDelegate"), Blinks, TEXT("Delegate"));
	Bad(Blinks, TEXT("what Blink changes is the match's"));
	On.Keep(TEXT("Blinking"), Blinks);
	Bad(On.Do(On.Call(AActor::StaticClass(), TEXT("SetLifeSpan"))), TEXT("is the match's to say"));
	Bad(On.Do(On.Call(AActor::StaticClass(), TEXT("K2_DestroyActor"))), TEXT("is the match's to say"));

	AActor* Actor = World->SpawnActor<AActor>(On.Compile());
	Check(!FPurrBuild::Build(World), TEXT("this machine's events that change the match are refused"));
	for (const TPair<UEdGraphNode*, const TCHAR*>& One : Wrong)
	{
		Check(One.Key->bHasCompilerMessage && One.Key->ErrorMsg.Contains(One.Value), *FString::Printf(TEXT("...with why (%s): %s"), One.Value, *One.Key->ErrorMsg));
	}
	for (const UEdGraphNode* One : Fine)
	{
		Check(!One->bHasCompilerMessage, *FString::Printf(TEXT("...and not %s %s"), *One->GetNodeTitle(ENodeTitleType::ListView).ToString(), *One->ErrorMsg));
	}
	Actor->Destroy();
}
