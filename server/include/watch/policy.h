#pragma once

#include <cstdint>

#include "watch/protocol.h"

namespace watch {

struct PolicyConfig {
    int battery_low_enter = 20;
    int battery_low_exit = 25;
    int activity_high_enter = 70;
    int activity_high_exit = 60;
    int rssi_weak_enter = -80;
    int rssi_weak_exit = -70;
    int min_dwell_sec = 30;

    int normal_report_interval = 10;
    int care_report_interval = 60;
    int boost_report_interval = 5;

    int normal_heartbeat_interval = 30;
    int care_heartbeat_interval = 30;
    int boost_heartbeat_interval = 10;
};

struct PolicyDecision {
    Mode mode = Mode::Normal;
    int report_interval = 10;
    int heartbeat_interval = 30;
    bool changed = false;
};

class PolicyEngine {
public:
    explicit PolicyEngine(PolicyConfig config = {});

    PolicyDecision evaluate(const Report& report, std::int64_t now_sec);

    void set_manual(Mode mode, std::int64_t now_sec, int duration_sec = 300);
    void clear_manual();

    Mode current_mode() const { return current_; }
    int interval_for(Mode mode) const;
    int heartbeat_interval_for(Mode mode) const;

private:
    int interval_for_impl(Mode mode) const;
    int heartbeat_interval_for_impl(Mode mode) const;

    PolicyConfig config_;
    Mode current_ = Mode::Normal;
    std::int64_t last_change_sec_ = 0;
    bool has_manual_ = false;
    Mode manual_mode_ = Mode::Normal;
    std::int64_t manual_until_sec_ = 0;
};

}  // namespace watch
