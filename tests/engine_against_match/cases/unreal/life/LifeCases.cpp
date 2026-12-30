// When things begin, tick, ring and end, and which class's code it is

#include "Clocks.h"
#include "Kinds.h"
#include "Made.h"
#include "Scene.h"

using namespace Against;

CASES(life)
{
	const TPair<const TCHAR*, EClock> Clocks[] =
	{
		{ TEXT("loops"), EClock::Loop }, { TEXT("loops_faster_than_a_tick"), EClock::Fast }, { TEXT("loops_once_a_tick"), EClock::FastOnce }, { TEXT("once"), EClock::Once }, { TEXT("first_delay"), EClock::First }, { TEXT("first_delay_of_zero"), EClock::FirstZero },
		{ TEXT("next_tick"), EClock::NextTick }, { TEXT("next_tick_from_itself"), EClock::NextTickTwice }, { TEXT("paused"), EClock::Pause }, { TEXT("cleared"), EClock::Clear }, { TEXT("set_again"), EClock::Again }, { TEXT("set_from_itself"), EClock::FromItself },
		{ TEXT("cleared_from_itself"), EClock::ClearsItself }, { TEXT("two_in_one_tick"), EClock::Two }, { TEXT("rate_of_zero"), EClock::Zero }, { TEXT("rate_below_zero"), EClock::Negative }, { TEXT("another_rate"), EClock::Rate },
		{ TEXT("set_as_it_begins"), EClock::InSpawned },
	};
	for (const auto& [Name, Does] : Clocks)
	{
		Scene(FString(TEXT("timers/")) + Name, 1.6, FString::Printf(TEXT("A timer: %s."), Name), [Does]
		{
			Watch(TEXT("clock"), Put<AClock>(V(0, 0, 0), [Does](AClock& Is) { Is.Does = Does; }), TEXT("Rings Story Left Gone Rate bActive bPaused bThere"));
			Allow(TEXT("number"), 0.1);
			if (Does == EClock::Fast || Does == EClock::FastOnce) Allow(TEXT("count"), 1, 2);
		});
	}
	Scene(TEXT("time/summed"), 1, TEXT("The time and the tick's length, and how long ago it began."), []
	{
		Watch(TEXT("times"), Put<ATimes>(V(0, 0, 0)), TEXT("Summed Now Delta Age"));
		Allow(TEXT("number"), 0.05);
	});

	const TPair<const TCHAR*, EMakes> Makes[] =
	{
		{ TEXT("one"), EMakes::One }, { TEXT("one_and_reads_it"), EMakes::ReadsIt }, { TEXT("three"), EMakes::Three }, { TEXT("one_turned"), EMakes::Turned }, { TEXT("as_it_begins"), EMakes::InSpawned }, { TEXT("one_and_destroys_it"), EMakes::DestroysSame },
		{ TEXT("one_that_ends_itself"), EMakes::DestroysLater }, { TEXT("one_and_ends_it"), EMakes::KillsIt }, { TEXT("one_and_ends_it_twice"), EMakes::KillsTwice }, { TEXT("one_with_a_life_span"), EMakes::LifeSpan }, { TEXT("two_and_finds_them"), EMakes::Finds },
		{ TEXT("one_attached_and_ends"), EMakes::Attached }, { TEXT("none_and_ends"), EMakes::KillsSelf },
	};
	for (const auto& [Name, Does] : Makes)
	{
		Scene(FString(TEXT("makes/")) + Name, 0.7, FString::Printf(TEXT("An Actor makes %s."), Name), [=]
		{
			ABook* Book = Put<ABook>(V(0, 0, 0));
			AMaker* Maker = Put<AMaker>(V(0, 0, 0), [=](AMaker& Is) { Is.Does = Does; Is.Book = Book; });
			Watch(TEXT("maker"), Maker, TEXT("there Read Many bValid Span"));
			Watch(TEXT("book"), Book, TEXT("Story"));
			WatchMade(TEXT("made"), ASpawnling::StaticClass(), TEXT("there place turn Power"));
			WatchCount(TEXT("how many"), ASpawnling::StaticClass());
			// Unreal's lives its first tick in the one it's made in. That has a scene of its own
			Allow(TEXT("number"), 2);
			Allow(TEXT("place"), 1.01);
		});
	}
	Scene(TEXT("makes/one_that_lives_at_once"), 0.3, TEXT("An Actor makes one: in which tick that one's code first runs."), []
	{
		Watch(TEXT("maker"), Put<AMaker>(V(0, 0, 0)), TEXT("LastTicks"));
		WatchMade(TEXT("made"), ASpawnling::StaticClass(), TEXT("there Ticks"));
	});
	Scene(TEXT("makes/one_and_keeps_a_pointer"), 0.7, TEXT("An Actor destroys one it made: whether the pointer it keeps is null."), []
	{
		Watch(TEXT("maker"), Put<AMaker>(V(0, 0, 0), [](AMaker& Is) { Is.Does = EMakes::KillsIt; }), TEXT("bThere bValid"));
	});
	Scene(TEXT("makes/initial_life_span"), 1, TEXT("An Actor whose class gives it half a second to live."), []
	{
		ABook* Book = Put<ABook>(V(0, 0, 0));
		Watch(TEXT("mortal"), Put<AMortal>(V(0, 0, 0), [Book](AMortal& Is) { Is.Book = Book; }), TEXT("there Has Ticks"));
		Watch(TEXT("book"), Book, TEXT("Story"));
	});

	Scene(TEXT("kinds/virtual"), 0.3, TEXT("Three classes that derive from each other: whose method is called, and what Super does."), []
	{
		TArray<TObjectPtr<AAnimal>> All;
		const auto Of = [&]<typename T>(const TCHAR* Name, T*)
		{
			ABook* Book = Put<ABook>(V(0, 0, 0));
			T* One = Put<T>(V(0, 0, 0), [Book](T& Is) { Is.Book = Book; });
			Watch(Name, One, TEXT("Ticks Ran Legs Pace"));
			Watch(FString(Name) + TEXT(" book"), Book, TEXT("Story"));
			All.Add(One);
		};
		Of(TEXT("animal"), static_cast<AAnimal*>(nullptr));
		Of(TEXT("dog"), static_cast<ADog*>(nullptr));
		Of(TEXT("puppy"), static_cast<APuppy*>(nullptr));
		Watch(TEXT("keeper"), Put<AKeeper>(V(0, 0, 0), [&](AKeeper& Is) { Is.All = All; }), TEXT("Sees Legs"));
	});
	Scene(TEXT("kinds/set_in_the_level"), 0.3, TEXT("One whose values the level sets, and one with its class's."), []
	{
		Watch(TEXT("set"), Put<ADog>(V(0, 0, 0), [](ADog& Is) { Is.Legs = 5; Is.Pace = 1; }), TEXT("Ticks Ran Legs Pace"));
		Watch(TEXT("plain"), Put<ADog>(V(0, 0, 0)), TEXT("Ticks Ran Legs Pace"));
	});
	Scene(TEXT("order/parts"), 0.3, TEXT("An Actor and its two components, each with code of its own: in which order they begin and tick."), []
	{
		ABook* Book = Put<ABook>(V(0, 0, 0));
		Put<AWhole>(V(0, 0, 0), [Book](AWhole& Is) { Is.Book = Is.First->Book = Is.Second->Book = Book; });
		Watch(TEXT("book"), Book, TEXT("Story"));
	});
}
