// Headless benchmark of the FMpire DSP: loads an instrument through the
// plugin's own state keys, plays a chord and measures the time each run() block
// takes.
//
//   bench <minimal|supersaw|fm|sink|all> <notes> [seconds] [block]
//
// Results go to stderr (stdout is full of the plugin's debug prints).

#include "DistrhoPluginInternal.hpp"

#include "curve.h"
#include "defines.h"
#include "fx_types.h"
#include "mod_types.h"
#include "utils.h"
#include "waveform.h"
#include "waveform_part.h"
#include "wavetable_creator.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include <signal.h>
#include <time.h>
#include <ucontext.h>

using namespace fmpire;
USE_NAMESPACE_DISTRHO

namespace
{
constexpr double sample_rate = 48000.0;

std::string f32(const float value)
{
	return encode_base64(reinterpret_cast<const uint8_t*>(&value),
						 sizeof(value));
}

std::string u32(const uint32_t value)
{
	return encode_base64(reinterpret_cast<const uint8_t*>(&value),
						 sizeof(value));
}

std::string i32(const int32_t value)
{
	return encode_base64(reinterpret_cast<const uint8_t*>(&value),
						 sizeof(value));
}

struct Plug
{
	PluginExporter exporter;
	size_t next_route = 0;

	static PluginExporter make()
	{
		d_nextBufferSize = 256;
		d_nextSampleRate = sample_rate;
		return PluginExporter(nullptr, nullptr, nullptr, nullptr);
	}

	Plug() :
		exporter(make())
	{
	}

	void set(const std::string& key, const std::string& value)
	{
		exporter.setState(key.c_str(), value.c_str());
	}

	std::string osc(const size_t index, const std::string& param) const
	{
		return "osc/" + std::to_string(index) + "/" + param;
	}

	void wavetable(const size_t index,
				   const std::vector<std::string>& functions)
	{
		WavetableCreator creator;
		while (creator.get_waveform(functions.size() - 1) == nullptr)
		{
			creator.add_waveform();
		}
		for (size_t frame = 0; frame < functions.size(); frame++)
		{
			Waveform* const waveform = creator.get_waveform(frame);
			static_cast<FunctionWaveformPart*>(waveform->get_part_by_idx(0))
				->set_function(functions[frame]);
		}
		creator.update();
		set(osc(index, "wavetable/all"), creator.get_state());
	}

	struct OscSetup
	{
		float volume = 0.0f;
		float wt_pos = 0.0f;
		float detune = 0.5f;
		float pan = 0.5f;
		int note_shift = 0;
		uint32_t unison = 1;
		float unison_detune = 0.3f;
		float unison_spread = 1.0f;
		float phase_random = 0.0f;
		float unison_phase_random = 1.0f;
		bool noise = false;
		uint32_t noise_type = 0;
	};

	void oscillator(const size_t index, OscSetup s)
	{
		// DET=1: nothing random (the voices seed their generators from their
		// address, which changes with the code), so two builds can be compared
		if (getenv("PERTURB") && index == 0)
		{
			s.detune += 1e-7f;
		}
		if (getenv("DET"))
		{
			s.phase_random = 0.0f;
			s.unison_phase_random = 0.0f;
			s.noise = false;
		}
		set(osc(index, "active"), "1");
		set(osc(index, "volume"), f32(s.volume));
		set(osc(index, "wt_pos"), f32(s.wt_pos));
		set(osc(index, "detune"), f32(s.detune));
		set(osc(index, "pan"), f32(s.pan));
		set(osc(index, "note_shift"), i32(s.note_shift));
		set(osc(index, "unison_size"), u32(s.unison));
		set(osc(index, "unison_detune"), f32(s.unison_detune));
		set(osc(index, "unison_spread"), f32(s.unison_spread));
		set(osc(index, "phase_random"), f32(s.phase_random));
		set(osc(index, "unison_phase_random"), f32(s.unison_phase_random));
		if (s.noise)
		{
			set(osc(index, "noise"), "1");
			set(osc(index, "noise_type"), u32(s.noise_type));
		}
	}

	// type: 0 AM, 1 FM, 2 PM, 3 RM
	void depth(const size_t carrier,
			   const size_t type,
			   const size_t modulator,
			   const float value)
	{
		if (getenv("NOMATRIX"))
		{
			return;
		}
		set(osc(carrier,
				"depth/" + std::to_string(type) + "/"
					+ std::to_string(modulator)),
			f32(value));
	}

