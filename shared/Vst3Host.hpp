// Loads a built plugin through its VST3 interface, as a host does. For the plugin tests.
#pragma once
#include "travesty/audio_processor.h"
#include "travesty/component.h"
#include "travesty/edit_controller.h"
#include "travesty/factory.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#if defined(_WIN32)
# ifndef NOMINMAX
#  define NOMINMAX
# endif
# include <windows.h>
#elif defined(__APPLE__)
# include <CoreFoundation/CoreFoundation.h>
#else
# include <dlfcn.h>
#endif

namespace fs = std::filesystem;
using Notes = std::vector<int>;

static int failures = 0;
static void check(bool ok, const std::string& what)
{
    if (!ok) {
        ++failures;
        std::printf("FAIL: %s\n", what.c_str());
    }
}
static void need(bool ok, const std::string& what)
{
    if (!ok) {
        std::printf("FAIL: %s\n", what.c_str());
        std::exit(1);
    }
}

// ---- Loading

using GetFactory = v3_plugin_factory** (V3_API*)();

static GetFactory loadPlugin(const fs::path& bundle)
{
#if defined(__APPLE__)
    const std::string path = fs::absolute(bundle).string();
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(nullptr, reinterpret_cast<const UInt8*>(path.c_str()), CFIndex(path.size()), true);
    CFBundleRef ref = CFBundleCreate(nullptr, url);
    CFRelease(url);
    need(ref && CFBundleLoadExecutable(ref), "load " + path);
    const auto entry = reinterpret_cast<bool (*)(CFBundleRef)>(CFBundleGetFunctionPointerForName(ref, CFSTR("bundleEntry")));
    need(entry && entry(ref), "bundleEntry");
    return reinterpret_cast<GetFactory>(CFBundleGetFunctionPointerForName(ref, CFSTR("GetPluginFactory")));
#else
    fs::path binary;
    for (const auto& file : fs::recursive_directory_iterator(bundle / "Contents"))
        if (file.path().extension() == ".so" || (file.is_regular_file() && file.path().extension() == ".vst3"))
            binary = fs::absolute(file.path());
    need(!binary.empty(), "no plugin binary in " + bundle.string());
# if defined(_WIN32)
    HMODULE module = LoadLibraryW(binary.wstring().c_str());
    need(module != nullptr, "load " + binary.string() + ": error " + std::to_string(GetLastError()));
    if (const auto entry = reinterpret_cast<bool (V3_API*)()>(reinterpret_cast<void*>(GetProcAddress(module, "InitDll"))))
        need(entry(), "InitDll");
    return reinterpret_cast<GetFactory>(reinterpret_cast<void*>(GetProcAddress(module, "GetPluginFactory")));
# else
    void* module = dlopen(binary.c_str(), RTLD_NOW | RTLD_LOCAL);
    need(module != nullptr, module ? "" : dlerror());
    const auto entry = reinterpret_cast<bool (*)(void*)>(dlsym(module, "ModuleEntry"));
    need(entry && entry(module), "ModuleEntry");
    return reinterpret_cast<GetFactory>(dlsym(module, "GetPluginFactory"));
# endif
#endif
}

// ---- The host's side of the interface. Each object starts with a pointer to its function table.

static v3_result V3_API noInterface(void*, const v3_tuid, void** out) { *out = nullptr; return V3_NO_INTERFACE; }
static uint32_t V3_API noCount(void*) { return 1; }
template <class Table> static void setBase(Table& t)
{
    t.query_interface = noInterface;
    t.ref = t.unref = noCount;
}

struct Events {
    v3_event_list_cpp* table;
    std::vector<v3_event> list;

    Events()
    {
        static v3_event_list_cpp t;
        setBase(t);
        t.list.get_event_count = [](void* self) -> uint32_t { return uint32_t(static_cast<Events*>(self)->list.size()); };
        t.list.get_event = [](void* self, int32_t i, v3_event* e) -> v3_result { *e = static_cast<Events*>(self)->list[size_t(i)]; return V3_OK; };
        t.list.add_event = [](void* self, v3_event* e) -> v3_result { static_cast<Events*>(self)->list.push_back(*e); return V3_OK; };
        table = &t;
    }
    v3_event_list** ptr() { return reinterpret_cast<v3_event_list**>(this); }
};

