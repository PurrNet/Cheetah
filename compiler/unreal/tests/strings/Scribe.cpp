#include "Scribe.h"
#include "Kismet/KismetStringLibrary.h"

void AScribe::Work()
{
	Formats(7, 3.14159f, 12345678901);
	Reads();
	Changes();
	Splits();
	Letters();
	Numbers();
	Lists();
	Nodes();
	Names(TEXT("scribeblue"));
}

void AScribe::Formats(int32 N, float X, int64 Far)
{
	const uint8 Small = 9;
	const double Exact = 1234.5;
	const FString Name = TEXT("Ann");
	Say(FString::Printf(TEXT("%02d:%02d.%03d"), N / 60, N, N * 10));
	Say(FString::Printf(TEXT("[%5d] [%-5d] [%05d] [%+d] [%+d]"), N, N, -N, N, -N));
	Say(FString::Printf(TEXT("[%6.2f] [%-8.1f] [%07.2f] [%.0f] [%f] [%+.1f]"), X, X, -X, X, X, X));
	Say(FString::Printf(TEXT("[%10s] [%-10s] [%.2s] [%s]"), *Name, *Name, *Name, TEXT("{plain}")));
	Say(FString::Printf(TEXT("%lld %x %X %08x %c%c 100%%"), Far, 255, 255, 48879, TEXT('o'), TEXT('k')));
	Say(FString::Printf(TEXT("%d %d %.1f"), Small, N > 3, Exact) + TEXT(" ")
		TEXT("joined \"quoted\" \\ \u00e9\ttab"));
	Say(FString::Printf(TEXT("%.2f"), 16777216.f) + FString::Printf(TEXT(" %.3f"), 12345.678f));
	Say(FString::FromInt(-N) + TEXT("|") + FString::FormatAsNumber(1234567) + TEXT("|") + FString::ChrN(3, TEXT('-')) + FString::Chr(TEXT('>')));
	Say(FString::SanitizeFloat(1.5) + TEXT(" ") + FString::SanitizeFloat(2.0) + TEXT(" ") + FString::SanitizeFloat(2.0, 0) + TEXT(" ") + FString::SanitizeFloat(0.25, 3) + TEXT(" ") + FString::SanitizeFloat(X));
	Say(LexToString(N) + LexToString(N > 3) + TEXT(" ") + LexToString(X) + LexToString(Name));
	Say(UEnum::GetValueAsString(Mood));
}

