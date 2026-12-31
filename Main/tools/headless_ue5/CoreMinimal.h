#pragma once
#define _CRT_SECURE_NO_WARNINGS
#include <string>
#include <vector>
#include <map>
#include <unordered_map>
#include <set>
#include <memory>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <cwctype>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <cstdarg>
#include <sstream>
#include <iostream>
#include <fstream>
#include <functional>
#include <type_traits>

using int32 = int;
using uint32 = unsigned int;
using int64 = long long;
using uint64 = unsigned long long;
using uint8 = unsigned char;
using SIZE_T = size_t;
using TCHAR = wchar_t;

#define TEXT(x) L##x
#define INDEX_NONE -1
#define UEXPLORER_API
#define UEXPLORERBRIDGE_API
#define UE_TWO_PI (6.28318530717958647692f)
#define FORCEINLINE inline
#ifndef PLATFORM_WINDOWS
#define PLATFORM_WINDOWS 0
#endif

namespace ESearchCase { enum Type { CaseSensitive, IgnoreCase }; }
namespace ESearchDir { enum Type { FromStart, FromEnd }; }

class FString {
public:
    std::wstring Data;
    FString() = default;
    FString(const wchar_t* S) : Data(S ? S : L"") {}
    FString(const std::wstring& S) : Data(S) {}
    FString(std::wstring&& S) : Data(std::move(S)) {}
    FString(int32 Count, wchar_t Ch) : Data(Count, Ch) {}

    static FString Chr(wchar_t Ch) { return FString(1, Ch); }
    static FString Printf(const wchar_t* Fmt, ...) {
        wchar_t Buf[4096];
        va_list Args;
        va_start(Args, Fmt);
        vswprintf(Buf, 4096, Fmt, Args);
        va_end(Args);
        return FString(Buf);
    }
    static FString FromInt(int32 V) { return FString(std::to_wstring(V)); }
    static FString SanitizeFloat(double V) {
        std::wostringstream ss; ss << V; return FString(ss.str());
    }

    const wchar_t* operator*() const { return Data.c_str(); }
    int32 Len() const { return (int32)Data.size(); }
    bool IsEmpty() const { return Data.empty(); }
    void Empty() { Data.clear(); }
    void Reserve(int32 N) { Data.reserve(N); }
    bool RemoveFromStart(const FString& Prefix, ESearchCase::Type Case = ESearchCase::IgnoreCase) {
        if (StartsWith(Prefix, Case)) {
            Data.erase(0, Prefix.Len());
            return true;
        }
        return false;
    }
    wchar_t operator[](int32 i) const { return Data[i]; }
    wchar_t& operator[](int32 i) { return Data[i]; }
    bool IsValidIndex(int32 i) const { return i >= 0 && i < (int32)Data.size(); }

    FString Left(int32 Count) const { return FString(Data.substr(0, std::max(0, std::min(Count, (int32)Data.size())))); }
    FString Right(int32 Count) const {
        int32 n = std::max(0, std::min(Count, (int32)Data.size()));
        return FString(Data.substr(Data.size() - n));
    }
    FString Mid(int32 Start, int32 Count = 0x7fffffff) const {
        if (Start >= (int32)Data.size()) return FString();
        if (Start < 0) { Count += Start; Start = 0; }
        if (Count <= 0) return FString();
        return FString(Data.substr(Start, Count));
    }
    FString LeftChop(int32 Count) const { return Left(Len() - Count); }
    void LeftChopInline(int32 Count) { *this = LeftChop(Count); }
    FString RightChop(int32 Count) const { return Mid(Count); }
    void RightChopInline(int32 Count) { *this = RightChop(Count); }
    bool IsNumeric() const {
        if (Data.empty()) return false;
        for (wchar_t c : Data) if (!std::iswdigit(c) && c != L'-' && c != L'+' && c != L'.') return false;
        return true;
    }
    void AppendChar(wchar_t Ch) { Data.push_back(Ch); }
    void Append(const FString& Other) { Data.append(Other.Data); }
    void Append(const TCHAR* Str, int32 Count) { if (Str && Count > 0) Data.append(Str, (size_t)Count); }
    void AppendInt(int32 Num) { Data.append(std::to_wstring(Num)); }

