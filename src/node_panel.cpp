#include "node_panel.h"
#include "utils.h"
#include <algorithm>
#include <filesystem>
#include <cctype>
#include <cmath>
#include <cstdio>

using namespace NodeSize;

SignalKind GetSignalKind(const daq::DataDescriptorPtr& descriptor)
{
    if (!descriptor.assigned())
        return SignalKind::Unknown;
    if (const auto dimensions = descriptor.getDimensions(); dimensions.assigned() && dimensions.getCount() > 0)
        return SignalKind::Vector;
    switch (descriptor.getSampleType())
    {
        case daq::SampleType::Float32:
        case daq::SampleType::Float64:
        case daq::SampleType::ComplexFloat32:
        case daq::SampleType::ComplexFloat64:
            return SignalKind::Float;
        case daq::SampleType::UInt8:
        case daq::SampleType::Int8:
        case daq::SampleType::UInt16:
        case daq::SampleType::Int16:
        case daq::SampleType::UInt32:
        case daq::SampleType::Int32:
        case daq::SampleType::UInt64:
        case daq::SampleType::Int64:
        case daq::SampleType::RangeInt64:
            return SignalKind::Integer;
        case daq::SampleType::Undefined:
            return SignalKind::Unknown;
        default:
            return SignalKind::Binary;
    }
}

static std::unordered_map<std::string, NodeCategory> known_categories;

void RememberCategory(const std::string& type_id, NodeCategory category)
{
    known_categories[type_id] = category;
}

NodeCategory GuessCategory(const std::string& type_id)
{
    if (const auto it = known_categories.find(type_id); it != known_categories.end())
        return it->second;
    const auto ends_with = [&](const std::string& end) { return type_id.size() >= end.size() && type_id.compare(type_id.size() - end.size(), end.size(), end) == 0; };
    for (const char* end : {"Input", "Source", "Generator", "WavReader", "FileReader"})
        if (ends_with(end))
            return NodeCategory::Source;
    for (const char* end : {"Output", "Writer", "Recorder", "Sink"})
        if (ends_with(end))
            return NodeCategory::Output;
    return NodeCategory::Effect;
}

void CategoryIconItem(NodeCategory category)
{
    const float size = ImGui::GetTextLineHeight();
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const ImVec2 box(size * 1.35f, size);
    ImGui::GetWindowDrawList()->AddRectFilled(at, at + box, CurrentTheme().category[(int)category], 3.0f);
    const float icon_size = size * 0.72f;
    const ImVec2 icon = ImGui::GetFont()->CalcTextSizeA(icon_size, FLT_MAX, 0.0f, CategoryIcon(category));
    ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), icon_size, at + (box - icon) * 0.5f, CurrentTheme().header_text, CategoryIcon(category));
    ImGui::Dummy(box);
    ImGui::SameLine();
}

NodeCategory GetNodeCategory(const daq::ComponentPtr& component)
{
    if (canCastTo<daq::IDevice>(component))
        return NodeCategory::Device;
    if (canCastTo<daq::IChannel>(component))
        return NodeCategory::Channel;
    if (canCastTo<daq::IRecorder>(component))
        return NodeCategory::Output;
    if (canCastTo<daq::IFunctionBlock>(component))
    {
        const daq::FunctionBlockPtr block = castTo<daq::IFunctionBlock>(component);
        const bool has_inputs = block.getInputPorts().getCount() > 0;
        const bool has_outputs = block.getSignals().getCount() > 0;
        if (!has_inputs && has_outputs)
            return NodeCategory::Source;
        if (has_inputs && !has_outputs)
            return NodeCategory::Output;
    }
    return NodeCategory::Effect;
}

std::string GetNodeTitle(const daq::ComponentPtr& component)
{
    const std::string name = component.getName().toStdString();
    if (!canCastTo<daq::IFunctionBlock>(component) || canCastTo<daq::IChannel>(component))
        return name;
    const std::string local_id = component.getLocalId().toStdString();
    if (name != local_id)
        return name;
    try
    {
        const auto type = daq::FunctionBlockPtr(castTo<daq::IFunctionBlock>(component)).getFunctionBlockType();
        if (!type.assigned() || !type.getName().assigned() || type.getName().getLength() == 0)
            return name;
        std::string title = type.getName().toStdString();
        const auto underscore = local_id.rfind('_');
        if (underscore != std::string::npos && local_id.substr(underscore + 1) != "1")
            title += " " + local_id.substr(underscore + 1);
        return title;
    }
    catch (...)
    {
        return name;
    }
}

// "LowCut" becomes "Low cut"
static std::string Readable(const std::string& name)
{
    std::string out;
    for (size_t i = 0; i < name.size(); ++i)
    {
        const unsigned char c = name[i];
        const bool starts_word = i > 0 && std::isupper(c) && std::islower((unsigned char)name[i - 1]);
        if (starts_word)
            out += ' ';
        const bool acronym = i + 1 < name.size() && std::isupper((unsigned char)name[i + 1]);
        out += starts_word && !acronym ? (char)std::tolower(c) : (char)c;
    }
    return out;
}

static ImVec2 TextSize(const std::string& text, float size)
{
    return ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str());
}

static std::string Shortened(const std::string& text, float size, float room)
{
    if (TextSize(text, size).x <= room)
        return text;
    std::string cut = text;
    while (!cut.empty() && TextSize(cut + "...", size).x > room)
    {
        // Do not cut inside a UTF-8 character
        do
            cut.pop_back();
        while (!cut.empty() && ((unsigned char)cut.back() & 0xC0) == 0x80);
        if (!cut.empty() && (unsigned char)cut.back() >= 0xC0)
            cut.pop_back();
    }
    return cut + "...";
}

static ImVec2 Local(float x, float y, ImRect node, float scale)
{
    return node.Min + ImVec2(x, y) * scale;
}

