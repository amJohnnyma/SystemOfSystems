#ifndef MATH_TYPES_H
#define MATH_TYPES_H

#include <cmath>
#include <iostream>
#include <vector>
#include <unordered_map>
#include <cstdint>

struct Vec2
{
    float x = 0.0f;
    float y = 0.0f;

    Vec2() = default;

    Vec2(float p_x, float p_y) : x(p_x), y(p_y) {}

    inline Vec2 operator+(const Vec2& rhs) const 
    {
        return Vec2(
                x + rhs.x, y + rhs.y
                );
    }

    inline Vec2 operator-(const Vec2& rhs) const 
    {
        return Vec2(
                x - rhs.x, y - rhs.y
                );
    }

    inline Vec2 operator*(float scalar) const 
    {
        return Vec2(
                x * scalar, y * scalar
                );
    }

    inline Vec2 operator/(float scalar) const 
    {
        return Vec2(
                x / scalar, y / scalar
                );
    }

    inline bool operator==(const Vec2& rhs) const
    {
        const float epsilon = 0.0001f;
        return std::abs(x - rhs.x) <= epsilon && std::abs(y - rhs.y) <= epsilon;
    }

    inline bool operator!=(const Vec2& rhs) const
    {
        return !(*this == rhs);
    }

    inline float length_squared() const {return x * x + y * y;}
    inline float length() const {return std::sqrt(length_squared());}

    inline Vec2 normalized() const 
    {
        float len = length();
        return (len > 0.0001f) ? Vec2(x/len,y/len) : Vec2(0.0f, 0.0f);
    }

    inline float distance_to(const Vec2& other) const 
    {
        return (*this - other).length();
    }
};

struct IntVec2
{
    int x = 0;
    int y = 0;

    IntVec2() = default;
    IntVec2(int p_x, int p_y) : x(p_x), y(p_y) {}

    inline bool operator==(const IntVec2& rhs) const {return x == rhs.x && y == rhs.y;}
};

struct Coord
{
    int x = 0;
    int y = 0;
    int level = 0;   // 0 = finest; only needed if buckets nest (see below)

    bool operator==(const Coord& o) const noexcept
    {
        return x == o.x && y == o.y && level == o.level;
    }
};

struct CoordHash
{
    size_t operator()(const Coord& c) const noexcept
    {
        uint64_t h = (static_cast<uint64_t>(static_cast<uint32_t>(c.x)) << 32) |
                      static_cast<uint32_t>(c.y);
        h ^= static_cast<uint64_t>(c.level) * 0x9e3779b97f4a7c15ULL;
        h ^= h >> 30; h *= 0xbf58476d1ce4e5b9ULL;
        h ^= h >> 27; h *= 0x94d049bb133111ebULL;
        h ^= h >> 31;
        return static_cast<size_t>(h);
    }
};





#endif
