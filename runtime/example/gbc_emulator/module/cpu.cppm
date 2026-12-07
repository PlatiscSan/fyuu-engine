module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <stdexcept>

#include <cstdint>

#include <bit>
#endif

export module fyuu_gbc:cpu;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_gbc {
	/** @brief Executes SM83 instructions against the machine-cycle bus. */
	class CPU {
		/** @brief CPU register snapshot at the handoff from the boot ROM to the cartridge. */
		struct BootRegisters {
			std::uint8_t a; ///< Accumulator value left by the boot ROM.
			std::uint8_t f; ///< Flag register value left by the boot ROM.
			std::uint16_t bc; ///< BC register pair value left by the boot ROM.
			std::uint16_t de; ///< DE register pair value left by the boot ROM.
			std::uint16_t hl; ///< HL register pair value left by the boot ROM.
		};

		static constexpr std::uint8_t s_zero = 0x80; ///< Zero flag bit in F.
		static constexpr std::uint8_t s_subtract = 0x40; ///< Subtract flag bit in F.
		static constexpr std::uint8_t s_half_carry = 0x20; ///< Half-carry flag bit in F.
		static constexpr std::uint8_t s_carry = 0x10; ///< Carry flag bit in F.
		static constexpr std::uint8_t s_flag_mask =
		    s_zero | s_subtract | s_half_carry | s_carry; ///< Mask of visible F bits.
		static constexpr std::uint8_t s_halt_opcode = 0x76; ///< HALT instruction opcode.
		static constexpr std::uint16_t s_first_interrupt_vector = 0x0040; ///< First maskable interrupt vector.
		static constexpr std::uint16_t s_interrupt_vector_stride = 8; ///< Size of each interrupt vector slot.
		static constexpr std::uint16_t s_high_page_base = 0xff00; ///< FF00 I/O page base address.
		static constexpr unsigned s_word_mask = 0xffff; ///< Mask for a 16-bit result.
		static constexpr unsigned s_add_hl_half_carry_mask =
		    0xfff; ///< Mask for the HL half-carry test.
		static constexpr unsigned s_bcd_maximum = 0x99; ///< Maximum packed BCD value.
		static constexpr unsigned s_bcd_tens_adjustment =
		    0x60; ///< High-digit packed BCD correction.

		static constexpr std::uint8_t s_dmg_boot_a = 0x01;
		static constexpr std::uint16_t s_dmg_boot_bc = 0x0013;
		static constexpr std::uint16_t s_dmg_boot_de = 0x00d8;
		static constexpr std::uint16_t s_dmg_boot_hl = 0x014d;
		static constexpr std::uint8_t s_cgb_boot_a = 0x11;
		static constexpr std::uint16_t s_cgb_boot_bc = 0x0000;
		static constexpr std::uint16_t s_cgb_boot_de = 0xff56;
		static constexpr std::uint16_t s_cgb_boot_hl = 0x000d;
		static constexpr std::uint16_t s_boot_stack_pointer = 0xfffe;
		static constexpr std::uint16_t s_cartridge_entry = 0x0100;

		/** @brief Register values left by the DMG boot ROM at the cartridge entry point. */
		static constexpr BootRegisters s_dmg_boot{
		    .a = s_dmg_boot_a,
		    .f = s_zero | s_half_carry | s_carry,
		    .bc = s_dmg_boot_bc,
		    .de = s_dmg_boot_de,
		    .hl = s_dmg_boot_hl
		};
		/** @brief Register values left by the CGB boot ROM at the cartridge entry point. */
		static constexpr BootRegisters s_cgb_boot{
		    .a = s_cgb_boot_a,
		    .f = s_zero,
		    .bc = s_cgb_boot_bc,
		    .de = s_cgb_boot_de,
		    .hl = s_cgb_boot_hl
		};

		/** @brief Stores the eight SM83 registers and the program counters. */
		struct Registers {
			std::uint8_t a; ///< Accumulator.
			std::uint8_t f; ///< Zero, subtract, half-carry and carry flags.
			std::uint8_t b, c; ///< BC register pair.
			std::uint8_t d, e; ///< DE register pair.
			std::uint8_t h, l; ///< HL register pair.
			std::uint16_t sp = s_boot_stack_pointer;
			std::uint16_t pc = s_cartridge_entry;
		};

		/** @brief Stores interrupt state and CPU stop and halt state. */
		struct ControlState {
			unsigned ime_delay = 0;
			bool ime = false;
			bool halted = false;
			bool halt_bug = false;
			bool stopped = false;
		};

		Registers m_registers;
		ControlState m_control;

