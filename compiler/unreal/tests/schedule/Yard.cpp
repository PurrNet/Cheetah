#include "Yard.h"

void AMark::Take(const FStruck& Struck)
{
	Total += Struck.By;
	Hits.Add(Struck.By);
}

void ATurret::Rise()
{
	Turn = 1;
	if (Mark) Mark->Send(FStruck{.By = 1});
}

void ATurret::Work()
{
	if (Turn > 1 && Mark)
	{
		Strike(2);
	}
}

void ATurret::Strike(int32 By)
{
	Mark->Total += By;
}

void ATurret::Spin()
{
	Turn += 1;
}

void ATurret::Load(int32 Shots)
{
	Turn = Shots;
}
