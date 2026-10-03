#ifndef FMPIRE_GLOBAL_PARAMS_H_INCLUDED
#define FMPIRE_GLOBAL_PARAMS_H_INCLUDED

#include "defines.h"
#include "utils.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace fmpire
{

// The settings of the whole plugin (the global panel). They are part of the
// plugin state, not host parameters: they are automated through the
// modulation system (TargetType::GLOBAL_PARAM, target_object = the enum
// value), so a host can reach them through a macro. Append only, the value is
// stored in routes and the saved state.
enum class GlobalParam : size_t
{
	MASTER_VOLUME,
	PORTAMENTO_ENABLED,
	PORTAMENTO_TIME,
	COUNT
};

constexpr size_t global_param_count = static_cast<size_t>(GlobalParam::COUNT);

// Values are actual ones (dB, seconds, 0/1); the UI knobs work on the
// normalized 0..1 value (global_param_to_norm/from_norm), and so does the
// modulation, which is added to it.
struct GlobalParamInfo
{
	const char* name;
	float min;
	float max;
	float def;
	bool logarithmic;
	bool modulatable;
};

inline const GlobalParamInfo& global_param_info(const GlobalParam param)
{
	static constexpr GlobalParamInfo table[global_param_count] = {
		// at or below the minimum the master volume is silence
		{  "Master volume", -60.0f, 6.0f,  0.0f, false,  true},
		{     "Portamento",   0.0f, 1.0f,  0.0f, false, false},
		// the time a glide takes, whatever the distance
		{"Portamento time",  0.01f, 2.0f, 0.15f,  true,  true},
	};
	return table[std::min(static_cast<size_t>(param), global_param_count - 1)];
}

inline float global_param_clamp(const GlobalParamInfo& info, const float value)
{
	return std::clamp(value, info.min, info.max);
}

inline float global_param_to_norm(const GlobalParamInfo& info,
								  const float value)
{
	const float clamped = global_param_clamp(info, value);
	if (info.logarithmic && info.min > 0.0f)
	{
		return std::log(clamped / info.min) / std::log(info.max / info.min);
	}
	return (clamped - info.min) / (info.max - info.min);
}

inline float global_param_from_norm(const GlobalParamInfo& info,
									const float norm)
{
	const float clamped = std::clamp(norm, 0.0f, 1.0f);
	if (info.logarithmic && info.min > 0.0f)
	{
		return info.min * std::pow(info.max / info.min, clamped);
	}
	return info.min + clamped * (info.max - info.min);
}

// The value of a modulated parameter: the offset is added to the normalized
// value, so it works the same for linear and logarithmic ones.
inline float global_param_modulated(const GlobalParam param,
									const float value,
									const float offset)
{
	const GlobalParamInfo& info = global_param_info(param);
	if (offset == 0.0f || !info.modulatable)
	{
		return value;
	}
	return global_param_from_norm(info,
								  global_param_to_norm(info, value) + offset);
}

// All values; the state format is defined here once for the DSP and the UI.
struct GlobalSettings
{
	std::array<float, global_param_count> values;

	GlobalSettings()
	{
		for (size_t param = 0; param < global_param_count; param++)
		{
			values[param] =
				global_param_info(static_cast<GlobalParam>(param)).def;
		}
	}

	float get(const GlobalParam param) const
	{
		return values[static_cast<size_t>(param)];
	}

	void set(const GlobalParam param, const float value)
	{
		if (std::isfinite(value))
		{
			values[static_cast<size_t>(param)] =
				global_param_clamp(global_param_info(param), value);
		}
	}

	// the number of values first, so a build with more of them can still read
	// the state
	std::string encode() const
	{
		const uint8_t count = static_cast<uint8_t>(global_param_count);
		std::string data = encode_base64(&count, sizeof(count));
		for (const float value : values)
		{
			data += encode_base64(reinterpret_cast<const uint8_t*>(&value),
								  sizeof(value));
		}
		return data;
	}

	void decode(std::string_view& data)
	{
		uint8_t count = 0;
		decode_base64(data, &count, sizeof(count));
		for (size_t param = 0; param < count; param++)
		{
			float value = 0.0f;
			decode_base64(data,
						  reinterpret_cast<uint8_t*>(&value),
						  sizeof(value));
			if (param < global_param_count)
			{
				set(static_cast<GlobalParam>(param), value);
			}
		}
	}
};

} // namespace fmpire

#endif // FMPIRE_GLOBAL_PARAMS_H_INCLUDED
