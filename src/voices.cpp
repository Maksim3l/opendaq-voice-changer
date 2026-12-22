#include "theme.h"
#include "voices.h"
#include "utils.h"
#include "ImGuiNotify.hpp"
#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>

namespace fs = std::filesystem;

static constexpr int MESSAGE_MS = 5000;

fs::path VoiceBar::Folder()
{
    static const fs::path folder = []
    {
        fs::path base;
        if (char* path = SDL_GetBasePath())
        {
            base = fs::u8path(path);
            SDL_free(path);
        }
        return base / "voices";
    }();
    return folder;
}

namespace
{
struct Graph
{
    std::vector<daq::FunctionBlockPtr> sources, effects, outputs;
};

Graph Sort(const daq::InstancePtr& instance)
{
    Graph graph;
    for (const daq::FunctionBlockPtr& block : instance.getFunctionBlocks())
    {
        const bool has_input = block.getInputPorts().getCount() > 0;
        const bool has_output = block.getSignals().getCount() > 0;
        (has_input && has_output ? graph.effects : has_output ? graph.sources : graph.outputs).push_back(block);
    }
    return graph;
}

std::string Id(const daq::ComponentPtr& component)
{
    return component.getGlobalId().toStdString();
}

// The source that is used, or the first one
daq::FunctionBlockPtr UsedSource(const Graph& graph)
{
    for (const auto* blocks : {&graph.effects, &graph.outputs})
        for (const auto& block : *blocks)
            for (const daq::InputPortPtr& input : block.getInputPorts())
                if (const daq::SignalPtr signal = input.getSignal(); signal.assigned())
                    for (const auto& source : graph.sources)
                        for (const daq::SignalPtr& own : source.getSignals())
                            if (Id(own) == Id(signal))
                                return source;
    return graph.sources.empty() ? nullptr : graph.sources[0];
}

// What is left of a name that can be used for a file
std::string FileName(std::string name)
{
    name.erase(std::remove_if(name.begin(), name.end(), [](unsigned char c) { return c < 32 || strchr("<>:\"/\\|?*", c); }), name.end());
    while (!name.empty() && (name.back() == ' ' || name.back() == '.'))
        name.pop_back();
    return name;
}

// Where a signal comes from: the block's place in the list and the signal's place in the block
std::optional<std::pair<int, int>> Find(const std::vector<daq::FunctionBlockPtr>& blocks, const daq::SignalPtr& signal)
{
    if (!signal.assigned())
        return std::nullopt;
    for (size_t b = 0; b < blocks.size(); ++b)
    {
        const auto signals = blocks[b].getSignals();
        for (size_t s = 0; s < signals.getCount(); ++s)
            if (Id(signals[s]) == Id(signal))
                return std::pair((int)b, (int)s);
    }
    return std::nullopt;
}

// Files that come with the app are kept relative to it, so a voice works on another computer too.
std::string ShortPath(const std::string& value)
{
    const std::string base = VoiceBar::Folder().parent_path().u8string() + (char)fs::path::preferred_separator;
    return value.rfind(base, 0) == 0 ? "app:" + value.substr(base.size()) : value;
}

std::string FullPath(const std::string& value)
{
    return value.rfind("app:", 0) == 0 ? (VoiceBar::Folder().parent_path() / fs::u8path(value.substr(4))).u8string() : value;
}

struct SavedBlock
{
    std::string type;
    ImVec2 position;
    std::vector<std::pair<std::string, std::string>> settings;
};
struct SavedWire
{
    int from_block, from_signal, to_block, to_input; // from_block -1 is the source, to_block -1 the output
};
struct SavedVoice
{
    std::vector<SavedBlock> blocks;
    std::vector<SavedWire> wires;
    std::optional<ImVec2> output_position;
};

SavedVoice Read(const fs::path& file)
{
    std::ifstream in(file);
    if (!in)
        throw std::runtime_error("the file cannot be opened");
    SavedVoice voice;
    std::string line;
    while (std::getline(in, line))
    {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        std::istringstream words(line);
        std::string kind;
        if (!(words >> kind) || kind[0] == '#')
            continue;
        bool is_good = true;
        if (kind == "block")
        {
            SavedBlock block;
            is_good = (bool)(words >> block.type >> block.position.x >> block.position.y);
            voice.blocks.push_back(block);
        }
        else if (kind == "set")
        {
            const size_t start = line.find("set ") + 4, equals = line.find('=', start);
            is_good = equals != std::string::npos && !voice.blocks.empty();
            if (is_good)
                voice.blocks.back().settings.emplace_back(line.substr(start, equals - start), line.substr(equals + 1));
        }
        else if (kind == "wire")
        {
            SavedWire wire;
            is_good = (bool)(words >> wire.from_block >> wire.from_signal >> wire.to_block >> wire.to_input);
            voice.wires.push_back(wire);
        }
        else if (kind == "output")
        {
            ImVec2 position;
            is_good = (bool)(words >> position.x >> position.y);
            voice.output_position = position;
        }
        else
            is_good = false;
        if (!is_good)
            throw std::runtime_error("this line is not understood: " + line);
    }
    const int count = (int)voice.blocks.size();
    for (const SavedWire& wire : voice.wires)
        if (wire.from_block < -1 || wire.from_block >= count || wire.to_block < -1 || wire.to_block >= count || wire.from_signal < 0 || wire.to_input < 0)
            throw std::runtime_error("a wire leads to a block that is not there");
    return voice;
}
}

