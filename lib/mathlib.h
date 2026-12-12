#ifndef MATHLIB_H
#define MATHLIB_H

#include <algorithm>
#include <cmath>
#include <vector>

constexpr float EPS = 1e-8;

struct Vec2D {
    double x = 0.0;
    double y = 0.0;
};

double dot(const Vec2D& a, const Vec2D& b);
double len(const Vec2D& v);
Vec2D normalized(Vec2D v, double eps = 1e-9);
double angleToHorizontalRad(const Vec2D& v);

inline bool isFinitePositive(double value) {
    return std::isfinite(value) && value > 0.0;
}

// q-quantile (0..1, nearest rank) of ascending values; 0 for none
inline double quantileOfSorted(const std::vector<double>& sorted, double q) {
    if (sorted.empty()) {
        return 0.0;
    }
    const auto index = static_cast<size_t>(std::lround(q * double(sorted.size() - 1)));
    return sorted[std::min(index, sorted.size() - 1)];
}


#endif //MATHLIB_H
