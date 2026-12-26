#include "Cells.h"

void ACellBoard::Step()
{
	Ticks++;
	if (Ticks == 1) Whole();
	if (Ticks == 2) Four();
	if (Ticks == 3) Keyed();
}

FIntPoint ACellBoard::CellOf(const FVector& At, float Across) const
{
	return FIntPoint(FMath::FloorToInt(At.X / Across), FMath::FloorToInt(At.Y / Across));
}

void ACellBoard::Whole()
{
	FIntPoint A(3, -4);
	const FIntPoint B = A * 2 + FIntPoint(1, 1) - Size;
	A.X += 2;
	A += B;
	A *= 2;
	A /= 3;
	UE_LOG(LogTemp, Display, TEXT("%s and %s, size %d, squared %d"), *A.ToString(), *B.ToString(), FIntPoint(3, 4).Size(), B.SizeSquared());
	UE_LOG(LogTemp, Display, TEXT("%s %s, %d to %d"), *A.ComponentMin(B).ToString(), *A.ComponentMax(B).ToString(), B.GetMin(), B.GetMax());
	FIntVector C = Corner * 3 / 2;
	C.Z -= 10;
	UE_LOG(LogTemp, Display, TEXT("%s, %d long, %d to %d"), *C.ToString(), C.Size(), C.GetMin(), C.GetMax());
	const FVector V(1.75f, -2.5f, 9);
	UE_LOG(LogTemp, Display, TEXT("%s, %s, %s"), *FIntVector(V).ToString(), *FVector2D(A).ToString(), *FVector(C).ToString());
	UE_LOG(LogTemp, Display, TEXT("%d %d %d"), A == B, C != FIntVector::ZeroValue, FIntPoint(7) == FIntPoint(7, 7));
	const float Halves = 2.5f;
	Way = { A, B, FIntPoint::NoneValue };
	Way.Add(FIntPoint(FMath::TruncToInt(Halves), 9));
	for (const FIntPoint& One : Way) UE_LOG(LogTemp, Display, TEXT("%d,%d"), One.X, One.Y);
	UE_LOG(LogTemp, Display, TEXT("%d"), Way.Contains(FIntPoint(2, 9)));
}

void ACellBoard::Four()
{
	FVector4 A = Tint * 2 + FVector4(FVector(1, 2, 3), 4);
	A.W -= 1;
	A /= 2;
	UE_LOG(LogTemp, Display, TEXT("%s, %.3f, %.3f"), *A.ToString(), A.Size(), A.Size3());
	UE_LOG(LogTemp, Display, TEXT("%s, %s"), *FVector(A).ToString(), *Mark.Plane.ToString());
	UE_LOG(LogTemp, Display, TEXT("%d %d"), A.Equals(A * 1.0f), FVector4(0, 0, 0, 5).IsNearlyZero3());
	UE_LOG(LogTemp, Display, TEXT("%s, %s"), *GetActorLocation().ToString(), *GetActorRotation().ToString());
}

void ACellBoard::Keyed()
{
	for (int32 Y = 0; Y < Size.Y; Y++)
		for (int32 X = 0; X < Size.X; X++) Tiles.Add(FIntPoint(X, Y), Y * Size.X + X);
	const FIntPoint At = CellOf(GetActorLocation(), 100);
	if (const int32* Found = Tiles.Find(At)) UE_LOG(LogTemp, Display, TEXT("%s holds %d of %d"), *At.ToString(), *Found, Tiles.Num());
	Tiles.Remove(At + FIntPoint(1, 0));
	Tiles[FIntPoint(0, 0)] += 50;
	for (const auto& Pair : Tiles) UE_LOG(LogTemp, Display, TEXT("%s: %d"), *Pair.Key.ToString(), Pair.Value);
	Filled.Add(Corner);
	Filled.Add(FIntVector(1, 2, 3));
	Filled.Add(Mark.Block);
	Mark.Cell.Y = Filled.Num();
	UE_LOG(LogTemp, Display, TEXT("%d filled, %s"), Filled.Num(), *Mark.Cell.ToString());
	const int32 Tile = GetTypeHash(At) % 6;
	UE_LOG(LogTemp, Display, TEXT("%d, %d, %d"), Tile, GetTypeHash(Corner), HashCombine(GetTypeHash(Corner), GetTypeHash(Ticks)));
	const FVector None(0, 0, 0);
	UE_LOG(LogTemp, Display, TEXT("%d %d, %d, %d"), GetTypeHash(None), GetTypeHash(-None), GetTypeHash(FQuat::Identity), GetTypeHash(2.5f));
	ShowCell(Mark.Cell, Corner, Tint);
}

void ACellBoard::Place(FIntPoint Cell)
{
	if (Tiles.Contains(Cell)) Way.Add(Cell);
}

void ACellBoard::ShowCell(FIntPoint Cell, FIntVector Block, FVector4 Color)
{
	Shown = Cell;
	ShownBlock = Block;
	ShownColor = Color;
}
