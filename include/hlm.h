#pragma once
#include <iostream>

#include <functional>

union float2;
union float3;
union float4;

namespace hlm {
float  mod(const float a, const float b);
float  floor(const float v);
float2 floor(const float2& v);
float3 floor(const float3& v);
float4 floor(const float4& v);
} // namespace hlm

union float2 {
    float data[2];
    struct {
        float x, y;
    };
    constexpr float2(): x(0), y(0) {}
    constexpr float2(float s): x(s), y(s) {}
    constexpr float2(float x_, float y_): x(x_), y(y_) {}
    constexpr float2& operator+=(float2 v) { return x += v.x, y += v.y, *this; }
    constexpr float2& operator-=(float2 v) { return x -= v.x, y -= v.y, *this; }
    constexpr float2& operator*=(float2 v) { return x *= v.x, y *= v.y, *this; }
    constexpr float2& operator/=(float2 v) { return x /= v.x, y /= v.y, *this; }
    constexpr float2  operator+(float2 v) const { return {x + v.x, y + v.y}; }
    constexpr float2  operator-(float2 v) const { return {x - v.x, y - v.y}; }
    constexpr float2  operator*(float2 v) const { return {x * v.x, y * v.y}; }
    constexpr float2  operator/(float2 v) const { return {x / v.x, y / v.y}; }
    constexpr float2  operator%(float2 v) const { return {hlm::mod(x, v.x), hlm::mod(y, v.y)}; }
    constexpr float2  operator-() const { return {-x, -y}; }
};
static_assert(sizeof(float2) == 2 * 4);

union float3 {
    float data[3];
    struct {
        float x, y, z;
    };
    constexpr float3(): x(0), y(0), z(0) {}
    constexpr float3(float s): x(s), y(s), z(s) {}
    constexpr float3(float x_, float y_, float z_): x(x_), y(y_), z(z_) {}

    explicit constexpr operator float2() const { return {x, y}; }
    constexpr float3&  operator+=(float3 v) { return x += v.x, y += v.y, z += v.z, *this; }
    constexpr float3&  operator-=(float3 v) { return x -= v.x, y -= v.y, z -= v.z, *this; }
    constexpr float3&  operator*=(float3 v) { return x *= v.x, y *= v.y, z *= v.z, *this; }
    constexpr float3&  operator/=(float3 v) { return x /= v.x, y /= v.y, z /= v.z, *this; }
    constexpr float3   operator+(float3 v) const { return {x + v.x, y + v.y, z + v.z}; }
    constexpr float3   operator-(float3 v) const { return {x - v.x, y - v.y, z - v.z}; }
    constexpr float3   operator*(float3 v) const { return {x * v.x, y * v.y, z * v.z}; }
    constexpr float3   operator/(float3 v) const { return {x / v.x, y / v.y, z / v.z}; }
    constexpr float3   operator%(float3 v) const { return {hlm::mod(x, v.x), hlm::mod(y, v.y), hlm::mod(z, v.z)}; }
    constexpr float3   operator-() const { return {-x, -y, -z}; }
};
static_assert(sizeof(float3) == 3 * 4);

union float4 {
    float data[4];
    struct {
        float x, y, z, w;
    };
    constexpr float4(): x(0), y(0), z(0), w(0) {}
    constexpr float4(float s): x(s), y(s), z(s), w(s) {}
    constexpr float4(float x_, float y_, float z_, float w_): x(x_), y(y_), z(z_), w(w_) {}
    explicit constexpr operator float2() const { return {x, y}; }
    explicit constexpr operator float3() const { return {x, y, z}; }
    constexpr float4&  operator+=(float4 v) { return x += v.x, y += v.y, z += v.z, w += v.w, *this; }
    constexpr float4&  operator-=(float4 v) { return x -= v.x, y -= v.y, z -= v.z, w -= v.w, *this; }
    constexpr float4&  operator*=(float4 v) { return x *= v.x, y *= v.y, z *= v.z, w *= v.w, *this; }
    constexpr float4&  operator/=(float4 v) { return x /= v.x, y /= v.y, z /= v.z, w /= v.w, *this; }

    constexpr float4 operator+(float4 v) const { return {x + v.x, y + v.y, z + v.z, w + v.w}; }
    constexpr float4 operator-(float4 v) const { return {x - v.x, y - v.y, z - v.z, w - v.w}; }
    constexpr float4 operator*(float4 v) const { return {x * v.x, y * v.y, z * v.z, w * v.w}; }
    constexpr float4 operator/(float4 v) const { return {x / v.x, y / v.y, z / v.z, w / v.w}; }
    constexpr float4 operator%(float4 v) const {
        return {hlm::mod(x, v.x), hlm::mod(y, v.y), hlm::mod(z, v.z), hlm::mod(w, v.w)};
    }

    constexpr float4 operator-() const { return {-x, -y, -z, -w}; }
};
static_assert(sizeof(float4) == 4 * 4);

union float4x4 {
    float  data[16];
    float4 rows[4] = {0};
    struct {
        float m_00, m_01, m_02, m_03, m_10, m_11, m_12, m_13, m_20, m_21, m_22, m_23, m_30, m_31, m_32, m_33;
    };
};
static_assert(sizeof(float4x4) == 4 * sizeof(float4));
std::ostream& operator<<(std::ostream& os, const float4x4& m);

