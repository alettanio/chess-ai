#pragma once
/*
 * Math types with the names of Unreal Engine. The axes are those of the engine: X right, Y up, -Z forward.
 * One unit is one meter, angles are degrees.
 */
#include "Core/Types.hpp"
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>
#include <string>

struct FRotator;
struct FVector {
    float X = 0, Y = 0, Z = 0;

    constexpr FVector() = default;
    explicit constexpr FVector(float all) : X(all), Y(all), Z(all) {}
    constexpr FVector(float x, float y, float z) : X(x), Y(y), Z(z) {}
    FVector(const glm::vec3& v) : X(v.x), Y(v.y), Z(v.z) {}
    operator glm::vec3() const { return {X, Y, Z}; }

    friend constexpr FVector operator+(const FVector& a, const FVector& b) { return {a.X + b.X, a.Y + b.Y, a.Z + b.Z}; }
    friend constexpr FVector operator-(const FVector& a, const FVector& b) { return {a.X - b.X, a.Y - b.Y, a.Z - b.Z}; }
    friend constexpr FVector operator*(const FVector& a, const FVector& b) { return {a.X * b.X, a.Y * b.Y, a.Z * b.Z}; }
    friend constexpr FVector operator*(const FVector& a, float s) { return {a.X * s, a.Y * s, a.Z * s}; }
    friend constexpr FVector operator*(float s, const FVector& a) { return a * s; }
    friend constexpr FVector operator/(const FVector& a, float s) { return {a.X / s, a.Y / s, a.Z / s}; }
    constexpr FVector operator-() const { return {-X, -Y, -Z}; }
    FVector& operator+=(const FVector& b) { return *this = *this + b; }
    FVector& operator-=(const FVector& b) { return *this = *this - b; }
    FVector& operator*=(float s) { return *this = *this * s; }
    FVector& operator/=(float s) { return *this = *this / s; }
    constexpr bool operator==(const FVector& b) const { return X == b.X && Y == b.Y && Z == b.Z; }
    constexpr bool operator!=(const FVector& b) const { return !(*this == b); }
    float& operator[](int axis) { return axis == 0 ? X : axis == 1 ? Y : Z; }
    float operator[](int axis) const { return axis == 0 ? X : axis == 1 ? Y : Z; }

    float Size() const { return std::sqrt(SizeSquared()); }
    float Length() const { return Size(); }
    constexpr float SizeSquared() const { return X * X + Y * Y + Z * Z; }
    /** @brief Length on the ground, without the height. */
    float SizeHorizontal() const { return std::sqrt(X * X + Z * Z); }
    bool IsNearlyZero(float tolerance = 1e-4f) const { return std::abs(X) <= tolerance && std::abs(Y) <= tolerance && std::abs(Z) <= tolerance; }
    bool Equals(const FVector& b, float tolerance = 1e-4f) const { return (*this - b).IsNearlyZero(tolerance); }
    /** @brief Length 1, or zero for a zero vector. */
    FVector GetSafeNormal() const { const float size = Size(); return size > 1e-8f ? *this / size : FVector(); }
    FVector GetClampedToMaxSize(float most) const { const float size = Size(); return size > most ? *this * (most / size) : *this; }
    /** @brief The same vector without the height. */
    constexpr FVector GetHorizontal() const { return {X, 0, Z}; }
    /** @brief Rotation that looks along this direction. */
    FRotator Rotation() const;
    std::string ToString() const;

    static constexpr float DotProduct(const FVector& a, const FVector& b) { return a.X * b.X + a.Y * b.Y + a.Z * b.Z; }
    static constexpr FVector CrossProduct(const FVector& a, const FVector& b) { return {a.Y * b.Z - a.Z * b.Y, a.Z * b.X - a.X * b.Z, a.X * b.Y - a.Y * b.X}; }
    static float Dist(const FVector& a, const FVector& b) { return (a - b).Size(); }
    static float DistSquared(const FVector& a, const FVector& b) { return (a - b).SizeSquared(); }
    static const FVector ZeroVector, OneVector, UpVector, ForwardVector, RightVector;
};
inline const FVector FVector::ZeroVector{0, 0, 0}, FVector::OneVector{1, 1, 1}, FVector::UpVector{0, 1, 0}, FVector::ForwardVector{0, 0, -1}, FVector::RightVector{1, 0, 0};

/** @brief Pitch turns around X (up is positive), Yaw around Y (left is positive) and Roll around Z. */
struct FRotator {
    float Pitch = 0, Yaw = 0, Roll = 0;

    constexpr FRotator() = default;
    constexpr FRotator(float pitch, float yaw, float roll) : Pitch(pitch), Yaw(yaw), Roll(roll) {}
    explicit FRotator(const glm::vec3& degrees) : Pitch(degrees.x), Yaw(degrees.y), Roll(degrees.z) {}
    explicit FRotator(const glm::quat& q) : FRotator(glm::degrees(glm::eulerAngles(q))) {}
    glm::vec3 Euler() const { return {Pitch, Yaw, Roll}; }
    glm::quat Quaternion() const { return glm::quat(glm::radians(Euler())); }

