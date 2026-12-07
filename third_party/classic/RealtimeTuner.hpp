#pragma once
// Detector-only router extracted verbatim from the auditioned Playground source.
#include <algorithm>
#include <cmath>
namespace skelly {
class StereoPitchRouter {
public:
    void prepare(double rate) noexcept {
        const double fs = std::clamp(std::isfinite(rate) ? rate : 48000.0, 8000.0, 192000.0);
        alpha_ = std::exp(-1.0 / (fs * 0.012));
        // Four-millisecond one-pole transition; audio output is unaffected.
        transitionStep_ = 1.0 - std::exp(-1.0 / (fs * 0.004));
        reset();
    }
    void reset() noexcept {
        leftPower_ = rightPower_ = covariance_ = 0.0;
        leftWeight_ = rightWeight_ = 0.0;
        source_ = 0;
        antiPhase_ = false;
    }
    float push(float left, float right) noexcept {
        const double k = 1.0 - alpha_;
        leftPower_ = alpha_ * leftPower_ + k * double(left) * left;
        rightPower_ = alpha_ * rightPower_ + k * double(right) * right;
        covariance_ = alpha_ * covariance_ + k * double(left) * right;
        const double powerProduct = leftPower_ * rightPower_;
        const double squaredCovariance = covariance_ * covariance_;
        // Enter anti-phase rescue at |rho| > 0.60; exit only below 0.40.
        // Previously a single threshold abruptly flipped mid to one side.
        const bool stronglyInverted = powerProduct > 1.0e-24 && covariance_ < 0.0;
        antiPhase_ = stronglyInverted && squaredCovariance >
            (antiPhase_ ? 0.16 : 0.36) * powerProduct;

        int desired = 0; // ordinary stereo uses mid
        if (antiPhase_) {
            // Once rescued, keep the same side through modest level drift.
            // Switching L->R across inverted channels would cancel analysis.
            if (source_ == 1 && leftPower_ >= 0.72 * rightPower_) desired = 1;
            else if (source_ == 2 && rightPower_ >= 0.72 * leftPower_) desired = 2;
            else desired = leftPower_ >= rightPower_ ? 1 : 2;
        } else if (leftPower_ > rightPower_ * (source_ == 1 ? 9.0 : 16.0)) {
            desired = 1;
        } else if (rightPower_ > leftPower_ * (source_ == 2 ? 9.0 : 16.0)) {
            desired = 2;
        }
        source_ = desired;
        leftWeight_ += transitionStep_ * ((desired == 1 ? 1.0 : 0.0) - leftWeight_);
        rightWeight_ += transitionStep_ * ((desired == 2 ? 1.0 : 0.0) - rightWeight_);
        // Fully settle after the crossfade: an exponential only approaches
        // 0/1 asymptotically, which breaks exact inverted-stereo tracking.
        // The residual (<5e-5) is below one audio detector LSB of interest.
        const double goalLeft = desired == 1 ? 1.0 : 0.0;
        const double goalRight = desired == 2 ? 1.0 : 0.0;
        if (std::abs(leftWeight_ - goalLeft) < 5.0e-5) leftWeight_ = goalLeft;
        if (std::abs(rightWeight_ - goalRight) < 5.0e-5) rightWeight_ = goalRight;
        const double mid = 0.5 * (double(left) + right);
        return float(mid + leftWeight_ * (double(left) - mid) +
                     rightWeight_ * (double(right) - mid));
    }
private:
    double alpha_ = 0.998, transitionStep_ = 0.005;
    double leftPower_ = 0.0, rightPower_ = 0.0, covariance_ = 0.0;
    double leftWeight_ = 0.0, rightWeight_ = 0.0;
    int source_ = 0;
    bool antiPhase_ = false;
};
}