void VoiceBar::Save(const daq::InstancePtr& instance, const ImGui::ImGuiNodes& nodes, const fs::path& file)
{
    const Graph graph = Sort(instance);
    std::ostringstream out;
    out.imbue(std::locale::classic());

    // Places are kept relative to the source, wherever that is when the voice is loaded.
    ImVec2 origin(0.0f, 0.0f);
    for (const auto& source : graph.sources)
        for (const daq::ConnectionPtr& connection : source.getSignals()[0].getConnections())
            for (const auto& effect : graph.effects)
                if (Id(connection.getInputPort()).rfind(Id(effect) + "/", 0) == 0)
                    origin = nodes.NodePosition(Id(source)).value_or(origin);

    for (const auto& effect : graph.effects)
    {
        const ImVec2 at = nodes.NodePosition(Id(effect)).value_or(origin) - origin;
        out << "block " << effect.getFunctionBlockType().getId().toStdString() << " " << at.x << " " << at.y << "\n";
        for (const daq::PropertyPtr& property : effect.getVisibleProperties())
        {
            const auto type = property.getValueType();
            if (property.getReadOnly() || (type != daq::ctBool && type != daq::ctInt && type != daq::ctFloat && type != daq::ctString))
                continue;
            const std::string name = property.getName().toStdString();
            const daq::BaseObjectPtr value = effect.getPropertyValue(name);
            if (!value.assigned())
                continue;
            out << "  set " << name << "=";
            if (type == daq::ctBool)
                out << ((bool)value ? 1 : 0);
            else if (type == daq::ctInt)
                out << (int64_t)value;
            else if (type == daq::ctFloat)
                out << (double)value;
            else
                out << ShortPath(static_cast<std::string>(value));
            out << "\n";
        }
    }

    const auto write_wire = [&](const daq::InputPortPtr& input, int to_block, int to_input)
    {
        const daq::SignalPtr signal = input.getSignal();
        if (const auto from = Find(graph.effects, signal))
            out << "wire " << from->first << " " << from->second << " " << to_block << " " << to_input << "\n";
        else if (const auto source = Find(graph.sources, signal))
            out << "wire -1 " << source->second << " " << to_block << " " << to_input << "\n";
        else
            return false;
        return true;
    };
    for (size_t e = 0; e < graph.effects.size(); ++e)
    {
        const auto inputs = graph.effects[e].getInputPorts();
        for (size_t i = 0; i < inputs.getCount(); ++i)
            write_wire(inputs[i], (int)e, (int)i);
    }
    bool is_heard = false;
    for (const auto& output : graph.outputs)
        if (!is_heard && output.getInputPorts().getCount() > 0 && write_wire(output.getInputPorts()[0], -1, 0))
        {
            is_heard = true;
            if (const auto at = nodes.NodePosition(Id(output)))
                out << "output " << (*at - origin).x << " " << (*at - origin).y << "\n";
        }
    if (!is_heard)
        throw std::runtime_error("connect the voice to an output first");

    std::error_code error;
    fs::create_directories(file.parent_path(), error);
    std::ofstream stream(file, std::ios::trunc);
    stream << out.str();
    stream.close();
    if (!stream)
        throw std::runtime_error("the file cannot be written");
}