    FString TrimStartAndEnd() const {
        size_t s = 0, e = Data.size();
        while (s < e && std::iswspace(Data[s])) ++s;
        while (e > s && std::iswspace(Data[e - 1])) --e;
        return FString(Data.substr(s, e - s));
    }
    void TrimStartAndEndInline() { *this = TrimStartAndEnd(); }

    FString ToLower() const {
        std::wstring R = Data;
        for (auto& c : R) c = (wchar_t)std::towlower(c);
        return FString(std::move(R));
    }
    FString ToUpper() const {
        std::wstring R = Data;
        for (auto& c : R) c = (wchar_t)std::towupper(c);
        return FString(std::move(R));
    }
    FString Replace(const wchar_t* From, const wchar_t* To) const {
        std::wstring R = Data;
        std::wstring F(From), T(To);
        if (F.empty()) return *this;
        size_t pos = 0;
        while ((pos = R.find(F, pos)) != std::wstring::npos) {
            R.replace(pos, F.size(), T);
            pos += T.size();
        }
        return FString(std::move(R));
    }

    bool Equals(const FString& Other, ESearchCase::Type Case = ESearchCase::CaseSensitive) const {
        if (Case == ESearchCase::CaseSensitive) return Data == Other.Data;
        if (Data.size() != Other.Data.size()) return false;
        for (size_t i = 0; i < Data.size(); ++i)
            if (std::towlower(Data[i]) != std::towlower(Other.Data[i])) return false;
        return true;
    }
    bool StartsWith(const FString& Prefix, ESearchCase::Type Case = ESearchCase::IgnoreCase) const {
        if (Prefix.Len() > Len()) return false;
        return Left(Prefix.Len()).Equals(Prefix, Case);
    }
    bool EndsWith(const FString& Suffix, ESearchCase::Type Case = ESearchCase::IgnoreCase) const {
        if (Suffix.Len() > Len()) return false;
        return Right(Suffix.Len()).Equals(Suffix, Case);
    }
    bool Contains(const FString& Sub, ESearchCase::Type Case = ESearchCase::IgnoreCase) const {
        if (Sub.IsEmpty()) return true;
        if (Case == ESearchCase::CaseSensitive) return Data.find(Sub.Data) != std::wstring::npos;
        return ToLower().Data.find(Sub.ToLower().Data) != std::wstring::npos;
    }
    int32 Find(const FString& Sub, ESearchCase::Type Case = ESearchCase::IgnoreCase, ESearchDir::Type Dir = ESearchDir::FromStart, int32 StartPos = 0) const {
        if (StartPos < 0) StartPos = 0;
        if (StartPos > Len()) return INDEX_NONE;
        if (Dir == ESearchDir::FromEnd) {
            size_t p = (Case == ESearchCase::CaseSensitive) ? Data.rfind(Sub.Data) : ToLower().Data.rfind(Sub.ToLower().Data);
            return p == std::wstring::npos ? INDEX_NONE : (int32)p;
        }
        if (Case == ESearchCase::CaseSensitive) {
            size_t p = Data.find(Sub.Data, StartPos);
            return p == std::wstring::npos ? INDEX_NONE : (int32)p;
        }
        size_t p = ToLower().Data.find(Sub.ToLower().Data, StartPos);
        return p == std::wstring::npos ? INDEX_NONE : (int32)p;
    }
    int32 Find(const FString& Sub, ESearchCase::Type Case, int32 StartPos) const {
        return Find(Sub, Case, ESearchDir::FromStart, StartPos);
    }
    bool FindChar(wchar_t Ch, int32& OutIdx) const {
        size_t p = Data.find(Ch);
        if (p == std::wstring::npos) { OutIdx = INDEX_NONE; return false; }
        OutIdx = (int32)p; return true;
    }
    bool FindLastChar(wchar_t Ch, int32& OutIdx) const {
        size_t p = Data.rfind(Ch);
        if (p == std::wstring::npos) { OutIdx = INDEX_NONE; return false; }
        OutIdx = (int32)p; return true;
    }

