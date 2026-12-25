#include "Wrong.h"

void AWrong::Work()
{
	Takes();
	Takes(1, 2, 3);
	Takes(TEXT("one"));
	Shout(1, 2);
	Foe->Takes(1, Foe);
	View([this] { Rings(); });
}

// Which class's plays isn't simulated code's to say
void AWorse::Toil()
{
	Super::Rings();
	AWrong::Takes(1);
}

void AWrong::Unfound() {}
int32 AWrong::Says() { return 1; }
void AWrong::Changes(int32& Out) {}
void AWrong::Holds(FBag Bag, const TArray<int32>& List, TSubclassOf<AWrong> Kind, UStaticMesh* Mesh) {}
void AWrong::Rings() {}
void AWrong::Takes(int32 A, int32 B) {}
void AWrong::Shout(int32 A) {}
void AWorse::Rings() {}
