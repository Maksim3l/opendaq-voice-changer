#include "renderer_plots.h"
#include "node_panel.h"
#include "utils.h"
#include "implot.h"
#include <algorithm>
#include <cfloat>
#include <cmath>

static constexpr int MaxPoints = 1000;
static constexpr float Gap = 10.0f, Padding = 10.0f;

bool IsRenderer(const daq::ComponentPtr& component)
{
    if (!canCastTo<daq::IFunctionBlock>(component))
        return false;
    const auto type = daq::FunctionBlockPtr(castTo<daq::IFunctionBlock>(component)).getFunctionBlockType();
    return type.assigned() && type.getId() == "RefFBModuleRenderer";
}

void RendererPlots::Clear()
{
    old_plots_ = std::move(plots_);
    plots_.clear();
}

void RendererPlots::Add(const std::string& uid, const daq::ComponentPtr& component)
{
    if (!IsRenderer(component))
        return;
    Plot plot;
    if (auto old = old_plots_.find(uid); old != old_plots_.end() && old->second.component == component)
        plot = std::move(old->second);
    plot.component = component;
    ReadProperties(plot);
    plots_[uid] = std::move(plot);
}

void RendererPlots::ConnectSignals()
{
    old_plots_.clear();
    for (auto& [uid, plot] : plots_)
    {
        std::vector<Trace> traces;
        try
        {
            for (const daq::InputPortPtr& port : daq::FunctionBlockPtr(castTo<daq::IFunctionBlock>(plot.component)).getInputPorts())
            {
                const daq::SignalPtr signal = port.getSignal();
                if (!signal.assigned())
                    continue;
                const auto old = std::find_if(plot.traces.begin(), plot.traces.end(), [&](const Trace& trace) { return trace.live.signal_ == signal; });
                if (old != plot.traces.end())
                {
                    traces.push_back(std::move(*old));
                    plot.traces.erase(old);
                    continue;
                }
                Trace trace;
                trace.id = signal.getGlobalId().toStdString();
                trace.name = signal.getName().toStdString();
                if (const auto parent = signal.getParent(); parent.assigned() && parent.getParent().assigned())
                    trace.name = GetNodeTitle(parent.getParent()) + ", " + trace.name;
                trace.live = OpenDAQSignal(signal, plot.duration, MaxPoints);
                trace.frozen = trace.live;
                traces.push_back(std::move(trace));
            }
        }
        catch (const std::exception&)
        {
            // What has been read so far is still shown
        }
        plot.traces = std::move(traces);
    }
}

void RendererPlots::OnDescriptorChanged(const std::string& signal_id)
{
    for (auto& [uid, plot] : plots_)
        for (Trace& trace : plot.traces)
            if (trace.id == signal_id)
            {
                try { trace.live = OpenDAQSignal(trace.live.signal_, plot.duration, MaxPoints); }
                catch (const std::exception&) {}
            }
}

void RendererPlots::ReadProperties(Plot& plot)
{
    try
    {
        const auto& block = plot.component;
        const auto number = [&](const char* name) { return (double)block.getPropertyValue(name); };
        const auto is_on = [&](const char* name) { return (bool)block.getPropertyValue(name); };
        plot.duration = std::max(0.001f, (float)number("Duration"));
        plot.thickness = std::max(0.5f, (float)number("LineThickness"));
        plot.one_plot = is_on("SingleXAxis") && is_on("SingleYAxis");
        plot.show_last = is_on("ShowLastValue");
        plot.custom_range = is_on("UseCustomMinMaxValue");
        plot.low = number("CustomMinValue");
        plot.high = number("CustomMaxValue");
        plot.custom_vector_range = is_on("UseCustom2dRangeValue");
        plot.vector_low = number("Custom2dMinRange");
        plot.vector_high = number("Custom2dMaxRange");
        // The size of the window the block opens by itself, made to fit beside the nodes
        static const ImVec2 sizes[] = {{640, 480}, {800, 600}, {1024, 768}, {1280, 720}, {1920, 1080}, {2560, 1440}};
        plot.size = sizes[std::clamp((int)number("Resolution"), 0, IM_ARRAYSIZE(sizes) - 1)] * 0.6f;
        const bool freeze = is_on("Freeze");
        if (freeze && !plot.freeze)
            for (Trace& trace : plot.traces)
                trace.frozen = trace.live;
        plot.freeze = freeze;
    }
    catch (const std::exception&)
    {
        // Keeps the values it had
    }
}