void VoiceBar::Load(const daq::InstancePtr& instance, ImGui::ImGuiNodes& nodes, const fs::path& file)
{
    // Everything that can be wrong with the file is found before the current voice is touched.
    const SavedVoice voice = Read(file);
    const auto types = instance.getAvailableFunctionBlockTypes();
    for (const SavedBlock& block : voice.blocks)
        if (!types.hasKey(block.type))
            throw std::runtime_error("the block " + block.type + " is not available");

    Graph graph = Sort(instance);
    if (graph.sources.empty())
        graph.sources.push_back(instance.addFunctionBlock("VoiceMicInput"));
    if (graph.outputs.empty())
        graph.outputs.push_back(instance.addFunctionBlock("VoiceSpeakerOutput"));

    // The source that is used now stays the source, and every output that is used now hears the new voice.
    daq::FunctionBlockPtr source = graph.sources[0];
    std::vector<daq::InputPortPtr> listeners;
    for (const auto* blocks : {&graph.outputs, &graph.effects})
        for (const auto& block : *blocks)
            for (const daq::InputPortPtr& input : block.getInputPorts())
            {
                const daq::SignalPtr signal = input.getSignal();
                if (const auto from = Find(graph.sources, signal))
                    source = graph.sources[from->first];
                if (blocks == &graph.outputs && signal.assigned())
                    listeners.push_back(input);
            }
    if (listeners.empty() && graph.outputs[0].getInputPorts().getCount() > 0)
        listeners.push_back(graph.outputs[0].getInputPorts()[0]);

    for (const auto& effect : graph.effects)
        instance.removeFunctionBlock(effect);

    std::vector<daq::FunctionBlockPtr> blocks;
    std::string problem;
    const ImVec2 origin = nodes.NodePosition(Id(source)).value_or(ImVec2(100.0f, 100.0f));
    for (const SavedBlock& saved : voice.blocks)
    {
        const daq::FunctionBlockPtr block = instance.addFunctionBlock(saved.type);
        blocks.push_back(block);
        nodes.PlaceNode(Id(block), origin + saved.position);
        for (const auto& [name, text] : saved.settings)
        {
            try
            {
                const auto type = block.getProperty(name).getValueType();
                std::istringstream number(text);
                number.imbue(std::locale::classic());
                double value = 0.0;
                if (type != daq::ctString && !(number >> value))
                    throw std::runtime_error("not a number");
                if (type == daq::ctBool)
                    block.setPropertyValue(name, value != 0.0);
                else if (type == daq::ctInt)
                    block.setPropertyValue(name, (int64_t)value);
                else if (type == daq::ctFloat)
                    block.setPropertyValue(name, value);
                else
                    block.setPropertyValue(name, FullPath(text));
            }
            catch (const std::exception& e)
            {
                problem = name + ": " + e.what();
            }
        }
    }
    for (const SavedWire& wire : voice.wires)
    {
        const auto signals = (wire.from_block < 0 ? source : blocks[wire.from_block]).getSignals();
        if (wire.from_signal >= (int)signals.getCount())
            continue;
        if (wire.to_block < 0)
            for (const auto& listener : listeners)
                listener.connect(signals[wire.from_signal]);
        else if (const auto inputs = blocks[wire.to_block].getInputPorts(); wire.to_input < (int)inputs.getCount())
            inputs[wire.to_input].connect(signals[wire.from_signal]);
    }
    if (voice.output_position)
        nodes.PlaceNode(Id(graph.outputs[0]), origin + *voice.output_position);
    if (!problem.empty())
        throw std::runtime_error("one setting was left as it is, " + problem);
}

static constexpr float CLIP_SECONDS = 12.0f;
static constexpr float SHORTEST_CLIP_SECONDS = 4.0f;