struct Queue {
    v3_param_value_queue_cpp* table;
    v3_param_id id;
    std::vector<std::pair<int, double>> points;

    Queue(v3_param_id i) : id(i)
    {
        static v3_param_value_queue_cpp t;
        setBase(t);
        t.queue.get_param_id = [](void* self) -> v3_param_id { return static_cast<Queue*>(self)->id; };
        t.queue.get_point_count = [](void* self) -> int32_t { return int32_t(static_cast<Queue*>(self)->points.size()); };
        t.queue.get_point = [](void* self, int32_t i, int32_t* offset, double* value) -> v3_result {
            const auto& p = static_cast<Queue*>(self)->points[size_t(i)];
            *offset = p.first;
            *value = p.second;
            return V3_OK;
        };
        t.queue.add_point = [](void*, int32_t, double, int32_t*) -> v3_result { return V3_OK; };
        table = &t;
    }
};

struct Changes {
    v3_param_changes_cpp* table;
    std::vector<Queue> queues;

    Changes()
    {
        static v3_param_changes_cpp t;
        setBase(t);
        t.changes.get_param_count = [](void* self) -> int32_t { return int32_t(static_cast<Changes*>(self)->queues.size()); };
        t.changes.get_param_data = [](void* self, int32_t i) -> v3_param_value_queue** {
            return reinterpret_cast<v3_param_value_queue**>(&static_cast<Changes*>(self)->queues[size_t(i)]);
        };
        t.changes.add_param_data = [](void* self, const v3_param_id* id, int32_t* index) -> v3_param_value_queue** {
            auto& list = static_cast<Changes*>(self)->queues;
            list.emplace_back(*id);
            *index = int32_t(list.size()) - 1;
            return reinterpret_cast<v3_param_value_queue**>(&list.back());
        };
        table = &t;
    }
    v3_param_changes** ptr() { return reinterpret_cast<v3_param_changes**>(this); }
};

struct Stream {
    v3_bstream_cpp* table;
    std::vector<uint8_t> bytes;
    size_t at = 0;

    Stream()
    {
        static v3_bstream_cpp t;
        setBase(t);
        t.stream.read = [](void* self, void* out, int32_t size, int32_t* done) -> v3_result {
            auto& s = *static_cast<Stream*>(self);
            const size_t n = std::min(size_t(size), s.bytes.size() - s.at);
            std::copy_n(s.bytes.begin() + std::ptrdiff_t(s.at), n, static_cast<uint8_t*>(out));
            s.at += n;
            if (done) *done = int32_t(n);
            return V3_OK;
        };
        t.stream.write = [](void* self, void* in, int32_t size, int32_t* done) -> v3_result {
            auto& s = *static_cast<Stream*>(self);
            const auto* p = static_cast<uint8_t*>(in);
            s.bytes.insert(s.bytes.end(), p, p + size);
            if (done) *done = size;
            return V3_OK;
        };
        t.stream.seek = [](void* self, int64_t pos, int32_t, int64_t*) -> v3_result { static_cast<Stream*>(self)->at = size_t(pos); return V3_OK; };
        t.stream.tell = [](void* self, int64_t* pos) -> v3_result { *pos = int64_t(static_cast<Stream*>(self)->at); return V3_OK; };
        table = &t;
    }
    v3_bstream** ptr() { return reinterpret_cast<v3_bstream**>(this); }
};

// ---- One instance of the plugin

struct Instance {
    v3_component** component = nullptr;
    v3_audio_processor** processor = nullptr;
    v3_edit_controller** controller = nullptr;
    std::map<std::string, v3_param_id> params;
    Events in, out;
    Changes changes, reported;
    v3_process_context context = {};
    float left[256], right[256];

