module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <vector>

#include <string>

#include <cmath>
#include <limits>

#include <cstdint>

#include <array>

#include <variant>

#include <string_view>

#include <span>

#include <bit>
#endif

module fyuu_engine:script_animation;
#if defined(__cpp_lib_modules)
import std;
#endif

import :script_values;

namespace {
	static_assert(sizeof(float) == 4);
	static_assert(std::numeric_limits<float>::is_iec559);
	static_assert(std::numeric_limits<float>::digits == 24);
	static_assert(std::numeric_limits<float>::max_exponent == 128);
	static_assert(std::numeric_limits<unsigned char>::digits == 8);

	/** @brief Reports the exact operation and malformed data location. */
	[[noreturn]] void InvalidAnimation(
	    std::string_view operation,
	    std::string_view context,
	    std::string_view reason
	) {
		throw std::invalid_argument{
		    std::string{operation} + ": " + std::string{context} + ": " + std::string{reason}
		};
	}

	/** @brief Requires exactly the declared unique string-keyed fields. */
	template <std::size_t FieldCount>
	std::span<fyuu_engine::ScriptTableEntry const> ReadRecord(
	    fyuu_engine::Value const& input,
	    std::array<std::string_view, FieldCount> const& fields,
	    std::string_view operation,
	    std::string_view context
	) {
		auto const* record = input.GetIf<std::vector<fyuu_engine::ScriptTableEntry>>();
		if (record == nullptr) {
			InvalidAnimation(operation, context, "expected a string-keyed record");
		}

		std::array<bool, FieldCount> seen{};
		for (auto const& entry : *record) {
			auto const* key = std::get_if<std::string>(&entry.key);
			if (key == nullptr) {
				InvalidAnimation(operation, context, "record keys must be strings");
			}

			std::size_t field = 0;
			while (field < fields.size() && std::string_view{*key} != fields[field]) {
				++field;
			}
			if (field == fields.size()) {
				InvalidAnimation(operation, context, "unexpected field '" + *key + "'");
			}
			if (seen[field]) {
				InvalidAnimation(operation, context, "duplicate field '" + *key + "'");
			}
			seen[field] = true;
		}

		for (std::size_t field = 0; field < fields.size(); ++field) {
			if (!seen[field]) {
				InvalidAnimation(
				    operation,
				    context,
				    "missing field '" + std::string{fields[field]} + "'"
				);
			}
		}

		return {record->data(), record->size()};
	}

	/** @brief Retrieves a required field without supplying defaults. */
	fyuu_engine::Value const& ReadField(
	    std::span<fyuu_engine::ScriptTableEntry const> record,
	    std::string_view field,
	    std::string_view operation,
	    std::string_view context
	) {
		for (auto const& entry : record) {
			auto const* key = std::get_if<std::string>(&entry.key);
			if (key != nullptr && std::string_view{*key} == field) {
				return entry.value;
			}
		}
		InvalidAnimation(operation, context, "missing field '" + std::string{field} + "'");
	}

	/** @brief Requires an explicit array rather than an integer-keyed record. */
	std::span<fyuu_engine::Value const> ReadArray(
	    fyuu_engine::Value const& input,
	    std::string_view operation,
	    std::string_view context
	) {
		auto const* array = input.GetIf<std::vector<fyuu_engine::Value>>();
		if (array == nullptr) {
			InvalidAnimation(operation, context, "expected an explicit array");
		}
		return {array->data(), array->size()};
	}

	/** @brief Requires an integer alternative without coercing doubles or bools. */
	std::int64_t ReadInteger(
	    fyuu_engine::Value const& input,
	    std::string_view operation,
	    std::string_view context
	) {
		auto const* integer = input.GetIf<std::int64_t>();
		if (integer == nullptr) {
			InvalidAnimation(operation, context, "expected an integer");
		}
		return *integer;
	}

	/** @brief Reads a finite numeric value without string or bool coercion. */
	double ReadNumber(
	    fyuu_engine::Value const& input,
	    std::string_view operation,
	    std::string_view context
	) {
		double result{};
		if (auto const* real = input.GetIf<double>()) {
			result = *real;
		} else if (auto const* integer = input.GetIf<std::int64_t>()) {
			result = static_cast<double>(*integer);
		} else {
			InvalidAnimation(operation, context, "expected a number");
		}

		if (!std::isfinite(result)) {
			InvalidAnimation(operation, context, "number must be finite");
		}
		return result;
	}

