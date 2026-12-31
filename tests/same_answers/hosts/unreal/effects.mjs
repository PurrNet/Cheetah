// Where a call can stand in Unreal's C++, for effects.mjs. C++ gives most of an expression no order, so a program says
// how often each call ran, and not when.
import { effects } from "../../effects.mjs";

const source = places => `// file
enum class EKind : uint8 { None, One, Two, Three };
USTRUCT()
struct FPair
{
	GENERATED_BODY()
	UPROPERTY() int32 A = 0;
	UPROPERTY() int32 B = 0;
	FPair() {}
	FPair(int32 InA, int32 InB) : A(InA), B(InB) {}
	int32 Sum(int32 More) const { return A + B * 2 + More; }
	void Raise(int32 By) { A += By; }
	FPair operator+(const FPair& Other) const { return FPair(A + Other.A, B + Other.B); }
};
// class
	UPROPERTY() int32 Trace = 0;
	UPROPERTY() int32 N = 0;
	UPROPERTY() int32 R = 0;
	UPROPERTY() FString S;
	UPROPERTY() bool bB = false;
	UPROPERTY() float F = 0;
	UPROPERTY() EKind Kind = EKind::None;
	UPROPERTY() FPair Pair;
	UPROPERTY() FVector At;
	UPROPERTY() TArray<int32> List;
	UPROPERTY() TMap<int32, int32> Map;
	UPROPERTY() TSet<int32> Set;
	UPROPERTY() TArray<int32> Row;
	UPROPERTY() int32 Age = 0;
	UPROPERTY() int32 Shots = 0;
	UPROPERTY() bool bOpen = false;
	UPROPERTY() TArray<int32> Marks;
	UPROPERTY() AIt* Other = nullptr;
	UPROPERTY() AIt* Near = nullptr;
	int32 Hit(int32 K)
	{
		static const int32 Tens[] = {1, 10, 100, 1000, 10000, 100000, 1000000, 10000000, 100000000};
		Trace += Tens[FMath::Abs(K % 9)];
		N++;
		return K;
	}
	bool Fire(int32 K) { Hit(K); return K % 2 == 1; }
	FString Name(int32 K) { Hit(K); return FString::Printf(TEXT("n%d"), K); }
	EKind Which(int32 K) { Hit(K); return static_cast<EKind>(K % 4); }
	float Half(int32 K) { Hit(K); return K * 0.5f; }
	FPair Two(int32 K) { Hit(K); return FPair(K, K + 1); }
	FVector Place(int32 K) { Hit(K); return FVector(K, K + 1, 0); }
	AIt* Pick(int32 K) { Hit(K); return this; }
	AIt* Found(int32 K) { Hit(K); return K % 2 == 1 ? this : nullptr; }
	int32 Three(int32 X, int32 Y, int32 Z = 3) { return X * 100 + Y * 10 + Z; }
	int32 Raise(int32 By, int32 More = 2) { Age += By; return Age + More; }
	bool Is(int32 Size) { return Shots == Size; }
	void Take(int32 From, int32& To) { To = From + 1; }
	void Grow(int32& What, int32 By) { What += By; }
${places.map(({ name, members, lines }) => `${members && members + "\n"}	int32 Go${name}()\n	{\n${lines.replace(/^(?=.)/gm, "		")}\n		return R;\n	}`).join("\n")}
	void Restart()
	{
		Trace = N = R = 0;
		S = TEXT("");
		bB = false;
		F = 0;
		Kind = EKind::None;
		Pair = FPair();
		At = FVector(0, 0, 0);
		List = {5, 6, 7};
		Map.Empty();
		Map.Add(1, 10);
		Map.Add(2, 20);
		Map.Add(3, 30);
		Set.Empty();
		Set.Add(1);
		Set.Add(2);
		Row = {7, 8, 9};
		Age = 2;
		Shots = 3;
		bOpen = false;
		Marks = {6, 5, 4};
		Other = nullptr;
		Near = this;
	}
	void Tell(const FString& Called, int32 Got)
	{
		Say(Called + FString::Printf(TEXT(" %d %d %d %d [%s] %d %d"), Trace, N, Got, R, *S, bB ? 1 : 0, static_cast<int32>(F * 8)));
		Say(Called + FString::Printf(TEXT(" %d %d %d %d %d"), static_cast<int32>(Kind), Pair.A, Pair.B, static_cast<int32>(At.X * 8), static_cast<int32>(At.Y * 8)));
		int32 All = List.Num(), Some = Marks.Num(), Pairs = Map.Num() * 10 + Set.Num();
		for (int32 X : List) All = (All * 11 + X) % 99991;
		for (int32 X : Marks) Some = (Some * 11 + X) % 99991;
		for (int32 I = 0; I < 20; I++) Pairs = (Pairs * 11 + (Map.Contains(I) ? Map[I] : 0) * 2 + (Set.Contains(I) ? 1 : 0)) % 99991;
		Say(Called + FString::Printf(TEXT(" %d %d %d %d %d %d"), Row[0], Row[1], Row[2], Age, Shots, bOpen ? 1 : 0));
		Say(Called + FString::Printf(TEXT(" %d %d %d %d"), All, Some, Pairs, Other == nullptr ? 0 : 1));
	}
// run
${places.map(({ name }) => `Restart();\n{ int32 Got = Go${name}(); Tell(TEXT("${name}"), Got); }`).join("\n")}
`;