void NodePanels::Clear()
{
    for (auto& [uid, panel] : panels_)
        old_panels_[uid] = std::move(panel);
    panels_.clear();
}

// Not a property: recorders are started and stopped through an interface of their own.
static const std::string RecordingRow = "@Recording";

float NodePanels::Add(const std::string& uid, const daq::ComponentPtr& component)
{
    Panel panel;
    panel.component = component;
    const bool is_channel = canCastTo<daq::IChannel>(component);
    const bool is_block = canCastTo<daq::IFunctionBlock>(component) && !is_channel;
    panel.is_block = is_block;
    const int most_rows = is_block ? 8 : is_channel ? 4 : 2;

    try
    {
        for (const daq::PropertyPtr& property : component.getVisibleProperties())
        {
            Row row;
            row.property = property.getName().toStdString();
            row.core_type = property.getValueType();
            row.read_only = property.getReadOnly();
            row.label = Readable(row.property);
            if (property.getUnit().assigned() && property.getUnit().getSymbol().assigned())
                row.unit = property.getUnit().getSymbol().toStdString();

            if (is_block && row.property == "Bypass" && row.core_type == daq::ctBool)
            {
                panel.has_bypass = true;
                continue;
            }

            const bool is_number = row.core_type == daq::ctInt || row.core_type == daq::ctFloat;
            if (const auto selection = property.getSelectionValues(); selection.assigned())
            {
                row.type = Row::Type::Choice;
                if (selection.supportsInterface<daq::IDict>())
                {
                    for (const auto& [key, text] : daq::DictPtr<daq::IInteger, daq::IBaseObject>(selection))
                        row.choices.emplace_back((int64_t)key, ValueToString(text));
                }
                else
                {
                    int64_t index = 0;
                    for (const auto& text : daq::ListPtr<daq::IBaseObject>(selection))
                        row.choices.emplace_back(index++, ValueToString(text));
                }
            }
            else if (row.core_type == daq::ctBool)
                row.type = Row::Type::Switch;
            else if (is_number && !row.read_only && property.getMinValue().assigned() && property.getMaxValue().assigned())
            {
                row.type = Row::Type::Slider;
                row.low = property.getMinValue();
                row.high = property.getMaxValue();
                if (!(row.high > row.low))
                    row.type = Row::Type::Value;
            }
            else if (is_number || (is_block && row.core_type == daq::ctString))
            {
                row.type = Row::Type::Value;
                if (row.core_type == daq::ctString && !row.read_only)
                    row.path_kind = GetPathKind(row.property, GetNodeCategory(component) == NodeCategory::Output);
            }
            else
            {
                ++panel.hidden_rows;
                continue;
            }

            if ((int)panel.rows.size() >= most_rows)
            {
                ++panel.hidden_rows;
                continue;
            }
            if (is_number && property.getDefaultValue().assigned())
                row.initial = (double)property.getDefaultValue();
            panel.rows.push_back(std::move(row));
        }
    }
    catch (const std::exception&)
    {
        // A property that cannot be read stays off the node, the Properties window still lists it.
    }
    if (canCastTo<daq::IRecorder>(component))
    {
        Row row;
        row.type = Row::Type::Switch;
        row.property = RecordingRow;
        row.label = "Record";
        row.core_type = daq::ctBool;
        panel.rows.push_back(std::move(row));
    }

    int ports = 0;
    if (canCastTo<daq::IFunctionBlock>(component))
    {
        const daq::FunctionBlockPtr block = castTo<daq::IFunctionBlock>(component);
        const auto inputs = is_channel ? block.getInputPorts(daq::search::Recursive(daq::search::Visible())) : block.getInputPorts();
        const auto outputs = is_channel ? block.getSignalsRecursive() : block.getSignals();
        ports = (int)std::max(inputs.getCount(), outputs.getCount());
        // One in, one out is where a comparison means something. Bigger blocks keep their ports readable instead.
        panel.has_scope = inputs.getCount() <= 1 && outputs.getCount() <= 1 && ports > 0;
        panel.has_level = panel.has_scope;
        panel.has_input = inputs.getCount() > 0;
        panel.has_both = panel.has_scope && inputs.getCount() > 0 && outputs.getCount() > 0;
        // What comes out much later is compared by how it sounds, which takes more than a moment to see
        if (panel.has_both && component.hasProperty("Delay") && component.getProperty("Delay").getReadOnly())
            panel.window_ms = 1000.0f;
    }
    else if (canCastTo<daq::IDevice>(component))
        ports = (int)daq::DevicePtr(castTo<daq::IDevice>(component)).getSignals().getCount();
    panel.top = Header + (ports > 0 ? PortTop + ports * PortRow + 4.0f : PortTop);

    if (auto old = old_panels_.find(uid); old != old_panels_.end())
    {
        panel.window_ms = old->second.window_ms;
        panel.recording_since = old->second.recording_since;
        panel.gain = old->second.gain;
    }

    ReadValues(panel);
    const float height = (panel.has_scope ? ScopeHeight(panel) + ScopeGap : 0.0f) + panel.rows.size() * RowStep + (panel.hidden_rows > 0 && is_block ? 20.0f : 0.0f) +
                         (panel.has_level ? Level : 0.0f);
    panels_[uid] = std::move(panel);
    return height;
}

float NodePanels::AddPreview(const std::string& uid, const daq::ComponentPtr& component)
{
    const float height = Add(uid, component);
    panels_[uid].component = nullptr;
    return height;
}

std::shared_ptr<SignalTap> NodePanels::TapFor(const daq::SignalPtr& signal, std::string& id)
{
    id.clear();
    if (!signal.assigned())
        return nullptr;
    id = signal.getGlobalId().toStdString();
    auto tap = taps_[id].lock();
    if (!tap || !tap->IsFor(signal))
    {
        tap = std::make_shared<SignalTap>(signal);
        taps_[id] = tap;
    }
    return tap;
}