	/** @brief Converts only finite values within the finite float32 range. */
	float ToFloat32(double value, std::string_view operation, std::string_view context) {
		double const maximum = static_cast<double>(std::numeric_limits<float>::max());
		if (!std::isfinite(value) || value < -maximum || value > maximum) {
			InvalidAnimation(operation, context, "number must fit the finite float32 range");
		}

		float const result = static_cast<float>(value);
		if (!std::isfinite(result)) {
			InvalidAnimation(operation, context, "float32 conversion is not finite");
		}
		return result;
	}

	/** @brief Reads exactly Count numeric components into float32 storage. */
	template <std::size_t Count>
	std::array<float, Count> ReadFloatArray(
	    fyuu_engine::Value const& input,
	    std::string_view operation,
	    std::string_view context
	) {
		auto const values = ReadArray(input, operation, context);
		if (values.size() != Count) {
			InvalidAnimation(
			    operation,
			    context,
			    "expected exactly " + std::to_string(Count) + " components"
			);
		}

		std::array<float, Count> result{};
		for (std::size_t component = 0; component < Count; ++component) {
			std::string const component_context =
			    std::string{context} + "[" + std::to_string(component) + "]";
			result[component] = ToFloat32(
			    ReadNumber(values[component], operation, component_context),
			    operation,
			    component_context
			);
		}
		return result;
	}

	/** @brief Validates xyzw quaternion length before and after float32 conversion. */
	std::array<float, 4> ReadRotation(
	    fyuu_engine::Value const& input,
	    std::string_view operation,
	    std::string_view context
	) {
		auto const values = ReadArray(input, operation, context);
		if (values.size() != 4) {
			InvalidAnimation(operation, context, "expected exactly four xyzw components");
		}

		std::array<float, 4> result{};
		double source_length_squared{};
		double packed_length_squared{};
		for (std::size_t component = 0; component < 4; ++component) {
			std::string const component_context =
			    std::string{context} + "[" + std::to_string(component) + "]";
			double const source = ReadNumber(values[component], operation, component_context);
			result[component] = ToFloat32(source, operation, component_context);

			source_length_squared += source * source;
			double const packed = static_cast<double>(result[component]);
			packed_length_squared += packed * packed;
		}

		if (std::abs(source_length_squared - 1.0) > 1e-3) {
			InvalidAnimation(operation, context, "quaternion squared-length error exceeds 0.001");
		}
		if (std::abs(packed_length_squared - 1.0) > 1e-3) {
			InvalidAnimation(
			    operation,
			    context,
			    "float32 quaternion squared-length error exceeds 0.001"
			);
		}
		return result;
	}

	/** @brief Reads all required TRS fields into position, xyzw rotation and scale order. */
	std::array<float, 10> ReadTransform(
	    std::span<fyuu_engine::ScriptTableEntry const> record,
	    std::string_view operation,
	    std::string_view context
	) {
		auto const position = ReadFloatArray<3>(
		    ReadField(record, "position", operation, context),
		    operation,
		    std::string{context} + ".position"
		);
		auto const rotation = ReadRotation(
		    ReadField(record, "rotation", operation, context),
		    operation,
		    std::string{context} + ".rotation"
		);
		auto const scale = ReadFloatArray<3>(
		    ReadField(record, "scale", operation, context),
		    operation,
		    std::string{context} + ".scale"
		);

		return {
		    position[0],
		    position[1],
		    position[2],
		    rotation[0],
		    rotation[1],
		    rotation[2],
		    rotation[3],
		    scale[0],
		    scale[1],
		    scale[2]
		};
	}