const calls = {
    int: ["Hit(@)", "N", "(R = Hit(@))", "(R += Hit(@))", "N++", "++Age"],
    plain: ["N"],
    bool: ["Fire(@)", "(N > 1)", "(bB = Fire(@))"],
    text: ["Name(@)", "S"],
    kind: ["Which(@)"],
    float: ["Half(@)", "F"],
    pair: ["Two(@)", "Pair"],
    vector: ["Place(@)", "At"],
    gate: ["Pick(@)", "this"],
    found: ["Found(@)"],
    line: ["Hit(@);", "N++;", "R = Hit(@);"],
};

// An object that no call gives. (What the calls change has either value here, as C++ gives an expression no order.)
const reads = { int: ["1"], plain: ["this->N", "List[N % 3]", "Near->Age", "Near->Marks[N % 3]", "Pair.A"], gate: ["Near"], found: ["Near"] };

const nothing = { found: "Found(@ * 2)" };

const shows = {
    int: "R = #int;",
    plain: "R = #plain;",
    bool: "bB = #bool;",
    text: "S = #text;",
    kind: "Kind = #kind;",
    float: "F = #float;",
    pair: "Pair = #pair;",
    vector: "At = #vector;",
    gate: "R = #gate->Age;",
    found: "R = #found == nullptr ? 1 : 2;",
};