void NodePanels::ConnectSignals()
{
    for (auto& [uid, panel] : panels_)
    {
        if (!panel.has_scope)
            continue;
        try
        {
            const daq::FunctionBlockPtr block = castTo<daq::IFunctionBlock>(panel.component);
            const bool is_channel = canCastTo<daq::IChannel>(panel.component);
            const auto inputs = is_channel ? block.getInputPorts(daq::search::Recursive(daq::search::Visible())) : block.getInputPorts();
            const auto outputs = is_channel ? block.getSignalsRecursive() : block.getSignals();
            panel.in = TapFor(inputs.getCount() > 0 ? inputs[0].getSignal() : daq::SignalPtr(), panel.in_id);
            panel.out = TapFor(outputs.getCount() > 0 ? outputs[0] : daq::SignalPtr(), panel.out_id);
        }
        catch (const std::exception&)
        {
            panel.in = panel.out = nullptr;
        }
    }
    old_panels_.clear();
    for (auto it = taps_.begin(); it != taps_.end();)
        it = it->second.expired() ? taps_.erase(it) : std::next(it);
}

void NodePanels::OnDescriptorChanged(const std::string& signal_id)
{
    if (auto it = taps_.find(signal_id); it != taps_.end())
        if (auto tap = it->second.lock())
            tap->Rebuild();
}

void NodePanels::ReadValues(Panel& panel)
{
    try
    {
        if (panel.has_bypass)
            panel.bypassed = panel.component.getPropertyValue("Bypass");
    }
    catch (...) {}

    panel.delay = 0.0;
    try
    {
        if (panel.has_both && panel.component.hasProperty("Delay"))
            if (const auto property = panel.component.getProperty("Delay"); property.getReadOnly() && property.getUnit().assigned())
            {
                const std::string unit = property.getUnit().getSymbol();
                const double value = panel.component.getPropertyValue("Delay");
                panel.delay = std::clamp(unit == "ms" ? value / 1000.0 : unit == "s" ? value : 0.0, 0.0, 10.0);
            }
    }
    catch (...) {}

    for (Row& row : panel.rows)
    {
        try
        {
            if (row.property == RecordingRow)
            {
                row.value = (bool)daq::RecorderPtr(castTo<daq::IRecorder>(panel.component)).getIsRecording() ? 1.0 : 0.0;
                if (row.value == 0.0)
                    panel.recording_since = -1.0;
                else if (panel.recording_since < 0.0)
                    panel.recording_since = ImGui::GetTime();
                continue;
            }
            const daq::BaseObjectPtr value = panel.component.getPropertyValue(row.property);
            if (row.type == Row::Type::Choice)
            {
                row.value = (double)(int64_t)value;
                row.text = "?";
                for (const auto& [key, text] : row.choices)
                    if (key == (int64_t)row.value)
                        row.text = text;
            }
            else if (row.type == Row::Type::Switch)
                row.value = (bool)value ? 1.0 : 0.0;
            else if (row.core_type == daq::ctString)
                row.text = value.assigned() ? static_cast<std::string>(value) : "";
            else
            {
                row.value = (double)value;
                char buffer[64];
                const bool percent = row.type == Row::Type::Slider && row.core_type == daq::ctFloat && row.unit.empty() && row.low == 0.0 && row.high == 1.0;
                if (percent)
                    snprintf(buffer, sizeof(buffer), "%.0f %%", row.value * 100.0);
                else
                {
                    const double span = row.type == Row::Type::Slider ? row.high - row.low : std::fabs(row.value);
                    const bool is_count = row.read_only && row.unit.empty() && row.value == std::floor(row.value);
                    const int decimals = row.core_type == daq::ctInt || is_count || span >= 200.0 ? 0 : span >= 10.0 ? 1 : 2;
                    snprintf(buffer, sizeof(buffer), "%.*f%s%s", decimals, row.value, row.unit.empty() ? "" : " ", row.unit.c_str());
                }
                row.text = buffer;
            }
        }
        catch (...)
        {
            row.text = "?";
        }
    }
}

void NodePanels::Update()
{
    const double now = ImGui::GetTime();
    for (auto& [id, weak] : taps_)
        if (auto tap = weak.lock())
            tap->Update();

    const bool read_values = last_values_ < 0.0 || now - last_values_ > 0.2;
    if (read_values)
        last_values_ = now;
    for (auto& [uid, panel] : panels_)
    {
        if (read_values)
            ReadValues(panel);
        // 25 pictures a second is easier on the eye than every frame
        if (panel.has_scope && now - panel.last_scope > 0.04)
        {
            panel.last_scope = now;
            CaptureScope(panel);
        }
    }
}

static constexpr double PieceSeconds = 0.02;