	/** @brief Requires a finite row-major affine matrix before and after conversion. */
	std::array<float, 16> ReadAffineMatrix(
	    fyuu_engine::Value const& input,
	    std::string_view operation,
	    std::string_view context
	) {
		auto const values = ReadArray(input, operation, context);
		if (values.size() != 16) {
			InvalidAnimation(operation, context, "expected exactly sixteen matrix elements");
		}

		std::array<float, 16> result{};
		for (std::size_t element = 0; element < result.size(); ++element) {
			std::string const element_context =
			    std::string{context} + "[" + std::to_string(element) + "]";
			double const source = ReadNumber(values[element], operation, element_context);
			if (element >= 12) {
				double const required = element == 15 ? 1.0 : 0.0;
				if (source != required) {
					InvalidAnimation(
					    operation,
					    element_context,
					    "affine last row must be 0, 0, 0, 1"
					);
				}
			}
			result[element] = ToFloat32(source, operation, element_context);
		}

		if (result[12] != 0.0f || result[13] != 0.0f || result[14] != 0.0f || result[15] != 1.0f) {
			InvalidAnimation(operation, context, "float32 affine last row must be 0, 0, 0, 1");
		}
		return result;
	}

	/** @brief Validates UTF-8 scalar encoding and rejects embedded NUL bytes. */
	void ValidateName(std::string_view name, std::string_view operation, std::string_view context) {
		std::size_t offset = 0;
		while (offset < name.size()) {
			auto const leading = static_cast<unsigned char>(name[offset]);
			if (leading == 0) {
				InvalidAnimation(operation, context, "name must not contain NUL");
			}
			if (leading < 0x80) {
				++offset;
				continue;
			}

			std::size_t width{};
			std::uint32_t code_point{};
			std::uint32_t minimum{};
			if (leading >= 0xc2 && leading <= 0xdf) {
				width = 2;
				code_point = leading & 0x1fu;
				minimum = 0x80u;
			} else if (leading >= 0xe0 && leading <= 0xef) {
				width = 3;
				code_point = leading & 0x0fu;
				minimum = 0x800u;
			} else if (leading >= 0xf0 && leading <= 0xf4) {
				width = 4;
				code_point = leading & 0x07u;
				minimum = 0x10000u;
			} else {
				InvalidAnimation(operation, context, "name is not valid UTF-8");
			}

			if (name.size() - offset < width) {
				InvalidAnimation(operation, context, "name contains truncated UTF-8");
			}
			for (std::size_t byte = 1; byte < width; ++byte) {
				auto const continuation = static_cast<unsigned char>(name[offset + byte]);
				if ((continuation & 0xc0u) != 0x80u) {
					InvalidAnimation(operation, context, "name is not valid UTF-8");
				}
				code_point = (code_point << 6) | (continuation & 0x3fu);
			}

			if (code_point < minimum || code_point > 0x10ffffu ||
			    (code_point >= 0xd800u && code_point <= 0xdfffu)) {
				InvalidAnimation(
				    operation,
				    context,
				    "name contains an invalid UTF-8 scalar encoding"
				);
			}
			offset += width;
		}
	}

	/** @brief Checks multiplication and string capacity before allocating packed data. */
	std::size_t CheckedByteCount(
	    std::size_t count,
	    std::size_t stride,
	    std::string_view operation,
	    std::string_view field
	) {
		if (count > std::string{}.max_size() / stride) {
			throw std::length_error{
			    std::string{operation} + ": " + std::string{field} + ": packed byte count overflows"
			};
		}
		return count * stride;
	}

	/** @brief Encodes one uint32 independently of host byte order. */
	std::array<char, 4> EncodeWord(std::uint32_t value) {
		std::array<char, 4> result{};
		for (std::size_t byte = 0; byte < result.size(); ++byte) {
			result[byte] = std::bit_cast<char>(static_cast<unsigned char>(value >> (byte * 8)));
		}
		return result;
	}

	/** @brief Encodes validated float32 values as a tightly packed LE record. */
	template <std::size_t Count>
	std::array<char, Count * 4> EncodeFloats(std::array<float, Count> const& values) {
		std::array<char, Count * 4> result{};
		for (std::size_t component = 0; component < Count; ++component) {
			auto const word = EncodeWord(std::bit_cast<std::uint32_t>(values[component]));
			for (std::size_t byte = 0; byte < word.size(); ++byte) {
				result[component * 4 + byte] = word[byte];
			}
		}
		return result;
	}
} // namespace

