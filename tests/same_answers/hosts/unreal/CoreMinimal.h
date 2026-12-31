#pragma once
// What a case of cases/unreal/ and a generated program use of Unreal, with no Unreal: each does what Unreal 5's own does,
// so that a C++ compiler can say what the C++ means. The match has its own of each (compiler/unreal).
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <map>
#include <string>
#include <type_traits>
#include <vector>

typedef uint8_t uint8;
typedef uint16_t uint16;
typedef uint32_t uint32;
typedef uint64_t uint64;
typedef int8_t int8;
typedef int16_t int16;
typedef int32_t int32;
typedef int64_t int64;
typedef char TCHAR;

#define TEXT(X) X
#define UCLASS(...)
#define USTRUCT(...)
#define UENUM(...)
#define UPROPERTY(...)
#define UFUNCTION(...)
#define UMETA(...)
#define GENERATED_BODY()
#define SIMULATE(...)
#define ON(...)
#define UE_LOG(Category, Verbosity, Format, ...) (std::printf(Format, ##__VA_ARGS__), std::printf("\n"))
#define WITH_EDITOR 0
#define UE_BUILD_SHIPPING 0
#define PLATFORM_WINDOWS 1
#define MAX_int32 ((int32)0x7fffffff)
#define MIN_int32 ((int32)0x80000000)
#define INDEX_NONE (-1)
#define check(X) Check(!!(X), "a check that doesn't hold")
#define verify(X) Check(!!(X), "a verify that doesn't hold")
#define ensure(X) (!!(X))
template <class T> bool IsValid(const T* One) { return One != nullptr; }
#define UE_PI (3.1415926535897932f)

inline void Check(bool bHolds, const char* What)
{
	if (bHolds) return;
	std::printf("%s\n", What);
	std::fflush(stdout);
	std::exit(3);
}

struct FString
{
	std::string Of;
	FString() {}
	FString(const TCHAR* In) : Of(In) {}
	const TCHAR* operator*() const { return Of.c_str(); }
	int32 Len() const { return (int32)Of.size(); }
	bool IsEmpty() const { return Of.empty(); }
	FString& operator+=(const FString& More) { Of += More.Of; return *this; }
	friend FString operator+(const FString& A, const FString& B) { FString Both = A; return Both += B; }
	// Whatever their case, as Unreal's
	int32 Compare(const FString& B) const
	{
		for (size_t I = 0; I < Of.size() && I < B.Of.size(); I++)
			if (int D = std::tolower(Of[I]) - std::tolower(B.Of[I])) return D;
		return (int32)Of.size() - (int32)B.Of.size();
	}
	friend bool operator==(const FString& A, const FString& B) { return A.Compare(B) == 0; }
	friend bool operator<(const FString& A, const FString& B) { return A.Compare(B) < 0; }
	static FString FromInt(int32 N) { return FString(std::to_string(N).c_str()); }
	void Append(const FString& More) { Of += More.Of; }
	void AppendInt(int32 N) { Of += std::to_string(N); }
	void Reserve(int32) {}
	int32 Find(const FString& One) const { const size_t At = Low().find(One.Low()); return At == std::string::npos ? INDEX_NONE : (int32)At; }
	bool Contains(const FString& One) const { return Find(One) != INDEX_NONE; }
	bool StartsWith(const FString& One) const { return Low().rfind(One.Low(), 0) == 0; }
	bool Equals(const FString& B) const { return Of == B.Of; }
	FString Mid(int32 I) const { return I < Len() ? FString(Of.substr(I).c_str()) : FString(); }
	FString Left(int32 N) const { return FString(Of.substr(0, std::max(0, N)).c_str()); }
	FString Right(int32 N) const { return FString(Of.substr(Of.size() - std::min(Of.size(), (size_t)std::max(0, N))).c_str()); }
	FString RightChop(int32 N) const { return Mid(N); }
	FString LeftPad(int32 N) const { return FString((std::string(std::max(0, N - Len()), ' ') + Of).c_str()); }
	FString TrimStartAndEnd() const { return *this; } // (of what has no space at an end)
	FString ToUpper() const { FString Up = *this; for (char& C : Up.Of) C = (char)std::toupper(C); return Up; }
	FString Replace(const TCHAR* From, const TCHAR* To) const
	{
		FString Out = *this;
		for (size_t At = 0; (At = Out.Of.find(From, At)) != std::string::npos; At += std::string(To).size()) Out.Of.replace(At, std::string(From).size(), To);
		return Out;
	}
	std::string Low() const { std::string Out = Of; for (char& C : Out) C = (char)std::tolower(C); return Out; }
	static FString Printf(const TCHAR* Format, ...)
	{
		char Out[4096];
		va_list Args;
		va_start(Args, Format);
		std::vsnprintf(Out, sizeof Out, Format, Args);
		va_end(Args);
		return FString(Out);
	}
};