    Instance(v3_plugin_factory** factory, const v3_tuid id)
    {
        void* obj = nullptr;
        need(v3_cpp_obj(factory)->create_instance(factory, id, v3_component_iid, &obj) == V3_OK && obj, "create the plugin");
        component = static_cast<v3_component**>(obj);
        need(v3_cpp_obj_initialize(component, nullptr) == V3_OK, "initialize");
        need(v3_cpp_obj_query_interface(component, v3_audio_processor_iid, &processor) == V3_OK, "audio processor");
        need(v3_cpp_obj_query_interface(component, v3_edit_controller_iid, &controller) == V3_OK, "edit controller");

        auto* const c = v3_cpp_obj(controller);
        for (int i = 0; i < c->get_parameter_count(controller); ++i) {
            v3_param_info info = {};
            c->get_parameter_info(controller, i, &info);
            std::string title;
            for (int j = 0; j < 128 && info.title[j]; ++j)
                title += char(info.title[j]);
            params.emplace(title, info.param_id);
        }
        auto* const comp = v3_cpp_obj(component);
        need(comp->get_bus_count(component, V3_EVENT, V3_INPUT) == 1 && comp->get_bus_count(component, V3_EVENT, V3_OUTPUT) == 1, "MIDI in and out");
        need(comp->get_bus_count(component, V3_AUDIO, V3_OUTPUT) == 1, "audio output");
        comp->activate_bus(component, V3_EVENT, V3_INPUT, 0, true);
        comp->activate_bus(component, V3_EVENT, V3_OUTPUT, 0, true);
        comp->activate_bus(component, V3_AUDIO, V3_OUTPUT, 0, true);
        v3_process_setup setup = {V3_REALTIME, V3_SAMPLE_32, 256, 48000.0};
        need(v3_cpp_obj(processor)->setup_processing(processor, &setup) == V3_OK, "setup");
        setActive(true);
    }

    void setActive(bool on)
    {
        if (on) v3_cpp_obj(component)->set_active(component, true);
        v3_cpp_obj(processor)->set_processing(processor, on);
        if (!on) v3_cpp_obj(component)->set_active(component, false);
    }

    void close()
    {
        setActive(false);
        v3_cpp_obj_unref(controller);
        v3_cpp_obj_unref(processor);
        v3_cpp_obj_terminate(component);
        v3_cpp_obj_unref(component);
    }

    void set(const std::string& name, double plain)
    {
        need(params.count(name) == 1, "parameter " + name);
        const v3_param_id id = params[name];
        const double v = v3_cpp_obj(controller)->plain_parameter_to_normalised(controller, id, plain);
        v3_cpp_obj(controller)->set_parameter_normalised(controller, id, v);
        changes.queues.emplace_back(id);
        changes.queues.back().points.push_back({0, v});
    }
    double get(const std::string& name)
    {
        const v3_param_id id = params[name];
        return v3_cpp_obj(controller)->normalised_parameter_to_plain(controller, id, v3_cpp_obj(controller)->get_parameter_normalised(controller, id));
    }

    void note(bool on, int pitch, float velocity = 1.f, int frame = 0)
    {
        v3_event e = {};
        e.sample_offset = frame;
        e.type = on ? V3_EVENT_NOTE_ON : V3_EVENT_NOTE_OFF;
        if (on) {
            e.note_on.pitch = int16_t(pitch);
            e.note_on.velocity = velocity;
            e.note_on.note_id = -1;
        } else {
            e.note_off.pitch = int16_t(pitch);
            e.note_off.note_id = -1;
        }
        in.list.push_back(e);
    }

    // Controllers reach a VST3 plugin as parameters. 128 is channel pressure, 129 is pitch bend.
    void controllerPoints(int number, std::vector<std::pair<int, double>> points)
    {
        v3_midi_mapping** mapping = nullptr;
        need(v3_cpp_obj_query_interface(controller, v3_midi_mapping_iid, &mapping) == V3_OK, "MIDI mapping");
        v3_param_id id = 0;
        need(v3_cpp_obj(mapping)->get_midi_controller_assignment(mapping, 0, 0, int16_t(number), &id) == V3_OK, "controller mapping");
        v3_cpp_obj_unref(mapping);
        changes.queues.emplace_back(id);
        changes.queues.back().points = std::move(points);
    }