namespace fyuu_engine::scripting {
	/** @brief Validates and packs a parent-before-child skeleton without reordering.
     * @throws std::invalid_argument For malformed records or invalid skeleton values.
     * @throws std::length_error If a packed stream exceeds string capacity.
     */
	Value PrepareSkeleton(std::span<Value const> joints) {
		constexpr std::string_view operation{"animation.PrepareSkeleton"};
		if (joints.empty() || joints.size() > 1024) {
			InvalidAnimation(operation, "joints", "joint count must be between 1 and 1024");
		}

		std::size_t const parent_bytes = CheckedByteCount(joints.size(), 4, operation, "parents");
		std::size_t const pose_bytes = CheckedByteCount(joints.size(), 40, operation, "rest_pose");
		std::size_t const matrix_bytes =
		    CheckedByteCount(joints.size(), 64, operation, "inverse_bind_matrices");

		std::vector<Value> names;
		names.reserve(joints.size());
		std::string parents;
		std::string rest_pose;
		std::string inverse_bind_matrices;
		parents.reserve(parent_bytes);
		rest_pose.reserve(pose_bytes);
		inverse_bind_matrices.reserve(matrix_bytes);

		for (std::size_t joint = 0; joint < joints.size(); ++joint) {
			std::string const context = "joints[" + std::to_string(joint) + "]";
			auto const record = ReadRecord(
			    joints[joint],
			    std::array<std::string_view, 4>{
			        "name",
			        "parent",
			        "rest_pose",
			        "inverse_bind_matrix"
			    },
			    operation,
			    context
			);

			auto const& name_value = ReadField(record, "name", operation, context);
			auto const* name = name_value.GetIf<std::string>();
			if (name == nullptr) {
				InvalidAnimation(operation, context + ".name", "expected a string");
			}
			ValidateName(*name, operation, context + ".name");

			std::int64_t const parent = ReadInteger(
			    ReadField(record, "parent", operation, context),
			    operation,
			    context + ".parent"
			);
			if (parent < -1 || parent >= static_cast<std::int64_t>(joint)) {
				InvalidAnimation(
				    operation,
				    context + ".parent",
				    "parent must be -1 or an earlier zero-based joint index"
				);
			}

			std::string const pose_context = context + ".rest_pose";
			auto const pose_record = ReadRecord(
			    ReadField(record, "rest_pose", operation, context),
			    std::array<std::string_view, 3>{"position", "rotation", "scale"},
			    operation,
			    pose_context
			);
			auto const pose = ReadTransform(pose_record, operation, pose_context);

			auto const matrix = ReadAffineMatrix(
			    ReadField(record, "inverse_bind_matrix", operation, context),
			    operation,
			    context + ".inverse_bind_matrix"
			);

			names.push_back(Value{std::string{*name}});
			auto const encoded_parent = EncodeWord(static_cast<std::uint32_t>(parent));
			auto const encoded_pose = EncodeFloats(pose);
			auto const encoded_matrix = EncodeFloats(matrix);
			parents.append(encoded_parent.data(), encoded_parent.size());
			rest_pose.append(encoded_pose.data(), encoded_pose.size());
			inverse_bind_matrices.append(encoded_matrix.data(), encoded_matrix.size());
		}

		std::vector<ScriptTableEntry> result;
		result.reserve(5);
		result.push_back(
		    {std::string{"joint_count"}, Value{static_cast<std::int64_t>(joints.size())}}
		);
		result.push_back({std::string{"names"}, Value{std::move(names)}});
		result.push_back({std::string{"parents"}, Value{std::move(parents)}});
		result.push_back({std::string{"rest_pose"}, Value{std::move(rest_pose)}});
		result.push_back(
		    {std::string{"inverse_bind_matrices"}, Value{std::move(inverse_bind_matrices)}}
		);
		return Value{std::move(result)};
	}

