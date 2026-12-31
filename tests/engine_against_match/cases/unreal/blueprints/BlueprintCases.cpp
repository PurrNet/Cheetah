// Blueprints' own graphs, which Unreal's virtual machine runs from Tick and the match as a method: loops, functions, macros, latent nodes and what each node gives

#include "Drawn.h"
#include "Engine/InheritableComponentHandler.h"
#include "K2Node_FormatText.h"
#include "K2Node_MakeArray.h"
#include "K2Node_SwitchInteger.h"
#include "K2Node_SwitchString.h"
#include "K2Node_Select.h"
#include "K2Node_VariableSetRef.h"
#include "Kismet/BlueprintMapLibrary.h"
#include "Kismet/KismetStringLibrary.h"
#include "PurrBody.h"
#include "PurrNodes.h"

using namespace Against;

namespace
{
	using FD = FDraw;

	UEdGraphNode* Loop(FD& On, const FFrom& First, const FFrom& Last)
	{
		UEdGraphNode* Node = On.Macro(TEXT("ForLoop"));
		On.Give(Node, { { TEXT("FirstIndex"), First }, { TEXT("LastIndex"), Last } });
		return On.Into(Node);
	}
	UEdGraphNode* Each(FD& On, const TCHAR* Name)
	{
		UEdGraphNode* Node = On.Macro(TEXT("ForEachLoop"));
		On.Wire(On.Get(Name), Name, Node, TEXT("Array"));
		return On.Into(Node);
	}
	// An array node, which takes the array's type as it's wired
	UEdGraphNode* Of(FD& On, const TCHAR* Function, const TCHAR* Name)
	{
		UEdGraphNode* Node = On.Array(Function);
		On.Wire(On.Get(Name), Name, Node, TEXT("TargetArray"));
		return Node;
	}
	UEdGraphNode* Maps(FD& On, const TCHAR* Function, const TCHAR* Name)
	{
		UEdGraphNode* Node = On.Call(UBlueprintMapLibrary::StaticClass(), Function);
		On.Wire(On.Get(Name), Name, Node, TEXT("TargetMap"));
		return Node;
	}
}