union int2 {
    int data[2];
    struct {
        int x, y;
    };
    constexpr int2(): x(0), y(0) {}
    constexpr int2(int s): x(s), y(s) {}
    constexpr int2(int x_, int y_): x(x_), y(y_) {}
    constexpr int2 operator+(int2 v) const { return {x + v.x, y + v.y}; }
    constexpr int2 operator-(int2 v) const { return {x - v.x, y - v.y}; }
    constexpr int2 operator*(int2 v) const { return {x * v.x, y * v.y}; }
    constexpr int2 operator/(int2 v) const { return {x / v.x, y / v.y}; }
    constexpr int2 operator%(int2 v) const { return {x % v.x, y % v.y}; }
};
static_assert(sizeof(int2) == 2 * 4);

union int3 {
    int data[3];
    struct {
        int x, y, z;
    };
    constexpr int3(): x(0), y(0), z(0) {}
    constexpr int3(int s): x(s), y(s), z(s) {}
    constexpr int3(int x_, int y_, int z_): x(x_), y(y_), z(z_) {}
    constexpr int3 operator+(int3 v) const { return {x + v.x, y + v.y, z + v.z}; }
    constexpr int3 operator-(int3 v) const { return {x - v.x, y - v.y, z - v.z}; }
    constexpr int3 operator*(int3 v) const { return {x * v.x, y * v.y, z * v.z}; }
    constexpr int3 operator/(int3 v) const { return {x / v.x, y / v.y, z / v.z}; }
    constexpr int3 operator%(int3 v) const { return {x % v.x, y % v.y, z % v.z}; }
};
static_assert(sizeof(int3) == 3 * 4);

union int4 {
    int data[4];
    struct {
        int x, y, z, w;
    };
    constexpr int4(): x(0), y(0), z(0), w(0) {}
    constexpr int4(int s): x(s), y(s), z(s), w(s) {}
    constexpr int4(int x_, int y_, int z_, int w_): x(x_), y(y_), z(z_), w(w_) {}
    constexpr int4 operator+(int4 v) const { return {x + v.x, y + v.y, z + v.z, w + v.w}; }
    constexpr int4 operator-(int4 v) const { return {x - v.x, y - v.y, z - v.z, w - v.w}; }
    constexpr int4 operator*(int4 v) const { return {x * v.x, y * v.y, z * v.z, w * v.w}; }
    constexpr int4 operator/(int4 v) const { return {x / v.x, y / v.y, z / v.z, w / v.w}; }
    constexpr int4 operator%(int4 v) const { return {x % v.x, y % v.y, z % v.z, w % v.w}; }
};
static_assert(sizeof(int4) == 4 * 4);

using uint = unsigned;

union uint2 {
    uint data[2];
    struct {
        uint x, y;
    };
};
static_assert(sizeof(uint2) == 2 * 4);

union uint3 {
    uint data[3];
    struct {
        uint x, y, z;
    };
};
static_assert(sizeof(uint3) == 3 * 4);

union uint4 {
    uint data[4];
    struct {
        uint x, y, z, w;
    };
};
static_assert(sizeof(uint4) == 4 * 4);

float  frac(const float v);
float2 frac(const float2& v);
float3 frac(const float3& v);
float4 frac(const float4& v);

float dot(const float2& a, const float2& b);
float dot(const float3& a, const float3& b);
float dot(const float4& a, const float4& b);
float length(const float2& v);
float length(const float3& v);
float length(const float4& v);

float distance(const float2& a, const float2& b);
float distance(const float3& a, const float3& b);
float distance(const float4& a, const float4& b);

float  lerp(float a, float b, float c);
float2 lerp(const float2& a, const float2& b, const float2& c);
float3 lerp(const float3& a, const float3& b, const float3& c);
float4 lerp(const float4& a, const float4& b, const float4& c);

float2 normalize(const float2& v);
float3 normalize(const float3& v);
//float4 normalize(const float4& v);

float2 min(const float2 a, const float2 b);
float3 min(const float3& a, const float3& b);
float4 min(const float4& a, const float4& b);
int2   min(const int2& a, const int2& b);
int3   min(const int3& a, const int3& b);
int4   min(const int4& a, const int4& b);
uint2  min(const uint2& a, const uint2& b);
uint3  min(const uint3& a, const uint3& b);
uint4  min(const uint4& a, const uint4& b);

float2 max(const float2 a, const float2 b);
float3 max(const float3& a, const float3& b);
float4 max(const float4& a, const float4& b);
int2   max(const int2& a, const int2& b);
int3   max(const int3& a, const int3& b);
int4   max(const int4& a, const int4& b);
uint2  max(const uint2& a, const uint2& b);
uint3  max(const uint3& a, const uint3& b);
uint4  max(const uint4& a, const uint4& b);

float4x4 transpose(const float4x4& m);

float4x4 id();
float4x4 translate(const float3& p);
float4x4 translate(float x, float y, float z);
float4x4 rotateX(float a);
float4x4 rotateY(float a);
float4x4 rotateZ(float a);
float4x4 mul(const float4x4& a, const float4x4& b);

float PerlinNoise2D(float2 position);