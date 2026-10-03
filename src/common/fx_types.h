#ifndef FX_TYPES_H_INCLUDED
#define FX_TYPES_H_INCLUDED

#include "defines.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace fmpire
{

// The kinds of effect a slot of the effect chain can hold. The values are
// stored in saved states, so only ever append.
enum class FxType : uint8_t
{
	FILTER,
	EQ,
	DISTORTION,
	ECHO,
	REVERB,
	CHORUS,
	PHASER,
	MULTIBAND,
	COUNT,
};

enum class FxScale : uint8_t
{
	LINEAR,
	LOG,
	// the value is the index of one of the choices
	STEPPED,
};

// Describes one parameter of an effect. The UI builds its knobs from this and
// the DSP uses the same ranges, so both sides always agree. Values are stored
// and sent as the actual value in the parameter's unit; the knobs work on the
// normalized 0..1 value, see fx_param_to_norm/fx_param_from_norm.
struct FxParamInfo
{
	const char* name;
	const char* label;
	float min;
	float max;
	float def;
	FxScale scale;
	const char* unit;
	// for FxScale::STEPPED: the names of the values min..max (steps of 1)
	const char* const* choices;
	size_t choice_count;
	bool modulatable;
};

struct FxTypeInfo
{
	const char* name;
	const char* short_name;
	size_t param_count;
	const FxParamInfo* params;
	// index of the parameter that blends dry and wet signal (applied by the
	// instance, not the effect itself), or -1 if the effect has none
	int mix_param;
};

// Effects that have no parameters yet are not implemented (see
// fx_type_available).
const FxTypeInfo& fx_type_info(const FxType type);

// Whether the DSP has an implementation of the effect.
bool fx_type_available(const FxType type);

float fx_param_to_norm(const FxParamInfo& info, const float value);
float fx_param_from_norm(const FxParamInfo& info, const float norm);

// The settings of one effect slot, as they are saved and sent to the DSP.
struct FxSlotSettings
{
	FxType type = FxType::FILTER;
	bool enabled = true;
	std::array<float, FMPIRE_FX_MAX_PARAMS> values{};

	FxSlotSettings();
	explicit FxSlotSettings(const FxType slot_type);

	// Switches to another effect and resets the parameters to its defaults.
	void set_type(const FxType new_type);

	std::string encode() const;
	void decode(std::string_view& data);
};

// The order of the slots in the chain, as a list of slot ids.
std::string encode_fx_order(const std::vector<uint8_t>& order);
std::vector<uint8_t> decode_fx_order(std::string_view& data);

// A single slot id (as it prefixes the settings of one slot in a state).
std::string encode_fx_id(const uint8_t id);
uint8_t decode_fx_id(std::string_view& data);

} // namespace fmpire

#endif // FX_TYPES_H_INCLUDED