    std::vector<v3_event>& block()
    {
        out.list.clear();
        std::fill_n(left, 256, 1.f);
        std::fill_n(right, 256, 1.f);
        float* channels[2] = {left, right};
        v3_audio_bus_buffers bus = {};
        bus.num_channels = 2;
        bus.channel_buffers_32 = channels;
        v3_process_data data = {};
        data.process_mode = V3_REALTIME;
        data.symbolic_sample_size = V3_SAMPLE_32;
        data.nframes = 256;
        data.num_output_buses = 1;
        data.outputs = &bus;
        data.input_params = changes.ptr();
        data.output_params = reported.ptr();
        data.input_events = in.ptr();
        data.output_events = out.ptr();
        data.ctx = &context;
        check(v3_cpp_obj(processor)->process(processor, &data) == V3_OK, "process");
        in.list.clear();
        changes.queues.clear();
        reported.queues.clear();
        return out.list;
    }

    Notes pitches(int type) const        // lowest first
    {
        Notes notes;
        for (const v3_event& e : out.list)
            if (e.type == type)
                notes.push_back(type == V3_EVENT_NOTE_ON ? e.note_on.pitch : e.note_off.pitch);
        std::sort(notes.begin(), notes.end());
        return notes;
    }

    // Where the host is, in quarter notes
    void transport(bool playing, double position, double tempo = 120, int beats = 4, int unit = 4)
    {
        context.state = V3_PROCESS_CTX_PROJECT_TIME_VALID | V3_PROCESS_CTX_TEMPO_VALID | V3_PROCESS_CTX_TIME_SIG_VALID
                        | (playing ? V3_PROCESS_CTX_PLAYING : 0);
        context.sample_rate = 48000;
        context.project_time_quarters = position;
        context.bpm = tempo;
        context.time_sig_numerator = beats;
        context.time_sig_denom = unit;
    }
    uint32_t latency() { return v3_cpp_obj(processor)->get_latency_samples(processor); }
};

// Loads the bundle and finds its plugin, which must have this name
struct Module {
    v3_plugin_factory** factory = nullptr;
    v3_class_info info = {};

    Module(const char* bundle, const std::string& name)
    {
        const GetFactory getFactory = loadPlugin(bundle);
        need(getFactory != nullptr, "GetPluginFactory");
        factory = getFactory();
        bool found = false;
        for (int i = 0; i < v3_cpp_obj(factory)->num_classes(factory) && !found; ++i) {
            v3_cpp_obj(factory)->get_class_info(factory, i, &info);
            found = std::string(info.category) == "Audio Module Class";
        }
        need(found && std::string(info.name) == name, "plugin class");
    }
};

// A full bend down, the middle, and a full bend up come out unchanged
static void checkPitchBend(Instance& p)
{
    for (const auto& [in, wanted] : {std::pair<double, int>{0.0, 0}, {8192.0 / 16383.0, 8192}, {1.0, 16383}}) {
        p.controllerPoints(129, {{0, in}});
        p.block();
        const bool one = p.out.list.size() == 1 && p.out.list[0].type == V3_EVENT_LEGACY_MIDI_CC_OUT;
        const int got = one ? p.out.list[0].midi_cc_out.value + 128 * p.out.list[0].midi_cc_out.value2 : -1;
        check(got == wanted, "pitch bend " + std::to_string(wanted) + ", got " + std::to_string(got));
    }
}

static void checkSilent(const Instance& p)
{
    check(std::all_of(p.left, p.left + 256, [](float v) { return v == 0.f; }) && std::equal(p.left, p.left + 256, p.right), "audio output is silent");
}

// Saves p after giving it these settings, then loads them into q
static void checkSaved(Instance& p, Instance& q, const std::map<std::string, double>& settings)
{
    for (const auto& [name, v] : settings)
        p.set(name, v);
    p.block();
    Stream stream;
    check(v3_cpp_obj(p.component)->get_state(p.component, stream.ptr()) == V3_OK && !stream.bytes.empty(), "save");
    stream.at = 0;
    check(v3_cpp_obj(q.component)->set_state(q.component, stream.ptr()) == V3_OK, "load");
    for (const auto& [name, v] : settings)
        check(std::lround(q.get(name)) == std::lround(v), "saved " + name);
}