// How much the sound differs in each piece of 20 ms: the difference in level over seven bands from low to high.
// A new voice has another wave even when it sounds alike, so comparing the samples would say nothing.
static void CompareSound(const std::vector<float>& before, const std::vector<float>& after, double rate, float full_scale, std::vector<unsigned char>& changes)
{
    constexpr int Bands = 7;
    const size_t piece = std::max<size_t>(1, (size_t)(rate * PieceSeconds)), pieces = before.size() / piece;
    const float quiet = full_scale > 0.0f ? full_scale * full_scale * 1e-6f : 1e-12f;
    float speed[Bands - 1];
    for (int i = 0; i < Bands - 1; ++i)
        speed[i] = 1.0f - (float)std::exp(-2.0 * 3.14159265 * 150.0 * (1 << i) / rate);

    static std::vector<float> levels[2];
    for (int which = 0; which < 2; ++which)
    {
        const std::vector<float>& sound = which == 0 ? before : after;
        levels[which].assign(pieces * Bands, 0.0f);
        float low[Bands - 1] = {};
        for (size_t at = 0; at < pieces; ++at)
        {
            float sums[Bands] = {};
            for (size_t i = at * piece; i < (at + 1) * piece; ++i)
            {
                float below = 0.0f;
                for (int band = 0; band < Bands - 1; ++band)
                {
                    low[band] += speed[band] * (sound[i] - low[band]);
                    sums[band] += (low[band] - below) * (low[band] - below);
                    below = low[band];
                }
                sums[Bands - 1] += (sound[i] - below) * (sound[i] - below);
            }
            for (int band = 0; band < Bands; ++band)
                levels[which][at * Bands + band] = 10.0f * std::log10(sums[band] / piece + quiet);
        }
    }
    changes.resize(pieces);
    for (size_t at = 0; at < pieces; ++at)
    {
        float sum = 0.0f;
        for (size_t i = at * Bands; i < (at + 1) * Bands; ++i)
            sum += (levels[0][i] - levels[1][i]) * (levels[0][i] - levels[1][i]);
        const float decibels = std::sqrt(sum / Bands);
        changes[at] = decibels < 2.5f ? 0 : decibels < 5.0f ? 1 : 2;
    }
}

void NodePanels::CaptureScope(Panel& panel)
{
    SignalTap* in = panel.in && panel.in->IsLive() ? panel.in.get() : nullptr;
    SignalTap* out = panel.out && panel.out->IsLive() ? panel.out.get() : nullptr;
    SignalTap* lead = in ? in : out;
    if (!lead)
    {
        panel.in_samples.clear();
        panel.out_samples.clear();
        panel.changes.clear();
        return;
    }

    // Slow signals get a longer window, so there is always something to see.
    const size_t most = (size_t)(lead->SampleRate() * 1.2);
    size_t count = std::clamp<size_t>((size_t)(lead->SampleRate() * panel.window_ms / 1000.0), std::min<size_t>(64, std::max<size_t>(2, most)), std::max<size_t>(2, most));
    const bool compare = in && out && in->TicksPerSample() == out->TicksPerSample();
    // The input is taken from as much earlier as the output is late, so both show the same sound
    const int64_t late = compare ? (int64_t)std::llround(panel.delay * in->SampleRate()) * in->TicksPerSample() : 0;
    if (late > 0)
        in->Keep(panel.delay + 1.5);
    const int64_t end = compare ? std::min(in->EndTick(), out->EndTick()) : lead->EndTick();

    static std::vector<float> a, b;
    // Short windows start where the wave crosses zero upwards, which holds a voice still.
    const size_t search = panel.window_ms <= 100.0f ? std::min(count / 2, (size_t)(lead->SampleRate() * 0.02)) : 0;
    if (!lead->Window(end - late, count + search, a, late > 0))
        return;
    const bool has_out = compare && out->Window(end, count + search, b, late > 0);

    size_t start = search;
    for (size_t i = search; i > 0; --i)
        if (a[i - 1] < 0.0f && a[i] >= 0.0f)
        {
            start = i;
            break;
        }
    panel.in_samples.assign(a.begin() + start, a.begin() + start + count);
    if (has_out)
        panel.out_samples.assign(b.begin() + start, b.begin() + start + count);
    else
        panel.out_samples.clear();
    panel.changes.clear();
    if (has_out && late > 0)
        CompareSound(panel.in_samples, panel.out_samples, lead->SampleRate(), lead->FullScale(), panel.changes);
    panel.shown_ms = (float)(count / lead->SampleRate() * 1000.0);

    float peak = 0.0f;
    for (float v : panel.in_samples)
        peak = std::max(peak, std::fabs(v));
    for (float v : panel.out_samples)
        peak = std::max(peak, std::fabs(v));
    // Quiet signals are drawn larger, down to a limit, so background noise stays small.
    peak = std::max(peak, lead->FullScale() > 0.0f ? lead->FullScale() * 0.03f : 1e-9f);
    panel.gain = std::max(peak, panel.gain * 0.97f);
}

bool NodePanels::IsBypassed(const std::string& uid) const
{
    const auto it = panels_.find(uid);
    return it != panels_.end() && it->second.has_bypass && it->second.bypassed;
}

NodePanels::Target NodePanels::Find(const Panel& panel, ImVec2 pos, float width) const
{
    Target target;
    if (panel.has_bypass && pos.y >= 0.0f && pos.y < Header && pos.x >= width - 36.0f && pos.x < width)
        target.kind = Target::Kind::Bypass;
    else if (pos.x >= Margin && pos.x <= width - Margin)
    {
        if (panel.has_scope && pos.y >= panel.top && pos.y < panel.top + ScopeHeight(panel))
            target.kind = Target::Kind::Scope;
        const float y = pos.y - RowsTop(panel);
        const int row = (int)std::floor(y / RowStep);
        if (y >= 0.0f && row < (int)panel.rows.size() && y - row * RowStep <= RowBox && !panel.rows[row].read_only)
        {
            target.kind = Target::Kind::Row;
            target.row = row;
        }
    }
    return target;
}

bool NodePanels::Hit(const std::string& uid, ImVec2 pos, float width) const
{
    const auto it = panels_.find(uid);
    return it != panels_.end() && Find(it->second, pos, width).kind != Target::Kind::None;
}

void NodePanels::WriteObject(Panel& panel, Row& row, const daq::BaseObjectPtr& value)
{
    try
    {
        panel.component.setPropertyValue(row.property, value);
    }
    catch (const std::exception& e)
    {
        if (on_error)
            on_error("Cannot set " + row.label + ": " + e.what());
    }
    ReadValues(panel);
}