    friend constexpr FRotator operator+(const FRotator& a, const FRotator& b) { return {a.Pitch + b.Pitch, a.Yaw + b.Yaw, a.Roll + b.Roll}; }
    friend constexpr FRotator operator-(const FRotator& a, const FRotator& b) { return {a.Pitch - b.Pitch, a.Yaw - b.Yaw, a.Roll - b.Roll}; }
    friend constexpr FRotator operator*(const FRotator& a, float s) { return {a.Pitch * s, a.Yaw * s, a.Roll * s}; }
    FRotator& operator+=(const FRotator& b) { return *this = *this + b; }
    FRotator& operator-=(const FRotator& b) { return *this = *this - b; }
    constexpr bool operator==(const FRotator& b) const { return Pitch == b.Pitch && Yaw == b.Yaw && Roll == b.Roll; }
    constexpr bool operator!=(const FRotator& b) const { return !(*this == b); }

    /** @brief Direction this rotation looks at. */
    FVector Vector() const { return RotateVector(FVector::ForwardVector); }
    FVector RotateVector(const FVector& v) const { return FVector(Quaternion() * glm::vec3(v)); }
    FVector UnrotateVector(const FVector& v) const { return FVector(glm::inverse(Quaternion()) * glm::vec3(v)); }
    /** @brief Angle between -180 and 180. */
    static float NormalizeAxis(float angle) { angle = std::fmod(angle + 180.f, 360.f); return angle < 0 ? angle + 180.f : angle - 180.f; }
    FRotator GetNormalized() const { return {NormalizeAxis(Pitch), NormalizeAxis(Yaw), NormalizeAxis(Roll)}; }
    std::string ToString() const { return FVector(Pitch, Yaw, Roll).ToString(); }
    static const FRotator ZeroRotator;
};
inline const FRotator FRotator::ZeroRotator{};
inline FRotator FVector::Rotation() const {
    const auto d = GetSafeNormal();
    if (d == ZeroVector) return {};
    return {glm::degrees(std::asin(std::clamp(d.Y, -1.f, 1.f))), glm::degrees(std::atan2(-d.X, -d.Z)), 0};
}
inline std::string FVector::ToString() const {
    char text[96];
    std::snprintf(text, sizeof text, "(%.2f, %.2f, %.2f)", X, Y, Z);
    return text;
}

struct FTransform {
    FVector Location;
    FRotator Rotation;
    FVector Scale3D{1, 1, 1};
    FTransform() = default;
    FTransform(const FVector& location, const FRotator& rotation = {}, const FVector& scale = FVector(1)) : Location(location), Rotation(rotation), Scale3D(scale) {}
    /** @brief Point of the local space in the world. */
    FVector TransformPosition(const FVector& local) const { return Location + Rotation.RotateVector(local * Scale3D); }
    FVector InverseTransformPosition(const FVector& world) const { const auto p = Rotation.UnrotateVector(world - Location); return {p.X / Scale3D.X, p.Y / Scale3D.Y, p.Z / Scale3D.Z}; }
};

/** @brief Numbers, interpolation and random values. */
struct FMath {
    static constexpr float PI = 3.14159265358979f;
    static constexpr float DegreesToRadians(float v) { return v * PI / 180.f; }
    static constexpr float RadiansToDegrees(float v) { return v * 180.f / PI; }
    /** Sine and the others take degrees. */
    static float SinD(float degrees) { return std::sin(DegreesToRadians(degrees)); }
    static float CosD(float degrees) { return std::cos(DegreesToRadians(degrees)); }
    static float Sin(float radians) { return std::sin(radians); }
    static float Cos(float radians) { return std::cos(radians); }
    static float Tan(float radians) { return std::tan(radians); }
    static float Atan2(float y, float x) { return std::atan2(y, x); }
    static float Sqrt(float v) { return std::sqrt(v); }
    static float Pow(float a, float b) { return std::pow(a, b); }
    static float Exp(float v) { return std::exp(v); }
    static float Fmod(float a, float b) { return std::fmod(a, b); }
    static int32_t FloorToInt(float v) { return int32_t(std::floor(v)); }
    static int32_t CeilToInt(float v) { return int32_t(std::ceil(v)); }
    static int32_t RoundToInt(float v) { return int32_t(std::lround(v)); }
    static float Frac(float v) { return v - std::floor(v); }
    template<class T> static constexpr T Abs(T v) { return v < T(0) ? -v : v; }
    template<class T> static constexpr T Square(T v) { return v * v; }
    template<class T> static constexpr T Sign(T v) { return v > T(0) ? T(1) : v < T(0) ? T(-1) : T(0); }
    template<class T> static constexpr T Min(T a, T b) { return b < a ? b : a; }
    template<class T> static constexpr T Max(T a, T b) { return a < b ? b : a; }
    template<class T> static constexpr T Clamp(T v, T low, T high) { return v < low ? low : high < v ? high : v; }
    static bool IsNearlyEqual(float a, float b, float tolerance = 1e-4f) { return std::abs(a - b) <= tolerance; }
    static bool IsNearlyZero(float v, float tolerance = 1e-4f) { return std::abs(v) <= tolerance; }