	void modulator(const size_t id,
				   const ModulatorType type,
				   const float seconds,
				   const LfoMode mode = LfoMode::NOTE)
	{
		ModulatorSettings settings;
		settings.type = type;
		settings.lfo_mode = mode;
		settings.length_seconds = seconds;
		const Curve curve = type == ModulatorType::LFO ? Curve::make_lfo()
													   : Curve::make_envelope();
		set("mod/" + std::to_string(id) + "/create",
			settings.encode() + curve.encode());
	}

	void route(const SourceId source,
			   const TargetType target,
			   const uint16_t object,
			   const float amount,
			   const bool bipolar = false)
	{
		RouteSettings settings;
		settings.source = source;
		settings.target = target;
		settings.target_object = object;
		settings.amount = amount;
		settings.bipolar = bipolar;
		set("route/" + std::to_string(next_route++) + "/set",
			settings.encode());
	}

	static SourceId mod(const uint16_t id)
	{
		return {SourceType::MODULATOR, id};
	}

	std::vector<uint8_t> fx_order;

	// params: {index, actual value}
	size_t add_fx(const FxType type,
				  const std::vector<std::pair<size_t, float>>& params = {})
	{
		if (getenv("NOFX"))
		{
			return 0;
		}
		const size_t id = fx_order.size();
		FxSlotSettings settings(type);
		for (const auto& [index, value] : params)
		{
			settings.values[index] = value;
		}
		set("fx/" + std::to_string(id) + "/create", settings.encode());
		fx_order.push_back(static_cast<uint8_t>(id));
		set("fx/order", encode_fx_order(fx_order));
		return id;
	}
};

const std::vector<std::string> saw_table = {
	"2*x-1",
	"(2*x-1)*0.8+0.2*sin(2*pi*x*3)",
	"(2*x-1)*0.6+0.4*sin(2*pi*x*5)",
	"(2*x-1)*0.4+0.6*sin(2*pi*x*2)",
	"(2*x-1)*0.2+0.3*sin(2*pi*x*7)+0.3*sin(2*pi*x*2)",
	"sin(2*pi*x)+0.5*sin(2*pi*x*3)+0.33*sin(2*pi*x*5)",
	"sin(2*pi*x)+0.7*sin(4*pi*x)+0.5*sin(6*pi*x)",
	"if(x<0.5,1,-1)",
};

const std::vector<std::string> sine_table = {"sin(2*pi*x)"};

// ---------------------------------------------------------------------------
// instruments

void supersaw(Plug& p)
{
	p.wavetable(0, saw_table);
	p.wavetable(1, saw_table);
	p.wavetable(2, sine_table);

	Plug::OscSetup a;
	a.unison = 16;
	a.unison_detune = 0.35f;
	p.oscillator(0, a);

	Plug::OscSetup b;
	b.unison = 12;
	b.unison_detune = 0.25f;
	b.note_shift = -12;
	b.wt_pos = 0.3f;
	p.oscillator(1, b);

	Plug::OscSetup sub;
	sub.note_shift = -12;
	p.oscillator(2, sub);

	p.modulator(0, ModulatorType::ENVELOPE, 1.0f);
	p.modulator(1, ModulatorType::ENVELOPE, 0.8f);
	p.modulator(2, ModulatorType::LFO, 2.0f, LfoMode::GLOBAL);

	for (size_t o = 0; o < 3; o++)
	{
		p.route(Plug::mod(0),
				TargetType::OSC_VOLUME,
				o,
				o == 2 ? 0.25f : 0.06f);
	}
	p.route(Plug::mod(2), TargetType::OSC_WT_POS, 0, 0.5f, true);
	p.route(Plug::mod(2), TargetType::OSC_WT_POS, 1, 0.4f, true);

	const size_t filter = p.add_fx(FxType::FILTER,
								   {
									   {0,       0},
									   {1, 1500.0f},
									   {2,    0.3f},
									   {3,       1}
    });
	p.add_fx(FxType::CHORUS);
	p.add_fx(FxType::EQ);
	p.add_fx(FxType::REVERB);
	p.route(Plug::mod(1),
			TargetType::FX_PARAM,
			fx_target_object(filter, 1),
			0.6f);
}

void fm(Plug& p)
{
	p.wavetable(0, sine_table);
	p.wavetable(1, sine_table);
	p.wavetable(2, saw_table);
	p.wavetable(3, sine_table);
	p.wavetable(4, sine_table);
	p.wavetable(5, sine_table);

	Plug::OscSetup carrier;
	p.oscillator(0, carrier);

	Plug::OscSetup mod1; // modulates 0 (FM)
	mod1.note_shift = 12;
	p.oscillator(1, mod1);

	Plug::OscSetup carrier2;
	carrier2.unison = 4;
	carrier2.unison_detune = 0.2f;
	p.oscillator(2, carrier2);

	Plug::OscSetup mod3; // PM into 2
	mod3.note_shift = 7;
	p.oscillator(3, mod3);

	Plug::OscSetup mod4; // AM into 2, FM into 0
	mod4.note_shift = -12;
	p.oscillator(4, mod4);

	Plug::OscSetup noise;
	noise.noise = true;
	noise.noise_type = 1;
	noise.unison = 2;
	p.oscillator(5, noise);

	p.depth(0, 1, 1, 0.5f);
	p.depth(0, 1, 4, 0.2f);
	p.depth(2, 2, 3, 0.4f);
	p.depth(2, 0, 4, 0.5f);
	p.depth(1, 1, 1, 0.1f); // feedback FM

	p.modulator(0, ModulatorType::ENVELOPE, 1.0f);
	p.modulator(1, ModulatorType::ENVELOPE, 0.6f);
	p.modulator(2, ModulatorType::LFO, 0.5f);
	p.modulator(3, ModulatorType::LFO, 3.0f, LfoMode::GLOBAL);

	p.route(Plug::mod(0), TargetType::OSC_VOLUME, 0, 0.2f);
	p.route(Plug::mod(0), TargetType::OSC_VOLUME, 2, 0.1f);
	p.route(Plug::mod(0), TargetType::OSC_VOLUME, 5, 0.02f);
	p.route(Plug::mod(1), matrix_target(1), matrix_target_object(0, 1), 0.5f);
	p.route(Plug::mod(2), matrix_target(2), matrix_target_object(2, 3), 0.3f);
	p.route(Plug::mod(3), TargetType::OSC_WT_POS, 2, 0.5f, true);
	p.route(Plug::mod(2), TargetType::OSC_DETUNE, 0, 0.02f, true);

	p.add_fx(FxType::DISTORTION,
			 {
				 {0, 14.0f},
				 {4,  0.6f},
				 {6,     2}
    });
	p.add_fx(FxType::PHASER);
	p.add_fx(FxType::ECHO);
	p.add_fx(FxType::MULTIBAND);
	p.add_fx(FxType::REVERB);
}

// everything on: 8 oscillators with unison, a full matrix, all effects
void kitchen_sink(Plug& p)
{
	for (size_t o = 0; o < FMPIRE_OSC_COUNT; o++)
	{
		p.wavetable(o, o % 2 ? saw_table : sine_table);
		Plug::OscSetup s;
		s.unison = o < 4 ? 8 : 4;
		s.note_shift = (int) o * 3 - 12;
		s.wt_pos = 0.1f * o;
		p.oscillator(o, s);
		for (size_t m = 0; m < FMPIRE_OSC_COUNT; m++)
		{
			if (m != o && (m + o) % 3 == 0)
			{
				p.depth(o, (m + o) % matrix_type_count, m, 0.15f);
			}
		}
	}
	p.modulator(0, ModulatorType::ENVELOPE, 1.0f);
	p.modulator(1, ModulatorType::ENVELOPE, 0.7f);
	p.modulator(2, ModulatorType::LFO, 0.4f);
	p.modulator(3, ModulatorType::LFO, 3.0f, LfoMode::GLOBAL);
	for (size_t o = 0; o < FMPIRE_OSC_COUNT; o++)
	{
		p.route(Plug::mod(0), TargetType::OSC_VOLUME, o, 0.03f);
		p.route(Plug::mod(2 + o % 2), TargetType::OSC_WT_POS, o, 0.4f, true);
	}
	p.route(Plug::mod(1), matrix_target(1), matrix_target_object(1, 0), 0.5f);
	p.route(Plug::mod(2), matrix_target(2), matrix_target_object(3, 0), 0.3f);

	const size_t filter = p.add_fx(FxType::FILTER,
								   {
									   {1, 3000.0f}
    });
	p.add_fx(FxType::DISTORTION,
			 {
				 {6, 2}
    });
	p.add_fx(FxType::EQ);
	p.add_fx(FxType::CHORUS);
	p.add_fx(FxType::PHASER);
	p.add_fx(FxType::ECHO);
	p.add_fx(FxType::MULTIBAND);
	p.add_fx(FxType::REVERB);
	p.route(Plug::mod(1),
			TargetType::FX_PARAM,
			fx_target_object(filter, 1),
			0.6f);
}

// a single plain sine, no effects: the floor of the engine
void minimal(Plug& p)
{
	p.wavetable(0, sine_table);
	Plug::OscSetup s;
	s.volume = 0.2f;
	p.oscillator(0, s);
}

// ---------------------------------------------------------------------------
// A tiny sampling profiler (perf isn't allowed here): a timer signal records
// the interrupted PC and the frame pointer chain of the audio thread.

constexpr size_t prof_depth = 24;
constexpr size_t prof_capacity = 1 << 20;

struct ProfSample
{
	uintptr_t frames[prof_depth];
	uint8_t count;
};

ProfSample* prof_samples = nullptr;
volatile size_t prof_count = 0;
timer_t prof_timer;

void prof_handler(int, siginfo_t*, void* context)
{
	if (prof_count >= prof_capacity)
	{
		return;
	}
	const ucontext_t* uc = static_cast<const ucontext_t*>(context);
	ProfSample& sample = prof_samples[prof_count];
	size_t n = 0;
	sample.frames[n++] = uc->uc_mcontext.gregs[REG_RIP];
	uintptr_t* fp =
		reinterpret_cast<uintptr_t*>(uc->uc_mcontext.gregs[REG_RBP]);
	while (n < prof_depth && fp != nullptr
		   && (reinterpret_cast<uintptr_t>(fp) & 7) == 0
		   && reinterpret_cast<uintptr_t>(fp) > 0x1000)
	{
		const uintptr_t ret = fp[1];
		uintptr_t* next = reinterpret_cast<uintptr_t*>(fp[0]);
		if (ret < 0x1000)
		{
			break;
		}
		sample.frames[n++] = ret;
		if (next <= fp)
		{
			break;
		}
		fp = next;
	}
	sample.count = static_cast<uint8_t>(n);
	prof_count = prof_count + 1;
}

void prof_start()
{
	if (!getenv("PROF"))
	{
		return;
	}
	prof_samples =
		static_cast<ProfSample*>(calloc(prof_capacity, sizeof(ProfSample)));

	struct sigaction action
	{
	};

	action.sa_sigaction = prof_handler;
	action.sa_flags = SA_SIGINFO | SA_RESTART;
	sigaction(SIGALRM, &action, nullptr);
	sigevent event{};
	event.sigev_notify = SIGEV_SIGNAL;
	event.sigev_signo = SIGALRM;
	timer_create(CLOCK_MONOTONIC, &event, &prof_timer);
	itimerspec spec{};
	spec.it_interval.tv_nsec = 250000; // 4 kHz
	spec.it_value.tv_nsec = 250000;
	timer_settime(prof_timer, 0, &spec, nullptr);
}

void prof_stop()
{
	if (!prof_samples)
	{
		return;
	}
	itimerspec spec{};
	timer_settime(prof_timer, 0, &spec, nullptr);
	FILE* out = fopen(getenv("PROF"), "w");
	for (size_t i = 0; i < prof_count; i++)
	{
		const ProfSample& sample = prof_samples[i];
		for (size_t f = 0; f < sample.count; f++)
		{
			fprintf(out,
					"%lx%c",
					(unsigned long) sample.frames[f],
					f + 1 == sample.count ? '\n' : ' ');
		}
	}
	fclose(out);
	fprintf(stderr, "%zu profile samples\n", (size_t) prof_count);
	free(prof_samples);
	prof_samples = nullptr;
}

struct Instrument
{
	const char* name;
	void (*setup)(Plug&);
};

const Instrument instruments[] = {
	{ "minimal",      minimal},
	{"supersaw",     supersaw},
	{	  "fm",		   fm},
	{    "sink", kitchen_sink},
};

// ---------------------------------------------------------------------------

struct Result
{
	double avg_ms_per_block;
	double max_ms_per_block;
	double cpu_percent;
	float peak;
	double rms;
};

Result run_scenario(const Instrument& instrument,
					const size_t notes,
					const double seconds,
					const size_t block)
{
	Plug plug;
	instrument.setup(plug);
	plug.exporter.setBufferSize(static_cast<uint32_t>(block), true);
	plug.exporter.activate();

	static const uint8_t chord[16] =
		{48, 55, 60, 64, 67, 71, 72, 76, 79, 83, 84, 88, 52, 57, 62, 69};

	const size_t total_blocks =
		static_cast<size_t>(seconds * sample_rate / block);
	const size_t release_block = total_blocks * 6 / 10;

	std::vector<float> left(block), right(block);
	float* outputs[2] = {left.data(), right.data()};
	const float* inputs[1] = {nullptr};

	std::vector<std::pair<double, size_t>> block_times;
	double total_ms = 0.0;
	double max_ms = 0.0;
	float peak = 0.0f;
	double sum_sq = 0.0;
	size_t counted = 0;

	FILE* dump = getenv("DUMP") ? fopen(getenv("DUMP"), "wb") : nullptr;
	prof_start();
	for (size_t b = 0; b < total_blocks; b++)
	{
		std::vector<MidiEvent> events;
		if (b == 0 || b == release_block)
		{
			for (size_t n = 0; n < notes; n++)
			{
				MidiEvent event{};
				event.frame = static_cast<uint32_t>(n % block);
				event.size = 3;
				event.data[0] = b == 0 ? 0x90 : 0x80;
				event.data[1] = chord[n % 16];
				event.data[2] = 100;
				events.push_back(event);
			}
		}

		const auto start = std::chrono::steady_clock::now();
		plug.exporter.run(inputs,
						  outputs,
						  static_cast<uint32_t>(block),
						  events.data(),
						  static_cast<uint32_t>(events.size()));
		const auto stop = std::chrono::steady_clock::now();

		if (dump)
		{
			fwrite(left.data(), sizeof(float), block, dump);
			fwrite(right.data(), sizeof(float), block, dump);
		}
		const double ms =
			std::chrono::duration<double, std::milli>(stop - start).count();
		total_ms += ms;
		block_times.emplace_back(ms, b);
		max_ms = std::max(max_ms, ms);
		for (size_t i = 0; i < block; i++)
		{
			peak = std::max({peak, std::fabs(left[i]), std::fabs(right[i])});
			sum_sq += left[i] * left[i] + right[i] * right[i];
		}
		counted += 2 * block;
	}

	if (dump)
	{
		fclose(dump);
	}
	prof_stop();
	if (getenv("WORST"))
	{
		std::sort(block_times.rbegin(), block_times.rend());
		for (size_t i = 0; i < 6; i++)
		{
			fprintf(stderr,
					"   worst #%zu: block %zu (release at %zu): %.3f ms\n",
					i,
					block_times[i].second,
					release_block,
					block_times[i].first);
		}
		std::vector<double> sorted;
		for (auto& bt : block_times)
		{
			sorted.push_back(bt.first);
		}
		std::sort(sorted.begin(), sorted.end());
		fprintf(stderr,
				"   median %.3f  p99 %.3f ms\n",
				sorted[sorted.size() / 2],
				sorted[sorted.size() * 99 / 100]);
	}

	Result r;
	r.avg_ms_per_block = total_ms / total_blocks;
	r.max_ms_per_block = max_ms;
	const double block_ms = 1000.0 * block / sample_rate;
	r.cpu_percent = 100.0 * r.avg_ms_per_block / block_ms;
	r.peak = peak;
	r.rms = std::sqrt(sum_sq / counted);
	return r;
}
} // namespace

