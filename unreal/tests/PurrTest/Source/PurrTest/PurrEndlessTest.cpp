// A loop of a simulated Blueprint that never ends: the editor goes on, the match is over, and the error names the Blueprint,
// its graph and the loop's node

#include "Engine/World.h"
#include "K2Node_IfThenElse.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"

void CheckEndless(UPurrMatch* Match, UWorld* World)
{
	FFlowDrawing Draw(TEXT("BP_Stuck"), ASimulatedActor::StaticClass());
	for (const TCHAR* Name : { TEXT("Ticks"), TEXT("Turns"), TEXT("Rounds") })
	{
		Draw.Variable(Name, FDrawing::Type(S::PC_Int));
	}
	Draw.Compile();
	Draw.From(Draw.Event(TEXT("SimulatedTick")));
	Draw.Grow(TEXT("Ticks"));
	Draw.When(TEXT("Ticks"), 20);
	UEdGraphNode* Loop = Draw.Macro(TEXT("WhileLoop"));
	UEdGraphNode* Less = Draw.Call(UKismetMathLibrary::StaticClass(), TEXT("Less_IntInt"));
	Draw.Wire(Draw.Get(TEXT("Turns")), TEXT("Turns"), Less, TEXT("A"));
	Draw.Say(Less, TEXT("B"), TEXT("4"));
	Draw.Wire(Less, TEXT("ReturnValue"), Loop, TEXT("Condition"));
	Draw.Do(Loop);
	Draw.From(Loop, TEXT("LoopBody"));
	Draw.Grow(TEXT("Rounds")); // And not Turns, which its condition reads
	AActor* Actor = World->SpawnActor<AActor>(Draw.Compile());
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a graph with a While Loop that never ends builds"));
	const FListens Log;
	const auto In = [Match] { return Match->GetState() == EPurrSessionState::Connected; };
	for (int32 Frame = 0; Frame < 60 && !In(); Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	Check(In(), TEXT("...and plays until it comes to it"));
	const double From = FPlatformTime::Seconds();
	while (In() && FPlatformTime::Seconds() - From < 60)
	{
		Match->Advance(1 / 60.0f);
	}
	const FString Why = TEXT("BP_Stuck, EventGraph, node 'While Loop': purr: this loop went round for 10 seconds without coming to an end");
	const bool bSaid = Log.Said.Contains(Why);
	if (!bSaid)
	{
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      said: %s"), *Log.Said);
	}
	Check(!In() && Match->GetState() == EPurrSessionState::Offline, TEXT("the match ends, and Unreal goes on"));
	Check(bSaid && Loop->bHasCompilerMessage && Loop->ErrorMsg.Contains(TEXT("this loop went round")), TEXT("...with an error on the loop's node, which the Output Log names with its Blueprint and graph"));
	Match->Stop();
	Actor->Destroy();
}