// "voice.wav" becomes "voice 2.wav" when there is already a recording with that name.
static std::string UnusedPath(const std::string& path)
{
    const auto wanted = std::filesystem::u8path(path);
    auto free = wanted;
    std::error_code error;
    for (int number = 2; std::filesystem::exists(free, error) && number < 10000; ++number)
    {
        free = wanted;
        free.replace_filename(std::filesystem::u8path(wanted.stem().u8string() + " " + std::to_string(number) + wanted.extension().u8string()));
    }
    return free.u8string();
}

void NodePanels::ToggleRecording(Panel& panel)
{
    try
    {
        const daq::RecorderPtr recorder = castTo<daq::IRecorder>(panel.component);
        if (recorder.getIsRecording())
            recorder.stopRecording();
        else
        {
            for (const Row& row : panel.rows)
                if (row.path_kind == PathKind::SaveFile && !row.text.empty())
                    if (const std::string path = UnusedPath(row.text); path != row.text)
                        panel.component.setPropertyValue(row.property, path);
            recorder.startRecording();
            if (!recorder.getIsRecording() && on_error)
                on_error("Cannot record: the file cannot be written");
        }
    }
    catch (const std::exception& e)
    {
        if (on_error)
            on_error(std::string("Cannot record, is something connected? ") + e.what());
    }
    ReadValues(panel);
}

void NodePanels::Write(Panel& panel, Row& row, double value)
{
    if (row.type == Row::Type::Slider)
        value = std::clamp(value, row.low, row.high);
    if (row.core_type == daq::ctInt)
        WriteObject(panel, row, daq::Integer((daq::Int)std::llround(value)));
    else if (row.core_type == daq::ctBool)
        WriteObject(panel, row, daq::Boolean(value != 0.0));
    else
        WriteObject(panel, row, daq::Floating(value));
}

void NodePanels::Press(const std::string& uid, ImVec2 pos, float width, bool is_double)
{
    pressed_ = {};
    const auto it = panels_.find(uid);
    if (it == panels_.end())
        return;
    Panel& panel = it->second;
    pressed_ = Find(panel, pos, width);

    if (pressed_.kind == Target::Kind::Bypass)
    {
        try
        {
            panel.component.setPropertyValue("Bypass", !panel.bypassed);
        }
        catch (const std::exception& e)
        {
            if (on_error)
                on_error(std::string("Cannot switch the block: ") + e.what());
        }
        ReadValues(panel);
    }
    else if (pressed_.kind == Target::Kind::Scope)
        panel.window_ms = panel.window_ms < 100.0f ? 250.0f : panel.window_ms < 500.0f ? 1000.0f : 50.0f;
    else if (pressed_.kind == Target::Kind::Row)
    {
        Row& row = panel.rows[pressed_.row];
        if (row.property == RecordingRow)
            ToggleRecording(panel);
        else if (row.type == Row::Type::Switch)
            Write(panel, row, row.value != 0.0 ? 0.0 : 1.0);
        else if (row.type == Row::Type::Slider && is_double)
        {
            Write(panel, row, row.initial);
            pressed_ = {};
        }
        else if (row.type == Row::Type::Slider && !ImGui::GetIO().KeyCtrl)
            Drag(uid, pos, width);
    }
}

void NodePanels::Drag(const std::string& uid, ImVec2 pos, float width)
{
    const auto it = panels_.find(uid);
    if (it == panels_.end() || pressed_.kind != Target::Kind::Row || pressed_.row >= (int)it->second.rows.size())
        return;
    Row& row = it->second.rows[pressed_.row];
    if (row.type != Row::Type::Slider || ImGui::GetIO().KeyCtrl)
        return;
    const double part = std::clamp((pos.x - Margin) / (width - 2.0f * Margin), 0.0f, 1.0f);
    double value = row.low + part * (row.high - row.low);
    if (row.core_type == daq::ctInt)
        value = std::round(value);
    if (std::fabs(value - row.value) > (row.high - row.low) * 1e-4)
        Write(it->second, row, value);
}

void NodePanels::Release(const std::string& uid, ImVec2 pos, float width)
{
    const Target target = pressed_;
    pressed_ = {};
    const auto it = panels_.find(uid);
    if (it == panels_.end() || target.kind != Target::Kind::Row || target.row >= (int)it->second.rows.size())
        return;
    const Target now = Find(it->second, pos, width);
    if (now.kind != target.kind || now.row != target.row)
        return;
    const Row& row = it->second.rows[target.row];
    const bool typed = row.type == Row::Type::Value || (row.type == Row::Type::Slider && ImGui::GetIO().KeyCtrl);
    if (row.type != Row::Type::Choice && !typed)
        return;
    if (row.path_kind != PathKind::None && HasPathDialog())
    {
        AskForPath(row.path_kind, row.text, [this, uid, property = row.property](const std::string& path)
        {
            // The block may be gone or changed by now
            const auto panel = panels_.find(uid);
            if (panel == panels_.end())
                return;
            for (Row& row : panel->second.rows)
                if (row.property == property)
                {
                    WriteObject(panel->second, row, daq::String(path));
                    break;
                }
        });
        return;
    }
    popup_uid_ = uid;
    popup_row_ = target.row;
    open_popup_ = true;
    if (row.core_type == daq::ctString)
        snprintf(popup_text_, sizeof(popup_text_), "%s", row.text.c_str());
    else
        snprintf(popup_text_, sizeof(popup_text_), "%g", row.value);
}