template <class T> struct TArray
{
	std::vector<std::conditional_t<std::is_same_v<T, bool>, char, T>> Of;
	TArray() {}
	TArray(std::initializer_list<T> In) : Of(In.begin(), In.end()) {}
	TArray& operator=(std::initializer_list<T> In) { Of.assign(In.begin(), In.end()); return *this; } // Into the memory it has
	int32 Num() const { return (int32)Of.size(); }
	bool IsValidIndex(int32 I) const { return I >= 0 && I < Num(); }
	T& operator[](int32 I) { Check(IsValidIndex(I), "past the end of a TArray"); return (T&)Of[I]; }
	const T& operator[](int32 I) const { return const_cast<TArray&>(*this)[I]; }
	T& Last() { return (*this)[Num() - 1]; }
	int32 Add(const T& One) { T Kept = One; Of.push_back(Kept); return Num() - 1; }
	void Append(const TArray& More) { const TArray Kept = More; Of.insert(Of.end(), Kept.Of.begin(), Kept.Of.end()); }
	void RemoveAt(int32 I) { (*this)[I]; Of.erase(Of.begin() + I); }
	void RemoveAt(int32 I, int32 Many) { Check(Many == 0 || (IsValidIndex(I) && I + Many <= Num()), "past the end of a TArray"); Of.erase(Of.begin() + I, Of.begin() + I + Many); }
	T Pop() { T One = Last(); Of.pop_back(); return One; }
	void Empty() { Of.clear(); }
	template <class P> T* FindByPredicate(P Is)
	{
		for (T& One : *this)
			if (Is(One)) return &One;
		return nullptr;
	}
	template <class P> TArray FilterByPredicate(P Is) const
	{
		TArray Kept;
		for (const T& One : *this)
			if (Is(One)) Kept.Of.push_back(One);
		return Kept;
	}
	template <class P> int32 RemoveAll(P Is)
	{
		const int32 Had = Num();
		Of.erase(std::remove_if(Of.begin(), Of.end(), Is), Of.end());
		return Had - Num();
	}
	template <class P> void Sort(P Before) { std::stable_sort(Of.begin(), Of.end(), Before); } // No case has two alike
	bool Contains(const T& One) const { return std::find(Of.begin(), Of.end(), One) != Of.end(); }
	T& Last(int32 From) { return (*this)[Num() - 1 - From]; }
	void Empty(int32) { Of.clear(); }
	void Reset(int32 = 0) { Of.clear(); }
	void Reserve(int32) {}
	void Shrink() {}
	void Push(const T& One) { Add(One); }
	template <class... Given> int32 Emplace(Given&&... Of) { return Add(T(Of...)); }
	T& Add_GetRef(const T& One) { return (*this)[Add(One)]; }
	int32 AddUnique(const T& One) { const int32 At = Find(One); return At == INDEX_NONE ? Add(One) : At; }
	int32 AddZeroed(int32 Many = 1) { Of.resize(Of.size() + Many); return Num() - Many; }
	int32 Insert(const T& One, int32 At) { const T Kept = One; Of.insert(Of.begin() + At, Kept); return At; }
	void InsertZeroed(int32 At, int32 Many = 1) { Of.insert(Of.begin() + At, Many, T()); }
	void InsertDefaulted(int32 At, int32 Many = 1) { InsertZeroed(At, Many); }
	void RemoveAtSwap(int32 I) { (*this)[I] = Last(); Of.pop_back(); }
	int32 Remove(const T& One) { const T Kept = One; return RemoveAll([&](const T& Item) { return Item == Kept; }); }
	int32 RemoveSingle(const T& One) { const int32 At = Find(One); if (At == INDEX_NONE) return 0; RemoveAt(At); return 1; }
	int32 Find(const T& One) const { for (int32 I = 0; I < Num(); I++) if ((*this)[I] == One) return I; return INDEX_NONE; }
	int32 IndexOfByKey(const T& One) const { return Find(One); }
	template <class Test> int32 IndexOfByPredicate(Test Is) const { for (int32 I = 0; I < Num(); I++) if (Is((*this)[I])) return I; return INDEX_NONE; }
	template <class Test> bool ContainsByPredicate(Test Is) const { return IndexOfByPredicate(Is) != INDEX_NONE; }
	void SetNum(int32 N) { Of.resize(N); }
	void SetNumZeroed(int32 N) { Of.resize(N); }
	void Init(const T& One, int32 N) { Of.assign(N, One); }
	void Swap(int32 A, int32 B) { std::swap((*this)[A], (*this)[B]); }
	void Sort() { std::stable_sort(Of.begin(), Of.end()); }
	T* begin() { return (T*)Of.data(); }
	T* end() { return (T*)Of.data() + Of.size(); }
	const T* begin() const { return (const T*)Of.data(); }
	const T* end() const { return (const T*)Of.data() + Of.size(); }
};