const places = {
    int: [
        "#int + #int", "#int - #int * #int", "-#int", "~#int", "#int / #int", "(#int << (#int % 4))", "(#int)", "static_cast<int32>(#int * 0.5f)", "(int32)#float", "int32(#float)", "?(#int, #int)", "?sizeof(#int)",
        "(#bool ? #int : #int)", "Three(#int, #int)", "Three(#int, #int, #int)", "this->Three(#int, #int)", "Row[#int % 3]", "List[#int % 3]", "Map[#int % 3 + 1]", "Map.FindRef(#int)", "Map.FindChecked(#int % 3 + 1)", "*Map.Find(#int % 3 + 1)", "Map.FindOrAdd(#int)",
        "(R = #int)", "(R += #int)", "(Row[#int % 3] = #int)", "Row[#int % 3]++", "++List[#int % 3]", "(List[#int % 3] += #int)", "#gate->Age++",
        "#gate->Age", "#gate->Raise(#int)", "#gate->Raise(#int, #int)", "#gate->Marks[#int % 3]", "#gate->Marks.Num()", "#gate->Pair.A", "#pair.A", "#pair.Sum(#int)", "FPair(#int, #int).Sum(#int)", "FPair{#int, #int}.B", "(#pair + #pair).A", "(*#gate).Age", "Row[#int % 3 == 0 ? 1 : 2]",
        "#text.Len()", "#text.Find(#text)", "FCString::Atoi(*FString::Printf(TEXT(\"4%d\"), #int))", "static_cast<int32>(#kind)", "(int32)#vector.X", "(int32)(#vector + #vector).X", "(int32)FVector(#int, #int, #int).Y", "(int32)FVector::DotProduct(#vector, #vector)",
        "FMath::Max(#int, #int)", "FMath::Min(#int, #int)", "FMath::Abs(#int)", "FMath::Clamp(#int, #int % 9, #int % 9 + 20)", "FMath::RoundToInt(#float)", "FMath::Square(#int)", "FMath::Sign(#int)", "FMath::Max3(#int, #int, #int)",
        "List.Find(#int)", "List.Add(#int)", "List.AddUnique(#int)", "List.IndexOfByPredicate([&](int32 X) { return X > #int; })", "List.IndexOfByKey(#int)", "List.FilterByPredicate([&](int32 X) { return X > #int; }).Num()", "(List.Pop() + #int)", "List.Last(#int % 3)", "List.Remove(#int)", "List.Insert(#int, #int % 3)", "List.RemoveAll([&](int32 X) { return X > #int + 4; })", "Map.Remove(#int)", "(Map.Num() + #int)",
        "[&](int32 X) { return X + #int; }(#int)", "TArray<int32>{#int, #int}.Num()", "TArray<int32>{#int, #int}[1]", "Map.FindAndRemoveChecked(#int % 3 + 1)",
    ],
    bool: [
        "(#bool && #bool)", "(#bool || #bool)", "!#bool", "(#bool & #bool)", "(#bool | #bool)", "#int > #int", "#int == #int", "(#bool ? #bool : #bool)", "#bool != #bool", "#found == nullptr", "!#found", "#gate == this", "#gate->Is(#int)", "IsValid(#found)", "(#found && #bool)",
        "#text == #text", "#text.Contains(#text)", "#text.StartsWith(TEXT(\"n\"))", "#text.IsEmpty()", "(#text + #text).IsEmpty()", "(#text + #text).Contains(#text)", "(#text + #text).Len() > #int", "#text.Equals(#text)", "#kind == EKind::Two", "List.Contains(#int)", "Map.Contains(#int)", "Set.Contains(#int)", "List.IsValidIndex(#int)", "List.ContainsByPredicate([&](int32 X) { return X == #int; })", "#gate->Marks.Contains(#int)", "FMath::IsNearlyEqual(#float, #float)", "#vector == #vector", "#vector.Equals(#vector)", "(#int && #int)", "Map.Find(#int) != nullptr", "Set.Remove(#int) > 0", "bool(#int)",
    ],
    text: [
        "#text + #text", "FString::Printf(TEXT(\"%d\"), #int)", "FString::Printf(TEXT(\"%d-%s\"), #int, *#text)", "FString::FromInt(#int)", "#text.Mid(#int % 2)", "#text.Left(#int)", "#text.Right(#int)", "#text.RightChop(#int % 2)", "#text.ToUpper()", "#text.Replace(TEXT(\"n\"), *#text)", "(#bool ? #text : #text)", "FString(TEXT(\"a\")) + #text", "#text.LeftPad(#int)", "#text.TrimStartAndEnd()", "(S = #text)", "(S += #text)",
    ],
    kind: ["static_cast<EKind>(#int % 4)", "(#bool ? #kind : #kind)", "(EKind)(#int % 4)"],
    float: ["(#float + #float)", "#float * #int", "-#float", "FMath::Sqrt(#float * 0)", "FMath::Lerp(#float, #float, #float)", "FMath::Clamp(#float, -9.f, #float * #float)", "(float)#vector.Y", "FMath::FInterpTo(#float, #float, 0.f, #float)", "(float)#int", "FMath::Max(#float, #float)", "(float)#vector.Size() * 0"],
    pair: ["FPair(#int, #int)", "FPair{#int, #int}", "#pair + #pair", "(#bool ? #pair : #pair)", "#gate->Pair", "(Pair = #pair)"],
    vector: ["FVector(#float, #float, #float)", "(#vector + #vector)", "-#vector", "#vector * #float", "(#bool ? #vector : #vector)", "#gate->At", "FVector(#int, 0, 0)", "FVector::CrossProduct(#vector, #vector)", "FMath::Lerp(#vector, #vector, #float)", "FVector(#float)"],
    gate: ["(#bool ? #gate : #gate)", "#gate->Pick(#int)"],
    found: ["(#bool ? #found : nullptr)", "#gate->Other"],
    line: [
        "Hit(#int);", "?(void)#int;", "#gate;", "#int;", "{ #line #line }", "int32 X = #int, Y = #int; R = X * 10 + Y;", "auto X = #pair; R = X.B;", "const int32 C = 4; R = C + #int;", "int32& Here = Row[#int % 3]; Here += #int;", "int32 X(#int); R = X;", "int32 X{#int}; R = X;", "FPair X(#int, #int); R = X.B;", "FPair X = {#int, #int}; R = X.B;", "const FPair& X = #pair; R = X.B;", "?static_cast<void>(#int);",
        "R = R = #int;", "R -= #int;", "R *= #int;", "R <<= #int % 3;", "bB &= #bool;", "bB |= #bool;", "S += #text;", "N += #int;", "F += #float;", "At += #vector;", "At.X = #float;", "At.X += #float;", "S.Append(#text);", "?Hit(#int), Hit(#int);", "S.Reserve(#int);", "S.AppendInt(#int);",
        "Row[#int % 3] = #int;", "Row[#int % 3] += #int;", "Row[#int % 3]--;", "List[#int % 3] = #int;", "List[#int % 3] += #int;", "Map.Add(#int, #int);", "Map[#int % 3 + 1] += #int;", "Map[#int % 3 + 1]++;", "Map.FindOrAdd(#int) += #int;", "Map.Emplace(#int, #int);", "Map.Remove(#int);", "Set.Add(#int);", "Set.Remove(#int);", "Map.Reserve(#int);", "Set.Reserve(#int);", "Map.Empty(#int);",
        "#gate->Age = #int;", "#gate->Age += #int;", "#gate->Age++;", "--#gate->Shots;", "#gate->Pair.A = #int;", "#gate->Pair = #pair;", "#gate->Pair.Raise(#int);", "#gate->Marks[#int % 3] = #int;", "#gate->Marks[N % 3] = #int;", "#gate->Marks.Add(#int);", "#gate->Raise(#int);", "#gate->Other = #found;", "#gate->bOpen = #bool;", "(*#gate).Raise(#int);", "#gate->Marks.Reserve(#int);",
        "Age += Raise(#int);", "#gate->Age += #gate->Raise(#int);", "Row[N % 3] = #int;", "Row[N % 3] += #int;", "List[N % 3] += #int;", "(N == 0 ? Other : this)->Age += #int;", "(N == 0 ? Other : this)->Age = #int;",
        "if (AIt* It = #found) R = It->Age; else R = #int;", "if (AIt* It = #found; It && #bool) R = 1;", "AIt* It = #found; if (It) It->Raise(#int);", "if (int32* V = Map.Find(#int)) R = *V; else #line", "if (const int32 V = #int) R = V;", "if (#found) R = 1; else R = #int;",
        "Pair = #pair;", "Pair.A = #int;", "Pair.Raise(#int);", "Pair = {#int, #int};", "?auto [X, Y] = #pair; R = X - Y;",
        "if (#bool) R = 1; else R = 2;", "if (#bool) { }", "if (#bool) { } else { }", "if (#bool) { } else R = #int;", "if (#bool) #line else #line", "if (#bool) R = 1; else if (#bool) R = 2; else #line", "?#bool && Fire(#int);", "?#bool ? Hit(#int) : Hit(#int);", "if (#int) R = 1;",
        "while (N < 4 && #bool) N++;", "while (#bool) { R++; N++; if (R > 1 || N > 20) break; }", "do { N++; } while (N < 3 && #bool);", "do #line while (N++ < 4);", "while (N++ < 3) #line",
        "for (int32 I = #int % 5; I < #int % 4 + 5; I += FMath::Max(1, #int)) R += I;", "for (int32 I = 0; I < 2; I++) R += #int;", "?for (; N < 3; Hit(#int)) R++;", "for (int32 I = 0; I < 3; I++) { if (#bool) continue; #line }", "?for (int32 I = 0, J = #int % 9; I < J; I++, J--) R += J;",
        "for (int32 X : #gate->Marks) R += X;", "for (int32 X : #gate->Marks) { }", "for (int32 X : Marks) R += X * #int;", "for (int32& X : Marks) X += #int;", "for (int32 X : {#int, #int}) R = R * 2 + X;", "for (auto& P : Map) R += P.Key * P.Value + #int;", "for (int32 X : TArray<int32>{#int, #int}) R += X;", "for (int32 X : List.FilterByPredicate([&](int32 Y) { return Y > #int; })) R += X;",
        "switch (#int) { case 1: R = #int; break; default: R = #int; break; }", "switch (#int) { }", "switch (#int) { default: break; }", "switch (#kind) { case EKind::One: case EKind::Two: #line break; default: break; }", "switch (#plain) { case 0: #line case 1: #line break; default: R = 9; }", "?switch (int32 V = #int) { case 1: R = V; break; default: R = V + #int; }", "switch (#plain) { case 1 + 0: R = 2; break; default: #line }", "switch (#int) { case 257: R = 1; break; case static_cast<uint8>(257): R = 2; break; default: R = 3; }", "switch (#plain) { case 0: #line break; case 1: R = 5; break; default: R = 9; }",
        "return #int;", "if (#bool) return #int; return #int;", "if (#bool) return #int; else return #int;", "for (int32 I = 0; I < 3; I++) if (#bool) return #int;",
        "Take(#int, R);", "int32 X; Take(#int, X); R = X + #int;", "Grow(R, #int);", "Grow(Row[#int % 3], #int);", "Grow(Pair.A, #int);", "Grow(#gate->Age, #int);",
        "List.Add(#int);", "List.Emplace(#int);", "List.Push(#int);", "List.Insert(#int, #int % 3);", "List.RemoveAt(#int % 3);", "List.RemoveAtSwap(#int % 3);", "List.Remove(#int);", "List.RemoveSingle(#int);", "List.Append(#gate->Marks);", "List.Append({#int, #int});", "List.RemoveAll([&](int32 X) { return X > #int + 4; });", "List.Reserve(#int);", "#gate->Marks.Empty();", "#gate->Marks.Shrink();", "List.SetNum(#int);", "List.SetNumZeroed(#int);", "List.Init(#int, #int);", "List.Swap(#int % 3, #int % 3);", "List.Sort([&](int32 X, int32 Y) { return X > Y; });", "#gate->Marks.Sort();", "List.Empty(#int);", "List.Reset(#int);", "List.AddZeroed(#int % 3 + 2);", "List.AddUnique(#int);", "List.Add_GetRef(#int) += #int;", "List.Pop(); R = List.Num() + #int;",
        "TArray<int32> Made; Made.Reserve(#int); R = Made.Num();", "TArray<int32> Made = {#int, #int}; R = Made[1];", "TArray<int32> Made{#int, #int}; R = Made[1];", "TArray<int32> Made; Made.Init(#int, #int); R = Made.Num();", "TMap<int32, int32> Made; Made.Add(#int, #int); R = Made.Num();", "int32 Made[2] = {#int, #int}; R = Made[1];", "TSet<int32> Made; Made.Add(#int); R = Made.Num();", "TArray<FPair> Made; Made.Add(FPair(#int, #int)); R = Made[0].B;", "TArray<FPair> Made; Made.Emplace(#int, #int); R = Made[0].B;",
        "TArray<int32> Made = {#int, #int};", "?TArray<int32>{#int, #int};", "TSet<int32> Made; Made.Add(#int);", "FPair Made(#int, #int);", "?FPair(#int, #int);", "?FVector(#int, 0, 0);", "#text;", "#vector;", "Map.FindAndRemoveChecked(#int % 3 + 1);", "Three(#int, #int);", "List.Contains(#int);", "Map.FindRef(#int);",
        "?S = FString(TEXT(\"a\u00011,2,3,4\u0002b\")) + #text;", "S = FString(TEXT(\"a\\uFDD0\\uE000b\")) + #text;", "?S = FString(TEXT(\"a\\x01\\x02\")) + #text;",
        ";", "int32 Late; Late = #int; R = Late;", "int32 Never = #int;", "bool bKept = #bool; if (bKept) R = 1;", "Hit(#int); Hit(#int);", "{ int32 X = #int; R = X; } { int32 X = #int; R += X; }", "?check(#bool || true);", "?if (!ensure(#bool)) R = #int;", "UE_LOG(LogTemp, Display, TEXT(\"%d\"), #int);", "?verify(#bool || true);",
        "auto Do = [&](int32 X) { return X + #int; }; R = Do(#int) + Do(2);", "auto Do = [&]() { return #int; }; R = Do() + Do();", "auto Do = [&]() { return #int; }; List.Reserve(Do());", "auto Do = [&]() { return #int; }; Row[Do() % 3] = Do();", "auto Do = [&]() { Hit(#int); }; Do(); Do();", "auto Do = [this](int32 X) { R += X; #line }; Do(#int);", "auto Do = [&](int32 X) { if (#bool) return #int; return X; }; R = Do(#int);", "?auto Do = [&, X = #int]() { return X; }; R = Do() + Do();", "auto Do = [&](int32 X) { R += X; Hit(#int); }; Do(1); Do(2); Do(3);",
        "List.ContainsByPredicate([&](int32 X) { return #bool; });", "List.FilterByPredicate([&](int32 X) { return #bool; });", "List.RemoveAll([&](int32 X) { return #bool; });", "List.IndexOfByPredicate([&](int32 X) { return #bool; });",
        "if (R > 1) #line", "?R = N, Hit(#int);", "?goto Done; Done: #line",
        ["?	TArray<int32>& Held~(int32 K) { Hit(K); return List; }", "Held~(#int)[#int % 3] += #int;"], ["?	TArray<int32>& Held~(int32 K) { Hit(K); return List; }", "Held~(#int)[#int % 3] = #int;"], ["?	TArray<int32>& Held~(int32 K) { Hit(K); return List; }", "Held~(#int)[#int % 3]++;"], ["?	TArray<int32>& Held~(int32 K) { Hit(K); return List; }", "Held~(#int).Add(#int);"], ["?	TMap<int32, int32>& Held~(int32 K) { Hit(K); return Map; }", "Held~(#int)[#int % 3 + 1] += #int;"],
        ["	FVector Here~() const { return At; }\n	FVector Move~(int32 K) { At = FVector(K, 0, 0); return At; }", "bB = Here~().Equals(Move~(#int));"], ["	FString Said~() const { return S; }\n	FString Name~(int32 K) { S = FString::FromInt(K); return S; }", "bB = Said~().Equals(Name~(#int));"], ["	FPair Both~() const { return Pair; }\n	int32 Put~(int32 K) { Pair.A = K; return K; }", "R = Both~().Sum(Put~(#int));"],
        ["	int32 Half~() const { return Shots; }", "R = Half~() + #int;"], ["	int32 Once~(int32 X) { return X * #int; }", "R = Once~(#int) + Once~(#int);"], ["	void Do~() { if (#bool) return; #line }", "Do~(); Do~();"], ["	void Go~Void() { return Do~(#int); }\n	void Do~(int32 X) { Hit(X); }", "Go~Void();"], ["	bool Ask~() { return #bool && #bool; }", "while (N < 5 && Ask~()) N++;"],
        ["	int32 Opt~(int32 X, int32 Y = 5) { return X - Y; }", "R = Opt~(#int) + Opt~(#int, #int);"], ["	int32 Deep~(int32 X) { if (X == 0) return #int; return Deep~(X - 1) + #int; }", "R = Deep~(2);"], ["	FPair Both~() { return FPair(#int, #int); }", "R = Both~().B;"], ["	FPair Both~() { return {#int, #int}; }", "R = Both~().B;"], ["	static int32 Twice~(int32 X) { return X + X; }", "R = Twice~(#int);"], ["	TArray<int32> Some~() { return {#int, #int}; }", "R = Some~()[1];"], ["	void None~(int32 X) { }", "None~(#int);"], ["	int32 Own~(const TArray<int32>& Of) { return Of.Num(); }", "R = Own~({#int, #int});"], ["	void Say~(const FString& What) { S = What; }", "Say~(FString::Printf(TEXT(\"%d%s\"), #int, *#text));"], ["	int32& Ref~(int32 I) { return Row[I % 3]; }", "Ref~(#int) += #int;"], ["	UPROPERTY() int32 Late~ = 0;\n	void Set~(int32 To = 4) { Late~ = To; }", "Set~(#int); Set~(); R = Late~;"],
    ],
};

const changes = /(^|[^=!<>])=(?!=)|\+\+|--|\b(Raise|Add|AddUnique|Insert|Remove|RemoveAll|Pop|FindOrAdd)\(/;

export default effects({ places, calls, reads, nothing, shows, source, changes });
