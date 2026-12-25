#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Cells.generated.h"

// Whole-numbered vectors, as a board's cells are, and FVector4

USTRUCT(BlueprintType)
struct FCellMark
{
	GENERATED_BODY()
	UPROPERTY() FIntPoint Cell = FIntPoint(4, 5);
	UPROPERTY() FIntVector Block = FIntVector::ZeroValue;
	UPROPERTY() FVector4 Plane;
};

UCLASS()
class ACellBoard : public ASimulatedActor
{
	GENERATED_BODY()
public:
	static constexpr int32 Wide = 3;
	UPROPERTY(EditAnywhere, Category = "Board") FIntPoint Size = FIntPoint(Wide, 2);
	UPROPERTY(EditAnywhere, Category = "Board") FIntVector Corner = FIntVector(1, 2, 3);
	UPROPERTY(EditAnywhere, Category = "Board") FVector4 Tint = FVector4(1, 0.5, 0.25, 1);
	UPROPERTY() TMap<FIntPoint, int32> Tiles;
	UPROPERTY() TSet<FIntVector> Filled;
	UPROPERTY() TArray<FIntPoint> Way;
	UPROPERTY() FCellMark Mark;
	UPROPERTY() int32 Ticks = 0;
	FIntPoint Shown;
	FIntVector ShownBlock;
	FVector4 ShownColor;

	SIMULATE() void Step();
	COMMAND(WithOwnership) void Place(FIntPoint Cell);
	VIEW_CALL() UFUNCTION() void ShowCell(FIntPoint Cell, FIntVector Block, FVector4 Color);

private:
	void Whole();
	void Four();
	void Keyed();
	FIntPoint CellOf(const FVector& At, float Across) const;
};
