#include "Asks.h"

#include "Kismet/GameplayStatics.h"

void AFeller::Work()
{
	Next->Mend(2);
	IHurt::Execute_Mend(Next.GetObject());
	IHurt::Execute_Hurt(Tree, 2);
	IHurt::Execute_Burn(Tree);
	IHurt::Execute_Bless(Tree);
	IHurt::Execute_Mend(Hat, 2);
	IHurt::Execute_Mend(3, 2);
	Tree = Next;
	Next->Hurts(3);
	Next->Hurt();
}

void AFeller::Ask()
{
	if (Cast<IWorn>(Tree))
	{
		Count++;
	}
	if (FindComponentByInterface<IHurt>())
	{
		Count++;
	}
	if (Tree->Implements<UListed>())
	{
		Count++;
	}
	if (Hat->Implements<UHurt>())
	{
		Count++;
	}
	if (Tree->Implements<ATree>())
	{
		Count++;
	}
	if (IListed* Row = Cast<IListed>(Tree))
	{
		Row->Row();
	}
	List->Row();
	UGameplayStatics::GetAllActorsWithInterface(this, UWorn::StaticClass(), Found);
	UGameplayStatics::GetAllActorsWithInterface(this, ATree::StaticClass(), Found);
	Count += IWorn::Slot();
	Count += Tree->Left();
	Count += Tree->GetComponentsByInterface(UWorn::StaticClass()).Num();
}