		explicit CPU(BootRegisters const& boot) :
		    m_registers{
		        .a = boot.a,
		        .f = boot.f,
		        .b = static_cast<std::uint8_t>(boot.bc >> 8),
		        .c = static_cast<std::uint8_t>(boot.bc),
		        .d = static_cast<std::uint8_t>(boot.de >> 8),
		        .e = static_cast<std::uint8_t>(boot.de),
		        .h = static_cast<std::uint8_t>(boot.hl >> 8),
		        .l = static_cast<std::uint8_t>(boot.hl)
		    },
		    m_control{} {
		}

		static std::uint16_t Pair(std::uint8_t high, std::uint8_t low) {
			return static_cast<std::uint16_t>((unsigned(high) << 8) | low);
		}

		/** @brief Resolves the encoded register-pair index to BC, DE, HL or SP. */
		std::uint16_t RegisterPair(unsigned index) const {
			switch (index) {
				case 0:
					return Pair(m_registers.b, m_registers.c);
				case 1:
					return Pair(m_registers.d, m_registers.e);
				case 2:
					return Pair(m_registers.h, m_registers.l);
				default:
					return m_registers.sp;
			}
		}

		void SetRegisterPair(unsigned index, std::uint16_t value) {
			auto const high = static_cast<std::uint8_t>(value >> 8);
			auto const low = static_cast<std::uint8_t>(value);
			switch (index) {
				case 0:
					m_registers.b = high;
					m_registers.c = low;
					break;
				case 1:
					m_registers.d = high;
					m_registers.e = low;
					break;
				case 2:
					m_registers.h = high;
					m_registers.l = low;
					break;
				default:
					m_registers.sp = value;
					break;
			}
		}

		template <typename Bus> std::uint8_t ReadRegister(Bus& bus, unsigned index) {
			switch (index) {
				case 0:
					return m_registers.b;
				case 1:
					return m_registers.c;
				case 2:
					return m_registers.d;
				case 3:
					return m_registers.e;
				case 4:
					return m_registers.h;
				case 5:
					return m_registers.l;
				case 6:
					return bus.Read(Pair(m_registers.h, m_registers.l));
				default:
					return m_registers.a;
			}
		}

		template <typename Bus> void WriteRegister(Bus& bus, unsigned index, std::uint8_t value) {
			switch (index) {
				case 0:
					m_registers.b = value;
					break;
				case 1:
					m_registers.c = value;
					break;
				case 2:
					m_registers.d = value;
					break;
				case 3:
					m_registers.e = value;
					break;
				case 4:
					m_registers.h = value;
					break;
				case 5:
					m_registers.l = value;
					break;
				case 6:
					bus.Write(Pair(m_registers.h, m_registers.l), value);
					break;
				default:
					m_registers.a = value;
					break;
			}
		}

		template <typename Bus> std::uint8_t Fetch(Bus& bus) {
			return bus.Read(m_registers.pc++);
		}

		template <typename Bus> std::uint16_t FetchWord(Bus& bus) {
			auto const low = Fetch(bus);
			return Pair(Fetch(bus), low);
		}

		template <typename Bus> void Push(Bus& bus, std::uint16_t value) {
			bus.Write(--m_registers.sp, static_cast<std::uint8_t>(value >> 8));
			bus.Write(--m_registers.sp, static_cast<std::uint8_t>(value));
		}

		template <typename Bus> std::uint16_t Pop(Bus& bus) {
			auto const low = bus.Read(m_registers.sp++);
			return Pair(bus.Read(m_registers.sp++), low);
		}

		bool Condition(unsigned index) const {
			auto const flag = index < 2 ? s_zero : s_carry;
			return ((m_registers.f & flag) != 0) == ((index & 1) != 0);
		}

		/** @brief Executes accumulator arithmetic and logic. CP updates only the flags. */
		void ALU(unsigned operation, unsigned value) {
			unsigned const accumulator = m_registers.a;
			unsigned const carry = (operation == 1 || operation == 3) && (m_registers.f & s_carry);
			unsigned result = 0;
			switch (operation) {
				case 0:
				case 1:
					result = accumulator + value + carry;
					m_registers.f =
					    ((accumulator & 15) + (value & 15) + carry > 15 ? s_half_carry : 0) |
					    (result > 255 ? s_carry : 0);
					break;
				case 2:
				case 3:
				case 7:
					result = accumulator - value - carry;
					m_registers.f = s_subtract |
					    ((accumulator & 15) < (value & 15) + carry ? s_half_carry : 0) |
					    (accumulator < value + carry ? s_carry : 0);
					break;
				case 4:
					result = accumulator & value;
					m_registers.f = s_half_carry;
					break;
				case 5:
					result = accumulator ^ value;
					m_registers.f = 0;
					break;
				case 6:
					result = accumulator | value;
					m_registers.f = 0;
					break;
			}
			auto const byte = static_cast<std::uint8_t>(result);
			if (byte == 0) {
				m_registers.f |= s_zero;
			}
			if (operation != 7) {
				m_registers.a = byte;
			}
		}