void AScribe::Reads()
{
	const FString Path = TEXT("Maps/Arena/Red.umap"), Nothing;
	Is(TEXT("contains"), Path.Contains(TEXT("arena")));
	Is(TEXT("contains, cased"), Path.Contains(TEXT("arena"), ESearchCase::CaseSensitive));
	Is(TEXT("contains nothing"), Path.Contains(Nothing));
	Is(TEXT("starts"), Path.StartsWith(TEXT("maps/")));
	Is(TEXT("starts, cased"), Path.StartsWith(TEXT("maps/"), ESearchCase::CaseSensitive));
	Is(TEXT("starts with nothing"), Path.StartsWith(Nothing));
	Is(TEXT("ends"), Path.EndsWith(TEXT(".UMAP")));
	Is(TEXT("ends, cased"), Path.EndsWith(TEXT(".UMAP"), ESearchCase::CaseSensitive));
	Is(TEXT("equals"), Path.Equals(TEXT("maps/arena/red.umap")));
	Is(TEXT("equals, any case"), Path.Equals(TEXT("maps/arena/red.umap"), ESearchCase::IgnoreCase));
	Is(TEXT("=="), Path == TEXT("maps/arena/red.umap"));
	Is(TEXT("<"), FString(TEXT("apple")) < FString(TEXT("Banana")));
	Is(TEXT("compares below"), FString(TEXT("a")).Compare(TEXT("B")) > 0 && FString(TEXT("a")).Compare(TEXT("B"), ESearchCase::IgnoreCase) < 0);
	Say(FString::Printf(TEXT("%d %d %d %d"), Path.Find(TEXT("A")), Path.Find(TEXT("A"), ESearchCase::CaseSensitive), Path.Find(TEXT("a"), ESearchCase::IgnoreCase, ESearchDir::FromEnd),
		Path.Find(TEXT("none"))));
	Say(FString::Printf(TEXT("%d %d"), Path.Find(TEXT("/"), ESearchCase::IgnoreCase, ESearchDir::FromStart, 5), Path.Find(TEXT("/"), ESearchCase::IgnoreCase, ESearchDir::FromEnd, 8)));
	int32 At = -5;
	Is(TEXT("a dot"), Path.FindChar(TEXT('.'), At) && At == 14);
	Is(TEXT("the last slash"), Path.FindLastChar(TEXT('/'), Where));
	Say(FString::Printf(TEXT("%d %d"), At, Where));
	Say(Path.Left(4) + TEXT("|") + Path.Right(5) + TEXT("|") + Path.Mid(5, 5) + TEXT("|") + Path.Mid(11) + TEXT("|") + Path.LeftChop(5) + TEXT("|") + Path.RightChop(11));
	Say(Path.Left(-1) + TEXT("|") + Path.Right(-1) + TEXT("|") + Path.Mid(-2, 5) + TEXT("|") + Path.Left(100) + TEXT("|") + Path.Right(100) + TEXT("|") + Path.LeftChop(100));
	Say(Path.ToUpper() + Path.ToLower() + Path.Reverse());
	Say(Path.Replace(TEXT("R"), TEXT("_")) + Path.Replace(TEXT("R"), TEXT("_"), ESearchCase::CaseSensitive) + Path.Replace(TEXT("/"), TEXT("")));
	Say(TEXT("[") + Line.TrimStart() + TEXT("] [") + Line.TrimEnd() + TEXT("] [") + Line.TrimStartAndEnd() + TEXT("]"));
	Say(TEXT("[") + FString(TEXT("ab")).LeftPad(5) + TEXT("] [") + FString(TEXT("ab")).RightPad(5) + TEXT("]"));
	Is(TEXT("empty"), Nothing.IsEmpty() && Nothing.Len() == 0 && !Path.IsValidIndex(Path.Len()));
}

void AScribe::Changes()
{
	FString Text = TEXT("Say hello");
	Text += TEXT(" there");
	Text += TEXT('!');
	Text.Append(TEXT("?"));
	Text.AppendChar(TEXT('.'));
	Text.AppendInt(Text.Len());
	Text.Appendf(TEXT(" %02d"), 5);
	Say(Text);
	Is(TEXT("a command"), Text.RemoveFromStart(TEXT("say ")));
	Is(TEXT("no command"), Text.RemoveFromStart(TEXT("tell ")) || Text.RemoveFromEnd(TEXT("06")));
	Is(TEXT("its end"), Text.RemoveFromEnd(TEXT(" 05"), ESearchCase::CaseSensitive));
	Text.InsertAt(0, TEXT('<'));
	Text.InsertAt(Text.Len(), TEXT(">>"));
	Text.RemoveAt(Text.Len() - 1);
	Text.RemoveAt(1, 2);
	Say(Text);
	const int32 Replaced = Text.ReplaceInline(TEXT("L"), TEXT("r"));
	Say(FString::Printf(TEXT("%d of them, "), Replaced) + Text);
	Text.ToUpperInline();
	Text.LeftInline(6);
	Text.RightChopInline(1);
	Say(Text);
	Line.TrimStartAndEndInline();
	Line.MidInline(5, 7);
	Say(Line);
	Text.Empty();
	Say(Text);
}

void AScribe::Splits()
{
	FString Key, Value, Rest = TEXT("a=b=c");
	Is(TEXT("splits"), Rest.Split(TEXT("="), &Key, &Value));
	Say(Key + TEXT("|") + Value);
	Is(TEXT("from its end"), Rest.Split(TEXT("="), &Key, nullptr, ESearchCase::IgnoreCase, ESearchDir::FromEnd));
	Say(Key + TEXT("|") + Value);
	Is(TEXT("into itself"), Rest.Split(TEXT("="), nullptr, &Rest));
	Say(Rest);
	Is(TEXT("over itself"), Key.Split(TEXT("="), &Key, &Rest));
	Is(TEXT("by what it hasn't"), Rest.Split(TEXT(";"), &Key, &Value));
	Say(Rest + TEXT("|") + Key + TEXT("|") + Value);
	TArray<FString> Parts;
	Say(FString::Printf(TEXT("%d "), FString(TEXT("one,,two,")).ParseIntoArray(Parts, TEXT(","))));
	Say(FString::Join(Parts, TEXT("+")));
	Say(FString::Printf(TEXT("%d "), FString(TEXT("one,,two,")).ParseIntoArray(Parts, TEXT(","), false)));
	Say(FString::Join(Parts, TEXT("+")));
	Say(FString::Printf(TEXT("%d "), FString(TEXT("oneANDtwo")).ParseIntoArray(Parts, TEXT("and"))));
	Say(FString::Join(Parts, TEXT("+")));
}