    template<typename ArrayType>
    int32 ParseIntoArray(ArrayType& OutArray, const wchar_t* Delim, bool bCullEmpty = true) const {
        OutArray.Empty();
        std::wstring D(Delim);
        size_t start = 0;
        while (start <= Data.size()) {
            size_t pos = Data.find(D, start);
            std::wstring tok = (pos == std::wstring::npos) ? Data.substr(start) : Data.substr(start, pos - start);
            if (!bCullEmpty || !tok.empty()) OutArray.Add(FString(std::move(tok)));
            if (pos == std::wstring::npos) break;
            start = pos + D.size();
        }
        return OutArray.Num();
    }
    template<typename ArrayType>
    int32 ParseIntoArrayWS(ArrayType& OutArray) const {
        OutArray.Empty();
        std::wistringstream iss(Data);
        std::wstring tok;
        while (iss >> tok) OutArray.Add(FString(std::move(tok)));
        return OutArray.Num();
    }
    template<typename ArrayType>
    int32 ParseIntoArrayLines(ArrayType& OutArray, bool bCullEmpty = true) const {
        OutArray.Empty();
        std::wistringstream iss(Data);
        std::wstring line;
        while (std::getline(iss, line)) {
            if (!line.empty() && line.back() == L'\r') line.pop_back();
            if (!bCullEmpty || !line.empty()) OutArray.Add(FString(std::move(line)));
        }
        return OutArray.Num();
    }
    template<typename ArrayType>
    static FString Join(const ArrayType& Arr, const wchar_t* Sep) {
        std::wstring Out;
        std::wstring S(Sep ? Sep : L"");
        for (int32 i = 0; i < Arr.Num(); ++i) {
            if (i > 0) Out += S;
            Out += *Arr[i];
        }
        return FString(std::move(Out));
    }

    bool operator==(const FString& O) const { return Equals(O, ESearchCase::IgnoreCase); }
    bool operator!=(const FString& O) const { return !(*this == O); }
    bool operator<(const FString& O) const { return Data < O.Data; }
    FString operator+(const FString& O) const { return FString(Data + O.Data); }
    FString& operator+=(const FString& O) { Data += O.Data; return *this; }
    FString& operator+=(wchar_t Ch) { Data.push_back(Ch); return *this; }
};
inline FString operator+(const wchar_t* A, const FString& B) { return FString(A) + B; }

class FName {
public:
    FString Str;
    FName() = default;
    FName(const wchar_t* S) : Str(S ? S : L"") {}
    FName(const FString& S) : Str(S) {}
    FString ToString() const { return Str; }
    bool IsNone() const { return Str.IsEmpty() || Str.Equals(TEXT("None"), ESearchCase::IgnoreCase); }
    bool operator==(const FName& O) const { return Str.Equals(O.Str, ESearchCase::IgnoreCase); }
};

struct FGuid {
    uint32 A = 0, B = 0, C = 0, D = 0;
    static bool Parse(const FString& S, FGuid& Out) {
        if (S.IsEmpty()) return false;
        Out.A = (uint32)std::hash<std::wstring>{}(S.Data);
        return true;
    }
    static FGuid NewGuid() {
        static uint32 Counter = 1;
        return { Counter++, 0x12345678u, 0x9ABCDEF0u, 1u };
    }
    bool IsValid() const { return A != 0 || B != 0 || C != 0 || D != 0; }
};

struct FVector4f {
    float X = 0, Y = 0, Z = 0, W = 0;
    FVector4f() = default;
    FVector4f(float x, float y, float z, float w) : X(x), Y(y), Z(z), W(w) {}
};
using FVector4 = FVector4f;

template<typename EnumT>
struct TEnumAsByte {
    EnumT Val{};
    TEnumAsByte() = default;
    TEnumAsByte(EnumT v) : Val(v) {}
    operator EnumT() const { return Val; }
    EnumT GetValue() const { return Val; }
    TEnumAsByte& operator=(EnumT v) { Val = v; return *this; }
    bool operator==(EnumT o) const { return Val == o; }
    bool operator!=(EnumT o) const { return Val != o; }
};

struct FLinearColor {
    float R = 0, G = 0, B = 0, A = 1;
    FLinearColor() = default;
    FLinearColor(float r, float g, float b, float a = 1.0f) : R(r), G(g), B(b), A(a) {}
    static const FLinearColor Black;
    static const FLinearColor White;
};
inline const FLinearColor FLinearColor::Black{0, 0, 0, 1};
inline const FLinearColor FLinearColor::White{1, 1, 1, 1};

