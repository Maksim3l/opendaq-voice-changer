#include "signal_tap.h"
#include "imgui.h"
#include <algorithm>
#include <cmath>

SignalTap::SignalTap(daq::SignalPtr signal)
    : signal_(signal)
{
    Rebuild();
}

void SignalTap::Rebuild()
{
    reader_ = nullptr;
    held_ = write_ = 0;
    level_ = 0.0f;
    full_scale_ = 0.0f;
    sample_rate_ = 0.0;
    try
    {
        const auto value = signal_.getDescriptor();
        const auto domain_signal = signal_.getDomainSignal();
        if (!value.assigned() || !domain_signal.assigned() || !domain_signal.getDescriptor().assigned())
            return;
        const auto domain = domain_signal.getDescriptor();
        const auto type = value.getSampleType();
        const bool is_number = type >= daq::SampleType::Float32 && type <= daq::SampleType::Int64;
        if (!is_number || value.getDimensions().getCount() > 0 || !domain.getRule().assigned() || domain.getRule().getType() != daq::DataRuleType::Linear)
            return;

        ticks_per_sample_ = std::max<int64_t>(1, (int64_t)daq::NumberPtr(domain.getRule().getParameters().get("delta")).getIntValue());
        const auto resolution = domain.getTickResolution();
        sample_rate_ = (double)resolution.getDenominator() / ((double)resolution.getNumerator() * (double)ticks_per_sample_);
        if (!(sample_rate_ > 0.0 && sample_rate_ <= 2e6))
            return;
        if (const auto range = value.getValueRange(); range.assigned())
            full_scale_ = (float)(((double)range.getHighValue() - (double)range.getLowValue()) * 0.5);

        ring_.assign(std::max<size_t>(256, (size_t)(sample_rate_ * seconds_kept_)), 0.0f);
        reader_ = daq::StreamReaderBuilder()
                      .setSignal(signal_)
                      .setSkipEvents(true)
                      .setValueReadType(daq::SampleType::Float32)
                      .setDomainReadType(daq::SampleType::Int64)
                      .build();
    }
    catch (...)
    {
        reader_ = nullptr;
    }
}

void SignalTap::Update()
{
    if (!reader_.assigned())
        return;
    static std::vector<float> values(8192);
    static std::vector<int64_t> ticks(8192);

    float peak = 0.0f;
    bool any = false;
    try
    {
        // Bounded, so a fast signal can never hold up the window.
        for (int pass = 0; pass < 64; ++pass)
        {
            daq::SizeT count = values.size();
            reader_.readWithDomain(values.data(), ticks.data(), &count);
            if (count == 0)
                break;
            any = true;
            if (held_ > 0 && ticks[0] != end_tick_ + ticks_per_sample_)
                held_ = 0; // a gap or a restart, older samples do not line up any more
            for (size_t i = 0; i < count; ++i)
            {
                ring_[write_] = values[i];
                write_ = (write_ + 1) % ring_.size();
                peak = std::max(peak, std::fabs(values[i]));
            }
            held_ = std::min(ring_.size(), held_ + (size_t)count);
            end_tick_ = ticks[count - 1];
        }
    }
    catch (...)
    {
        reader_ = nullptr;
        return;
    }

    const double now = ImGui::GetTime();
    const float fall = std::exp(-ImGui::GetIO().DeltaTime / 0.25f);
    if (any)
        last_data_ = now;
    level_ = any ? std::max(peak, level_ * fall) : (now - last_data_ > 0.15 ? level_ * fall : level_);
}

bool SignalTap::IsLive() const
{
    return reader_.assigned() && held_ > 0 && ImGui::GetTime() - last_data_ < 1.0;
}

void SignalTap::Keep(double seconds)
{
    if (seconds <= seconds_kept_)
        return;
    seconds_kept_ = seconds;
    if (!reader_.assigned())
        return;
    ring_.assign(std::max<size_t>(256, (size_t)(sample_rate_ * seconds)), 0.0f);
    held_ = write_ = 0;
}

bool SignalTap::Window(int64_t end_tick, size_t count, std::vector<float>& out, bool fill) const
{
    if (!reader_.assigned() || end_tick > end_tick_)
        return false;
    const size_t back = (size_t)((end_tick_ - end_tick) / ticks_per_sample_);
    const size_t ready = back < held_ ? std::min(count, held_ - back) : 0;
    if (ready < count && !fill)
        return false;
    out.assign(count, 0.0f);
    if (ready == 0)
        return true;
    size_t from = (write_ + 2 * ring_.size() - back - ready) % ring_.size();
    for (size_t i = count - ready; i < count; ++i)
    {
        out[i] = ring_[from];
        from = from + 1 == ring_.size() ? 0 : from + 1;
    }
    return true;
}

std::optional<float> SignalTap::LevelDb() const
{
    if (!reader_.assigned() || full_scale_ <= 0.0f)
        return std::nullopt;
    return 20.0f * std::log10(std::max(level_ / full_scale_, 1e-5f));
}