	/** @brief Packs complete local TRS keys with uint32 key-record prefix offsets.
     * @note Empty tracks remain empty; no identity keys are inserted.
     * @throws std::invalid_argument For invalid times, transforms or record schemas.
     * @throws std::length_error For prefix-offset or packed-byte overflow.
     */
	Value PrepareClip(double duration, std::span<Value const> tracks) {
		constexpr std::string_view operation{"animation.PrepareClip"};
		if (!std::isfinite(duration) || !(duration > 0.0)) {
			InvalidAnimation(operation, "duration", "duration must be finite and positive");
		}
		float const packed_duration = ToFloat32(duration, operation, "duration");
		if (!(packed_duration > 0.0f)) {
			InvalidAnimation(
			    operation,
			    "duration",
			    "duration must remain positive after float32 conversion"
			);
		}
		if (tracks.empty() || tracks.size() > 1024) {
			InvalidAnimation(operation, "tracks", "track count must be between 1 and 1024");
		}

		std::uint32_t total_keys{};
		for (std::size_t track = 0; track < tracks.size(); ++track) {
			std::string const context = "tracks[" + std::to_string(track) + "]";
			auto const keys = ReadArray(tracks[track], operation, context);
			std::uint32_t const remaining = std::numeric_limits<std::uint32_t>::max() - total_keys;
			if (keys.size() > remaining) {
				throw std::length_error{
				    std::string{operation} + ": key-record prefix offsets exceed uint32"
				};
			}
			total_keys += static_cast<std::uint32_t>(keys.size());
		}

		std::size_t const offset_bytes =
		    CheckedByteCount(tracks.size() + 1, 4, operation, "key_offsets");
		std::size_t const key_bytes =
		    CheckedByteCount(static_cast<std::size_t>(total_keys), 44, operation, "keys");

		std::string key_offsets;
		std::string packed_keys;
		key_offsets.reserve(offset_bytes);
		packed_keys.reserve(key_bytes);

		auto const first_offset = EncodeWord(0);
		key_offsets.append(first_offset.data(), first_offset.size());
		std::uint32_t offset{};

		for (std::size_t track = 0; track < tracks.size(); ++track) {
			std::string const track_context = "tracks[" + std::to_string(track) + "]";
			auto const keys = ReadArray(tracks[track], operation, track_context);
			double previous_time{};
			float previous_packed_time{};

			for (std::size_t key = 0; key < keys.size(); ++key) {
				std::string const context = track_context + "[" + std::to_string(key) + "]";
				auto const record = ReadRecord(
				    keys[key],
				    std::array<std::string_view, 4>{"time", "position", "rotation", "scale"},
				    operation,
				    context
				);

				double const time = ReadNumber(
				    ReadField(record, "time", operation, context),
				    operation,
				    context + ".time"
				);
				if (time < 0.0 || time > duration) {
					InvalidAnimation(
					    operation,
					    context + ".time",
					    "time must be within [0, duration]"
					);
				}
				if (key != 0 && !(time > previous_time)) {
					InvalidAnimation(
					    operation,
					    context + ".time",
					    "key times must be strictly increasing"
					);
				}

				float const packed_time = ToFloat32(time, operation, context + ".time");
				if (packed_time < 0.0f || packed_time > packed_duration) {
					InvalidAnimation(
					    operation,
					    context + ".time",
					    "float32 time must be within the float32 clip range"
					);
				}
				if (key != 0 && !(packed_time > previous_packed_time)) {
					InvalidAnimation(
					    operation,
					    context + ".time",
					    "key times must remain strictly increasing "
					    "after float32 conversion"
					);
				}

				auto const transform = ReadTransform(record, operation, context);
				std::array<float, 11> const packed_record{
				    packed_time,
				    transform[0],
				    transform[1],
				    transform[2],
				    transform[3],
				    transform[4],
				    transform[5],
				    transform[6],
				    transform[7],
				    transform[8],
				    transform[9]
				};
				auto const encoded = EncodeFloats(packed_record);
				packed_keys.append(encoded.data(), encoded.size());

				previous_time = time;
				previous_packed_time = packed_time;
			}

			offset += static_cast<std::uint32_t>(keys.size());
			auto const encoded_offset = EncodeWord(offset);
			key_offsets.append(encoded_offset.data(), encoded_offset.size());
		}

		std::vector<ScriptTableEntry> result;
		result.reserve(4);
		result.push_back(
		    {std::string{"joint_count"}, Value{static_cast<std::int64_t>(tracks.size())}}
		);
		result.push_back(
		    {std::string{"duration"}, Value{static_cast<double>(packed_duration)}}
		);
		result.push_back({std::string{"key_offsets"}, Value{std::move(key_offsets)}});
		result.push_back({std::string{"keys"}, Value{std::move(packed_keys)}});
		return Value{std::move(result)};
	}