		/** @brief Implements the CB rotates, shifts and nibble swap. */
		std::uint8_t Shift(unsigned operation, unsigned value) {
			unsigned result = 0, carry = 0;
			switch (operation) {
				case 0:
					carry = value >> 7;
					result = (value << 1) | carry;
					break;
				case 1:
					carry = value & 1;
					result = (value >> 1) | (carry << 7);
					break;
				case 2:
					carry = value >> 7;
					result = (value << 1) | ((m_registers.f & s_carry) != 0);
					break;
				case 3:
					carry = value & 1;
					result = (value >> 1) | ((m_registers.f & s_carry) << 3);
					break;
				case 4:
					carry = value >> 7;
					result = value << 1;
					break;
				case 5: {
					constexpr unsigned sign_bit = 1u << 7;
					carry = value & 1;
					result = (value >> 1) | (value & sign_bit);
					break;
				}
				case 6:
					result = (value >> 4) | (value << 4);
					break;
				case 7:
					carry = value & 1;
					result = value >> 1;
					break;
			}
			auto const byte = static_cast<std::uint8_t>(result);
			m_registers.f = (byte == 0 ? s_zero : 0) | (carry != 0 ? s_carry : 0);
			return byte;
		}

		/** @brief Adjusts the accumulator to packed BCD using the previous operation's N, H and C. */
		void DecimalAdjust() {
			unsigned adjust = 0;
			bool carry = (m_registers.f & s_carry) != 0;
			if (m_registers.f & s_subtract) {
				adjust =
				    (carry ? s_bcd_tens_adjustment : 0) | ((m_registers.f & s_half_carry) ? 6 : 0);
				m_registers.a = static_cast<std::uint8_t>(m_registers.a - adjust);
			} else {
				carry |= m_registers.a > s_bcd_maximum;
				adjust = (carry ? s_bcd_tens_adjustment : 0) |
				    ((m_registers.f & s_half_carry) || (m_registers.a & 15) > 9 ? 6 : 0);
				m_registers.a = static_cast<std::uint8_t>(m_registers.a + adjust);
			}
			m_registers.f = (m_registers.f & s_subtract) | (m_registers.a == 0 ? s_zero : 0) |
			    (carry ? s_carry : 0);
		}

		/** @brief Computes the signed SP addition with flags from its low unsigned byte. */
		std::uint16_t AddStackOffset(std::uint8_t offset) {
			m_registers.f = ((m_registers.sp & 15) + (offset & 15) > 15 ? s_half_carry : 0) |
			    ((m_registers.sp & 255) + offset > 255 ? s_carry : 0);
			return static_cast<std::uint16_t>(m_registers.sp + static_cast<std::int8_t>(offset));
		}

		/** @brief Decodes the CB operation group, bit or shift index, and register operand. */
		template <typename Bus> void Extended(Bus& bus) {
			unsigned const opcode = Fetch(bus);
			unsigned const group = opcode >> 6;
			unsigned const bit = (opcode >> 3) & 7;
			unsigned const reg = opcode & 7;
			auto const value = ReadRegister(bus, reg);
			switch (group) {
				case 0:
					WriteRegister(bus, reg, Shift(bit, value));
					break;
				case 1:
					m_registers.f = (m_registers.f & s_carry) | s_half_carry |
					    ((value & (1u << bit)) ? 0 : s_zero);
					break;
				case 2:
					WriteRegister(bus, reg, static_cast<std::uint8_t>(value & ~(1u << bit)));
					break;
				case 3:
					WriteRegister(bus, reg, static_cast<std::uint8_t>(value | (1u << bit)));
					break;
			}
		}