void AScribe::Letters()
{
	int32 Capitals = 0, Digits = 0, Sum = 0;
	FString Turned;
	const FString Text = TEXT("Room 42b, OK?");
	for (const TCHAR C : Text)
	{
		if (FChar::IsUpper(C)) Capitals++;
		if (FChar::IsDigit(C))
		{
			Digits++;
			Sum += C - '0';
		}
		if (C == TEXT(' ')) continue;
		Turned += FChar::IsLower(C) ? FChar::ToUpper(C) : FChar::ToLower(C);
	}
	Say(FString::Printf(TEXT("%d %d %d %s"), Capitals, Digits, Sum, *Turned));
	const TCHAR First = Text[0], Next = TCHAR(First + 1);
	Say(FString::Printf(TEXT("%c %c %d"), First, Next, int32(Text[Text.Len() - 1])));
	Is(TEXT("letters"), FChar::IsAlpha(First) && !FChar::IsAlpha(Text[5]) && FChar::IsAlnum(Text[5]) && FChar::IsPunct(Text[8]) && FChar::IsWhitespace(Text[4]) && FChar::IsHexDigit(Text[7]));
	switch (Text[6])
	{
	case TEXT('2'): Say(TEXT("two")); break;
	default: Say(TEXT("something else")); break;
	}
}

void AScribe::Numbers()
{
	Say(FString::Printf(TEXT("%d %d %d %d"), FCString::Atoi(TEXT(" -42 apples")), FCString::Atoi(TEXT("none")), FCString::Atoi(TEXT("+7")), FCString::Atoi(TEXT("2147483647"))));
	Say(FString::Printf(TEXT("%.3f %.3f %.1f %.1f"), FCString::Atof(TEXT("1.5e2x")), FCString::Atod(TEXT("-.25")), FCString::Atod(TEXT("3.")), FCString::Atof(TEXT("e"))));
	Say(FString::Printf(TEXT("%lld"), FCString::Atoi64(TEXT("-9000000000"))));
	Is(TEXT("numeric"), FString(TEXT("-12.5")).IsNumeric() && !FString(TEXT("1.2.3")).IsNumeric() && !FString(TEXT("12a")).IsNumeric() && !FString().IsNumeric());
	Is(TEXT("true"), FString(TEXT("True")).ToBool() && FString(TEXT("1")).ToBool() && !FString(TEXT("no")).ToBool());
	int32 N = 5;
	Is(TEXT("a number"), LexTryParseString(N, TEXT("12")));
	Is(TEXT("zero"), LexTryParseString(N, TEXT("0")));
	Is(TEXT("not one"), LexTryParseString(N, TEXT("x")));
	float X = 0;
	LexFromString(X, TEXT("2.5"));
	Say(FString::Printf(TEXT("%d %.1f"), N, X));
}

void AScribe::Lists()
{
	TArray<FString> Names = {TEXT("Ann"), TEXT("bob"), TEXT("Ann"), TEXT("Cid")};
	Is(TEXT("in the list"), Names.Contains(TEXT("ANN")) && !Names.Contains(TEXT("Dan")));
	Names.AddUnique(TEXT("BOB"));
	Names.AddUnique(TEXT("Eve"));
	Say(FString::Printf(TEXT("%d %d"), Names.Num(), Names.Find(TEXT("cid"))));
	const int32 Removed = Names.Remove(TEXT("ann"));
	Say(FString::Printf(TEXT("%d "), Removed) + FString::Join(Names, TEXT(" ")));
}

