#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>

namespace JetEngine::Launcher::Private {

// Owner-thread, fixed histograms. Values are conservative bucket upper bounds,
// CPU callback wall time and callback cadence, never GPU timestamps/scanout.
class FrameTimingProbe final {
public:
    using Clock = std::chrono::steady_clock;
    struct Summary {
        std::uint64_t frames = 0;
        std::uint64_t tail = 0;
        double seconds = 0.0;
        double frame95 = 0.0;
        double frame99 = 0.0;
        double work95 = 0.0;
        double work99 = 0.0;
    };
    using Sink = void (*)(const Summary&);

    void Update(double milliseconds) noexcept {
        updateMs_ += milliseconds;
    }

    void Draw(Clock::time_point start, Sink sink) {
        const auto end = Clock::now();
        if (previous_ != Clock::time_point{}) {
            Add(frame_, Ms(end - previous_));
            Add(work_, updateMs_ + Ms(end - start));
            ++frames_;
        }
        previous_ = end;
        updateMs_ = 0.0;
        if (window_ == Clock::time_point{}) {
            window_ = end;
        }
        const auto elapsed = std::chrono::duration<double>(end - window_).count();
        if (elapsed >= 10.0 && frames_ > 0) {
            Summary value{frames_,
                          frame_[127],
                          elapsed,
                          Percentile(frame_, 95),
                          Percentile(frame_, 99),
                          Percentile(work_, 95),
                          Percentile(work_, 99)};
            sink(value);
            frame_ = {};
            work_ = {};
            frames_ = 0;
            window_ = end;
        }
    }

    class Scope final {
    public:
        Scope(FrameTimingProbe& probe, bool draw, Sink sink, bool enabled = true)
            : probe_(probe), draw_(draw), sink_(sink), enabled_(enabled) {
        }
        ~Scope() {
            if (!enabled_)
                return;
            if (draw_) {
                probe_.Draw(start_, sink_);
            } else {
                probe_.Update(Ms(Clock::now() - start_));
            }
        }

    private:
        FrameTimingProbe& probe_;
        bool draw_;
        Sink sink_;
        bool enabled_;
        Clock::time_point start_ = Clock::now();
    };

private:
    static double Ms(Clock::duration duration) noexcept {
        return std::chrono::duration<double, std::milli>(duration).count();
    }
    static void Add(std::array<std::uint64_t, 128>& bins, double ms) noexcept {
        const auto bin = ms >= 63.5 ? 127u : static_cast<std::size_t>(std::max(0.0, ms) * 2.0);
        ++bins[bin];
    }
    double Percentile(const std::array<std::uint64_t, 128>& bins, unsigned percent) const noexcept {
        const auto rank = (frames_ * percent + 99) / 100;
        std::uint64_t total = 0;
        for (std::size_t i = 0; i < bins.size(); ++i) {
            total += bins[i];
            if (total >= rank) {
                return i == 127 ? -1.0 : static_cast<double>(i + 1) * 0.5;
            }
        }
        return -1.0;
    }

    std::array<std::uint64_t, 128> frame_{};
    std::array<std::uint64_t, 128> work_{};
    Clock::time_point previous_{};
    Clock::time_point window_{};
    std::uint64_t frames_ = 0;
    double updateMs_ = 0.0;
};

} // namespace JetEngine::Launcher::Private