		/** @brief Decodes 00–3F. Idle cycles represent internal work without a bus access. */
		template <typename Bus> void ExecuteLow(Bus& bus, unsigned y, unsigned z) {
			unsigned const pair = y >> 1;
			switch (z) {
				case 0:
					switch (y) {
						case 0:
							break;
						case 1: {
							auto const address = FetchWord(bus);
							bus.Write(address, static_cast<std::uint8_t>(m_registers.sp));
							bus.Write(
							    static_cast<std::uint16_t>(address + 1),
							    static_cast<std::uint8_t>(m_registers.sp >> 8)
							);
							break;
						}
						case 2:
							++m_registers.pc;
							m_control.stopped = !bus.Stop();
							break;
						default: {
							auto const offset = static_cast<std::int8_t>(Fetch(bus));
							if (y == 3 || Condition(y - 4)) {
								bus.Idle();
								m_registers.pc =
								    static_cast<std::uint16_t>(m_registers.pc + offset);
							}
							break;
						}
					}
					break;
				case 1:
					if ((y & 1) == 0) {
						SetRegisterPair(pair, FetchWord(bus));
					} else {
						unsigned const left = Pair(m_registers.h, m_registers.l),
						               right = RegisterPair(pair);
						unsigned const result = left + right;
						bus.Idle();
						m_registers.f = (m_registers.f & s_zero) |
						    ((left & s_add_hl_half_carry_mask) +
							             (right & s_add_hl_half_carry_mask) >
							         s_add_hl_half_carry_mask ?
							     s_half_carry :
							     0) |
						    (result > s_word_mask ? s_carry : 0);
						SetRegisterPair(2, static_cast<std::uint16_t>(result));
					}
					break;
				case 2: {
					auto const address = RegisterPair(pair < 2 ? pair : 2);
					if (y & 1) {
						m_registers.a = bus.Read(address);
					} else {
						bus.Write(address, m_registers.a);
					}
					if (pair >= 2) {
						SetRegisterPair(
						    2,
						    static_cast<std::uint16_t>(address + (pair == 2 ? 1 : -1))
						);
					}
					break;
				}
				case 3: {
					auto const value = RegisterPair(pair);
					bus.Idle();
					SetRegisterPair(pair, static_cast<std::uint16_t>(value + ((y & 1) ? -1 : 1)));
					break;
				}
				case 4:
				case 5: {
					auto const value = ReadRegister(bus, y);
					bool const subtract = z == 5;
					auto const result = static_cast<std::uint8_t>(value + (subtract ? -1 : 1));
					m_registers.f = (m_registers.f & s_carry) | (result == 0 ? s_zero : 0) |
					    (subtract ? s_subtract : 0) |
					    ((value & 15) == (subtract ? 0 : 15) ? s_half_carry : 0);
					WriteRegister(bus, y, result);
					break;
				}
				case 6:
					WriteRegister(bus, y, Fetch(bus));
					break;
				case 7:
					switch (y) {
						case 0:
						case 1:
						case 2:
						case 3:
							m_registers.a = Shift(y, m_registers.a);
							m_registers.f &= s_carry;
							break;
						case 4:
							DecimalAdjust();
							break;
						case 5:
							m_registers.a = static_cast<std::uint8_t>(~m_registers.a);
							m_registers.f |= s_subtract | s_half_carry;
							break;
						case 6:
							m_registers.f = (m_registers.f & s_zero) | s_carry;
							break;
						case 7:
							m_registers.f =
							    (m_registers.f & s_zero) | ((m_registers.f ^ s_carry) & s_carry);
							break;
					}
					break;
			}
		}

		template <typename Bus> void Return(Bus& bus) {
			m_registers.pc = Pop(bus);
			bus.Idle();
		}

		template <typename Bus> void Call(Bus& bus, std::uint16_t target) {
			bus.Idle();
			Push(bus, m_registers.pc);
			m_registers.pc = target;
		}

