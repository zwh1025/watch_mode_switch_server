#include "watch/policy.h"

#include <limits>
#include <utility>

namespace watch {

PolicyEngine::PolicyEngine(PolicyConfig config) : config_(config) {}

PolicyDecision PolicyEngine::evaluate(const Report& report, std::int64_t now_sec) {
    bool manual_active = false;
    Mode desired = current_;

    if (has_manual_) {
        if (now_sec < manual_until_sec_) {
            manual_active = true;
            desired = manual_mode_;
        } else {
            has_manual_ = false;
        }
    }

    if (!manual_active) {
        const int battery = report.battery;
        const int activity = report.activity;
        const int rssi = report.rssi;

        if (current_ == Mode::Care && battery < config_.battery_low_exit) {
            desired = Mode::Care;
        } else if (current_ == Mode::Boost &&
                   (activity >= config_.activity_high_exit ||
                    rssi <= config_.rssi_weak_exit)) {
            desired = Mode::Boost;
        } else if (battery < config_.battery_low_enter) {
            desired = Mode::Care;
        } else if (activity > config_.activity_high_enter ||
                   rssi < config_.rssi_weak_enter) {
            desired = Mode::Boost;
        } else {
            desired = Mode::Normal;
        }
    }

    const bool dwell_elapsed =
        last_change_sec_ == 0 || (now_sec - last_change_sec_ >= config_.min_dwell_sec);
    if (!manual_active && desired != current_ && !dwell_elapsed) {
        desired = current_;
    }

    const bool changed = desired != current_;
    if (changed) {
        current_ = desired;
        last_change_sec_ = now_sec;
    }

    PolicyDecision decision;
    decision.mode = current_;
    decision.report_interval = interval_for_impl(current_);
    decision.heartbeat_interval = heartbeat_interval_for_impl(current_);
    decision.changed = changed;
    return decision;
}

void PolicyEngine::set_manual(Mode mode, std::int64_t now_sec, int duration_sec) {
    has_manual_ = true;
    manual_mode_ = mode;
    manual_until_sec_ =
        duration_sec > 0 ? now_sec + duration_sec : std::numeric_limits<std::int64_t>::max();
    current_ = mode;
    last_change_sec_ = now_sec;
}

void PolicyEngine::clear_manual() {
    has_manual_ = false;
    manual_until_sec_ = 0;
    last_change_sec_ = 0;
}

int PolicyEngine::interval_for(Mode mode) const {
    return interval_for_impl(mode);
}

int PolicyEngine::heartbeat_interval_for(Mode mode) const {
    return heartbeat_interval_for_impl(mode);
}

int PolicyEngine::interval_for_impl(Mode mode) const {
    switch (mode) {
        case Mode::Normal:
            return config_.normal_report_interval;
        case Mode::Care:
            return config_.care_report_interval;
        case Mode::Boost:
            return config_.boost_report_interval;
    }
    return config_.normal_report_interval;
}

int PolicyEngine::heartbeat_interval_for_impl(Mode mode) const {
    switch (mode) {
        case Mode::Normal:
            return config_.normal_heartbeat_interval;
        case Mode::Care:
            return config_.care_heartbeat_interval;
        case Mode::Boost:
            return config_.boost_heartbeat_interval;
    }
    return config_.normal_heartbeat_interval;
}

}  // namespace watch