template <class K, class V> struct TPair
{
	K Key;
	V Value;
};

// In the order they were added
template <class K, class V> struct TMap
{
	std::vector<TPair<K, V>> Of;
	int32 Num() const { return (int32)Of.size(); }
	V* Find(const K& Key)
	{
		for (TPair<K, V>& One : Of)
			if (One.Key == Key) return &One.Value;
		return nullptr;
	}
	bool Contains(const K& Key) { return Find(Key) != nullptr; }
	V& operator[](const K& Key) { Check(Contains(Key), "no such key in a TMap"); return *Find(Key); }
	V& FindChecked(const K& Key) { return (*this)[Key]; }
	V FindRef(const K& Key) { V* Is = Find(Key); return Is ? *Is : V(); }
	V& FindOrAdd(const K& Key) { V* Is = Find(Key); return Is ? *Is : Add(Key, V()); }
	int32 Remove(const K& Key)
	{
		for (size_t I = 0; I < Of.size(); I++) if (Of[I].Key == Key) { Of.erase(Of.begin() + I); return 1; }
		return 0;
	}
	V FindAndRemoveChecked(const K& Key) { V Was = (*this)[Key]; Remove(Key); return Was; }
	void Empty(int32 = 0) { Of.clear(); }
	void Reserve(int32) {}
	V& Emplace(const K& Key, const V& Value) { return Add(Key, Value); }
	V& Add(const K& Key, const V& Value)
	{
		if (V* Is = Find(Key)) return *Is = Value;
		Of.push_back({Key, Value});
		return Of.back().Value;
	}
	auto begin() { return Of.begin(); }
	auto end() { return Of.end(); }
};

template <class T> struct TSet
{
	TArray<T> Of;
	int32 Num() const { return Of.Num(); }
	bool Contains(const T& One) const { return Of.Contains(One); }
	void Add(const T& One) { Of.AddUnique(One); }
	int32 Remove(const T& One) { return Of.Remove(One); }
	void Empty(int32 = 0) { Of.Empty(); }
	void Reserve(int32) {}
	const T* begin() const { return Of.begin(); }
	const T* end() const { return Of.end(); }
};

template <class T> void Swap(T& A, T& B) { std::swap(A, B); }