void VoiceBar::StartClip(const daq::InstancePtr& instance)
{
    const daq::FunctionBlockPtr source = UsedSource(Sort(instance));
    if (!source.assigned() || source.getSignals().getCount() == 0)
        throw std::runtime_error("add a Mic Input block first");
    const daq::SignalPtr signal = source.getSignals()[0];
    const daq::SignalPtr time = signal.getDomainSignal();
    if (!signal.getDescriptor().assigned() || !time.assigned() || !time.getDescriptor().assigned())
        throw std::runtime_error("no sound comes from " + source.getName().toStdString());
    const auto resolution = time.getDescriptor().getTickResolution();
    const double delta = time.getDescriptor().getRule().getParameters().get("delta");
    clip_rate_ = (unsigned)std::lround((double)resolution.getDenominator() / ((double)resolution.getNumerator() * delta));
    clip_reader_ = daq::StreamReaderBuilder().setSignal(signal).setValueReadType(daq::SampleType::Float32)
                       .setDomainReadType(daq::SampleType::Int64).setSkipEvents(true).build();
    clip_samples_.clear();
    clip_level_ = 0.0f;
    clip_ = Clip::Recording;
}

void VoiceBar::ReadClip()
{
    std::vector<float> block(clip_rate_ / 5);
    const size_t wanted = (size_t)(CLIP_SECONDS * clip_rate_);
    float peak = 0.0f;
    for (daq::SizeT count = block.size(); clip_samples_.size() < wanted; count = block.size())
    {
        clip_reader_.read(block.data(), &count);
        if (count == 0)
            break;
        for (size_t i = 0; i < count; ++i)
            peak = std::max(peak, std::fabs(block[i]));
        clip_samples_.insert(clip_samples_.end(), block.begin(), block.begin() + count);
    }
    clip_level_ = std::max(peak, clip_level_ * 0.9f);
    if (clip_samples_.size() < wanted)
        return;

    clip_samples_.resize(wanted);
    clip_reader_ = nullptr;
    clip_ = Clip::Done;

    // Speech counts in pieces of 50 ms that are not much quieter than the loudest ones
    const size_t piece = clip_rate_ / 20;
    std::vector<float> levels;
    size_t clipped = 0;
    peak = 0.0f;
    for (size_t at = 0; at + piece <= clip_samples_.size(); at += piece)
    {
        double sum = 0.0;
        for (size_t i = at; i < at + piece; ++i)
        {
            const float size = std::fabs(clip_samples_[i]);
            peak = std::max(peak, size);
            clipped += size > 0.99f;
            sum += size * size;
        }
        levels.push_back((float)std::sqrt(sum / piece));
    }
    std::sort(levels.begin(), levels.end());
    const float loud = levels[levels.size() * 9 / 10], quiet = levels[levels.size() / 20];
    const auto spoken = std::count_if(levels.begin(), levels.end(), [&](float level) { return level > 0.1f * loud; });
    clip_is_usable_ = peak > 0.003f;
    clip_advice_ = !clip_is_usable_                             ? "Nothing was heard. Is this the right microphone?"
                   : loud < 0.01f                               ? "Very quiet. Come closer to the microphone."
                   : clipped > clip_samples_.size() / 2000      ? "Too loud, it crackles. Move back a little."
                   : spoken < SHORTEST_CLIP_SECONDS * 20        ? "Mostly pauses. Keep talking the whole time."
                   : quiet > 0.2f * loud                        ? "Noise behind the voice, or no pause at all. A quiet room works better."
                                                                : "";
}

void VoiceBar::SaveClip(const std::string& name) const
{
    std::error_code error;
    fs::create_directories(Folder(), error);
    std::ofstream wav(Folder() / fs::u8path(name + ".wav"), std::ios::binary | std::ios::trunc);
    const auto put = [&](auto value) { wav.write((const char*)&value, sizeof(value)); };
    const uint32_t size = (uint32_t)clip_samples_.size() * 2;
    wav << "RIFF";
    put(36 + size);
    wav << "WAVEfmt ";
    put((uint32_t)16);
    put((uint16_t)1);
    put((uint16_t)1);
    put((uint32_t)clip_rate_);
    put((uint32_t)clip_rate_ * 2);
    put((uint16_t)2);
    put((uint16_t)16);
    wav << "data";
    put(size);
    for (const float sample : clip_samples_)
        put((int16_t)std::lround(std::clamp(sample, -1.0f, 1.0f) * 32767.0f));
    wav.close();

    std::ofstream voice(Folder() / fs::u8path(name + ".voice"), std::ios::trunc);
    voice << "block VoiceNoiseGate 276 0\n  set Threshold=-55\n"
          << "block VoiceAiVoice 552 0\n  set Model=1\n  set VoiceFile=app:voices/" << name << ".wav\n"
          << "wire -1 0 0 0\nwire 0 0 1 0\nwire 1 0 -1 0\noutput 828 0\n";
    voice.close();
    if (!wav || !voice)
        throw std::runtime_error("the file cannot be written");
}

