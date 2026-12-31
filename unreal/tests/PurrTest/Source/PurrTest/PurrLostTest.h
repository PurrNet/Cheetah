#pragma once

#include "CoreMinimal.h"
#include "K2Node_MatchResult.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "PurrLostTest.generated.h"

/** A node that sets the match's result and has no pin for it, which what writes a graph has no line for. */
UCLASS()
class UPurrTestSilent : public UK2Node_MatchResult
{
	GENERATED_BODY()

public:
	virtual void AllocateDefaultPins() override;
	virtual void ExpandNode(FKismetCompilerContext& CompilerContext, UEdGraph* SourceGraph) override;
};

UENUM(BlueprintType)
enum class EPurrTestWay : uint8
{
	Left,
	Right,
};

/** A function whose white pins are the entries of what it gives. */
UCLASS()
class UPurrTestWays : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "PurrTest", meta = (ExpandEnumAsExecs = "Way"))
	static void ChooseWay(EPurrTestWay& Way) { Way = EPurrTestWay::Right; }
};
