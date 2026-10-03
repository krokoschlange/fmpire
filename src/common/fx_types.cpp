#include "fx_types.h"

#include "utils.h"

#include <algorithm>
#include <cmath>

namespace fmpire
{

namespace
{

template<typename T> void append(std::string& out, const T value)
{
	out += encode_base64(reinterpret_cast<const uint8_t*>(&value), sizeof(T));
}

template<typename T> T read(std::string_view& in)
{
	T value{};
	decode_base64(in, reinterpret_cast<uint8_t*>(&value), sizeof(T));
	return value;
}

constexpr const char* filter_modes[] = {"Low", "Band", "High", "Notch"};
constexpr const char* filter_slopes[] = {"12 dB", "24 dB"};

// clang-format off
constexpr FxParamInfo filter_params[] = {
	{"Mode",      "MODE",  0.0f,  3.0f,     0.0f,    FxScale::STEPPED, "",   filter_modes,  4, false},
	{"Cutoff",    "FREQ",  20.0f, 20000.0f, 1000.0f, FxScale::LOG,     "Hz", nullptr,       0, true},
	{"Resonance", "RES",   0.0f,  1.0f,     0.2f,    FxScale::LINEAR,  "",   nullptr,       0, true},
	{"Slope",     "SLOPE", 0.0f,  1.0f,     0.0f,    FxScale::STEPPED, "",   filter_slopes, 2, false},
	{"Drive",     "DRIVE", 0.0f,  1.0f,     0.0f,    FxScale::LINEAR,  "",   nullptr,       0, true},
};
// clang-format on

constexpr const char* distortion_types[] = {"Soft", "Hard", "Fold", "Asym"};
constexpr const char* oversampling_choices[] = {"Off", "2x", "4x"};

// clang-format off
constexpr FxParamInfo eq_params[] = {
	{"Low shelf frequency",  "LOW",   20.0f,   1000.0f,  100.0f,  FxScale::LOG,    "Hz", nullptr, 0, true},
	{"Low shelf gain",       "L GAIN",  -18.0f,  18.0f,    0.0f,    FxScale::LINEAR, "dB", nullptr, 0, true},
	{"Mid 1 frequency",      "MID1",  100.0f,  8000.0f,  500.0f,  FxScale::LOG,    "Hz", nullptr, 0, true},
	{"Mid 1 gain",           "M1 GAIN",  -18.0f,  18.0f,    0.0f,    FxScale::LINEAR, "dB", nullptr, 0, true},
	{"Mid 1 width (Q)",      "M1 Q",     0.2f,    10.0f,    1.0f,    FxScale::LOG,    "",   nullptr, 0, true},
	{"Mid 2 frequency",      "MID2",  200.0f,  16000.0f, 3000.0f, FxScale::LOG,    "Hz", nullptr, 0, true},
	{"Mid 2 gain",           "M2 GAIN",  -18.0f,  18.0f,    0.0f,    FxScale::LINEAR, "dB", nullptr, 0, true},
	{"Mid 2 width (Q)",      "M2 Q",     0.2f,    10.0f,    1.0f,    FxScale::LOG,    "",   nullptr, 0, true},
	{"High shelf frequency", "HIGH",  1000.0f, 20000.0f, 8000.0f, FxScale::LOG,    "Hz", nullptr, 0, true},
	{"High shelf gain",      "H GAIN",  -18.0f,  18.0f,    0.0f,    FxScale::LINEAR, "dB", nullptr, 0, true},
	{"Output",               "OUT",   -18.0f,  18.0f,    0.0f,    FxScale::LINEAR, "dB", nullptr, 0, true},
};

constexpr FxParamInfo distortion_params[] = {
	{"Drive",  "DRIVE", 0.0f,   40.0f,    12.0f,   FxScale::LINEAR,  "dB", nullptr,          0, true},
	{"Bias",   "BIAS",  -1.0f,  1.0f,     0.0f,    FxScale::LINEAR,  "",   nullptr,          0, true},
	{"Tone",   "TONE",  200.0f, 20000.0f, 8000.0f, FxScale::LOG,     "Hz", nullptr,          0, true},
	{"Output", "OUT",   -24.0f, 12.0f,    0.0f,    FxScale::LINEAR,  "dB", nullptr,          0, true},
	{"Mix",    "MIX",   0.0f,   1.0f,     1.0f,    FxScale::LINEAR,  "",   nullptr,          0, true},
	{"Shape",  "SHAPE", 0.0f,   3.0f,     0.0f,    FxScale::STEPPED, "",   distortion_types, 4, false},
	{"Oversampling (fewer aliasing artifacts, a little latency)", "OVERSMP", 0.0f, 2.0f, 1.0f, FxScale::STEPPED, "", oversampling_choices, 3, false},
};
// clang-format on

constexpr const char* echo_divisions[] =
	{"1/16", "1/8T", "1/8", "1/8.", "1/4", "1/4.", "1/2", "1/1"};
constexpr const char* off_on[] = {"Off", "On"};

// clang-format off
constexpr FxParamInfo echo_params[] = {
	{"Time",          "TIME",   1.0f,    2000.0f,  350.0f,  FxScale::LOG,     "ms", nullptr,        0, true},
	{"Feedback",      "FDBK",   0.0f,    0.95f,    0.4f,    FxScale::LINEAR,  "",   nullptr,        0, true},
	{"Tone (low pass of the repeats)", "TONE", 500.0f, 20000.0f, 6000.0f, FxScale::LOG, "Hz", nullptr, 0, true},
	{"Low cut of the repeats", "LOCUT", 20.0f, 2000.0f, 80.0f,  FxScale::LOG,     "Hz", nullptr,        0, true},
	{"Mix",           "MIX",    0.0f,    1.0f,     0.3f,    FxScale::LINEAR,  "",   nullptr,        0, true},
	{"Ping pong",     "PING PONG", 0.0f, 1.0f,     0.0f,    FxScale::STEPPED, "",   off_on,         2, false},
	{"Sync to tempo", "SYNC",   0.0f,    1.0f,     0.0f,    FxScale::STEPPED, "",   off_on,         2, false},
	{"Note length",   "NOTE",   0.0f,    7.0f,     4.0f,    FxScale::STEPPED, "",   echo_divisions, 8, false},
};

constexpr FxParamInfo reverb_params[] = {
	{"Size",      "SIZE",  0.0f,   1.0f,     0.5f,    FxScale::LINEAR, "",   nullptr, 0, true},
	{"Decay time", "DECAY", 0.2f,  20.0f,    2.0f,    FxScale::LOG,    "s",  nullptr, 0, true},
	{"Damping (high cut of the tail)", "DAMP", 1000.0f, 20000.0f, 8000.0f, FxScale::LOG, "Hz", nullptr, 0, true},
	{"Pre-delay", "PRE",   0.0f,   200.0f,   10.0f,   FxScale::LINEAR, "ms", nullptr, 0, true},
	{"Width",     "WIDTH", 0.0f,   1.0f,     1.0f,    FxScale::LINEAR, "",   nullptr, 0, true},
	{"Modulation", "MOD",  0.0f,   1.0f,     0.3f,    FxScale::LINEAR, "",   nullptr, 0, true},
	{"Mix",       "MIX",   0.0f,   1.0f,     0.3f,    FxScale::LINEAR, "",   nullptr, 0, true},
};

constexpr const char* chorus_voices[] = {"1", "2", "3", "4"};

constexpr FxParamInfo chorus_params[] = {
	{"Rate",   "RATE",   0.05f, 10.0f, 0.8f,  FxScale::LOG,     "Hz", nullptr,        0, true},
	{"Depth",  "DEPTH",  0.0f,  1.0f,  0.5f,  FxScale::LINEAR,  "",   nullptr,        0, true},
	{"Delay",  "DELAY",  2.0f,  30.0f, 12.0f, FxScale::LINEAR,  "ms", nullptr,        0, true},
	{"Stereo spread", "SPREAD", 0.0f, 1.0f, 0.5f, FxScale::LINEAR, "", nullptr,       0, true},
	{"Mix",    "MIX",    0.0f,  1.0f,  0.5f,  FxScale::LINEAR,  "",   nullptr,        0, true},
	{"Voices", "VOICES", 0.0f,  3.0f,  1.0f,  FxScale::STEPPED, "",   chorus_voices,  4, false},
};

constexpr const char* phaser_stages[] = {"2", "4", "6", "8", "10", "12"};

constexpr FxParamInfo phaser_params[] = {
	{"Rate",     "RATE",   0.02f,  10.0f,   0.4f,    FxScale::LOG,     "Hz", nullptr,        0, true},
	{"Depth",    "DEPTH",  0.0f,   1.0f,    0.7f,    FxScale::LINEAR,  "",   nullptr,        0, true},
	{"Center frequency", "CENTER", 100.0f, 8000.0f, 1000.0f, FxScale::LOG, "Hz", nullptr,   0, true},
	{"Feedback", "FDBK",   -0.95f, 0.95f,   0.5f,    FxScale::LINEAR,  "",   nullptr,        0, true},
	{"Stereo spread", "SPREAD", 0.0f, 1.0f, 0.5f,    FxScale::LINEAR,  "",   nullptr,        0, true},
	{"Mix",      "MIX",    0.0f,   1.0f,    0.5f,    FxScale::LINEAR,  "",   nullptr,        0, true},
	{"Stages",   "STAGES", 0.0f,   5.0f,    2.0f,    FxScale::STEPPED, "",   phaser_stages,  6, false},
};

constexpr FxParamInfo multiband_params[] = {
	{"Depth (how strongly loud parts are pushed down and quiet parts pulled up)", "DEPTH", 0.0f, 1.0f, 0.5f, FxScale::LINEAR, "", nullptr, 0, true},
	{"Time (scales the attack and release of all bands)", "TIME", 0.2f, 5.0f, 1.0f, FxScale::LOG, "x", nullptr, 0, true},
	{"Low band gain",  "L GAIN", -18.0f, 18.0f, 0.0f, FxScale::LINEAR, "dB", nullptr, 0, true},
	{"Mid band gain",  "M GAIN", -18.0f, 18.0f, 0.0f, FxScale::LINEAR, "dB", nullptr, 0, true},
	{"High band gain", "H GAIN", -18.0f, 18.0f, 0.0f, FxScale::LINEAR, "dB", nullptr, 0, true},
	{"Crossover between the low and the mid band",  "LOW X",  40.0f,   1000.0f,  120.0f,  FxScale::LOG, "Hz", nullptr, 0, true},
	{"Crossover between the mid and the high band", "HIGH X", 1500.0f, 12000.0f, 2500.0f, FxScale::LOG, "Hz", nullptr, 0, true},
	{"Mix", "MIX", 0.0f, 1.0f, 1.0f, FxScale::LINEAR, "", nullptr, 0, true},
};
// clang-format on

constexpr FxTypeInfo type_infos[] = {
	{    "Filter", "FILTER",     std::size(filter_params),     filter_params, -1},
	{		"EQ",     "EQ",         std::size(eq_params),         eq_params, -1},
	{"Distortion",   "DIST", std::size(distortion_params), distortion_params,  4},
	{	  "Echo",   "ECHO",       std::size(echo_params),       echo_params,  4},
	{    "Reverb", "REVERB",     std::size(reverb_params),     reverb_params,  6},
	{    "Chorus", "CHORUS",     std::size(chorus_params),     chorus_params,  4},
	{    "Phaser", "PHASER",     std::size(phaser_params),     phaser_params,  5},
	{"Multiband", "MB COMP", std::size(multiband_params), multiband_params, 7},
};
static_assert(std::size(type_infos) == static_cast<size_t>(FxType::COUNT));

float finite_clamped(const float value,
					 const float min,
					 const float max,
					 const float fallback)
{
	return std::isfinite(value) ? std::clamp(value, min, max) : fallback;
}

} // namespace

const FxTypeInfo& fx_type_info(const FxType type)
{
	const size_t index = static_cast<size_t>(type);
	return type_infos[index < std::size(type_infos) ? index : 0];
}

bool fx_type_available(const FxType type)
{
	return fx_type_info(type).param_count > 0;
}

float fx_param_to_norm(const FxParamInfo& info, const float value)
{
	if (info.max <= info.min)
	{
		return 0.0f;
	}
	const float clamped = std::clamp(value, info.min, info.max);
	if (info.scale == FxScale::LOG && info.min > 0.0f)
	{
		return std::log(clamped / info.min) / std::log(info.max / info.min);
	}
	return (clamped - info.min) / (info.max - info.min);
}

float fx_param_from_norm(const FxParamInfo& info, const float norm)
{
	const float clamped = std::clamp(norm, 0.0f, 1.0f);
	switch (info.scale)
	{
	case FxScale::LOG:
		if (info.min > 0.0f)
		{
			return info.min * std::pow(info.max / info.min, clamped);
		}
		return lerp(info.min, info.max, clamped);
	case FxScale::STEPPED:
		return std::round(lerp(info.min, info.max, clamped));
	default:
		return lerp(info.min, info.max, clamped);
	}
}

FxSlotSettings::FxSlotSettings()
{
	set_type(FxType::FILTER);
}

FxSlotSettings::FxSlotSettings(const FxType slot_type)
{
	set_type(slot_type);
}

void FxSlotSettings::set_type(const FxType new_type)
{
	type = static_cast<size_t>(new_type) < static_cast<size_t>(FxType::COUNT)
			 ? new_type
			 : FxType::FILTER;
	values.fill(0.0f);

	const FxTypeInfo& info = fx_type_info(type);
	for (size_t index = 0; index < info.param_count; index++)
	{
		values[index] = info.params[index].def;
	}
}

std::string FxSlotSettings::encode() const
{
	const FxTypeInfo& info = fx_type_info(type);

	std::string out;
	append<uint8_t>(out, static_cast<uint8_t>(type));
	append<uint8_t>(out, enabled ? 1 : 0);
	append<uint8_t>(out, static_cast<uint8_t>(info.param_count));
	if (info.param_count > 0)
	{
		out += encode_base64(reinterpret_cast<const uint8_t*>(values.data()),
							 info.param_count * sizeof(float));
	}
	return out;
}

void FxSlotSettings::decode(std::string_view& data)
{
	const uint8_t raw_type = read<uint8_t>(data);
	set_type(raw_type < static_cast<uint8_t>(FxType::COUNT)
				 ? static_cast<FxType>(raw_type)
				 : FxType::FILTER);
	enabled = read<uint8_t>(data) != 0;

	// the stored list may be shorter (older version) or longer (newer
	// version) than ours: missing parameters keep their default
	const size_t stored_count =
		std::min<size_t>(read<uint8_t>(data), FMPIRE_FX_MAX_PARAMS);
	std::array<float, FMPIRE_FX_MAX_PARAMS> stored{};
	if (stored_count > 0)
	{
		decode_base64(data,
					  reinterpret_cast<uint8_t*>(stored.data()),
					  stored_count * sizeof(float));
	}

	const FxTypeInfo& info = fx_type_info(type);
	for (size_t index = 0; index < std::min(stored_count, info.param_count);
		 index++)
	{
		const FxParamInfo& param = info.params[index];
		values[index] =
			finite_clamped(stored[index], param.min, param.max, param.def);
		if (param.scale == FxScale::STEPPED)
		{
			values[index] = std::round(values[index]);
		}
	}
}

std::string encode_fx_order(const std::vector<uint8_t>& order)
{
	std::string out;
	append<uint8_t>(out, static_cast<uint8_t>(order.size()));
	if (!order.empty())
	{
		out += encode_base64(order.data(), order.size());
	}
	return out;
}

std::vector<uint8_t> decode_fx_order(std::string_view& data)
{
	const size_t count =
		std::min<size_t>(read<uint8_t>(data), FMPIRE_FX_MAX_SLOTS);
	std::vector<uint8_t> order(count);
	if (count > 0)
	{
		decode_base64(data, order.data(), count);
	}
	return order;
}

std::string encode_fx_id(const uint8_t id)
{
	std::string out;
	append<uint8_t>(out, id);
	return out;
}

uint8_t decode_fx_id(std::string_view& data)
{
	return read<uint8_t>(data);
}

} // namespace fmpire