CASES(blueprints)
{
	// Loops
	Drawn(TEXT("loops/for"), 0.3, TEXT("A For Loop from 0 to 4 sums its index, and is over with one of Completed."), TEXT("Ticks Sum Over Order"), [](FD& On)
	{
		On.Has(FD::Int(), TEXT("Sum Over Order"));
		On.Begin();
		On.Put(TEXT("Order"), 0);
		UEdGraphNode* Node = Loop(On, 0, 4);
		On.Put(TEXT("Sum"), On.Is(TEXT("Add_IntInt"), { { TEXT("A"), On.Var(TEXT("Sum")) }, { TEXT("B"), FFrom(Node, TEXT("Index")) } }));
		On.Append(TEXT("Order"), FFrom(Node, TEXT("Index")));
		On.OutOf(Node, 1);
		On.Grow(TEXT("Over"));
	});
	Drawn(TEXT("loops/for_none"), 0.3, TEXT("A For Loop from 3 to 1 runs no body, and is completed."), TEXT("Ticks Sum Over"), [](FD& On)
	{
		On.Has(FD::Int(), TEXT("Sum Over"));
		On.Begin();
		UEdGraphNode* Node = Loop(On, 3, 1);
		On.Grow(TEXT("Sum"));
		On.OutOf(Node, 1);
		On.Grow(TEXT("Over"));
	});
	Drawn(TEXT("loops/index_once_over"), 0.3, TEXT("The Index of a For Loop, read from Completed."), TEXT("After"), [](FD& On)
	{
		On.Has(FD::Int(), TEXT("Runs After"));
		On.Begin();
		UEdGraphNode* Node = Loop(On, 0, 4);
		On.Grow(TEXT("Runs"));
		On.OutOf(Node, 1);
		On.Put(TEXT("After"), FFrom(Node, TEXT("Index")));
	});
	Drawn(TEXT("loops/element_once_over"), 0.3, TEXT("The Array Index and Array Element of a For Each Loop, read from Completed."), TEXT("After Kept"), [](FD& On)
	{
		On.Has(FD::ArrayOf(FD::Int()), TEXT("Items=(5,3,8,1)"));
		On.Has(FD::Int(), TEXT("Runs After Kept"));
		On.Begin();
		UEdGraphNode* Node = Each(On, TEXT("Items"));
		On.Grow(TEXT("Runs"));
		On.OutOf(Node, 1);
		On.Put(TEXT("After"), FFrom(Node, TEXT("Array Index")));
		On.Put(TEXT("Kept"), FFrom(Node, TEXT("Array Element")));
	});
	Drawn(TEXT("loops/last_index_changes"), 0.3, TEXT("A For Loop whose Last Index is a variable that its body takes from."), TEXT("Runs Most"), [](FD& On)
	{
		On.Has(FD::Int(), TEXT("Runs Most"));
		On.Begin();
		On.Put(TEXT("Runs"), 0);
		On.Put(TEXT("Most"), 9);
		Loop(On, 0, On.Var(TEXT("Most")));
		On.Grow(TEXT("Runs"));
		On.Put(TEXT("Most"), On.Is(TEXT("Subtract_IntInt"), { { TEXT("A"), On.Var(TEXT("Most")) }, { TEXT("B"), 1 } }));
	});
	Drawn(TEXT("loops/for_with_break"), 0.3, TEXT("A For Loop With Break stops at 3, and is completed."), TEXT("Runs Over"), [](FD& On)
	{
		On.Has(FD::Int(), TEXT("Runs Over"));
		On.Begin();
		UEdGraphNode* Node = On.Macro(TEXT("ForLoopWithBreak"));
		On.Give(Node, { { TEXT("FirstIndex"), 0 }, { TEXT("LastIndex"), 9 } });
		On.Into(Node);
		On.Grow(TEXT("Runs"));
		On.If(On.Is(TEXT("EqualEqual_IntInt"), { { TEXT("A"), FFrom(Node, TEXT("Index")) }, { TEXT("B"), 3 } }));
		On.Then(On.Last, Node, On.Out, On.Exec(Node, EGPD_Input, 1));
		On.OutOf(Node, 1);
		On.Grow(TEXT("Over"));
	});
	Drawn(TEXT("loops/for_each"), 0.3, TEXT("A For Each Loop goes over an array."), TEXT("Sum Order Over"), [](FD& On)
	{
		On.Has(FD::ArrayOf(FD::Int()), TEXT("Items=(5,3,8,1)"));
		On.Has(FD::Int(), TEXT("Sum Order Over"));
		On.Begin();
		On.Put(TEXT("Order"), 0);
		UEdGraphNode* Node = Each(On, TEXT("Items"));
		On.Put(TEXT("Sum"), On.Is(TEXT("Add_IntInt"), { { TEXT("A"), On.Var(TEXT("Sum")) }, { TEXT("B"), FFrom(Node, TEXT("Array Element")) } }));
		On.Append(TEXT("Order"), FFrom(Node, TEXT("Array Element")));
		On.OutOf(Node, 1);
		On.Grow(TEXT("Over"));
	});
	Drawn(TEXT("loops/for_each_removes"), 0.3, TEXT("A For Each Loop whose body takes the first one out of its array."), TEXT("Runs Order Left"), [](FD& On)
	{
		On.Has(FD::ArrayOf(FD::Int()), TEXT("Items"));
		On.Has(FD::Int(), TEXT("Runs Order Left"));
		On.Begin();
		On.Put(TEXT("Order"), 0);
		Of(On, TEXT("Array_Clear"), TEXT("Items"));
		for (int32 i = 1; i <= 6; i++)
		{
			UEdGraphNode* Adds = On.Do(Of(On, TEXT("Array_Add"), TEXT("Items")));
			On.Say(Adds, TEXT("NewItem"), *FString::FromInt(i));
		}
		UEdGraphNode* Node = Each(On, TEXT("Items"));
		On.Grow(TEXT("Runs"));
		On.Append(TEXT("Order"), FFrom(Node, TEXT("Array Element")));
		UEdGraphNode* Takes = On.Do(Of(On, TEXT("Array_Remove"), TEXT("Items")));
		On.Say(Takes, TEXT("IndexToRemove"), TEXT("0"));
		On.OutOf(Node, 1);
		On.Put(TEXT("Left"), Of(On, TEXT("Array_Length"), TEXT("Items")));
		On.Do(Of(On, TEXT("Array_Clear"), TEXT("Items")));
	});
	Drawn(TEXT("loops/while"), 0.3, TEXT("A While Loop halves a number."), TEXT("Runs Now"), [](FD& On)
	{
		On.Has(FD::Int(), TEXT("Runs Now"));
		On.Begin();
		On.Put(TEXT("Now"), 100);
		UEdGraphNode* Node = On.Macro(TEXT("WhileLoop"));
		On.Give(Node, TEXT("Condition"), On.Is(TEXT("Greater_IntInt"), { { TEXT("A"), On.Var(TEXT("Now")) }, { TEXT("B"), 1 } }));
		On.Into(Node);
		On.Grow(TEXT("Runs"));
		On.Put(TEXT("Now"), On.Is(TEXT("Divide_IntInt"), { { TEXT("A"), On.Var(TEXT("Now")) }, { TEXT("B"), 2 } }));
	});
	Drawn(TEXT("loops/nested"), 0.3, TEXT("A For Loop in another, whose ends are the outer's index."), TEXT("Order Runs"), [](FD& On)
	{
		On.Has(FD::Int(), TEXT("Order Runs"));
		On.Begin();
		On.Put(TEXT("Order"), 0);
		UEdGraphNode* Outer = Loop(On, 1, 3);
		UEdGraphNode* Inner = Loop(On, 1, FFrom(Outer, TEXT("Index")));
		On.Append(TEXT("Order"), FFrom(Inner, TEXT("Index")));
		On.Grow(TEXT("Runs"));
	});

	// Macros of Unreal's own that keep something
	for (const TCHAR* Name : { TEXT("DoOnce"), TEXT("FlipFlop"), TEXT("Do N") })
	{
		Drawn(FString(TEXT("macros/")) + FString(Name).Replace(TEXT(" "), TEXT("_")), 0.5, FString::Printf(TEXT("%s each tick: how often each of its ways goes on."), Name), TEXT("Ticks First Second"), [Name](FD& On)
		{
			On.Has(FD::Int(), TEXT("First Second"));
			On.Begin();
			UEdGraphNode* Node = On.Macro(Name);
			if (FString(Name) == TEXT("Do N")) On.Say(Node, TEXT("N"), TEXT("5"));
			On.Into(Node);
			On.Grow(TEXT("First"));
			if (FString(Name) != TEXT("FlipFlop")) return;
			On.OutOf(Node, 1);
			On.Grow(TEXT("Second"));
		});
	}
	Drawn(TEXT("macros/gate"), 0.8, TEXT("A Gate that is opened at the tenth tick and closed at the thirtieth."), TEXT("Ticks Through"), [](FD& On)
	{
		On.Has(FD::Int(), TEXT("Through"));
		On.Begin();
		UEdGraphNode* Gate = On.Macro(TEXT("Gate"));
		On.Say(Gate, TEXT("bStartClosed"), TEXT("true"));
		On.At(10);
		On.Then(On.Last, Gate, On.Out, On.Exec(Gate, EGPD_Input, 1));
		On.Back();
		On.At(30);
		On.Then(On.Last, Gate, On.Out, On.Exec(Gate, EGPD_Input, 2));
		On.Back();
		On.Into(Gate);
		On.Grow(TEXT("Through"));
	});

	// When a node that works something out does so
	Drawn(TEXT("pure/again_for_each"), 0.2, TEXT("One Add node that two Sets read, the first of which changes what it adds."), TEXT("A B"), [](FD& On)
	{
		On.Has(FD::Int(), TEXT("A B"));
		On.Begin();
		UEdGraphNode* Sum = On.Is(TEXT("Add_IntInt"), { { TEXT("A"), On.Var(TEXT("A")) }, { TEXT("B"), 1 } });
		On.Put(TEXT("A"), Sum);
		On.Put(TEXT("B"), Sum);
	});
	Drawn(TEXT("pure/set_gives"), 0.2, TEXT("What a Set gives by its own pin, once the variable is changed again."), TEXT("A B C"), [](FD& On)
	{
		On.Has(FD::Int(), TEXT("A B C"));
		On.Begin();
		UEdGraphNode* Sets = On.Put(TEXT("A"), On.Var(TEXT("Ticks")));
		On.Put(TEXT("A"), 100);
		On.Put(TEXT("B"), FFrom(Sets, TEXT("Output_Get")));
		On.Put(TEXT("C"), On.Var(TEXT("A")));
	});

	// Functions
	Drawn(TEXT("functions/gives_two"), 0.2, TEXT("A function that gives two values, both of which are read."), TEXT("A B"), [](FD& On)
	{
		On.Has(FD::Int(), TEXT("A B"));
		On.Compile();
		On.Function(TEXT("Split"), { { TEXT("Of"), FD::Int() } }, { { TEXT("Tens"), FD::Int() }, { TEXT("Ones"), FD::Int() } });
		const FFrom Taken(On.Begins, TEXT("Of"));
		On.Returns({ { TEXT("Tens"), FFrom(On.Is(TEXT("Divide_IntInt"), { { TEXT("A"), Taken }, { TEXT("B"), 10 } })) }, { TEXT("Ones"), FFrom(On.Is(TEXT("Percent_IntInt"), { { TEXT("A"), Taken }, { TEXT("B"), 10 } })) } });
		On.Begin();
		UEdGraphNode* Call = On.Do(On.Own(TEXT("Split"), { { TEXT("Of"), FFrom(On.Is(TEXT("Multiply_IntInt"), { { TEXT("A"), On.Var(TEXT("Ticks")) }, { TEXT("B"), 7 } })) } }));
		On.Put(TEXT("A"), FFrom(Call, TEXT("Tens")));
		On.Put(TEXT("B"), FFrom(Call, TEXT("Ones")));
	});
	Drawn(TEXT("functions/by_reference"), 0.2, TEXT("A function changes a number and an array it takes by reference: the variables that were given have it."), TEXT("Life Many"), [](FD& On)
	{
		On.Has(FD::Int(), TEXT("Life=100 Many"));
		On.Has(FD::ArrayOf(FD::Int()), TEXT("Items"));
		On.Compile();
		FEdGraphPinType Life = FD::Int(), Items = FD::ArrayOf(FD::Int());
		Life.bIsReference = Items.bIsReference = true;
		On.Function(TEXT("Hurt"), { { TEXT("Its"), Life }, { TEXT("Wounds"), Items } }, {});
		UEdGraphNode* Less = On.Is(TEXT("Subtract_IntInt"), { { TEXT("A"), FFrom(On.Begins, TEXT("Its")) }, { TEXT("B"), 7 } });
		UEdGraphNode* Sets = On.Do(On.Add<UK2Node_VariableSetRef>([](UK2Node_VariableSetRef*) {})); // Set By-Ref Var
		On.Wire(On.Begins, TEXT("Its"), Sets, TEXT("Target"));
		On.Wire(Less, TEXT("ReturnValue"), Sets, TEXT("Value"));
		UEdGraphNode* Adds = On.Array(TEXT("Array_Add"));
		On.Wire(On.Begins, TEXT("Wounds"), Adds, TEXT("TargetArray"));
		On.Say(Adds, TEXT("NewItem"), TEXT("7"));
		On.Do(Adds);
		On.Returns({});
		On.Begin();
		On.Do(On.Own(TEXT("Hurt"), { { TEXT("Its"), On.Var(TEXT("Life")) }, { TEXT("Wounds"), On.Var(TEXT("Items")) } }));
		On.Put(TEXT("Many"), Of(On, TEXT("Array_Length"), TEXT("Items")));
	});
	Drawn(TEXT("functions/returns_early"), 0.2, TEXT("A function one way of which returns nothing: what it gives then."), TEXT("A Most"), [](FD& On)
	{
		On.Has(FD::Int(), TEXT("A Most"));
		On.Compile();
		On.Function(TEXT("Odd"), { { TEXT("Of"), FD::Int() } }, { { TEXT("Is"), FD::Int() } });
		On.If(On.Is(TEXT("EqualEqual_IntInt"), { { TEXT("A"), FFrom(On.Is(TEXT("Percent_IntInt"), { { TEXT("A"), FFrom(On.Begins, TEXT("Of")) }, { TEXT("B"), 2 } })) }, { TEXT("B"), 1 } }));
		On.Returns({ { TEXT("Is"), FFrom(On.Begins, TEXT("Of")) } });
		On.Begin();
		UEdGraphNode* Call = On.Do(On.Own(TEXT("Odd"), { { TEXT("Of"), On.Var(TEXT("Ticks")) } }));
		On.Put(TEXT("A"), FFrom(Call, TEXT("Is")));
	});

	// What nodes give
	Drawn(TEXT("numbers/bytes"), 0.5, TEXT("Bytes added, taken and multiplied past their end."), TEXT("Up Down Times"), [](FD& On)
	{
		On.Has(FD::Byte(), TEXT("Up Down Times=1"));
		On.Begin();
		On.Put(TEXT("Up"), On.Is(TEXT("Add_ByteByte"), { { TEXT("A"), On.Var(TEXT("Up")) }, { TEXT("B"), 50 } }));
		On.Put(TEXT("Down"), On.Is(TEXT("Subtract_ByteByte"), { { TEXT("A"), On.Var(TEXT("Down")) }, { TEXT("B"), 30 } }));
		On.Put(TEXT("Times"), On.Is(TEXT("Multiply_ByteByte"), { { TEXT("A"), On.Var(TEXT("Times")) }, { TEXT("B"), 3 } }));
	});
	Drawn(TEXT("numbers/bytes_summed"), 0.5, TEXT("A sum of bytes that goes on as an Integer."), TEXT("Sum"), [](FD& On)
	{
		On.Has(FD::Byte(), TEXT("Up=200"));
		On.Has(FD::Int(), TEXT("Sum"));
		On.Begin();
		UEdGraphNode* Wide = On.Is(TEXT("Conv_ByteToInt"), { { TEXT("InByte"), FFrom(On.Is(TEXT("Add_ByteByte"), { { TEXT("A"), On.Var(TEXT("Up")) }, { TEXT("B"), 100 } })) } });
		On.Put(TEXT("Sum"), Wide);
	});
	Drawn(TEXT("numbers/divided_by_zero"), 0.2, TEXT("An Integer and a Float divided by 0, and the rest of it: 0 in Blueprint."), TEXT("Whole Rest Real Mod"), [](FD& On)
	{
		On.Has(FD::Int(), TEXT("Whole=5 Rest=5 Zero"));
		On.Has(FD::Real(), TEXT("Real=5 Mod=5 Nothing"));
		On.Begin();
		On.Put(TEXT("Whole"), On.Is(TEXT("Divide_IntInt"), { { TEXT("A"), On.Var(TEXT("Ticks")) }, { TEXT("B"), On.Var(TEXT("Zero")) } }));
		On.Put(TEXT("Rest"), On.Is(TEXT("Percent_IntInt"), { { TEXT("A"), On.Var(TEXT("Ticks")) }, { TEXT("B"), On.Var(TEXT("Zero")) } }));
		On.Put(TEXT("Real"), On.Is(TEXT("Divide_DoubleDouble"), { { TEXT("A"), TEXT("3.0") }, { TEXT("B"), On.Var(TEXT("Nothing")) } }));
		On.Put(TEXT("Mod"), On.Is(TEXT("Percent_FloatFloat"), { { TEXT("A"), TEXT("3.0") }, { TEXT("B"), On.Var(TEXT("Nothing")) } }));
	});
	Drawn(TEXT("numbers/rounding"), 0.8, TEXT("Round, Floor, Ceil, Truncate and the rest of a Float below and above 0."), TEXT("Round Floor Ceil Trunc Mod Wrapped Clamped"), [](FD& On)
	{
		On.Has(FD::Int(), TEXT("Round Floor Ceil Trunc"));
		On.Has(FD::Real(), TEXT("X Mod Wrapped Clamped"));
		On.Begin();
		On.Put(TEXT("X"), On.Is(TEXT("Multiply_DoubleDouble"), { { TEXT("A"), FFrom(On.Is(TEXT("Conv_IntToDouble"), { { TEXT("InInt"), FFrom(On.Is(TEXT("Subtract_IntInt"), { { TEXT("A"), On.Var(TEXT("Ticks")) }, { TEXT("B"), 24 } })) } })) }, { TEXT("B"), TEXT("0.25") } }));
		On.Put(TEXT("Round"), On.Is(TEXT("Round"), { { TEXT("A"), On.Var(TEXT("X")) } }));
		On.Put(TEXT("Floor"), On.Is(TEXT("FFloor"), { { TEXT("A"), On.Var(TEXT("X")) } }));
		On.Put(TEXT("Ceil"), On.Is(TEXT("FCeil"), { { TEXT("A"), On.Var(TEXT("X")) } }));
		On.Put(TEXT("Trunc"), On.Is(TEXT("FTrunc"), { { TEXT("A"), On.Var(TEXT("X")) } }));
		On.Put(TEXT("Mod"), On.Is(TEXT("Percent_FloatFloat"), { { TEXT("A"), On.Var(TEXT("X")) }, { TEXT("B"), TEXT("1.5") } }));
		On.Put(TEXT("Wrapped"), On.Is(TEXT("FWrap"), { { TEXT("Value"), On.Var(TEXT("X")) }, { TEXT("Min"), TEXT("-1.0") }, { TEXT("Max"), TEXT("2.0") } }));
		On.Put(TEXT("Clamped"), On.Is(TEXT("FClamp"), { { TEXT("Value"), On.Var(TEXT("X")) }, { TEXT("Min"), TEXT("-1.0") }, { TEXT("Max"), TEXT("2.0") } }));
	});
	Drawn(TEXT("numbers/counts_in_floats"), 0.8, TEXT("A Float variable, which has 64 bits, goes on by 0.1 and by 1 from 100000000."), TEXT("Units Tenths"), [](FD& On)
	{
		On.Has(FD::Real(), TEXT("Large=100000000.0 Small"));
		On.Has(FD::Int(), TEXT("Units Tenths"));
		On.Begin();
		On.Put(TEXT("Large"), On.Is(TEXT("Add_DoubleDouble"), { { TEXT("A"), On.Var(TEXT("Large")) }, { TEXT("B"), TEXT("1.0") } }));
		On.Put(TEXT("Small"), On.Is(TEXT("Add_DoubleDouble"), { { TEXT("A"), On.Var(TEXT("Small")) }, { TEXT("B"), TEXT("0.1") } }));
		On.Put(TEXT("Units"), On.Is(TEXT("FTrunc"), { { TEXT("A"), FFrom(On.Is(TEXT("Subtract_DoubleDouble"), { { TEXT("A"), On.Var(TEXT("Large")) }, { TEXT("B"), TEXT("100000000.0") } })) } }));
		On.Put(TEXT("Tenths"), On.Is(TEXT("Round"), { { TEXT("A"), FFrom(On.Is(TEXT("Multiply_DoubleDouble"), { { TEXT("A"), On.Var(TEXT("Small")) }, { TEXT("B"), TEXT("1000.0") } })) } }));
	});
	Drawn(TEXT("vectors/normalize"), 0.3, TEXT("Normalize of a small vector, whose Tolerance is larger than it."), TEXT("Way Tiny"), [](FD& On)
	{
		On.Has(FD::Vector(), TEXT("Way Tiny"));
		On.Begin();
		UEdGraphNode* Small = On.Is(TEXT("MakeVector"), { { TEXT("X"), TEXT("0.01") }, { TEXT("Y"), TEXT("0.02") }, { TEXT("Z"), TEXT("0.0") } });
		On.Put(TEXT("Way"), On.Is(TEXT("Normal"), { { TEXT("A"), FFrom(Small) }, { TEXT("Tolerance"), TEXT("0.0001") } }));
		On.Put(TEXT("Tiny"), On.Is(TEXT("Normal"), { { TEXT("A"), FFrom(Small) }, { TEXT("Tolerance"), TEXT("0.5") } }));
	});
	Drawn(TEXT("maps/find"), 0.3, TEXT("Find of a map: the value, and whether there was one."), TEXT("Value Times bHad bOther"), [](FD& On)
	{
		FEdGraphPinType Is = FD::Int();
		Is.ContainerType = EPinContainerType::Map;
		Is.PinValueType = FEdGraphTerminalType::FromPinType(FD::Int());
		On.Has(Is, TEXT("Prices"));
		On.Has(FD::Int(), TEXT("Value Times"));
		On.Has(FD::Bool(), TEXT("bHad bOther"));
		On.Begin();
		UEdGraphNode* Adds = On.Do(Maps(On, TEXT("Map_Add"), TEXT("Prices")));
		On.Give(Adds, { { TEXT("Key"), On.Var(TEXT("Ticks")) }, { TEXT("Value"), FFrom(On.Is(TEXT("Multiply_IntInt"), { { TEXT("A"), On.Var(TEXT("Ticks")) }, { TEXT("B"), 3 } })) } });
		UEdGraphNode* Finds = Maps(On, TEXT("Map_Find"), TEXT("Prices"));
		On.Say(Finds, TEXT("Key"), TEXT("5"));
		On.Put(TEXT("Value"), FFrom(Finds, TEXT("Value")));
		On.Put(TEXT("bHad"), FFrom(Finds));
		On.Put(TEXT("bOther"), Maps(On, TEXT("Map_Contains"), TEXT("Prices")));
		On.Put(TEXT("Times"), Maps(On, TEXT("Map_Length"), TEXT("Prices")));
	});

	// Time
	Drawn(TEXT("latent/delay"), 1, TEXT("A Delay of a quarter of a second from the fifth tick, and one asked each tick."), TEXT("Once Each"), [](FD& On)
	{
		On.Has(FD::Int(), TEXT("Once Each"));
		On.Begin();
		On.At(5);
		On.Does(TEXT("Delay"), { { TEXT("Duration"), TEXT("0.25") } });
		On.Grow(TEXT("Once"));
		On.Back();
		On.Does(TEXT("Delay"), { { TEXT("Duration"), TEXT("0.2") } });
		On.Grow(TEXT("Each"));
	});
	Drawn(TEXT("latent/delay_and_tick"), 0.6, TEXT("What a Delay's end finds in a variable that the graph counts up each tick."), TEXT("Once"), [](FD& On)
	{
		On.Has(FD::Int(), TEXT("Once"));
		On.Begin();
		On.At(5);
		On.Does(TEXT("Delay"), { { TEXT("Duration"), TEXT("0.25") } });
		On.Put(TEXT("Once"), On.Var(TEXT("Ticks")));
	});
	Drawn(TEXT("latent/delay_until_next_tick"), 0.3, TEXT("Delay Until Next Tick from the fifth."), TEXT("Once"), [](FD& On)
	{
		On.Has(FD::Int(), TEXT("Once"));
		On.Begin();
		On.At(5);
		On.Does(TEXT("DelayUntilNextTick"), {});
		On.Grow(TEXT("Once"));
	});
	Drawn(TEXT("latent/retriggerable_delay"), 1, TEXT("A Retriggerable Delay asked for the first twenty ticks."), TEXT("Once"), [](FD& On)
	{
		On.Has(FD::Int(), TEXT("Once"));
		On.Begin();
		On.If(On.Is(TEXT("Less_IntInt"), { { TEXT("A"), On.Var(TEXT("Ticks")) }, { TEXT("B"), 20 } }));
		On.Does(TEXT("RetriggerableDelay"), { { TEXT("Duration"), TEXT("0.2") } });
		On.Grow(TEXT("Once"));
	});
	Drawn(TEXT("latent/timer_by_name"), 1, TEXT("Set Timer by Function Name, looping, whose event counts."), TEXT("Rings"), [](FD& On)
	{
		On.Has(FD::Int(), TEXT("Rings"));
		On.Begin();
		On.At(5);
		On.Does(TEXT("K2_SetTimer"), { { TEXT("FunctionName"), TEXT("Ring") }, { TEXT("Time"), TEXT("0.2") }, { TEXT("bLooping"), TEXT("true") } });
		On.Custom(TEXT("Ring"));
		On.Grow(TEXT("Rings"));
	});

	// Text
	Drawn(TEXT("text/built"), 0.5, TEXT("Numbers appended to text, and text cut and asked."), TEXT("Said Cut Long bHas"), [](FD& On)
	{
		UClass* const Strings = UKismetStringLibrary::StaticClass();
		On.Has(FD::Text(), TEXT("Said Cut"));
		On.Has(FD::Int(), TEXT("Long"));
		On.Has(FD::Bool(), TEXT("bHas"));
		On.Begin();
		UEdGraphNode* Real = On.Is(TEXT("Conv_DoubleToString"), { { TEXT("InDouble"), FFrom(On.Is(TEXT("Multiply_DoubleDouble"), { { TEXT("A"), FFrom(On.Is(TEXT("Conv_IntToDouble"), { { TEXT("InInt"), On.Var(TEXT("Ticks")) } })) }, { TEXT("B"), TEXT("0.75") } })) } }, Strings);
		On.Put(TEXT("Said"), On.Is(TEXT("Concat_StrStr"), { { TEXT("A"), FFrom(On.Is(TEXT("Conv_IntToString"), { { TEXT("InInt"), On.Var(TEXT("Ticks")) } }, Strings)) }, { TEXT("B"), FFrom(Real) } }, Strings));
		On.Put(TEXT("Cut"), On.Is(TEXT("GetSubstring"), { { TEXT("SourceString"), On.Var(TEXT("Said")) }, { TEXT("StartIndex"), 1 }, { TEXT("Length"), 3 } }, Strings));
		On.Put(TEXT("Long"), On.Is(TEXT("Len"), { { TEXT("S"), On.Var(TEXT("Said")) } }, Strings));
		On.Put(TEXT("bHas"), On.Is(TEXT("Contains"), { { TEXT("SearchIn"), On.Var(TEXT("Said")) }, { TEXT("Substring"), TEXT("5") } }, Strings));
	});
	Drawn(TEXT("arrays/past_the_end"), 0.2, TEXT("Get of an array past its end gives 0, and Last Index what it is."), TEXT("Value Last Where bHas"), [](FD& On)
	{
		On.Has(FD::ArrayOf(FD::Int()), TEXT("Items=(5,3,8,1)"));
		On.Has(FD::Int(), TEXT("Value=9 Last Where"));
		On.Has(FD::Bool(), TEXT("bHas"));
		On.Begin();
		UEdGraphNode* Gets = Of(On, TEXT("Array_Get"), TEXT("Items"));
		On.Give(Gets, TEXT("Index"), On.Var(TEXT("Ticks")));
		On.Put(TEXT("Value"), FFrom(Gets, TEXT("Item")));
		On.Put(TEXT("Last"), Of(On, TEXT("Array_LastIndex"), TEXT("Items")));
		UEdGraphNode* Finds = Of(On, TEXT("Array_Find"), TEXT("Items"));
		On.Say(Finds, TEXT("ItemToFind"), TEXT("8"));
		On.Put(TEXT("Where"), Finds);
		UEdGraphNode* Has = Of(On, TEXT("Array_Contains"), TEXT("Items"));
		On.Say(Has, TEXT("ItemToFind"), TEXT("4"));
		On.Put(TEXT("bHas"), Has);
	});
	Drawn(TEXT("switch/on_int"), 0.2, TEXT("A Switch on Int by the tick, whose other ways are its Default."), TEXT("Order"), [](FD& On)
	{
		On.Has(FD::Int(), TEXT("Order"));
		On.Begin();
		UK2Node_SwitchInteger* Node = On.Add<UK2Node_SwitchInteger>([](UK2Node_SwitchInteger* Is) { Is->StartIndex = 2; });
		Node->AddPinToSwitchNode();
		Node->AddPinToSwitchNode();
		On.Give(Node, TEXT("Selection"), On.Var(TEXT("Ticks")));
		On.Do(Node);
		On.From(Node, TEXT("2"));
		On.Append(TEXT("Order"), 2);
		On.From(Node, TEXT("3"));
		On.Append(TEXT("Order"), 3);
		On.From(Node, TEXT("Default"));
		On.Append(TEXT("Order"), 9);
	});

	// What a Blueprint starts with, and who may change it
	Drawn(TEXT("defaults/of_each_kind"), 0.2, TEXT("Variables of each type start with their Default Value."), TEXT("Whole Real bYes Said Way Sum"), [](FD& On)
	{
		On.Has(FD::Int(), TEXT("Whole=7 Sum"));
		On.Has(FD::Real(), TEXT("Real=2.5"));
		On.Has(FD::Bool(), TEXT("bYes=true"));
		On.Has(FD::Text(), TEXT("Said=Some"));
		On.Has(FD::Vector(), TEXT("Way=1,2,3"));
		On.Has(FD::ArrayOf(FD::Int()), TEXT("Items=(3,1,2)"));
		On.Begin();
		On.Grow(TEXT("Whole"));
		On.Put(TEXT("Real"), On.Is(TEXT("Add_DoubleDouble"), { { TEXT("A"), On.Var(TEXT("Real")) }, { TEXT("B"), TEXT("0.5") } }));
		On.Append(TEXT("Sum"), Of(On, TEXT("Array_Length"), TEXT("Items")));
	});
	Drawn(TEXT("begins/spawned_and_ticks"), 0.2, TEXT("On Spawned sets what the ticks go on from."), TEXT("Ticks Sum"), [](FD& On)
	{
		On.Has(FD::Int(), TEXT("Sum"));
		On.Begin();
		On.Grow(TEXT("Sum"));
		On.From(On.Event(TEXT("OnSpawned")));
		On.Put(TEXT("Sum"), 100);
	});
	Drawn(TEXT("begins/construction_script"), 0.2, TEXT("The Construction Script sets a variable from another, which the ticks go on from."), TEXT("Ticks Sum"), [](FD& On)
	{
		On.Has(FD::Int(), TEXT("First=20 Sum"));
		On.Begin();
		On.Grow(TEXT("Sum"));
		UEdGraph* Events = On.Graph;
		On.Graph = FBlueprintEditorUtils::FindUserConstructionScript(On.Blueprint);
		TArray<UK2Node_FunctionEntry*> Entry;
		On.Graph->GetNodesOfClass(Entry);
		On.From(Entry[0]);
		On.Put(TEXT("Sum"), On.Is(TEXT("Multiply_IntInt"), { { TEXT("A"), On.Var(TEXT("First")) }, { TEXT("B"), 3 } }));
		On.Graph = Events;
	});

	const auto Adds = [](FD& On) // Each tick, as much as it's told
	{
		On.Has(FD::Int(), TEXT("Ticks Step=5 Sum"));
		On.Begin();
		On.Put(TEXT("Sum"), On.Is(TEXT("Add_IntInt"), { { TEXT("A"), On.Var(TEXT("Sum")) }, { TEXT("B"), On.Var(TEXT("Step")) } }));
		FBlueprintEditorUtils::SetBlueprintOnlyEditableFlag(On.Blueprint, TEXT("Step"), false);
	};
	Scene(TEXT("defaults/own_of_an_instance"), 0.2, TEXT("Three of a Blueprint, two with a value of their own in Details."), [=]
	{
		UClass* Is = Blueprint(TEXT("defaults/adds"), ASimulatedActor::StaticClass(), Adds);
		const auto With = [Is](double X, int32 Step) { return PutOf(Is, FTransform(V(X, 0, 0)), [Step](AActor* One) { if (Step != 5) SetIn(One, TEXT("Step"), Step); }); };
		Watch(TEXT("two"), With(0, 2), TEXT("Sum Step"));
		Watch(TEXT("default"), With(200, 5), TEXT("Sum Step"));
		Watch(TEXT("none"), With(400, 0), TEXT("Sum Step"));
	});
	Scene(TEXT("children/another_default"), 0.2, TEXT("A child Blueprint with nothing but another default for its parent's variable, beside its parent."), [=]
	{
		UClass* Parent = Blueprint(TEXT("defaults/adds"), ASimulatedActor::StaticClass(), Adds);
		UClass* Child = Blueprint(TEXT("children/adds_more"), Parent, [](FD& On) { SetIn(On.Compile()->GetDefaultObject<AActor>(), TEXT("Step"), 9); });
		Watch(TEXT("parent"), PutOf(Parent, FTransform::Identity), TEXT("Sum Step"));
		Watch(TEXT("child"), PutOf(Child, FTransform(V(200, 0, 0))), TEXT("Sum Step"));
		Watch(TEXT("own"), PutOf(Child, FTransform(V(400, 0, 0)), [](AActor* One) { SetIn(One, TEXT("Step"), 1); }), TEXT("Sum Step"));
	});
	Scene(TEXT("children/event_calls_parent"), 0.2, TEXT("A child's Simulated Tick calls its parent's before what it does itself."), [=]
	{
		UClass* Parent = Blueprint(TEXT("defaults/adds"), ASimulatedActor::StaticClass(), Adds);
		UClass* Child = Blueprint(TEXT("children/calls_parent"), Parent, [](FD& On)
		{
			On.Has(FD::Int(), TEXT("Seen"));
			On.Compile();
			On.From(On.Event(TEXT("SimulatedTick")));
			On.Parent(TEXT("SimulatedTick"));
			On.Append(TEXT("Seen"), On.Var(TEXT("Ticks")));
		});
		Watch(TEXT("it"), PutOf(Child, FTransform::Identity), TEXT("Ticks Sum Seen"));
	});
	Scene(TEXT("children/event_of_its_own"), 0.2, TEXT("A child's Simulated Tick is there in its parent's place, which doesn't run."), [=]
	{
		UClass* Parent = Blueprint(TEXT("defaults/adds"), ASimulatedActor::StaticClass(), Adds);
		UClass* Child = Blueprint(TEXT("children/in_its_place"), Parent, [](FD& On)
		{
			On.Has(FD::Int(), TEXT("Seen"));
			On.Compile();
			On.From(On.Event(TEXT("SimulatedTick")));
			On.Grow(TEXT("Seen"));
		});
		Watch(TEXT("it"), PutOf(Child, FTransform::Identity), TEXT("Ticks Sum Seen"));
	});
	Scene(TEXT("children/function_overridden"), 0.2, TEXT("The parent's event calls a function that a child overrides, and a child of that again, each with its parent's."), []
	{
		UClass* Parent = Blueprint(TEXT("children/has_worth"), ASimulatedActor::StaticClass(), [](FD& On)
		{
			On.Has(FD::Int(), TEXT("Ticks Sum"));
			On.Compile();
			On.Function(TEXT("Worth"), {}, { { TEXT("Is"), FD::Int() } });
			On.Returns({ { TEXT("Is"), 3 } });
			On.From(On.Event(TEXT("SimulatedTick")));
			On.Grow(TEXT("Ticks"));
			UEdGraphNode* Asks = On.Do(On.Own(TEXT("Worth"), {}));
			On.Put(TEXT("Sum"), On.Is(TEXT("Add_IntInt"), { { TEXT("A"), On.Var(TEXT("Sum")) }, { TEXT("B"), FFrom(Asks, TEXT("Is")) } }));
		});
		const auto More = [](const TCHAR* Function, int32 By)
		{
			return [=](FD& On)
			{
				On.Compile();
				UEdGraphNode* Its = On.Override(TEXT("Worth"));
				On.Returns({ { TEXT("Is"), FFrom(On.Is(Function, { { TEXT("A"), FFrom(Its, TEXT("Is")) }, { TEXT("B"), By } })) } });
			};
		};
		UClass* Child = Blueprint(TEXT("children/worth_ten_more"), Parent, More(TEXT("Add_IntInt"), 10));
		UClass* Grandchild = Blueprint(TEXT("children/worth_twice"), Child, More(TEXT("Multiply_IntInt"), 2));
		Watch(TEXT("parent"), PutOf(Parent, FTransform::Identity), TEXT("Ticks Sum"));
		Watch(TEXT("child"), PutOf(Child, FTransform(V(200, 0, 0))), TEXT("Ticks Sum"));
		Watch(TEXT("grandchild"), PutOf(Grandchild, FTransform(V(400, 0, 0))), TEXT("Ticks Sum"));
	});

	// Components of the Components tab
	const auto Falls = [](FD& On)
	{
		USCS_Node* Root = On.Part<UBoxComponent>(TEXT("Box"), nullptr, [](UBoxComponent* Box)
		{
			Box->SetBoxExtent(FVector(20));
			Box->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		});
		On.Part<USceneComponent>(TEXT("Hand"), Root, [](USceneComponent* Hand) { Hand->SetRelativeLocation(FVector(50, 0, 10)); });
		On.Part<UPurrBodyComponent>(TEXT("Body"), nullptr, [](UPurrBodyComponent*) {});
		On.Has(FD::Int(), TEXT("Ticks"));
		On.Has(FD::Vector(), TEXT("At"));
		On.Begin();
		On.Put(TEXT("At"), On.Is(TEXT("K2_GetComponentLocation"), { { TEXT("self"), On.Var(TEXT("Hand")) } }, USceneComponent::StaticClass()));
	};
	Scene(TEXT("parts/box_falls"), 1, TEXT("A box with a Purr Body, both of the Components tab, falls on a floor turned, and reads where a component under it is."), [=]
	{
		Floor();
		AActor* Is = PutOf(Blueprint(TEXT("parts/falls"), ASimulatedActor::StaticClass(), Falls), FTransform(FRotator(0, 30, 0), V(0, 0, 150)));
		Watch(TEXT("box"), Is, TEXT("place turn At*"));
		Soft();
		Allow(TEXT("turn"), 15, 3); // It tips as it bounces
	});
	Scene(TEXT("parts/of_a_child"), 0.6, TEXT("A child Blueprint whose box is taller than its parent's."), [=]
	{
		Floor();
		UClass* Parent = Blueprint(TEXT("parts/falls"), ASimulatedActor::StaticClass(), Falls);
		UClass* Child = Blueprint(TEXT("parts/falls_as_well"), Parent, [](FD& On)
		{
			On.Compile();
			const USCS_Node* Box = CastChecked<UBlueprintGeneratedClass>(On.Blueprint->ParentClass)->SimpleConstructionScript->FindSCSNode(TEXT("Box"));
			UBoxComponent* Its = Cast<UBoxComponent>(On.Blueprint->GetInheritableComponentHandler(true)->CreateOverridenComponentTemplate(FComponentKey(Box))); // As its Details do
			if (!Its) return Fail(TEXT("a child Blueprint can't have a component of its parent's changed"));
			Its->SetBoxExtent(FVector(20, 20, 60));
		});
		Watch(TEXT("parent"), PutOf(Parent, FTransform(V(0, 0, 100))), TEXT("place turn"));
		Watch(TEXT("child"), PutOf(Child, FTransform(V(300, 0, 100))), TEXT("place turn"));
		Soft();
		Allow(TEXT("turn"), 15, 3);
	});

	// What a graph makes and takes away
	Drawn(TEXT("made/spawns_and_destroys"), 0.8, TEXT("Match Spawn at the fifth tick, kept in a variable, and Destroy Actor at the thirtieth."), TEXT("Ticks bThere"), [](FD& On)
	{
		UClass* Adds = Blueprint(TEXT("made/counts"), ASimulatedActor::StaticClass(), [](FD& Its)
		{
			Its.Has(FD::Int(), TEXT("Ticks"));
			Its.Begin();
		});
		On.Variable(TEXT("Kept"), FD::Type(S::PC_Object, ASimulatedActor::StaticClass()));
		On.Has(FD::Bool(), TEXT("bThere"));
		On.Begin();
		On.At(5);
		UEdGraphNode* Node = On.Does(TEXT("MatchSpawn"), { { TEXT("Location"), TEXT("100,0,0") } }, UPurrMatchNodes::StaticClass());
		On.Choose(Node, TEXT("Class"), Adds);
		On.Put(TEXT("Kept"), Node);
		On.Back();
		On.At(30);
		On.Does(TEXT("K2_DestroyActor"), { { TEXT("self"), On.Var(TEXT("Kept")) } }, AActor::StaticClass());
		On.Back();
		On.Put(TEXT("bThere"), On.Is(TEXT("IsValid"), { { TEXT("Object"), On.Var(TEXT("Kept")) } }, UKismetSystemLibrary::StaticClass()));
	});
	Drawn(TEXT("moves/turns_and_goes"), 0.5, TEXT("Add Actor Local Rotation, then Add Actor Local Offset, each tick."), TEXT("place turn"), [](FD& On)
	{
		On.Part<USceneComponent>(TEXT("Root"), nullptr, [](USceneComponent*) {});
		On.Begin();
		On.Does(TEXT("K2_AddActorLocalRotation"), { { TEXT("DeltaRotation"), TEXT("0,6,0") } }, AActor::StaticClass());
		On.Does(TEXT("K2_AddActorLocalOffset"), { { TEXT("DeltaLocation"), TEXT("5,0,1") } }, AActor::StaticClass());
	});
}
