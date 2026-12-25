#include "Wrong.h"

void AWrongList::Run()
{
	Books.Sort();
	Others.Sort();
	Books.Sort([](const FBook& A) { return A.Pages > 3; });
	Books.Sort(3);
	Books.Sort([](const FBook& A, const FBook& B) { });
	Books.RemoveAll(IsLong);
	Books.RemoveAll(&FBook::Size);
	Books.RemoveAll([](const FBook& Book) { Book.Pages = 1; return true; });
	Books.RemoveAll([](FBook& Book) { return Book.Name; });
	Pages.RemoveAll(TGreater<int32>());
	Pages.GetData();
	Pages.AddUninitialized(3);
	Pages.HeapPush(3);
	Pages.Find(TEXT("a"));
	Pages.Init(1);
	Algo::BinarySearch(Pages, 3);
	Algo::CountIf(Most, [](int32 Page) { return Page > 3; });
	Algo::Transform(Pages, Books, [](int32 Page) { return Page; });
	Algo::MaxElement(Books);
	Match::FindAll<AWrongList>().Sort([](const AWrongList& A, const AWrongList& B) { return A.Most < B.Most; });
	Match::FindAll<AWrongList>().Add(nullptr);
	auto Late = [=](int32 Page) { return Page > Most; };
	auto Fine = [&](int32 Page, int32 Of = 1) { return Page / Of > Most; };
	Fine();
	Fine = Late;
	Most = Fine;
	Later([this] { Most = 1; });
	const int32 Sum = Algo::Accumulate(Books, 0);
	auto Round = [&](int32 Page) { return Round(Page - 1); };
	Most = Round(3);
	const TArray<int32> Fixed = {1, 2};
	Algo::Sort(Fixed);
	Algo::ForEach(Fixed, [](int32& Page) { Page = 2; });
	Pages.RemoveAll([](int32 Page) { co_await Match::NextTick(); return true; });
	if (Books == Books) Most = 1;
}
