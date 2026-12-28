#ifndef MATHLIB_H
#define MATHLIB_H

#include <algorithm>
#include <cmath>
#include <cstdint>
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

// width bits (1..64) of value starting at bit offset
inline uint64_t bitField64(uint64_t value, unsigned offset, unsigned width) {
    const uint64_t mask = width >= 64 ? ~uint64_t{0} : (uint64_t{1} << width) - 1;
    return (value >> offset) & mask;
}

// value with width bits (1..64) at bit offset replaced by the low bits of field
inline uint64_t withBitField64(uint64_t value, unsigned offset, unsigned width, uint64_t field) {
    const uint64_t mask = width >= 64 ? ~uint64_t{0} : (uint64_t{1} << width) - 1;
    return (value & ~(mask << offset)) | ((field & mask) << offset);
}

// a smooth ramp 0..1 of t in 0..1 (clamped): (1 - cos(pi t)) / 2, its rate is zero at both ends
inline double cosineRamp(double t) {
    return (1.0 - std::cos(M_PI * std::clamp(t, 0.0, 1.0))) / 2.0;
}

// the rate of cosineRamp() by t: pi / 2 sin(pi t), zero outside 0..1
inline double cosineRampRate(double t) {
    return t <= 0.0 || t >= 1.0 ? 0.0 : M_PI / 2.0 * std::sin(M_PI * t);
}

inline constexpr double GRAVITY_MPS2 = 9.80665;  // standard gravity

// the degree 7 polynomial p(s) of a smooth segment, s in 0..1: p(0) = 0, p'(0) = rate0, p(1) = delta, p'(1) = rate1, the 2nd
// and the 3rd derivatives are zero at both ends; the coefficients of s^0..s^7
inline void septicHermiteCoefficients(double delta, double rate0, double rate1, double (&coefficients)[8]) {
    const double shift = delta - rate0;
    const double rateChange = rate1 - rate0;
    coefficients[0] = 0;
    coefficients[1] = rate0;
    coefficients[2] = 0;
    coefficients[3] = 0;
    coefficients[4] = 35 * shift - 15 * rateChange;
    coefficients[5] = -84 * shift + 39 * rateChange;
    coefficients[6] = 70 * shift - 34 * rateChange;
    coefficients[7] = -20 * shift + 10 * rateChange;
}

// the derivative of the given order of the polynomial with the coefficients of s^0..s^7 at s
inline double septicPolynomialDerivative(const double (&coefficients)[8], unsigned order, double s) {
    double value = 0;
    for (unsigned power = 7; power + 1 > order; --power) {
        double factor = coefficients[power];
        for (unsigned k = 0; k < order; ++k) {
            factor *= double(power - k);
        }
        value = value * s + factor;
        if (power == order) { break; }
    }
    return value;
}

inline bool isFinitePositive(double value) {
    return std::isfinite(value) && value > 0.0;
}

// part of whole in percents, 0 for whole == 0
inline double percentOfCnt(uint64_t part, uint64_t whole) {
    return whole == 0 ? 0.0 : 100.0 * double(part) / double(whole);
}

// q-quantile (0..1, nearest rank) of ascending values; 0 for none
inline double quantileOfSorted(const std::vector<double>& sorted, double q) {
    if (sorted.empty()) {
        return 0.0;
    }
    const auto index = static_cast<size_t>(std::lround(q * double(sorted.size() - 1)));
    return sorted[std::min(index, sorted.size() - 1)];
}

// q-quantile (0..1, nearest rank) of unordered values, they are reordered; 0 for none
inline float quantileOfUnsortedFloats(std::vector<float>& values, float q) {
    if (values.empty()) {
        return 0.0F;
    }
    const auto index = std::min(static_cast<size_t>(std::lround(q * float(values.size() - 1))), values.size() - 1);
    std::nth_element(values.begin(), values.begin() + long(index), values.end());
    return values[index];
}

// the least squares line y = a + b * x of the points: the RMS of the residuals; false with fewer than 2 points or equal xs
inline bool linearFitRms(const std::vector<double>& xs, const std::vector<double>& ys, double& rms) {
    rms = 0.0;
    const size_t cnt = xs.size();
    if (cnt < 2 || ys.size() != cnt) {
        return false;
    }
    double xMean = 0.0;
    double yMean = 0.0;
    for (size_t i = 0; i < cnt; ++i) {
        xMean += xs[i];
        yMean += ys[i];
    }
    xMean /= double(cnt);
    yMean /= double(cnt);
    double xx = 0.0;
    double xy = 0.0;
    for (size_t i = 0; i < cnt; ++i) {
        xx += (xs[i] - xMean) * (xs[i] - xMean);
        xy += (xs[i] - xMean) * (ys[i] - yMean);
    }
    if (xx <= 0.0) {
        return false;
    }
    const double slope = xy / xx;
    double residualSum = 0.0;
    for (size_t i = 0; i < cnt; ++i) {
        const double residual = ys[i] - (yMean + slope * (xs[i] - xMean));
        residualSum += residual * residual;
    }
    rms = std::sqrt(residualSum / double(cnt));
    return true;
}

// Theil-Sen estimator: the median of the slopes between all point pairs with different x, robust to outliers;
// false without such pairs
inline bool theilSenSlope(const std::vector<double>& xs, const std::vector<double>& ys, double& slope) {
    slope = 0.0;
    if (xs.size() != ys.size()) {
        return false;
    }
    std::vector<double> slopes;
    slopes.reserve(xs.size() * (xs.size() - (xs.empty() ? 0 : 1)) / 2);
    for (size_t i = 0; i < xs.size(); ++i) {
        for (size_t j = i + 1; j < xs.size(); ++j) {
            if (xs[j] != xs[i]) {
                slopes.push_back((ys[j] - ys[i]) / (xs[j] - xs[i]));
            }
        }
    }
    if (slopes.empty()) {
        return false;
    }
    const size_t middle = slopes.size() / 2;
    std::nth_element(slopes.begin(), slopes.begin() + long(middle), slopes.end());
    slope = slopes[middle];
    if (slopes.size() % 2 == 0) {
        slope = (slope + *std::max_element(slopes.begin(), slopes.begin() + long(middle))) / 2.0;
    }
    return true;
}

#endif //MATHLIB_H
