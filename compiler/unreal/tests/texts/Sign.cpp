#include "Sign.h"

void ASign::Read()
{
	if (Match::Tick() != 1) return;
	// Unreal's == takes a letter and its capital as one
	const FString Shout = TEXT("OPEN"), Hush = TEXT("open");
	UE_LOG(LogTemp, Display, TEXT("%d %d %d %d"), Says == Shout, Says == TEXT("oPEN"), Says != Hush, Says == TEXT("Opened"));
	UE_LOG(LogTemp, Display, TEXT("%d %d"), Says == TEXT(""), Says != TEXT(""));
	UE_LOG(LogTemp, Display, TEXT("%d %d, %.1f %.1f %.1f"), Lines, Signs::Lines, Signs::Wide, Signs::Neon::Wide, Doors::Wood::Wide);
}