namespace FMath {
    template<typename T> T Min(T a, T b) { return a < b ? a : b; }
    template<typename T> T Max(T a, T b) { return a > b ? a : b; }
    template<typename T> T Min3(T a, T b, T c) { return Min(a, Min(b, c)); }
    template<typename T> T Clamp(T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }
    template<typename T> T Abs(T v) { return v < 0 ? -v : v; }
    inline bool IsNearlyZero(float v, float tol = 1e-6f) { return std::fabs(v) <= tol; }
    inline bool IsNearlyEqual(float a, float b, float tol = 1e-6f) { return std::fabs(a - b) <= tol; }
    inline float Sqrt(float v) { return std::sqrt(v); }
    inline int32 DivideAndRoundUp(int32 Dividend, int32 Divisor) { return (Dividend + Divisor - 1) / Divisor; }
    inline int32 RoundToInt32(float v) { return (int32)std::llround(v); }
    inline int32 RoundToInt(float v) { return (int32)std::llround(v); }
    inline int32 CeilToInt(float v) { return (int32)std::ceil(v); }
    inline int32 FloorToInt(float v) { return (int32)std::floor(v); }
    inline float FloorToFloat(float v) { return std::floor(v); }
    inline float CeilToFloat(float v) { return std::ceil(v); }
    inline float RoundHalfToEven(float v) { return std::rint(v); }
    inline float Log2(float v) { return std::log2(v); }
    inline float Exp2(float v) { return std::exp2(v); }
    inline float Sin(float v) { return std::sin(v); }
    inline float Cos(float v) { return std::cos(v); }
    inline float Fmod(float a, float b) { return std::fmod(a, b); }
    inline float Pow(float a, float b) { return std::pow(a, b); }
    inline bool IsFinite(float v) { return std::isfinite(v); }
}

namespace FChar {
    inline bool IsAlnum(wchar_t c) { return std::iswalnum(c) != 0; }
    inline bool IsDigit(wchar_t c) { return std::iswdigit(c) != 0; }
}

namespace FMemory {
    inline void Memcpy(void* Dst, const void* Src, SIZE_T Count) { std::memcpy(Dst, Src, Count); }
}

namespace FCString {
    inline int32 Atoi(const wchar_t* S) { return S ? std::wcstol(S, nullptr, 10) : 0; }
    inline int64 Atoi64(const wchar_t* S) { return S ? std::wcstoll(S, nullptr, 10) : 0; }
    inline float Atof(const wchar_t* S) { return S ? std::wcstof(S, nullptr) : 0.0f; }
    inline uint32 Strtoui64(const wchar_t* S, wchar_t** End, int Base) { return S ? (uint32)std::wcstoull(S, End, Base) : 0; }
}

template<typename T>
class TArray {
public:
    std::vector<T> Vec;
    int32 Add(const T& Item) { Vec.push_back(Item); return (int32)Vec.size() - 1; }
    int32 Add(T&& Item) { Vec.push_back(std::move(Item)); return (int32)Vec.size() - 1; }
    int32 AddUnique(const T& Item) {
        for (int32 i = 0; i < Num(); ++i) if (Vec[i] == Item) return i;
        return Add(Item);
    }
    void Append(const TArray<T>& Other) { Vec.insert(Vec.end(), Other.Vec.begin(), Other.Vec.end()); }
    int32 Num() const { return (int32)Vec.size(); }
    bool IsEmpty() const { return Vec.empty(); }
    void Empty() { Vec.clear(); }
    void Reset(int32 NewSize = 0) { Vec.clear(); if (NewSize > 0) Vec.reserve(NewSize); }
    void Reserve(int32 N) { Vec.reserve(N); }
    void SetNum(int32 NewNum) { Vec.resize(NewNum); }
    void SetNumUninitialized(int32 NewNum) { Vec.resize(NewNum); }
    void SetNumZeroed(int32 NewNum) { Vec.assign(NewNum, T{}); }
    T* GetData() { return Vec.data(); }
    const T* GetData() const { return Vec.data(); }
    int32 Remove(const T& Item) {
        int32 r = 0;
        for (auto it = Vec.begin(); it != Vec.end(); ) {
            if (*it == Item) { it = Vec.erase(it); ++r; } else ++it;
        }
        return r;
    }
    void Sort() { std::sort(Vec.begin(), Vec.end()); }
    template<typename Pred>
    void Sort(Pred P) {
        if constexpr (std::is_pointer_v<T> && std::is_invocable_v<Pred, const std::remove_pointer_t<T>&, const std::remove_pointer_t<T>&>) {
            std::sort(Vec.begin(), Vec.end(), [&](const T& A, const T& B) { return P(*A, *B); });
        } else {
            std::sort(Vec.begin(), Vec.end(), P);
        }
    }
    int32 Find(const T& Item) const {
        for (int32 i = 0; i < Num(); ++i) if (Vec[i] == Item) return i;
        return INDEX_NONE;
    }
    bool IsValidIndex(int32 i) const { return i >= 0 && i < (int32)Vec.size(); }
    T& operator[](int32 i) { return Vec[i]; }
    const T& operator[](int32 i) const { return Vec[i]; }
    T& Last() { return Vec.back(); }
    const T& Last() const { return Vec.back(); }
    void Pop() { if (!Vec.empty()) Vec.pop_back(); }
    bool Contains(const T& Item) const { return std::find(Vec.begin(), Vec.end(), Item) != Vec.end(); }
    auto begin() { return Vec.begin(); }
    auto end() { return Vec.end(); }
    auto begin() const { return Vec.begin(); }
    auto end() const { return Vec.end(); }
};

