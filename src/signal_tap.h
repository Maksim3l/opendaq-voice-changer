#pragma once
#include <opendaq/opendaq.h>
#include <optional>
#include <vector>

// Keeps the latest samples of one signal, with the time tick of each, for the scopes and level meters on the nodes.
class SignalTap
{
public:
    explicit SignalTap(daq::SignalPtr signal);

    void Update();
    void Rebuild();
    bool IsFor(const daq::SignalPtr& signal) const { return signal_ == signal; }

    bool IsReadable() const { return reader_.assigned(); }
    // False when nothing has arrived for a second
    bool IsLive() const;
    double SampleRate() const { return sample_rate_; }
    // The tick of the newest sample
    int64_t EndTick() const { return end_tick_; }
    int64_t TicksPerSample() const { return ticks_per_sample_; }
    // Copies the count samples that end at end_tick, oldest first. While there are not that many yet it returns false,
    // or fills the start with silence.
    bool Window(int64_t end_tick, size_t count, std::vector<float>& out, bool fill = false) const;
    // Keeps at least this much, for a look further back
    void Keep(double seconds);
    // Peak in dB of the full range the signal declares. Empty when it declares none.
    std::optional<float> LevelDb() const;
    // Half of the declared range, or 0
    float FullScale() const { return full_scale_; }

private:
    daq::SignalPtr signal_;
    daq::StreamReaderPtr reader_;
    double sample_rate_ = 0.0;
    int64_t ticks_per_sample_ = 1;
    int64_t end_tick_ = 0;
    size_t held_ = 0;
    size_t write_ = 0;
    std::vector<float> ring_;
    double seconds_kept_ = 1.5;
    float full_scale_ = 0.0f;
    float level_ = 0.0f;
    double last_data_ = 0.0;
};