void RendererPlots::Update()
{
    const double now = ImGui::GetTime();
    const bool read_values = last_values_ < 0.0 || now - last_values_ > 0.1;
    if (read_values)
        last_values_ = now;
    for (auto& [uid, plot] : plots_)
    {
        if (read_values)
            ReadProperties(plot);
        for (Trace& trace : plot.traces)
        {
            try
            {
                trace.live.UpdateConfiguration(plot.duration, MaxPoints);
                trace.live.RebuildIfInvalid();
                trace.live.Update();
            }
            catch (const std::exception&)
            {
                // A signal that cannot be read, such as one without a steady rate, stays empty
            }
        }
    }
}

static ImU32 TraceColor(size_t index)
{
    const Theme& theme = CurrentTheme();
    const ImU32 colors[] = {theme.scope_in, theme.change_medium, theme.signal[1], theme.signal[2], theme.change_small, theme.change_strong};
    return colors[index % IM_ARRAYSIZE(colors)];
}

void RendererPlots::DrawPlot(const Plot& plot, size_t first, size_t count, ImVec2 size, float scale)
{
    // From here it is one signal, or all of them in one plot
    double low = DBL_MAX, high = -DBL_MAX, end = 0.0, smallest = 0.0;
    double x_low = 0.0, x_high = 1.0;
    bool is_vector = false;
    for (size_t i = first; i < first + count; ++i)
    {
        const OpenDAQSignal& signal = plot.freeze ? plot.traces[i].frozen : plot.traces[i].live;
        const bool has_axes = !signal.axes_.empty();
        const size_t points = has_axes ? signal.plot_values_avg_.size() : signal.points_in_plot_buffer_;
        for (size_t j = 0; j < points; ++j)
        {
            low = std::min(low, has_axes ? signal.plot_values_avg_[j] : signal.plot_values_min_[j]);
            high = std::max(high, has_axes ? signal.plot_values_avg_[j] : signal.plot_values_max_[j]);
        }
        end = std::max(end, signal.end_time_seconds_);
        // Silence is not blown up to the full height
        smallest = std::max(smallest, ((double)signal.value_range_max_ - signal.value_range_min_) * 0.02);
        if (has_axes)
        {
            is_vector = true;
            x_high = std::max(1.0, (double)points - 1.0);
            if (const auto* values = std::get_if<std::vector<double>>(&signal.axes_[0].values_); values && values->size() > 1)
            {
                x_low = values->front();
                x_high = values->back();
            }
        }
    }
    if (low > high)
        low = high = 0.0;
    if (high - low < smallest || high - low < 1e-12)
    {
        const double middle = (high + low) * 0.5, half = std::max(smallest, 1e-6) * 0.5;
        low = middle - half;
        high = middle + half;
    }
    const double margin = (high - low) * 0.05;
    low -= margin;
    high += margin;
    if (plot.custom_range && plot.high > plot.low)
    {
        low = plot.low;
        high = plot.high;
    }
    if (is_vector && plot.custom_vector_range && plot.vector_high > plot.vector_low)
    {
        x_low = plot.vector_low;
        x_high = plot.vector_high;
    }
    if (!(x_high > x_low))
        x_high = x_low + 1.0;

    ImGui::PushID((int)first);
    if (ImPlot::BeginPlot("##Plot", size, ImPlotFlags_NoTitle | ImPlotFlags_NoLegend | ImPlotFlags_NoInputs | ImPlotFlags_NoMouseText | ImPlotFlags_NoFrame))
    {
        ImPlot::SetupAxes(nullptr, nullptr);
        if (!is_vector)
        {
            // How long ago, so the labels stand still
            x_low = end - plot.duration;
            x_high = end;
            double ticks[5];
            char texts[5][24];
            const char* labels[5];
            for (int i = 0; i < 5; ++i)
            {
                const double ago = plot.duration * (1.0 - i / 4.0);
                ticks[i] = end - ago;
                if (i == 4)
                    snprintf(texts[i], sizeof(texts[i]), "now");
                else
                    snprintf(texts[i], sizeof(texts[i]), plot.duration < 1.0f ? "-%.3g ms" : "-%.3g s", plot.duration < 1.0f ? ago * 1000.0 : ago);
                labels[i] = texts[i];
            }
            ImPlot::SetupAxisTicks(ImAxis_X1, ticks, 5, labels);
        }
        ImPlot::SetupAxisLimits(ImAxis_X1, x_low, x_high, ImGuiCond_Always);
        ImPlot::SetupAxisLimits(ImAxis_Y1, low, high, ImGuiCond_Always);
        for (size_t i = first; i < first + count; ++i)
        {
            const OpenDAQSignal& signal = plot.freeze ? plot.traces[i].frozen : plot.traces[i].live;
            const ImVec4 color = ImGui::ColorConvertU32ToFloat4(TraceColor(i));
            ImGui::PushID((int)i);
            if (!signal.axes_.empty())
            {
                ImPlot::SetNextLineStyle(color, plot.thickness * scale);
                const auto* values = std::get_if<std::vector<double>>(&signal.axes_[0].values_);
                if (values && values->size() > 1)
                    ImPlot::PlotLine("##Line", values->data(), signal.plot_values_avg_.data(), (int)std::min(values->size(), signal.plot_values_avg_.size()));
                else
                    ImPlot::PlotLine("##Line", signal.plot_values_avg_.data(), (int)signal.plot_values_avg_.size());
            }
            else if (signal.points_in_plot_buffer_ > 0)
            {
                const int points = (int)signal.points_in_plot_buffer_;
                // Until the buffer has filled up once the oldest point is the first one
                const int offset = signal.points_in_plot_buffer_ < signal.plot_values_avg_.size() ? 0 : (int)signal.pos_in_plot_buffer_;
                ImPlot::SetNextFillStyle(color, 0.45f);
                ImPlot::PlotShaded("##Range", signal.plot_times_seconds_.data(), signal.plot_values_min_.data(), signal.plot_values_max_.data(), points, 0, offset);
                ImPlot::SetNextLineStyle(color, plot.thickness * scale);
                ImPlot::PlotLine("##Line", signal.plot_times_seconds_.data(), signal.plot_values_avg_.data(), points, 0, offset);
            }
            ImGui::PopID();
        }
        ImPlot::EndPlot();
    }
    ImGui::PopID();
}