int main(int argc, char** argv)
{
	const std::string which = argc > 1 ? argv[1] : "all";
	const size_t notes = argc > 2 ? std::strtoul(argv[2], nullptr, 10) : 4;
	const double seconds = argc > 3 ? std::atof(argv[3]) : 5.0;
	const size_t block = argc > 4 ? std::strtoul(argv[4], nullptr, 10) : 256;

	// the plugin prints a lot of debug output to stdout
	if (!freopen("/dev/null", "w", stdout))
	{
		return 1;
	}

	fprintf(stderr,
			"%-9s %5s %9s %9s %7s %7s %7s\n",
			"instr",
			"notes",
			"avg ms/blk",
			"max ms/blk",
			"cpu %",
			"peak",
			"rms");

	for (const Instrument& instrument : instruments)
	{
		if (which != "all" && which != instrument.name)
		{
			continue;
		}
		const std::vector<size_t> note_counts =
			which == "all" ? std::vector<size_t>{1, 4, 8, 16}
						   : std::vector<size_t>{notes};
		for (const size_t n : note_counts)
		{
			const Result r = run_scenario(instrument, n, seconds, block);
			fprintf(stderr,
					"%-9s %5zu %9.4f %9.4f %7.2f %7.3f %7.4f\n",
					instrument.name,
					n,
					r.avg_ms_per_block,
					r.max_ms_per_block,
					r.cpu_percent,
					r.peak,
					r.rms);
		}
	}
	return 0;
}
