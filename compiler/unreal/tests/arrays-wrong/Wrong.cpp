#include "Wrong.h"

void AWrongShelf::Run()
{
	Books.Append(Names);
	Books.Append(5);
	Books.Insert(3);
	const TArray<int32> Fixed = {1};
	Fixed.Swap(0, 1);
	Books.HeapPop();
}