void NodePanels::RenderPopups()
{
    if (open_popup_)
    {
        ImGui::OpenPopup("NodeValue");
        ImGui::SetNextWindowPos(ImGui::GetMousePos() + ImVec2(-20.0f, 12.0f));
    }
    ImGui::SetNextWindowSizeConstraints(ImVec2(160.0f, 0.0f), ImVec2(640.0f, 420.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 8.0f));
    if (ImGui::BeginPopup("NodeValue"))
    {
        const auto it = panels_.find(popup_uid_);
        if (it == panels_.end() || popup_row_ < 0 || popup_row_ >= (int)it->second.rows.size())
            ImGui::CloseCurrentPopup();
        else
        {
            Panel& panel = it->second;
            Row& row = panel.rows[popup_row_];
            ImGui::TextDisabled("%s", row.label.c_str());
            if (row.type == Row::Type::Choice)
            {
                for (size_t i = 0; i < row.choices.size(); ++i)
                {
                    ImGui::PushID((int)i);
                    const bool chosen = row.choices[i].first == (int64_t)row.value;
                    if (ImGui::Selectable(row.choices[i].second.c_str(), chosen))
                    {
                        const auto key = row.choices[i].first;
                        WriteObject(panel, row, daq::Integer(key));
                        ImGui::PopID();
                        break;
                    }
                    ImGui::PopID();
                }
            }
            else
            {
                if (open_popup_)
                    ImGui::SetKeyboardFocusHere();
                ImGui::SetNextItemWidth(220.0f);
                const bool is_text = row.core_type == daq::ctString;
                if (ImGui::InputText("##value", popup_text_, sizeof(popup_text_),
                                     ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll | (is_text ? 0 : ImGuiInputTextFlags_CharsScientific)))
                {
                    if (is_text)
                        WriteObject(panel, row, daq::String(popup_text_));
                    else
                        Write(panel, row, std::atof(popup_text_));
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                ImGui::TextUnformatted(row.unit.c_str());
            }
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
    open_popup_ = false;
}

void NodePanels::DrawScope(Panel& panel, ImDrawList* draw_list, ImRect rect, float scale, float alpha, bool hovered)
{
    const Theme& theme = CurrentTheme();
    draw_list->AddRectFilled(rect.Min, rect.Max, WithAlpha(theme.scope_background, alpha), 4.0f * scale);
    // What comes in above what goes out
    const float row = rect.GetHeight() * (panel.has_both ? 0.5f : 1.0f);
    const float in_middle = rect.Min.y + row * 0.5f, out_middle = rect.Max.y - row * 0.5f;
    draw_list->AddLine(ImVec2(rect.Min.x, in_middle), ImVec2(rect.Max.x, in_middle), WithAlpha(theme.scope_axis, alpha));
    if (panel.has_both)
        draw_list->AddLine(ImVec2(rect.Min.x, out_middle), ImVec2(rect.Max.x, out_middle), WithAlpha(theme.scope_axis, alpha));

    const float small_text = 10.5f * scale;
    if (panel.in_samples.size() < 2)
    {
        const char* text = panel.has_input && !panel.in ? "Nothing connected" : "No samples";
        const ImVec2 size = TextSize(text, small_text * 1.15f);
        draw_list->AddText(ImGui::GetFont(), small_text * 1.15f, rect.GetCenter() - size * 0.5f, WithAlpha(theme.text_dim, alpha), text);
        return;
    }

    const std::vector<float>& a = panel.in_samples;
    const std::vector<float>& b = panel.out_samples;
    // A signal that never crosses zero is drawn around its own middle.
    float low = FLT_MAX, high = -FLT_MAX;
    for (float v : a) { low = std::min(low, v); high = std::max(high, v); }
    for (float v : b) { low = std::min(low, v); high = std::max(high, v); }
    float centre = 0.0f, reach = std::max(panel.gain, 1e-9f);
    if (low > 0.0f || high < 0.0f)
    {
        centre = (low + high) * 0.5f;
        reach = std::max((high - low) * 0.5f, std::fabs(centre) * 0.01f + 1e-9f);
    }

    const size_t count = a.size();
    const int columns = (int)std::min<size_t>(count, (size_t)std::clamp(rect.GetWidth(), 32.0f, 400.0f));
    const float half = row * 0.5f - 3.0f * scale;
    float middle = in_middle;
    const auto y_of = [&](float v) { return middle - std::clamp((v - centre) / reach, -1.0f, 1.0f) * half; };
    const auto x_of = [&](int column) { return rect.Min.x + rect.GetWidth() * column / (float)(columns - 1); };
    // Each column shows the lowest and highest sample in it, so short peaks are never skipped.
    const auto add_column = [&](const std::vector<float>& samples, int column, ImVector<ImVec2>& points)
    {
        const size_t from = count * column / columns, to = std::max(from + 1, count * (column + 1) / columns);
        const auto [least, most] = std::minmax_element(samples.begin() + from, samples.begin() + to);
        const float x = x_of(column);
        if (least == most)
            points.push_back(ImVec2(x, y_of(*least)));
        else
        {
            points.push_back(ImVec2(x, y_of(least < most ? *least : *most)));
            points.push_back(ImVec2(x, y_of(least < most ? *most : *least)));
        }
    };

    draw_list->PushClipRect(rect.Min, rect.Max, true);
    static ImVector<ImVec2> points;
    const bool changed = !b.empty() && a != b;
    points.resize(0);
    for (int column = 0; column < columns; ++column)
        add_column(a, column, points);
    draw_list->AddPolyline(points.Data, points.Size, WithAlpha(theme.scope_in, alpha), 0, std::max(1.0f, 1.3f * scale));

    middle = out_middle;
    if (!b.empty() && !changed)
    {
        for (ImVec2& point : points)
            point.y += out_middle - in_middle;
        draw_list->AddPolyline(points.Data, points.Size, WithAlpha(theme.scope_in, alpha), 0, std::max(1.0f, 1.3f * scale));
    }
    if (changed)
    {
        const float fade = std::pow(0.93f, 376.0f / columns);
        float run = 0.0f;
        int last_class = -1;
        points.resize(0);
        const ImU32 colors[] = {theme.change_small, theme.change_medium, theme.change_strong};
        const auto flush = [&]
        {
            if (points.Size > 1)
                draw_list->AddPolyline(points.Data, points.Size, WithAlpha(colors[last_class], alpha), 0, std::max(1.0f, 1.6f * scale));
        };
        for (int column = 0; column < columns; ++column)
        {
            const size_t from = count * column / columns, to = std::max(from + 1, count * (column + 1) / columns);
            float difference = 0.0f;
            for (size_t i = from; i < to; ++i)
                difference = std::max(difference, std::fabs(a[i] - b[i]));
            run = std::max(difference / reach, run * fade);
            const int change = !panel.changes.empty() ? panel.changes[std::min(panel.changes.size() - 1, panel.changes.size() * column / columns)]
                               : run < 0.12f           ? 0
                               : run < 0.35f           ? 1
                                                       : 2;
            if (change != last_class)
            {
                const ImVec2 join = points.Size > 0 ? points.back() : ImVec2();
                const bool had = points.Size > 0;
                flush();
                points.resize(0);
                if (had)
                    points.push_back(join);
                last_class = change;
            }
            add_column(b, column, points);
        }
        flush();
    }

    char text[32];
    if (panel.shown_ms >= 1000.0f)
        snprintf(text, sizeof(text), "%.1f s", panel.shown_ms / 1000.0f);
    else
        snprintf(text, sizeof(text), "%.0f ms", panel.shown_ms);
    const ImVec2 size = TextSize(text, small_text);
    const ImVec2 corner = rect.Max - size - ImVec2(5.0f, 3.0f) * scale;
    draw_list->AddRectFilled(corner - ImVec2(3.0f, 1.0f) * scale, corner + size + ImVec2(3.0f, 1.0f) * scale, WithAlpha(theme.scope_background, 0.75f * alpha), 3.0f * scale);
    draw_list->AddText(ImGui::GetFont(), small_text, corner, WithAlpha(hovered ? theme.text : theme.text_dim, alpha), text);
    draw_list->PopClipRect();
}

void NodePanels::Draw(const std::string& uid, ImDrawList* draw_list, ImRect node, float scale, ImVec2 mouse, bool hovered, bool dimmed)
{
    const auto it = panels_.find(uid);
    if (it == panels_.end())
        return;
    Panel& panel = it->second;
    const Theme& theme = CurrentTheme();
    ImFont* font = ImGui::GetFont();
    const float width = node.GetWidth() / scale;
    const float text_size = 14.0f * scale;
    const Target over = hovered ? Find(panel, (mouse - node.Min) / scale, width) : Target{};
    const float alpha = dimmed || panel.bypassed ? 0.45f : 1.0f;

    if (panel.has_bypass)
    {
        const char* icon = ICON_FA_POWER_OFF;
        const ImVec2 size = TextSize(icon, text_size);
        const ImVec2 centre = Local(width - 20.0f, Header * 0.5f, node, scale);
        if (over.kind == Target::Kind::Bypass)
            draw_list->AddRectFilled(centre - ImVec2(12.0f, 11.0f) * scale, centre + ImVec2(12.0f, 11.0f) * scale, IM_COL32(255, 255, 255, 40), 4.0f * scale);
        draw_list->AddText(font, text_size, centre - size * 0.5f, WithAlpha(theme.header_text, panel.bypassed ? 0.5f : 1.0f), icon);
        if (panel.bypassed)
        {
            const ImVec2 off = TextSize("off", text_size * 0.86f);
            draw_list->AddText(font, text_size * 0.86f, ImVec2(centre.x - 14.0f * scale - off.x, centre.y - off.y * 0.5f), WithAlpha(theme.header_text, 0.85f), "off");
        }
    }

    if (panel.has_scope)
        DrawScope(panel, draw_list, ImRect(Local(Margin, panel.top, node, scale), Local(width - Margin, panel.top + ScopeHeight(panel), node, scale)), scale, alpha,
                  over.kind == Target::Kind::Scope);

    float y = RowsTop(panel);
    for (int i = 0; i < (int)panel.rows.size(); ++i, y += RowStep)
    {
        const Row& row = panel.rows[i];
        const ImRect box(Local(Margin, y, node, scale), Local(width - Margin, y + RowBox, node, scale));
        const float rounding = 4.0f * scale;
        const bool is_over = over.kind == Target::Kind::Row && over.row == i;
        // A muted output is the one switch people look for when they hear nothing.
        const bool alert = row.type == Row::Type::Switch && row.property == "Mute" && row.value != 0.0;
        if (!row.read_only)
            draw_list->AddRectFilled(box.Min, box.Max, WithAlpha(alert ? theme.alert : theme.row, alpha), rounding);
        if (row.type == Row::Type::Slider)
        {
            const float part = (float)std::clamp((row.value - row.low) / (row.high - row.low), 0.0, 1.0);
            if (part > 0.0f)
            {
                draw_list->PushClipRect(box.Min, ImVec2(box.Min.x + box.GetWidth() * part, box.Max.y), true);
                draw_list->AddRectFilled(box.Min, box.Max, WithAlpha(theme.row_fill, alpha), rounding);
                draw_list->PopClipRect();
            }
        }
        if (is_over)
            draw_list->AddRectFilled(box.Min, box.Max, theme.row_hover, rounding);

        if (row.property == RecordingRow)
        {
            const bool on = row.value != 0.0;
            if (on)
                draw_list->AddRectFilled(box.Min, box.Max, WithAlpha(theme.change_strong, is_over ? 0.85f : 1.0f), rounding);
            char text[32] = "Record";
            if (on)
            {
                const int seconds = (int)(ImGui::GetTime() - panel.recording_since);
                snprintf(text, sizeof(text), "Stop  %d:%02d", seconds / 60, seconds % 60);
            }
            const float mark = 9.0f * scale, gap = 7.0f * scale;
            const ImVec2 size = TextSize(text, text_size);
            const ImVec2 at(box.GetCenter().x - (mark + gap + size.x) * 0.5f, box.GetCenter().y);
            if (on)
                draw_list->AddRectFilled(ImVec2(at.x, at.y - mark * 0.5f), ImVec2(at.x + mark, at.y + mark * 0.5f), IM_COL32_WHITE, 1.5f * scale);
            else
                draw_list->AddCircleFilled(ImVec2(at.x + mark * 0.5f, at.y), mark * 0.5f, theme.change_strong);
            draw_list->AddText(font, text_size, ImVec2(at.x + mark + gap, at.y - size.y * 0.5f), on ? IM_COL32_WHITE : theme.text, text);
            continue;
        }

        const float text_y = box.GetCenter().y - text_size * 0.5f;
        const ImU32 label_color = WithAlpha(row.read_only ? theme.text_dim : alert ? theme.header_text : theme.text, alpha);
        const float label_width = TextSize(row.label, text_size).x;
        draw_list->AddText(font, text_size, ImVec2(box.Min.x + 8.0f * scale, text_y), label_color, row.label.c_str());

        if (row.type == Row::Type::Switch)
        {
            const ImVec2 check(box.Max.x - 22.0f * scale, box.GetCenter().y - 7.0f * scale);
            const bool on = row.value != 0.0;
            draw_list->AddRectFilled(check, check + ImVec2(14.0f, 14.0f) * scale, WithAlpha(on ? (alert ? IM_COL32(0, 0, 0, 90) : theme.check_on) : theme.check_off, alpha), 3.0f * scale);
            if (on)
            {
                const float size = 10.0f * scale;
                const ImVec2 mark = TextSize(ICON_FA_CHECK, size);
                draw_list->AddText(font, size, check + ImVec2(7.0f, 7.0f) * scale - mark * 0.5f, WithAlpha(IM_COL32_WHITE, alpha), ICON_FA_CHECK);
            }
            continue;
        }

        const float arrow = row.type == Row::Type::Choice && !row.read_only ? 18.0f * scale : 0.0f;
        const float room = box.GetWidth() - label_width - 24.0f * scale - arrow;
        const bool is_file = row.path_kind != PathKind::None;
        const std::string shown = is_file ? row.text.substr(row.text.find_last_of("/\\") + 1) : row.text;
        const std::string value = Shortened(shown.empty() ? (is_file ? "Choose..." : "(empty)") : shown, text_size, room);
        const float value_width = TextSize(value, text_size).x;
        draw_list->AddText(font, text_size, ImVec2(box.Max.x - 8.0f * scale - arrow - value_width, text_y), WithAlpha(row.read_only ? theme.text_dim : theme.text, alpha), value.c_str());
        if (arrow > 0.0f)
        {
            const float size = 10.0f * scale;
            draw_list->AddText(font, size, ImVec2(box.Max.x - 17.0f * scale, box.GetCenter().y - size * 0.5f), WithAlpha(theme.text_dim, alpha), ICON_FA_CHEVRON_DOWN);
        }
    }

    if (panel.hidden_rows > 0 && panel.is_block)
    {
        char text[48];
        snprintf(text, sizeof(text), "%d more in Properties", panel.hidden_rows);
        draw_list->AddText(font, text_size * 0.86f, Local(Margin + 8.0f, y + 1.0f, node, scale), WithAlpha(theme.text_dim, alpha), text);
        y += 20.0f;
    }

    if (panel.has_level)
    {
        const SignalTap* tap = panel.out ? panel.out.get() : panel.in.get();
        const auto level = tap ? tap->LevelDb() : std::nullopt;
        const float size = 12.0f * scale;
        const float centre_y = Local(0.0f, y + 9.0f, node, scale).y;
        const ImU32 dim = WithAlpha(theme.text_dim, alpha);
        draw_list->AddText(font, size, ImVec2(Local(Margin, 0.0f, node, scale).x, centre_y - size * 0.5f), dim, "Level");
        char text[24];
        if (!level)
            snprintf(text, sizeof(text), "no scale");
        else if (*level < -60.0f)
            snprintf(text, sizeof(text), "silent");
        else
            snprintf(text, sizeof(text), "%.0f dB", *level);
        const float value_width = TextSize(text, size).x;
        draw_list->AddText(font, size, ImVec2(Local(width - Margin, 0.0f, node, scale).x - value_width, centre_y - size * 0.5f), dim, text);

        const float from = Margin + 36.0f, to = width - Margin - 46.0f;
        const int blocks = 20;
        const float lit = level ? (*level + 60.0f) / 60.0f * blocks : 0.0f;
        for (int i = 0; i < blocks; ++i)
        {
            const float x0 = from + (to - from) * i / blocks, x1 = from + (to - from) * (i + 1) / blocks - 1.5f;
            const float block_db = -60.0f + 60.0f * i / blocks;
            const ImU32 color = i >= lit ? theme.level_empty : block_db >= -6.0f ? theme.level_hot : block_db >= -15.0f ? theme.level_loud : theme.level_ok;
            draw_list->AddRectFilled(ImVec2(Local(x0, 0.0f, node, scale).x, centre_y - 5.0f * scale), ImVec2(Local(x1, 0.0f, node, scale).x, centre_y + 5.0f * scale), WithAlpha(color, alpha), 1.5f * scale);
        }
    }

    if (over.kind == Target::Kind::Bypass)
        ImGui::SetTooltip(panel.bypassed ? "Switch the block on" : "Pass the sound through unchanged");
}