void VoiceBar::RenderRecorder(const daq::InstancePtr& instance, ImGui::ImGuiNodes& nodes)
{
    if (!ImGui::BeginPopup("RecordClip"))
    {
        clip_reader_ = nullptr; // closed while recording
        clip_ = Clip::None;
        return;
    }
    const float u = ImGui::GetFontSize() / 14.0f, width = 380.0f * u;
    const auto report = [](const std::exception& e) { ImGui::InsertNotification({ImGuiToastType::Error, MESSAGE_MS, "Not recorded: %s", e.what()}); };
    try
    {
        if (clip_ == Clip::Recording)
            ReadClip();

        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
        if (clip_ == Clip::None)
        {
            ImGui::TextUnformatted("The AI will speak with the voice you record.");
            ImGui::TextDisabled("One person in a quiet room, in the mood you want. Only your own voice, or of someone who agrees.");
        }
        else if (clip_ == Clip::Recording)
        {
            ImGui::TextUnformatted("Talk until the bar is full, about anything, or read this:");
            ImGui::TextWrapped("\"Good evening everybody! You will not believe what happened to me today. I walked into the shop, and there it was, "
                               "the last one, right in front of me. So of course I took it, and now I am the happiest person in town.\"");
        }
        else if (clip_advice_.empty())
            ImGui::TextUnformatted("Sounds good.");
        else
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(CurrentTheme().warning), "%s", clip_advice_.c_str());
        ImGui::PopTextWrapPos();

        if (clip_ == Clip::Recording)
        {
            const float done = clip_samples_.size() / (CLIP_SECONDS * clip_rate_);
            char left[32];
            snprintf(left, sizeof(left), "%.0f s left", std::ceil(CLIP_SECONDS * (1.0f - done)));
            ImGui::ProgressBar(done, ImVec2(width, 0.0f), left);
            ImGui::ProgressBar(clip_level_, ImVec2(width, 5.0f * u), "");
            if (ImGui::Button("Cancel"))
            {
                clip_reader_ = nullptr;
                clip_ = Clip::None;
            }
        }
        else
        {
            if (ImGui::IsWindowAppearing())
                ImGui::SetKeyboardFocusHere();
            ImGui::SetNextItemWidth(width);
            const bool is_entered = ImGui::InputTextWithHint("##clipname", "Name of the voice", name_, sizeof(name_), ImGuiInputTextFlags_EnterReturnsTrue);
            const std::string name = FileName(name_);
            std::error_code error;
            const bool is_taken = !name.empty() && (fs::exists(Folder() / fs::u8path(name + ".voice"), error) || fs::exists(Folder() / fs::u8path(name + ".wav"), error));
            const bool can_save = !name.empty() && !is_taken;
            if (clip_ == Clip::Done && clip_is_usable_)
            {
                ImGui::BeginDisabled(!can_save);
                if (ImGui::Button("Save and use") || (is_entered && can_save))
                {
                    SaveClip(name);
                    current_ = name;
                    listed_at_ = -10.0;
                    clip_ = Clip::None;
                    ImGui::CloseCurrentPopup();
                    Load(instance, nodes, Folder() / fs::u8path(name + ".voice"));
                    fit_in_ = 3;
                }
                ImGui::EndDisabled();
                ImGui::SameLine();
            }
            if (ImGui::Button(clip_ == Clip::Done ? "Record again" : "Record 12 seconds"))
                StartClip(instance);
            if (is_taken)
            {
                ImGui::SameLine();
                ImGui::TextDisabled("This name is taken");
            }
        }
    }
    catch (const std::exception& e)
    {
        clip_reader_ = nullptr;
        clip_ = Clip::None;
        report(e);
    }
    ImGui::EndPopup();
}

void VoiceBar::ListFiles()
{
    if (ImGui::GetTime() - listed_at_ < 2.0)
        return;
    listed_at_ = ImGui::GetTime();
    files_.clear();
    std::error_code error;
    for (const auto& entry : fs::directory_iterator(Folder(), error))
        if (entry.path().extension() == ".voice")
            files_.push_back(entry.path());
    std::sort(files_.begin(), files_.end());
}