    template<class T> static T Lerp(const T& a, const T& b, float alpha) { return T(a + (b - a) * alpha); }
    static float InverseLerp(float a, float b, float v) { return a == b ? 0 : (v - a) / (b - a); }
    static float GetMappedRangeValueClamped(float inLow, float inHigh, float outLow, float outHigh, float v) { return Lerp(outLow, outHigh, Clamp(InverseLerp(inLow, inHigh, v), 0.f, 1.f)); }
    static float SmoothStep(float a, float b, float v) { const float t = Clamp(InverseLerp(a, b, v), 0.f, 1.f); return t * t * (3 - 2 * t); }
    /** @brief Approach a target quickly at first, independent of the frame rate. Speed 0 jumps. */
    static float FInterpTo(float current, float target, float deltaTime, float speed) { return speed <= 0 ? target : target + (current - target) * std::exp(-speed * deltaTime); }
    static FVector VInterpTo(const FVector& current, const FVector& target, float deltaTime, float speed) { return speed <= 0 ? target : target + (current - target) * std::exp(-speed * deltaTime); }
    static FRotator RInterpTo(const FRotator& current, const FRotator& target, float deltaTime, float speed) { return speed <= 0 ? target : target - (target - current).GetNormalized() * std::exp(-speed * deltaTime); }
    /** @brief Approach a target with a constant speed per second. */
    static float FInterpConstantTo(float current, float target, float deltaTime, float speed) { const float step = speed * deltaTime; return current + Clamp(target - current, -step, step); }
    static FVector VInterpConstantTo(const FVector& current, const FVector& target, float deltaTime, float speed) { return current + (target - current).GetClampedToMaxSize(speed * deltaTime); }
    static float FindDeltaAngleDegrees(float from, float to) { return FRotator::NormalizeAxis(to - from); }
    /** @brief Rotation at the first point that looks at the second one. */
    static FRotator FindLookAtRotation(const FVector& from, const FVector& to) { return (to - from).Rotation(); }

    static std::mt19937& RandomGenerator() { static std::mt19937 generator{std::random_device{}()}; return generator; }
    static void SeedRandom(uint32_t seed) { RandomGenerator().seed(seed); }
    /** @brief Between 0 and 1. */
    static float FRand() { return std::uniform_real_distribution<float>(0, 1)(RandomGenerator()); }
    static float RandRange(float low, float high) { return low + (high - low) * FRand(); }
    /** @brief Both limits are possible results. */
    static int32_t RandRange(int32_t low, int32_t high) { return std::uniform_int_distribution<int32_t>(Min(low, high), Max(low, high))(RandomGenerator()); }
    static bool RandBool() { return RandRange(0, 1) != 0; }
    /** @brief Random direction with length 1. */
    static FVector VRand() { FVector v; do v = {RandRange(-1.f, 1.f), RandRange(-1.f, 1.f), RandRange(-1.f, 1.f)}; while (v.SizeSquared() > 1 || v.SizeSquared() < 1e-4f); return v.GetSafeNormal(); }
    static FVector RandPointInBox(const FVector& center, const FVector& extent) { return center + FVector(RandRange(-extent.X, extent.X), RandRange(-extent.Y, extent.Y), RandRange(-extent.Z, extent.Z)); }
};

// ---- As properties: lists of numbers ---------------------------------------
template<> struct TBppJson<FVector> {
    static FJson To(const FVector& v) { auto json = FJson::Array(); for (int i = 0; i < 3; ++i) json.Add(double(v[i])); return json; }
    static bool From(const FJson& json, FVector& v) { if (json.Size() != 3) return false; for (int i = 0; i < 3; ++i) v[i] = float(json[size_t(i)].AsNumber()); return true; }
    static const BppTypeNode& Node() { static const BppTypeNode node{EBppKind::Vector}; return node; }
};
template<> struct TBppJson<FRotator> {
    static FJson To(const FRotator& r) { return TBppJson<FVector>::To({r.Pitch, r.Yaw, r.Roll}); }
    static bool From(const FJson& json, FRotator& r) { FVector v; if (!TBppJson<FVector>::From(json, v)) return false; r = {v.X, v.Y, v.Z}; return true; }
    static const BppTypeNode& Node() { static const BppTypeNode node{EBppKind::Rotator}; return node; }
};
template<> struct TBppJson<FTransform> {
    static FJson To(const FTransform& t) { auto json = FJson::Object(); json.Set("Location", TBppJson<FVector>::To(t.Location)); json.Set("Rotation", TBppJson<FRotator>::To(t.Rotation)); json.Set("Scale", TBppJson<FVector>::To(t.Scale3D)); return json; }
    static bool From(const FJson& json, FTransform& t) { TBppJson<FVector>::From(json["Location"], t.Location); TBppJson<FRotator>::From(json["Rotation"], t.Rotation); TBppJson<FVector>::From(json["Scale"], t.Scale3D); return json.IsObject(); }
    static const BppTypeNode& Node() { static const BppTypeNode node{EBppKind::Transform}; return node; }
};
