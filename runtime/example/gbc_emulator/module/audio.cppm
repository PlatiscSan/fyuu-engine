module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>

#include <cstdint>

#include <array>

#include <span>
#endif

export module fyuu_gbc:audio;
import :format;
import :registers;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_gbc {

	/** @brief Clocks the two pulse channels, wave channel and noise channel. */
	class Audio {
		/** @brief Holds a channel's length counter, waveform phase and envelope state. */
		struct Channel {
			unsigned length = 0;
			unsigned phase = 0;
			unsigned timer = 0;
			unsigned volume = 0;
			unsigned envelope_timer = 0;
			bool length_enabled = false;
			bool enabled = false;
		};
		/** @brief Offsets in the APU register array, counting from NR10. */
		enum RegisterOffset : unsigned {
			Sweep = 0,
			Pulse1Length = 1,
			Pulse1FrequencyLow = 3,
			Pulse1Control = 4,
			Pulse2Length = 6,
			Pulse2Control = 9,
			WaveEnable = 10,
			WaveLength = 11,
			WaveVolume = 12,
			WaveControl = 14,
			NoiseLength = 16,
			NoisePolynomial = 18,
			NoiseControl = 19,
			MasterVolume = 20,
			StereoRouting = 21
		};

		static constexpr std::uint8_t s_sweep_read_as_one = 0x80;
		static constexpr std::uint8_t s_pulse_length_read_as_one = 0x3f;
		static constexpr std::uint8_t s_channel_control_read_as_one = 0xbf;
		static constexpr std::uint8_t s_wave_enable_read_as_one = 0x7f;
		static constexpr std::uint8_t s_wave_volume_read_as_one = 0x9f;
		static constexpr std::uint8_t s_status_read_as_one = 0x70;
		static constexpr std::uint8_t s_wave_dac_enable = 0x80;
		static constexpr std::uint8_t s_envelope_dac_mask = 0xf8;
		static constexpr std::uint8_t s_control_non_frequency_bits = 0xf8;
		static constexpr std::uint8_t s_length_enable = 0x40;
		static constexpr std::uint8_t s_channel_trigger = 0x80;
		static constexpr std::uint8_t s_power_enable = 0x80;
		static constexpr unsigned s_left_routing_channel_1 = 0x10;
		static constexpr std::uint16_t s_noise_lfsr_reset = 0x7fff;
		static constexpr unsigned s_noise_short_feedback_index = 6;
		static constexpr unsigned s_noise_short_feedback_bit = 1u << s_noise_short_feedback_index;
		static constexpr std::uint8_t s_boot_master_volume = 0x77;
		static constexpr std::uint8_t s_boot_stereo_routing = 0xf3;
		static constexpr std::uint8_t s_duty_1_of_8 = 0x01;
		static constexpr std::uint8_t s_duty_2_of_8 = 0x81;
		static constexpr std::uint8_t s_duty_4_of_8 = 0x87;
		static constexpr std::uint8_t s_duty_6_of_8 = 0x7e;

		/// @brief Unmapped and write-only bits in NR10–NR52 read as one.
		static constexpr std::array<std::uint8_t, 23> s_read_mask{
		    s_sweep_read_as_one,
		    s_pulse_length_read_as_one,
		    0,
		    s_byte_mask,
		    s_channel_control_read_as_one,
		    s_byte_mask,
		    s_pulse_length_read_as_one,
		    0,
		    s_byte_mask,
		    s_channel_control_read_as_one,
		    s_wave_enable_read_as_one,
		    s_byte_mask,
		    s_wave_volume_read_as_one,
		    s_byte_mask,
		    s_channel_control_read_as_one,
		    s_byte_mask,
		    s_byte_mask,
		    0,
		    0,
		    s_channel_control_read_as_one,
		    0,
		    0,
		    s_status_read_as_one
		};
		static constexpr std::array<std::uint8_t, 4>
		    s_duty{s_duty_1_of_8, s_duty_2_of_8, s_duty_4_of_8, s_duty_6_of_8};
		static constexpr std::array<unsigned, 4>
		    s_length_register{Pulse1Length, Pulse2Length, WaveLength, NoiseLength};
		static constexpr std::array<unsigned, 4>
		    s_control_register{Pulse1Control, Pulse2Control, WaveControl, NoiseControl};
		static constexpr unsigned s_clock_frequency = 4'194'304;

		std::array<std::uint8_t, 23> m_registers{};
		std::array<std::uint8_t, 16> m_wave{};
		std::array<Channel, 4> m_channels{};
		std::array<std::uint8_t, 2048> m_samples{};
		std::size_t m_sample_size = 0;
		/// @brief An integer phase accumulator resamples the base clock to 48 kHz across frames.
		unsigned m_sample_clock = 0, m_frame_step = 0;
		/// @brief Channel 1 uses a sweep shadow frequency. Channel 3 has a brief wave RAM access window.
		unsigned m_sweep_frequency = 0, m_sweep_timer = 0, m_wave_access = 0;
		std::uint8_t m_wave_sample = 0; ///< The byte latched by the last wave RAM fetch.
		std::uint16_t m_noise_bits = s_noise_lfsr_reset;
		bool m_color, m_powered = true, m_sweep_enabled = false, m_sweep_negated = false;

		unsigned Frequency(unsigned index) const {
			auto const control = s_control_register[index];
			return ((m_registers[control] & 7) << 8) | m_registers[control - 1];
		}

		/** @brief Computes the waveform step period in base clock ticks for each channel. */
		unsigned Period(unsigned index) const {
			if (index < 3) {
				return (2048 - Frequency(index)) * (index == 2 ? 2 : 4);
			}
			unsigned const divider = m_registers[NoisePolynomial] & 7;
			return (divider == 0 ? 8 : divider * 16) << (m_registers[NoisePolynomial] >> 4);
		}

		unsigned LengthLimit(unsigned index) const {
			return index == 2 ? 256 : 64;
		}

		std::uint8_t Envelope(unsigned index) const {
			return m_registers[s_control_register[index] - 2];
		}

		/** @brief NR30 enables the wave DAC. The other DACs use the envelope register's high five bits. */
		bool DacEnabled(unsigned index) const {
			return index == 2 ? (m_registers[WaveEnable] & s_wave_dac_enable) != 0 :
			                    (Envelope(index) & s_envelope_dac_mask) != 0;
		}

		unsigned ReadWaveIndex(unsigned requested) const {
			return m_channels[2].enabled ? (m_channels[2].phase >> 1) : requested;
		}

		unsigned SweepNext() {
			unsigned const shift = m_registers[Sweep] & 7;
			unsigned const delta = m_sweep_frequency >> shift;
			if (m_registers[Sweep] & 8) {
				m_sweep_negated = true;
				return m_sweep_frequency - delta;
			}
			return m_sweep_frequency + delta;
		}

		/** @brief Clocks channel 1 sweep and disables it if the frequency exceeds 11 bits. */
		void ClockSweep() {
			if (!m_sweep_enabled || --m_sweep_timer != 0) {
				return;
			}
			unsigned const period = (m_registers[Sweep] >> 4) & 7;
			m_sweep_timer = period == 0 ? 8 : period;
			unsigned const shift = m_registers[Sweep] & 7;
			if (period == 0) {
				return;
			}
			auto const next = SweepNext();
			if (next > 2047) {
				m_channels[0].enabled = false;
				return;
			}
			/// A zero shift still checks overflow and records use of negate mode.
			if (shift == 0) {
				return;
			}
			m_sweep_frequency = next;
			m_registers[Pulse1FrequencyLow] = static_cast<std::uint8_t>(next);
			m_registers[Pulse1Control] = static_cast<std::uint8_t>(
			    (m_registers[Pulse1Control] & s_control_non_frequency_bits) | (next >> 8)
			);
			if (SweepNext() > 2047) {
				m_channels[0].enabled = false;
			}
		}

		/** @brief Applies length-enable edge behavior and reloads a newly triggered channel. */
		void WriteControl(unsigned index, std::uint8_t value) {
			auto& channel = m_channels[index];
			bool const length_enabled = (value & s_length_enable) != 0;
			bool const trigger = (value & s_channel_trigger) != 0;
			bool const skip_length = (m_frame_step & 1) != 0;
			if (!channel.length_enabled && length_enabled && skip_length && channel.length != 0 &&
			    --channel.length == 0 && !trigger) {
				channel.enabled = false;
			}
			channel.length_enabled = length_enabled;
			if (!trigger) {
				return;
			}
			if (index == 2 && !m_color && channel.enabled && channel.timer == 2) {
				/// Retriggering during the DMG sample fetch can overwrite the beginning of wave RAM.
				unsigned const byte = ((channel.phase + 1) & 31) >> 1;
				if (byte < 4) {
					m_wave[0] = m_wave[byte];
				} else {
					unsigned const aligned = byte & ~3u;
					for (unsigned i = 0; i < 4; ++i) {
						m_wave[i] = m_wave[aligned + i];
					}
				}
			}
			channel.enabled = DacEnabled(index);
			if (channel.length == 0) {
				channel.length = LengthLimit(index) - (skip_length && length_enabled ? 1 : 0);
			}
			channel.timer = Period(index);
			if (index == 2) {
				/// The first wave RAM fetch follows the trigger delay and the programmed period.
				channel.timer += 6;
				channel.phase = 0;
				m_wave_access = 0;
			} else {
				auto const envelope = Envelope(index);
				channel.volume = envelope >> 4;
				channel.envelope_timer = (envelope & 7) ? envelope & 7 : 8;
			}
			if (index == 0) {
				m_sweep_frequency = Frequency(0);
				unsigned const period = (m_registers[Sweep] >> 4) & 7;
				m_sweep_timer = period == 0 ? 8 : period;
				m_sweep_enabled = period != 0 || (m_registers[Sweep] & 7);
				m_sweep_negated = false;
				if ((m_registers[Sweep] & 7) && SweepNext() > 2047) {
					channel.enabled = false;
				}
			}
			if (index == 3) {
				m_noise_bits = s_noise_lfsr_reset;
			}
		}

		unsigned Sample(unsigned index) const {
			auto const& channel = m_channels[index];
			if (index < 2) {
				return (s_duty[m_registers[s_length_register[index]] >> 6] &
				        (1u << (7 - channel.phase))) ?
				    channel.volume :
				    0;
			}
			if (index == 3) {
				return (m_noise_bits & 1) ? 0 : channel.volume;
			}
			unsigned const volume = (m_registers[WaveVolume] >> 5) & 3;
			if (volume == 0) {
				return 0;
			}
			return ((m_wave_sample >> ((channel.phase & 1) ? 0 : 4)) & 15) >> (volume - 1);
		}

		/** @brief Mixes the hardware routing and volume controls into unsigned stereo PCM. */
		void OutputSample() {
			if (m_sample_size + s_audio_channels > m_samples.size()) {
				return;
			}
			int left = 0, right = 0;
			for (unsigned index = 0; index < m_channels.size(); ++index) {
				if (!m_channels[index].enabled) {
					continue;
				}
				int const sample = int(Sample(index)) * 2 - 15;
				if (m_registers[StereoRouting] & (s_left_routing_channel_1 << index)) {
					left += sample;
				}
				if (m_registers[StereoRouting] & (1u << index)) {
					right += sample;
				}
			}
			m_samples[m_sample_size++] = static_cast<std::uint8_t>(
			    128 + left * (int((m_registers[MasterVolume] >> 4) & 7) + 1) / 4
			);
			m_samples[m_sample_size++] = static_cast<std::uint8_t>(
			    128 + right * (int(m_registers[MasterVolume] & 7) + 1) / 4
			);
		}

	public:
		explicit Audio(bool color) : m_color(color) {
			m_registers[MasterVolume] = s_boot_master_volume;
			m_registers[StereoRouting] = s_boot_stereo_routing;
		}

		void ClearSamples() {
			m_sample_size = 0;
		}
		std::span<std::uint8_t const> Samples() const {
			return {m_samples.data(), m_sample_size};
		}

		/** @brief Clocks the 512 Hz sequencer on a falling edge of the audio divider. */
		void ClockFrameSequencer() {
			if (!m_powered) {
				return;
			}
			/// Even sequencer steps clock length. Steps 2 and 6 clock sweep. Step 7 clocks envelopes.
			if ((m_frame_step & 1) == 0) {
				for (auto& channel : m_channels) {
					if (channel.length_enabled && channel.length != 0 && --channel.length == 0) {
						channel.enabled = false;
					}
				}
			}
			if (m_frame_step == 2 || m_frame_step == 6) {
				ClockSweep();
			}
			if (m_frame_step == 7) {
				for (unsigned index = 0; index < m_channels.size(); ++index) {
					auto& channel = m_channels[index];
					if (index == 2 || channel.envelope_timer == 0 ||
					    --channel.envelope_timer != 0) {
						continue;
					}
					unsigned const envelope = Envelope(index);
					unsigned const period = envelope & 7;
					channel.envelope_timer = period == 0 ? 8 : period;
					if (period != 0) {
						if ((envelope & 8) && channel.volume < 15) {
							++channel.volume;
						}
						if ((envelope & 8) == 0 && channel.volume > 0) {
							--channel.volume;
						}
					}
				}
			}
			m_frame_step = (m_frame_step + 1) & 7;
		}

		/** @brief Advances waveform timers and emits stereo PCM when the sample phase wraps. */
		void Tick() {
			if (m_wave_access != 0) {
				--m_wave_access;
			}
			for (unsigned index = 0; index < m_channels.size(); ++index) {
				auto& channel = m_channels[index];
				if (!channel.enabled || (channel.timer != 0 && --channel.timer != 0)) {
					continue;
				}
				channel.timer = Period(index);
				if (index < 2) {
					channel.phase = (channel.phase + 1) & 7;
				} else if (index == 2) {
					channel.phase = (channel.phase + 1) & 31;
					m_wave_sample = m_wave[channel.phase >> 1];
					m_wave_access = 2;
				} else {
					/// The LFSR feeds back the XOR of its low bits. Short mode also writes bit six.
					unsigned const feedback = (m_noise_bits ^ (m_noise_bits >> 1)) & 1;
					m_noise_bits =
					    static_cast<std::uint16_t>((m_noise_bits >> 1) | (feedback << 14));
					if (m_registers[NoisePolynomial] & 8) {
						m_noise_bits = static_cast<std::uint16_t>(
						    (m_noise_bits & ~s_noise_short_feedback_bit) |
						    (feedback << s_noise_short_feedback_index)
						);
					}
				}
			}
			m_sample_clock += s_audio_frequency;
			if (m_sample_clock >= s_clock_frequency) {
				m_sample_clock -= s_clock_frequency;
				OutputSample();
			}
		}

		std::uint8_t Read(unsigned address) const {
			if (address >= IORegister::WaveRAM) {
				if (m_channels[2].enabled && !m_color && m_wave_access == 0) {
					return s_unmapped_byte;
				}
				return m_wave[ReadWaveIndex(address - IORegister::WaveRAM)];
			}
			if (address == IORegister::NR26) {
				unsigned state = s_status_read_as_one | (m_powered ? s_power_enable : 0);
				for (unsigned index = 0; index < m_channels.size(); ++index) {
					if (m_channels[index].enabled) {
						state |= 1u << index;
					}
				}
				return static_cast<std::uint8_t>(state);
			}
			auto const index = address - IORegister::NR10;
			return index < m_registers.size() ? m_registers[index] | s_read_mask[index] :
			                                    s_unmapped_byte;
		}

		/** @brief Writes wave RAM and controls APU power, DACs and channel triggers. */
		void Write(unsigned address, std::uint8_t value) {
			if (address >= IORegister::WaveRAM) {
				if (!m_channels[2].enabled || m_color || m_wave_access != 0) {
					m_wave[ReadWaveIndex(address - IORegister::WaveRAM)] = value;
				}
				return;
			}
			if (address == IORegister::NR26) {
				bool const power = (value & s_power_enable) != 0;
				if (m_powered && !power) {
					m_registers.fill(0);
					for (auto& channel : m_channels) {
						unsigned const length = channel.length;
						channel = {};
						channel.length = m_color ? 0 : length;
					}
					m_sweep_enabled = false;
					m_sweep_negated = false;
				}
				if (!m_powered && power) {
					m_frame_step = 0;
					m_wave_sample = 0;
				}
				m_powered = power;
				return;
			}
			unsigned const reg = address - IORegister::NR10;
			if (reg >= m_registers.size()) {
				return;
			}
			for (unsigned index = 0; index < m_channels.size(); ++index) {
				if (reg == s_length_register[index] && (m_powered || !m_color)) {
					auto const limit = LengthLimit(index);
					m_channels[index].length = limit - (value & (limit - 1));
				}
			}
			if (!m_powered) {
				return;
			}
			if (reg == Sweep && m_sweep_negated && (value & 8) == 0) {
				m_channels[0].enabled = false;
			}
			m_registers[reg] = value;
			for (unsigned index = 0; index < m_channels.size(); ++index) {
				if (reg == s_control_register[index]) {
					WriteControl(index, value);
				}
				if (!DacEnabled(index)) {
					m_channels[index].enabled = false;
				}
			}
		}

		std::uint8_t Pcm(unsigned pair) const {
			unsigned const first = pair * 2;
			unsigned const low = m_channels[first].enabled ? Sample(first) : 0;
			unsigned const high = m_channels[first + 1].enabled ? Sample(first + 1) : 0;
			return static_cast<std::uint8_t>(low | (high << 4));
		}
	};
} // namespace fyuu_gbc