		/** @brief Decodes C0–FF stack operations, jumps, immediate ALU operations and I/O. */
		template <typename Bus> void ExecuteHigh(Bus& bus, unsigned y, unsigned z) {
			unsigned const pair = y >> 1;
			switch (z) {
				case 0:
					if (y < 4) {
						bus.Idle();
						if (Condition(y)) {
							Return(bus);
						}
					} else if (y == 4) {
						bus.Write(s_high_page_base | Fetch(bus), m_registers.a);
					} else if (y == 6) {
						m_registers.a = bus.Read(s_high_page_base | Fetch(bus));
					} else {
						auto const result = AddStackOffset(Fetch(bus));
						bus.Idle();
						if (y == 5) {
							bus.Idle();
							m_registers.sp = result;
						} else {
							SetRegisterPair(2, result);
						}
					}
					return;
				case 1:
					if ((y & 1) == 0) {
						auto const value = Pop(bus);
						if (pair == 3) {
							m_registers.a = static_cast<std::uint8_t>(value >> 8);
							m_registers.f = static_cast<std::uint8_t>(value & s_flag_mask);
						} else {
							SetRegisterPair(pair, value);
						}
					} else if (y == 1 || y == 3) {
						Return(bus);
						if (y == 3) {
							m_control.ime = true;
							m_control.ime_delay = 0;
						}
					} else if (y == 5) {
						m_registers.pc = Pair(m_registers.h, m_registers.l);
					} else {
						bus.Idle();
						m_registers.sp = Pair(m_registers.h, m_registers.l);
					}
					return;
				case 2:
					if (y < 4) {
						auto const target = FetchWord(bus);
						if (Condition(y)) {
							bus.Idle();
							m_registers.pc = target;
						}
					} else if (y == 4) {
						bus.Write(s_high_page_base | m_registers.c, m_registers.a);
					} else if (y == 5) {
						bus.Write(FetchWord(bus), m_registers.a);
					} else if (y == 6) {
						m_registers.a = bus.Read(s_high_page_base | m_registers.c);
					} else {
						m_registers.a = bus.Read(FetchWord(bus));
					}
					return;
				case 3:
					switch (y) {
						case 0:
							m_registers.pc = FetchWord(bus);
							bus.Idle();
							return;
						case 1:
							Extended(bus);
							return;
						case 6:
							m_control.ime = false;
							m_control.ime_delay = 0;
							return;
						case 7:
							if (m_control.ime_delay == 0) {
								m_control.ime_delay = 2;
							}
							return;
						default:
							break;
					}
					break;
				case 4:
					if (y < 4) {
						auto const target = FetchWord(bus);
						if (Condition(y)) {
							Call(bus, target);
						}
						return;
					}
					break;
				case 5:
					if ((y & 1) == 0) {
						bus.Idle();
						Push(
						    bus,
						    pair == 3 ? Pair(m_registers.a, m_registers.f) : RegisterPair(pair)
						);
						return;
					}
					if (y == 1) {
						Call(bus, FetchWord(bus));
						return;
					}
					break;
				case 6:
					ALU(y, Fetch(bus));
					return;
				case 7:
					Call(bus, static_cast<std::uint16_t>(y * 8));
					return;
			}
			throw std::runtime_error{"Cartridge executed an illegal SM83 instruction"};
		}

	public:
		/** @brief Initializes the register values left by the DMG or CGB boot ROM. */
		explicit CPU(bool color) : CPU(color ? s_cgb_boot : s_dmg_boot) {
		}

		/** @brief Executes an instruction, interrupt entry or one halted machine cycle. */
		template <typename Bus> void Step(Bus& bus) {
			auto const pending = bus.PendingInterrupts();
			if (m_control.stopped) {
				if (!bus.JoypadPressed()) {
					bus.Idle();
					return;
				}
				m_control.stopped = false;
			}
			if (m_control.halted) {
				if (pending == 0) {
					bus.Idle();
					return;
				}
				m_control.halted = false;
			}
			if (m_control.ime && pending != 0) {
				auto const index = std::countr_zero(static_cast<unsigned>(pending));
				m_control.ime = false;
				m_control.ime_delay = 0;
				m_control.halt_bug = false;
				/// Interrupt entry takes five machine cycles and pushes the return PC high byte first.
				bus.AcknowledgeInterrupt(index);
				bus.Idle();
				bus.Idle();
				Push(bus, m_registers.pc);
				bus.Idle();
				m_registers.pc = static_cast<std::uint16_t>(
				    s_first_interrupt_vector + s_interrupt_vector_stride * index
				);
				return;
			}
			unsigned const opcode = bus.Read(m_registers.pc);
			if (m_control.halt_bug) {
				m_control.halt_bug = false;
			} else {
				++m_registers.pc;
			}
			/// x is the instruction group. y and z select its operations and register operands.
			unsigned const x = opcode >> 6, y = (opcode >> 3) & 7, z = opcode & 7;
			switch (x) {
				case 0:
					ExecuteLow(bus, y, z);
					break;
				case 1:
					if (opcode == s_halt_opcode) {
						m_control.halt_bug = !m_control.ime && bus.PendingInterrupts() != 0;
						m_control.halted = !m_control.halt_bug;
					} else {
						WriteRegister(bus, y, ReadRegister(bus, z));
					}
					break;
				case 2:
					ALU(y, ReadRegister(bus, z));
					break;
				case 3:
					ExecuteHigh(bus, y, z);
					break;
			}
			if (m_control.ime_delay != 0 && --m_control.ime_delay == 0) {
				m_control.ime = true;
			}
		}
	};
} // namespace fyuu_gbc