template<typename K, typename V>
struct TPair {
    K Key;
    V Value;
};

template<typename K, typename V>
class TMap {
public:
    std::vector<TPair<K, V>> Entries;
    V& Add(const K& k, const V& v) {
        for (auto& e : Entries) if (e.Key == k) { e.Value = v; return e.Value; }
        Entries.push_back({k, v});
        return Entries.back().Value;
    }
    V& Emplace(const K& k, const V& v) { return Add(k, v); }
    V& operator[](const K& k) { return FindOrAdd(k); }
    V& FindOrAdd(const K& k) {
        for (auto& e : Entries) if (e.Key == k) return e.Value;
        Entries.push_back({k, V{}});
        return Entries.back().Value;
    }
    V* Find(const K& k) {
        for (auto& e : Entries) if (e.Key == k) return &e.Value;
        return nullptr;
    }
    const V* Find(const K& k) const {
        for (auto& e : Entries) if (e.Key == k) return &e.Value;
        return nullptr;
    }
    template<typename Q>
    requires std::is_pointer_v<K>
    const V* Find(const Q* k) const {
        for (auto& e : Entries) if (e.Key == k) return &e.Value;
        return nullptr;
    }
    V FindRef(const K& k) const {
        if (const V* p = Find(k)) return *p;
        return V{};
    }
    bool Contains(const K& k) const { return Find(k) != nullptr; }
    int32 Remove(const K& k) {
        int32 removed = 0;
        for (auto it = Entries.begin(); it != Entries.end(); ) {
            if (it->Key == k) { it = Entries.erase(it); ++removed; } else ++it;
        }
        return removed;
    }
    void Empty() { Entries.clear(); }
    int32 Num() const { return (int32)Entries.size(); }
    struct Iterator {
        std::vector<TPair<K, V>>& E;
        size_t Idx;
        bool bRemoved = false;
        Iterator(std::vector<TPair<K, V>>& e, size_t i) : E(e), Idx(i) {}
        explicit operator bool() const { return Idx < E.size(); }
        Iterator& operator++() { if (!bRemoved) ++Idx; bRemoved = false; return *this; }
        const K& Key() const { return E[Idx].Key; }
        V& Value() { return E[Idx].Value; }
        void RemoveCurrent() { E.erase(E.begin() + Idx); bRemoved = true; }
    };
    Iterator CreateIterator() { return Iterator(Entries, 0); }
    auto begin() { return Entries.begin(); }
    auto end() { return Entries.end(); }
    auto begin() const { return Entries.begin(); }
    auto end() const { return Entries.end(); }
};