void VoiceBar::Render(const daq::InstancePtr& instance, ImGui::ImGuiNodes& nodes)
{
    ListFiles();
    if (fit_in_ > 0 && --fit_in_ == 0)
        nodes.FitView();
    const Theme& theme = CurrentTheme();
    const float u = ImGui::GetFontSize() / 14.0f;
    const auto report = [](const char* what, const std::exception& e)
    { ImGui::InsertNotification({ImGuiToastType::Error, MESSAGE_MS, "%s: %s", what, e.what()}); };

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 7.0f) * u);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(12.0f, 5.0f) * u);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 13.0f * u);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f, 6.0f) * u);
    if (ImGui::BeginChild("Voices", ImVec2(0.0f, 0.0f), ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_AutoResizeY, ImGuiWindowFlags_NoScrollbar))
    {
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("Voice");
        const float right = ImGui::GetWindowPos().x + ImGui::GetWindowWidth() - 12.0f * u;
        // Continue on the next line when the window is too narrow
        const auto next = [&](const std::string& label)
        {
            ImGui::SameLine();
            if (ImGui::GetCursorScreenPos().x + ImGui::CalcTextSize(label.c_str(), nullptr, true).x + 24.0f * u > right)
                ImGui::NewLine();
        };

        for (const fs::path& file : files_)
        {
            const std::string name = file.stem().u8string();
            const bool is_current = name == current_;
            next(name);
            if (is_current)
            {
                ImGui::PushStyleColor(ImGuiCol_Button, theme.category[(int)NodeCategory::Effect]);
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, theme.category[(int)NodeCategory::Effect]);
                ImGui::PushStyleColor(ImGuiCol_Text, theme.header_text);
            }
            if (ImGui::Button(name.c_str()))
            {
                try
                {
                    current_ = name;
                    Load(instance, nodes, file);
                    fit_in_ = 3;
                }
                catch (const std::exception& e) { report(name.c_str(), e); }
            }
            if (is_current)
                ImGui::PopStyleColor(3);
            if (ImGui::BeginPopupContextItem())
            {
                if (ImGui::MenuItem("Save the current settings here"))
                {
                    try
                    {
                        Save(instance, nodes, file);
                        current_ = name;
                    }
                    catch (const std::exception& e) { report("Not saved", e); }
                }
                if (ImGui::BeginMenu("Delete"))
                {
                    if (ImGui::MenuItem("Yes, delete this voice"))
                    {
                        std::error_code error;
                        fs::remove(file, error);
                        listed_at_ = -10.0;
                    }
                    ImGui::EndMenu();
                }
                ImGui::EndPopup();
            }
        }

        const std::string save = std::string(ICON_FA_PLUS) + "  Save voice";
        next(save);
        if (ImGui::Button(save.c_str()))
        {
            name_[0] = '\0';
            ImGui::OpenPopup("SaveVoice");
        }
        if (ImGui::BeginPopup("SaveVoice"))
        {
            if (ImGui::IsWindowAppearing())
                ImGui::SetKeyboardFocusHere();
            ImGui::SetNextItemWidth(220.0f * u);
            const bool is_entered = ImGui::InputTextWithHint("##name", "Name of the voice", name_, sizeof(name_), ImGuiInputTextFlags_EnterReturnsTrue);
            const std::string name = FileName(name_);
            const fs::path file = Folder() / fs::u8path(name + ".voice");
            std::error_code error;
            const bool is_taken = !name.empty() && fs::exists(file, error);
            ImGui::SameLine();
            ImGui::BeginDisabled(name.empty());
            if ((ImGui::Button(is_taken ? "Replace" : "Save") || (is_entered && !is_taken)) && !name.empty())
            {
                try
                {
                    Save(instance, nodes, file);
                    current_ = name;
                    listed_at_ = -10.0;
                    ImGui::CloseCurrentPopup();
                }
                catch (const std::exception& e) { report("Not saved", e); }
            }
            ImGui::EndDisabled();
            ImGui::EndPopup();
        }

        const std::string record = std::string(ICON_FA_MICROPHONE) + "  New AI voice";
        next(record);
        if (ImGui::Button(record.c_str()))
        {
            name_[0] = '\0';
            clip_ = Clip::None;
            ImGui::OpenPopup("RecordClip");
        }
        RenderRecorder(instance, nodes);
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(4);
}