void RendererPlots::Draw(const std::string& uid, ImDrawList* draw_list, ImRect node, float scale, bool dimmed)
{
    const auto it = plots_.find(uid);
    if (it == plots_.end())
        return;
    const Plot& plot = it->second;
    const Theme& theme = CurrentTheme();
    const ImVec2 at(node.Max.x + Gap * scale, node.Min.y);
    const ImRect box(at, at + plot.size * scale);
    draw_list->AddRectFilled(box.Min, box.Max, theme.scope_background, NodeSize::Rounding * scale);
    draw_list->AddRect(box.Min, box.Max, theme.check_off, NodeSize::Rounding * scale);

    const float text_size = 13.0f * scale;
    if (plot.traces.empty())
    {
        const char* text = "Nothing connected";
        const ImVec2 size = ImGui::GetFont()->CalcTextSizeA(text_size, FLT_MAX, 0.0f, text);
        draw_list->AddText(ImGui::GetFont(), text_size, box.GetCenter() - size * 0.5f, theme.text_dim, text);
        return;
    }

    // The plots are items of the window. They leave no trace in its layout, which would make the canvas scroll.
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    const ImGuiWindowTempData layout = window->DC;
    ImGui::PushID(uid.c_str());
    ImGui::PushClipRect(box.Min, box.Max, true);
    ImGui::PushFont(nullptr, std::max(1.0f, text_size * 0.9f) * ImGui::GetStyle().FontSizeBase / ImGui::GetFontSize());
    if (dimmed)
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.45f);
    ImPlot::PushStyleVar(ImPlotStyleVar_PlotPadding, ImVec2(4.0f, 4.0f) * scale);
    ImPlot::PushStyleVar(ImPlotStyleVar_LabelPadding, ImVec2(4.0f, 4.0f) * scale);
    ImPlot::PushStyleVar(ImPlotStyleVar_PlotMinSize, ImVec2(1.0f, 1.0f));
    ImPlot::PushStyleColor(ImPlotCol_PlotBg, IM_COL32_BLACK_TRANS);
    ImPlot::PushStyleColor(ImPlotCol_PlotBorder, theme.scope_axis);
    ImPlot::PushStyleColor(ImPlotCol_AxisText, theme.text_dim);

    const size_t parts = plot.one_plot ? 1 : plot.traces.size();
    const float title = 20.0f * scale, pad = Padding * scale;
    const float height = (box.GetHeight() - pad * 1.5f) / parts;
    for (size_t part = 0; part < parts; ++part)
    {
        const size_t first = plot.one_plot ? 0 : part, count = plot.one_plot ? plot.traces.size() : 1;
        const ImVec2 corner(box.Min.x + pad, box.Min.y + pad * 0.75f + height * part);
        float x = corner.x;
        for (size_t i = first; i < first + count; ++i)
        {
            const OpenDAQSignal& signal = plot.freeze ? plot.traces[i].frozen : plot.traces[i].live;
            std::string text = plot.traces[i].name;
            if (plot.show_last && signal.axes_.empty() && signal.points_in_plot_buffer_ > 0)
            {
                char value[32];
                const size_t size = signal.plot_values_avg_.size();
                snprintf(value, sizeof(value), "  %.4g", signal.plot_values_avg_[(signal.pos_in_plot_buffer_ + size - 1) % size]);
                text += value;
            }
            if (!signal.signal_unit_.empty())
                text += " " + signal.signal_unit_;
            const float dot = 4.0f * scale;
            draw_list->AddCircleFilled(ImVec2(x + dot, corner.y + title * 0.5f), dot, WithAlpha(TraceColor(i), dimmed ? 0.45f : 1.0f));
            draw_list->AddText(ImGui::GetFont(), text_size, ImVec2(x + dot * 3.5f, corner.y + (title - text_size) * 0.5f), WithAlpha(theme.header_text, dimmed ? 0.45f : 0.9f), text.c_str());
            x += dot * 7.0f + ImGui::GetFont()->CalcTextSizeA(text_size, FLT_MAX, 0.0f, text.c_str()).x;
        }
        ImGui::SetCursorScreenPos(corner + ImVec2(0.0f, title));
        const ImVec2 size(box.GetWidth() - pad * 2.0f, height - title);
        if (size.x > 20.0f && size.y > 10.0f)
            DrawPlot(plot, first, count, size, scale);
    }

    ImPlot::PopStyleColor(3);
    ImPlot::PopStyleVar(3);
    if (dimmed)
        ImGui::PopStyleVar();
    ImGui::PopFont();
    ImGui::PopClipRect();
    ImGui::PopID();
    window->DC.CursorPos = layout.CursorPos;
    window->DC.CursorPosPrevLine = layout.CursorPosPrevLine;
    window->DC.CursorMaxPos = layout.CursorMaxPos;
    window->DC.IdealMaxPos = layout.IdealMaxPos;
    window->DC.CurrLineSize = layout.CurrLineSize;
    window->DC.PrevLineSize = layout.PrevLineSize;
    window->DC.CurrLineTextBaseOffset = layout.CurrLineTextBaseOffset;
    window->DC.PrevLineTextBaseOffset = layout.PrevLineTextBaseOffset;
    window->DC.IsSameLine = layout.IsSameLine;
    window->DC.IsSetPos = layout.IsSetPos;
}