void AScribe::Nodes()
{
	const FString Path = TEXT("Maps/Arena/Red.umap");
	Is(TEXT("a map"), Path.MatchesWildcard(TEXT("maps/*.UMAP")) && Path.MatchesWildcard(TEXT("*a?/R?d.*")) && !Path.MatchesWildcard(TEXT("maps/*"), ESearchCase::CaseSensitive));
	Is(TEXT("as it is"), Path.MatchesWildcard(Path) && Path.MatchesWildcard(TEXT("*")) && Path.MatchesWildcard(TEXT("Maps/Arena/Red.umap?")) && !Path.MatchesWildcard(TEXT("?")) && !Path.MatchesWildcard(TEXT("")));
	Say(FString::Printf(TEXT("%d %d %d"), UKismetStringLibrary::FindSubstring(Path, TEXT("A")), UKismetStringLibrary::FindSubstring(Path, TEXT("A"), true, true), UKismetStringLibrary::FindSubstring(Path, TEXT("a"), false, false, 7)));
	Is(TEXT("contains"), UKismetStringLibrary::Contains(Path, TEXT("RED")) && !UKismetStringLibrary::Contains(Path, TEXT("RED"), Path.Len() > 3));
	Say(FString::Join(UKismetStringLibrary::ParseIntoArray(TEXT("a  b c")), TEXT("|")) + FString::Join(UKismetStringLibrary::ParseIntoArray(TEXT("a,,b"), TEXT(","), false), TEXT("|")));
	Say(FString::Join(UKismetStringLibrary::GetCharacterArrayFromString(TEXT("Hello")), TEXT("-")));
	Say(UKismetStringLibrary::TimeSecondsToString(65.5f) + TEXT(" ") + UKismetStringLibrary::TimeSecondsToString(-3599.996f) + TEXT(" ") + UKismetStringLibrary::TimeSecondsToString(0));
}

void AScribe::Names(FName Side)
{
	static const FName Green(TEXT("ScribeGreen"));
	Say(Team.ToString() + TEXT(" ") + Nobody.ToString() + TEXT(" ") + Blue.ToString() + TEXT(" ") + Green.ToString() + TEXT(" ") + FName(NAME_None).ToString() + TEXT(" ") + LexToString(Team));
	Is(TEXT("the same"), Side == Blue && Side != Green && Team == TEXT("SCRIBERED") && Blue.IsEqual(Side) && !Blue.IsEqual(Side, ENameCase::CaseSensitive));
	Is(TEXT("none"), Nobody.IsNone() && Nobody == NAME_None && FName(TEXT("none")).IsNone() && !Team.IsNone() && Team != NAME_None && Nobody.IsValid());
	FString Worked = TEXT("Scribe");
	Worked += FString::FromInt(7);
	const FName Seven(*Worked), Word(*Worked.Left(0));
	Is(TEXT("worked out"), Seven == TEXT("scribe7") && Word.IsNone() && FName(*Nobody.ToString()).IsNone());
	Is(TEXT("in order"), Blue.LexicalLess(Green) && Green.Compare(Blue) > 0 && Side.Compare(Blue) == 0);
	Team = Side == Blue ? Green : Side;
	FString Told;
	Team.ToString(Told);
	Marks = {Blue, TEXT("ScribeOwl")};
	Marks.AddUnique(TEXT("SCRIBEOWL"));
	Marks.Add(Seven);
	Say(FString::Printf(TEXT("%s %d %d %d"), *Told, Marks.Num(), Marks.Find(TEXT("scribeowl")), Marks.Contains(Green)));
	Held.Add(TEXT("ScribeKey"), 2);
	Held.Add(TEXT("SCRIBEKEY"), 3);
	Held.FindOrAdd(Blue) += 5;
	Held.FindOrAdd(Side) += 5;
	const int32* Has = Held.Find(Side);
	Say(FString::Printf(TEXT("%d %d %d %d"), Held.Num(), Held.FindRef(TEXT("scribekey")), Has ? *Has : 0, Held.Contains(Seven)));
	TSet<FName> Seen;
	for (const FName& One : Marks) Seen.Add(One);
	Seen.Add(Side);
	Seen.Add(Green);
	int32 There = 0;
	for (const FName One : Seen) There += Marks.Contains(One);
	Say(FString::Printf(TEXT("%d %d %d"), Seen.Num(), Seen.Contains(TEXT("SCRIBEGREEN")), There));
}