template<typename T>
class TSet {
public:
    std::vector<T> Items;
    void Add(const T& v) { if (!Contains(v)) Items.push_back(v); }
    bool Contains(const T& v) const {
        for (const auto& x : Items) if (x == v) return true;
        return false;
    }
    int32 Remove(const T& v) {
        int32 r = 0;
        for (auto it = Items.begin(); it != Items.end(); ) {
            if (*it == v) { it = Items.erase(it); ++r; } else ++it;
        }
        return r;
    }
    void Empty() { Items.clear(); }
    int32 Num() const { return (int32)Items.size(); }
    struct Iterator {
        std::vector<T>& I;
        size_t Idx;
        bool bRemoved = false;
        Iterator(std::vector<T>& i, size_t idx) : I(i), Idx(idx) {}
        explicit operator bool() const { return Idx < I.size(); }
        Iterator& operator++() { if (!bRemoved) ++Idx; bRemoved = false; return *this; }
        const T& operator*() const { return I[Idx]; }
        const T* operator->() const { return &I[Idx]; }
        void RemoveCurrent() { I.erase(I.begin() + Idx); bRemoved = true; }
    };
    Iterator CreateIterator() { return Iterator(Items, 0); }
    auto begin() { return Items.begin(); }
    auto end() { return Items.end(); }
    auto begin() const { return Items.begin(); }
    auto end() const { return Items.end(); }
};

template<typename T>
class TSharedPtr {
public:
    std::shared_ptr<T> Ptr;
    TSharedPtr() = default;
    TSharedPtr(std::nullptr_t) : Ptr(nullptr) {}
    TSharedPtr(std::shared_ptr<T> P) : Ptr(std::move(P)) {}
    template<typename U> TSharedPtr(const TSharedPtr<U>& O) : Ptr(O.Ptr) {}
    bool IsValid() const { return (bool)Ptr; }
    explicit operator bool() const { return (bool)Ptr; }
    T* Get() const { return Ptr.get(); }
    T* operator->() const { return Ptr.get(); }
    T& operator*() const { return *Ptr; }
};
template<typename T, typename... Args> TSharedPtr<T> MakeShared(Args&&... args) { return TSharedPtr<T>(std::make_shared<T>(std::forward<Args>(args)...)); }
template<typename T> T&& MoveTemp(T& Val) { return static_cast<T&&>(Val); }

#define DEFINE_LOG_CATEGORY_STATIC(Cat, Def, Comp)
#define UE_LOG(Cat, Verb, Fmt, ...) do {} while(0)
#define UTF8_TO_TCHAR(x) L""
#define NAME_None FName()
#define RF_Transient 4
#define REN_DontCreateRedirectors 1
#define REN_NonTransactional 2
#define REN_ForceNoResetLoaders 4
inline struct UPackage* GetTransientPackage() { return nullptr; }
template<typename T> class TConstArrayView {
public:
    const T* DataPtr = nullptr;
    int32 Count = 0;
    const T* GetData() const { return DataPtr; }
    int32 Num() const { return Count; }
    const T* begin() const { return DataPtr; }
    const T* end() const { return DataPtr + Count; }
};
template<typename T> TConstArrayView<T> MakeConstArrayView(const T* D, int32 C) { return {D, C}; }
struct FSharedBuffer {
    const void* GetData() const { return nullptr; }
    uint64 GetSize() const { return 0; }
};
struct FRHICommandListImmediate {};
inline void FlushRenderingCommands() {}
struct FEnqueueDummy { template<typename F> void operator()(F&&) const {} };
#define ENQUEUE_RENDER_COMMAND(Name) FEnqueueDummy{}
inline void GInitDummy() {}
static inline struct FShaderCompilingManagerDummy { explicit operator bool() const { return false; } } GShaderCompilingManager;

class UObject {
public:
    UObject* Outer = nullptr;
    FString ObjName;
    virtual ~UObject() = default;
    virtual const wchar_t* GetClassName() const { return L"UObject"; }
    virtual UObject* GetClass() const { return const_cast<UObject*>(this); }
    virtual FString GetName() const { return ObjName.IsEmpty() ? FString(GetClassName()) : ObjName; }
    virtual FString GetPathName() const { return ObjName; }
    void Rename(const wchar_t*, UObject* NewOuter, int32) { Outer = NewOuter; }
    template<typename T> bool IsA() const { return dynamic_cast<const T*>(this) != nullptr; }
    static UObject* StaticClass() { return nullptr; }
};
using UClass = UObject;
template<typename T> T* Cast(UObject* Obj) { return dynamic_cast<T*>(Obj); }
template<typename T> const T* Cast(const UObject* Obj) { return dynamic_cast<const T*>(Obj); }