	/** @brief Packs exactly four validated influences per source vertex.
     * @note Joint order and weights are preserved without normalization or merging.
     * @throws std::invalid_argument For invalid counts, fields, indices or weights.
     * @throws std::length_error If either packed stream exceeds string capacity.
     */
	Value PrepareSkinning(std::int64_t joint_count, std::span<Value const> influences) {
		constexpr std::string_view operation{"animation.PrepareSkinning"};
		if (joint_count < 1 || joint_count > 1024) {
			InvalidAnimation(operation, "joint_count", "joint count must be between 1 and 1024");
		}
		if (influences.empty()) {
			InvalidAnimation(
			    operation,
			    "influences",
			    "at least one source-vertex influence record is required"
			);
		}

		std::size_t const byte_count =
		    CheckedByteCount(influences.size(), 16, operation, "influence streams");
		std::string joint_indices;
		std::string joint_weights;
		joint_indices.reserve(byte_count);
		joint_weights.reserve(byte_count);

		for (std::size_t vertex = 0; vertex < influences.size(); ++vertex) {
			std::string const context = "influences[" + std::to_string(vertex) + "]";
			auto const record = ReadRecord(
			    influences[vertex],
			    std::array<std::string_view, 2>{"joints", "weights"},
			    operation,
			    context
			);
			auto const joints = ReadArray(
			    ReadField(record, "joints", operation, context),
			    operation,
			    context + ".joints"
			);
			auto const weights = ReadArray(
			    ReadField(record, "weights", operation, context),
			    operation,
			    context + ".weights"
			);
			if (joints.size() != 4 || weights.size() != 4) {
				InvalidAnimation(
				    operation,
				    context,
				    "joints and weights must each contain exactly four items"
				);
			}

			std::array<std::uint32_t, 4> packed_joints{};
			std::array<float, 4> packed_weights{};
			double source_weight_sum{};
			double packed_weight_sum{};

			for (std::size_t influence = 0; influence < 4; ++influence) {
				std::string const joint_context =
				    context + ".joints[" + std::to_string(influence) + "]";
				std::int64_t const joint = ReadInteger(joints[influence], operation, joint_context);
				if (joint < 0 || joint >= joint_count) {
					InvalidAnimation(
					    operation,
					    joint_context,
					    "joint index must be within [0, joint_count)"
					);
				}
				packed_joints[influence] = static_cast<std::uint32_t>(joint);

				std::string const weight_context =
				    context + ".weights[" + std::to_string(influence) + "]";
				double const weight = ReadNumber(weights[influence], operation, weight_context);
				if (weight < 0.0) {
					InvalidAnimation(operation, weight_context, "weight must be nonnegative");
				}

				packed_weights[influence] = ToFloat32(weight, operation, weight_context);
				if (packed_weights[influence] < 0.0f) {
					InvalidAnimation(
					    operation,
					    weight_context,
					    "float32 weight must be nonnegative"
					);
				}

				source_weight_sum += weight;
				packed_weight_sum += static_cast<double>(packed_weights[influence]);
			}

			if (std::abs(source_weight_sum - 1.0) > 1e-3) {
				InvalidAnimation(operation, context + ".weights", "weight sum error exceeds 0.001");
			}
			if (std::abs(packed_weight_sum - 1.0) > 1e-3) {
				InvalidAnimation(
				    operation,
				    context + ".weights",
				    "float32 weight sum error exceeds 0.001"
				);
			}

			for (auto const joint : packed_joints) {
				auto const encoded = EncodeWord(joint);
				joint_indices.append(encoded.data(), encoded.size());
			}
			auto const encoded_weights = EncodeFloats(packed_weights);
			joint_weights.append(encoded_weights.data(), encoded_weights.size());
		}

		std::vector<ScriptTableEntry> result;
		result.reserve(2);
		result.push_back({std::string{"joint_indices"}, Value{std::move(joint_indices)}});
		result.push_back({std::string{"joint_weights"}, Value{std::move(joint_weights)}});
		return Value{std::move(result)};
	}
} // namespace fyuu_engine::scripting