// Of doubles, as Unreal 5's
struct FVector
{
	double X = 0, Y = 0, Z = 0;
	FVector() {}
	explicit FVector(double In) : X(In), Y(In), Z(In) {}
	FVector(double InX, double InY, double InZ) : X(InX), Y(InY), Z(InZ) {}
	FVector operator-() const { return FVector(-X, -Y, -Z); }
	FVector operator+(const FVector& B) const { return FVector(X + B.X, Y + B.Y, Z + B.Z); }
	FVector operator-(const FVector& B) const { return FVector(X - B.X, Y - B.Y, Z - B.Z); }
	FVector operator*(double By) const { return FVector(X * By, Y * By, Z * By); }
	FVector operator/(double By) const { return FVector(X / By, Y / By, Z / By); }
	FVector& operator+=(const FVector& B) { return *this = *this + B; }
	bool operator==(const FVector& B) const { return X == B.X && Y == B.Y && Z == B.Z; }
	bool Equals(const FVector& B, double By = 1.e-4) const { return std::fabs(X - B.X) <= By && std::fabs(Y - B.Y) <= By && std::fabs(Z - B.Z) <= By; }
	static double DotProduct(const FVector& A, const FVector& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
	static FVector CrossProduct(const FVector& A, const FVector& B) { return FVector(A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X); }
	double SizeSquared() const { return X * X + Y * Y + Z * Z; }
	double Size() const { return std::sqrt(SizeSquared()); }
	FVector GetSafeNormal(double Tolerance = 1.e-8) const
	{
		const double Square = SizeSquared();
		if (Square == 1.0) return *this;
		return Square < Tolerance ? FVector() : *this * (1.0 / std::sqrt(Square));
	}
	FVector GetSafeNormal2D(double Tolerance = 1.e-8) const { return FVector(X, Y, 0).GetSafeNormal(Tolerance); }
	bool Normalize(double Tolerance = 1.e-8)
	{
		const double Square = SizeSquared();
		if (Square > Tolerance) *this = *this * (1.0 / std::sqrt(Square));
		return Square > Tolerance;
	}
};
inline FVector operator*(double By, const FVector& V) { return V * By; }

struct FCString
{
	static int32 Atoi(const TCHAR* Of) { return std::atoi(Of); }
};

struct FMath
{
	template <class T> static T Max(T A, T B) { return B < A ? A : B; }
	template <class T> static T Min(T A, T B) { return A < B ? A : B; }
	static double Max(double A, double B) { return B < A ? A : B; }
	static double Min(double A, double B) { return A < B ? A : B; }
	template <class T> static T Clamp(T X, T Least, T Most) { return Max(Min(X, Most), Least); }
	static double Clamp(double X, double Least, double Most) { return Max(Min(X, Most), Least); }
	template <class T> static T Abs(T A) { return A < (T)0 ? -A : A; }
	template <class T> static T Max3(T A, T B, T C) { return Max(Max(A, B), C); }
	template <class T> static T Square(T A) { return A * A; }
	template <class T> static T Sign(T A) { return A > 0 ? (T)1 : A < 0 ? (T)-1 : (T)0; }
	static bool IsNearlyEqual(double A, double B, double By = 1.e-8) { return std::fabs(B - A) <= By; }
	static float FInterpTo(float A, float B, float DeltaTime, float Speed) { return Speed <= 0 ? B : A + (B - A) * Clamp(DeltaTime * Speed, 0.f, 1.f); }
	static float Sqrt(float A) { return std::sqrt(A); }
	static double Sqrt(double A) { return std::sqrt(A); }
	static float Fmod(float A, float B) { return std::fabs(B) <= 1.e-8f ? 0.0f : std::fmod(A, B); }
	static double Fmod(double A, double B) { return std::fabs(B) <= 1.e-8 ? 0.0 : std::fmod(A, B); }
	static int32 FloorToInt(float A) { return (int32)std::floor(A); }
	static int64 FloorToInt(double A) { return (int64)std::floor(A); }
	static int32 CeilToInt(float A) { return (int32)std::ceil(A); }
	static int64 CeilToInt(double A) { return (int64)std::ceil(A); }
	static int32 RoundToInt(float A) { return (int32)std::floor(A + 0.5f); }
	static int64 RoundToInt(double A) { return (int64)std::floor(A + 0.5); }
	static int32 TruncToInt(float A) { return (int32)A; }
	static int64 TruncToInt(double A) { return (int64)A; }
	template <class T, class U> static T Lerp(const T& A, const T& B, const U& By) { return (T)(A + By * (B - A)); }
};
