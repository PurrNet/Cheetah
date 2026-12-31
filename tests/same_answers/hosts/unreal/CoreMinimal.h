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
	V& FindOrAdd(const K& Key)
	{
		if (V* Is = Find(Key)) return *Is;
		return Add(Key, V());
	}
	V& Add(const K& Key, const V& Value)
	{
		if (V* Is = Find(Key)) return *Is = Value;
		Of.push_back({Key, Value});
		return Of.back().Value;
	}
	int32 Remove(const K& Key) { return (int32)std::erase_if(Of, [&](const TPair<K, V>& One) { return One.Key == Key; }); }
	void Empty() { Of.clear(); }
	auto begin() { return Of.begin(); }
	auto end() { return Of.end(); }
};

// In the order they were added
template <class T> struct TSet
{
	std::vector<T> Of;
	int32 Num() const { return (int32)Of.size(); }
	bool Contains(const T& One) const { return std::find(Of.begin(), Of.end(), One) != Of.end(); }
	void Add(const T& One) { if (!Contains(One)) Of.push_back(One); }
	int32 Remove(const T& Key) { return (int32)std::erase_if(Of, [&](const T& One) { return One == Key; }); }
	void Empty() { Of.clear(); }
	auto begin() const { return Of.begin(); }
	auto end() const { return Of.end(); }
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

struct FMath
{
	template <class T> static T Max(T A, T B) { return B < A ? A : B; }
	template <class T> static T Min(T A, T B) { return A < B ? A : B; }
	static double Max(double A, double B) { return B < A ? A : B; }
	static double Min(double A, double B) { return A < B ? A : B; }
	template <class T> static T Clamp(T X, T Least, T Most) { return Max(Min(X, Most), Least); }
	static double Clamp(double X, double Least, double Most) { return Max(Min(X, Most), Least); }
	template <class T> static T Abs(T A) { return A < (T)0 ? -A : A; }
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
