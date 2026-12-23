#include <algorithm>
#include <hlm.h>

float  hlm::mod(const float a, const float b) { return a - b * floor(a / b); }
float  hlm::floor(const float v) { return std::floor(v); }
float2 hlm::floor(const float2& v) { return {floor(v.x), floor(v.y)}; }
float3 hlm::floor(const float3& v) { return {floor(v.x), floor(v.y), floor(v.z)}; }
float4 hlm::floor(const float4& v) { return {floor(v.x), floor(v.y), floor(v.z), floor(v.w)}; }

float  frac(const float v) { return v - hlm::floor(v); }
float2 frac(const float2& v) { return v - hlm::floor(v); }
float3 frac(const float3& v) { return v - hlm::floor(v); }
float4 frac(const float4& v) { return v - hlm::floor(v); }

float dot(const float2& a, const float2& b) { return a.x * b.x + a.y * b.y; }
float dot(const float3& a, const float3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float dot(const float4& a, const float4& b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }

float length(const float2& v) { return std::sqrt(dot(v, v)); }
float length(const float3& v) { return std::sqrt(dot(v, v)); }
float length(const float4& v) { return std::sqrt(dot(v, v)); }

float distance(const float2& a, const float2& b) { return length(b - a); }
float distance(const float3& a, const float3& b) { return length(b - a); }
float distance(const float4& a, const float4& b) { return length(b - a); }

float  lerp(float a, float b, float c) { return a + (b - a) * c; }
float2 lerp(float2 a, float2 b, float2 c) { return a + (b - a) * c; }
float3 lerp(float3 a, float3 b, float3 c) { return a + (b - a) * c; }
float4 lerp(float4 a, float4 b, float4 c) { return a + (b - a) * c; }

float2 normalize(const float2& v) { return v / length(v); }
float3 normalize(const float3& v) { return v / length(v); }
//float4 normalize(const float4& v) { return v / length(v); }

inline float2 min(const float2& a, const float2& b) { return {std::min(a.x, b.x), std::min(a.y, b.y)}; }
inline float3 min(const float3& a, const float3& b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
inline float4 min(const float4& a, const float4& b) {
    return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z), std::min(a.w, b.w)};
}

inline int2 min(const int2& a, const int2& b) { return {std::min(a.x, b.x), std::min(a.y, b.y)}; }
inline int3 min(const int3& a, const int3& b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
inline int4 min(const int4& a, const int4& b) {
    return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z), std::min(a.w, b.w)};
}

inline uint2 min(const uint2& a, const uint2& b) { return {std::min(a.x, b.x), std::min(a.y, b.y)}; }
inline uint3 min(const uint3& a, const uint3& b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
inline uint4 min(const uint4& a, const uint4& b) {
    return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z), std::min(a.w, b.w)};
}

inline float2 max(const float2& a, const float2& b) { return {std::max(a.x, b.x), std::max(a.y, b.y)}; }
inline float3 max(const float3& a, const float3& b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }
inline float4 max(const float4& a, const float4& b) {
    return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z), std::max(a.w, b.w)};
}

inline int2 max(const int2& a, const int2& b) { return {std::max(a.x, b.x), std::max(a.y, b.y)}; }
inline int3 max(const int3& a, const int3& b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }
inline int4 max(const int4& a, const int4& b) {
    return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z), std::max(a.w, b.w)};
}

inline uint2 max(const uint2& a, const uint2& b) { return {std::max(a.x, b.x), std::max(a.y, b.y)}; }
inline uint3 max(const uint3& a, const uint3& b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }
inline uint4 max(const uint4& a, const uint4& b) {
    return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z), std::max(a.w, b.w)};
}

// clang-format off
float4x4 transpose(const float4x4& m) {
    return {m.m_00, m.m_10, m.m_20, m.m_30,
            m.m_01, m.m_11, m.m_21, m.m_31,
            m.m_02, m.m_12, m.m_22, m.m_32,
            m.m_03, m.m_13, m.m_23, m.m_33};
}
// clang-format on

std::ostream& operator<<(std::ostream& os, const float4x4& m) {
    os << "----\n"
       << m.m_00 << " " << m.m_01 << " " << m.m_02 << " " << m.m_03 << "\n"
       << m.m_10 << " " << m.m_11 << " " << m.m_12 << " " << m.m_13 << "\n"
       << m.m_20 << " " << m.m_21 << " " << m.m_22 << " " << m.m_23 << "\n"
       << m.m_30 << " " << m.m_31 << " " << m.m_32 << " " << m.m_33;
    return os;
}

float4x4 id() { return {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}; }

float4x4 translate(const float3& p) { return translate(p.x, p.y, p.z); }
float4x4 translate(float x, float y, float z) { return {1, 0, 0, x, 0, 1, 0, y, 0, 0, 1, z, 0, 0, 0, 1}; }

float4x4 rotateX(float a) { return {1, 0, 0, 0, 0, std::cos(a), -std::sin(a), 0, 0, std::sin(a), std::cos(a), 0, 0, 0, 0, 1}; }

float4x4 rotateY(float a) { return {std::cos(a), 0, std::sin(a), 0, 0, 1, 0, 0, -std::sin(a), 0, std::cos(a), 0, 0, 0, 0, 1}; }

float4x4 rotateZ(float a) { return {std::cos(a), -std::sin(a), 0, 0, std::sin(a), std::cos(a), 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}; }

float4x4 mul(const float4x4& a, const float4x4& b) {
    float4x4 out{};
    for(int r = 0; r < 4; ++r)
        for(int c = 0; c < 4; ++c)
            for(int i = 0; i < 4; ++i) out.rows[r].data[c] += a.rows[r].data[i] * b.rows[i].data[c];
    return out;
}

float2 PerlinNoiseDir2D(int2 position) {
    const int2 pos = position % 289;

    float f = 0;
    f       = (34 * pos.x + 1);
    f       = hlm::mod(f * pos.x, 289) + pos.y;
    f       = hlm::mod((34 * f + 1) * f, 289);
    f       = frac(f / 43) * 2 - 1;

    float x = f - round(f);
    float y = abs(f) - 0.5;

    return normalize(float2(x, y));
}

float PerlinNoise2D(float2 position) {
    const int2   gridPositon = int2(std::floor(position.x), std::floor(position.y));
    const float2 gridOffset  = frac(position);

    const float d00 = dot(PerlinNoiseDir2D(gridPositon + int2(0, 0)), gridOffset - float2(0, 0));
    const float d01 = dot(PerlinNoiseDir2D(gridPositon + int2(0, 1)), gridOffset - float2(0, 1));
    const float d10 = dot(PerlinNoiseDir2D(gridPositon + int2(1, 0)), gridOffset - float2(1, 0));
    const float d11 = dot(PerlinNoiseDir2D(gridPositon + int2(1, 1)), gridOffset - float2(1, 1));

    const float2 interpolationWeights = gridOffset * gridOffset * gridOffset * (gridOffset * (gridOffset * 6 - 15) + 10);

    const float d0 = lerp(d00, d01, interpolationWeights.y);
    const float d1 = lerp(d10, d11, interpolationWeights.y);

    return lerp(d0, d1, interpolationWeights.x);
}