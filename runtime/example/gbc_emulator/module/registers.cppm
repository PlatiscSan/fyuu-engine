export module fyuu_gbc:registers;

namespace fyuu_gbc {
	inline constexpr unsigned s_byte_mask = 0xff;
	/// @brief Value returned by unavailable bus mappings.
	inline constexpr unsigned s_unmapped_byte = 0xff;
	inline constexpr unsigned s_vram_bank_size = 0x2000;

	/** @brief Start addresses of the memory windows used by the emulator bus. */
	enum MemoryAddress : unsigned {
		VideoRAM = 0x8000,
		CartridgeRAM = 0xa000,
		WorkRAM = 0xc000,
		ObjectAttributeMemory = 0xfe00,
		UnusableOAM = 0xfea0,
		HighRAM = 0xff80
	};

	/** @brief Hardware register addresses, using the names in the GB memory map. */
	enum IORegister : unsigned {
		JOYP = 0xff00,
		SB = 0xff01,
		SC = 0xff02,
		DIV = 0xff04,
		TIMA = 0xff05,
		TMA = 0xff06,
		TAC = 0xff07,
		IF = 0xff0f,
		NR10 = 0xff10,
		NR26 = 0xff26,
		WaveRAM = 0xff30,
		WaveRAMEnd = 0xff3f,
		LCDC = 0xff40,
		STAT = 0xff41,
		SCY = 0xff42,
		SCX = 0xff43,
		LY = 0xff44,
		LYC = 0xff45,
		DMA = 0xff46,
		BGP = 0xff47,
		OBP0 = 0xff48,
		OBP1 = 0xff49,
		WY = 0xff4a,
		WX = 0xff4b,
		KEY1 = 0xff4d,
		VBK = 0xff4f,
		BOOT = 0xff50,
		HDMA1 = 0xff51,
		HDMA2 = 0xff52,
		HDMA3 = 0xff53,
		HDMA4 = 0xff54,
		HDMA5 = 0xff55,
		BCPS = 0xff68,
		BCPD = 0xff69,
		OCPS = 0xff6a,
		OCPD = 0xff6b,
		OPRI = 0xff6c,
		SVBK = 0xff70,
		CGBUndocumented72 = 0xff72,
		CGBUndocumented73 = 0xff73,
		CGBUndocumented74 = 0xff74,
		CGBUndocumented75 = 0xff75,
		PCM12 = 0xff76,
		PCM34 = 0xff77,
		IE = 0xffff
	};

	/** @brief Interrupt request bits shared by IF and IE. */
	enum Interrupt : unsigned {
		VBlank = 1u << 0,
		LCDStat = 1u << 1,
		Timer = 1u << 2,
		Serial = 1u << 3,
		Joypad = 1u << 4,
		InterruptMask = VBlank | LCDStat | Timer | Serial | Joypad
	};
} // namespace fyuu_gbc
