<!-- SPDX-License-Identifier: GPL-3.0-only -->
# Daisy Seed board facts (libDaisy source)

Source: `electro-smith/libDaisy`, pinned tag `v9.0.0`, commit `08087203debc646d3710ec8caa35bac6cf20ab5e`. Machine: owner's Windows laptop, Claude session. Clone date (New York): 2026-12-04. Method: read-only clone, source reading; nothing measured; no source copied here. All paths are relative to the libDaisy repository root at the pinned commit. A question the source does not answer is written `not found in source`.

## Pin table (Seed D-numbers to MCU port and pin)

Port: `daisy_seed.h` lines 209-262 (namespace `seed`). Order of the same pins in the board array: `src/daisy_seed.cpp:15-52`. Alternate functions for these pins come from the peripheral pin maps in the next section; `daisy_seed.h` itself gives port and pin and the analog aliases only. D31 and D32 are marked in source as unique to Daisy Seed 2 DFM (`src/daisy_seed.h:256`).

| Seed pin | MCU pin | Analog alias | Source line | Path |
| --- | --- | --- | --- | --- |
| D0 | PB12 | not found in source | `constexpr Pin D0  = Pin(PORTB, 12);` | src/daisy_seed.h:210 |
| D1 | PC11 | not found in source | `constexpr Pin D1  = Pin(PORTC, 11);` | src/daisy_seed.h:211 |
| D2 | PC10 | not found in source | `constexpr Pin D2  = Pin(PORTC, 10);` | src/daisy_seed.h:212 |
| D3 | PC9 | not found in source | `constexpr Pin D3  = Pin(PORTC, 9);` | src/daisy_seed.h:213 |
| D4 | PC8 | not found in source | `constexpr Pin D4  = Pin(PORTC, 8);` | src/daisy_seed.h:214 |
| D5 | PD2 | not found in source | `constexpr Pin D5  = Pin(PORTD, 2);` | src/daisy_seed.h:215 |
| D6 | PC12 | not found in source | `constexpr Pin D6  = Pin(PORTC, 12);` | src/daisy_seed.h:216 |
| D7 | PG10 | not found in source | `constexpr Pin D7  = Pin(PORTG, 10);` | src/daisy_seed.h:217 |
| D8 | PG11 | not found in source | `constexpr Pin D8  = Pin(PORTG, 11);` | src/daisy_seed.h:218 |
| D9 | PB4 | not found in source | `constexpr Pin D9  = Pin(PORTB, 4);` | src/daisy_seed.h:219 |
| D10 | PB5 | not found in source | `constexpr Pin D10 = Pin(PORTB, 5);` | src/daisy_seed.h:220 |
| D11 | PB8 | not found in source | `constexpr Pin D11 = Pin(PORTB, 8);` | src/daisy_seed.h:221 |
| D12 | PB9 | not found in source | `constexpr Pin D12 = Pin(PORTB, 9);` | src/daisy_seed.h:222 |
| D13 | PB6 | not found in source | `constexpr Pin D13 = Pin(PORTB, 6);` | src/daisy_seed.h:223 |
| D14 | PB7 | not found in source | `constexpr Pin D14 = Pin(PORTB, 7);` | src/daisy_seed.h:224 |
| D15 | PC0 | A0 | `constexpr Pin D15 = Pin(PORTC, 0);` | src/daisy_seed.h:225 |
| D16 | PA3 | A1 | `constexpr Pin D16 = Pin(PORTA, 3);` | src/daisy_seed.h:226 |
| D17 | PB1 | A2 | `constexpr Pin D17 = Pin(PORTB, 1);` | src/daisy_seed.h:227 |
| D18 | PA7 | A3 | `constexpr Pin D18 = Pin(PORTA, 7);` | src/daisy_seed.h:228 |
| D19 | PA6 | A4 | `constexpr Pin D19 = Pin(PORTA, 6);` | src/daisy_seed.h:229 |
| D20 | PC1 | A5 | `constexpr Pin D20 = Pin(PORTC, 1);` | src/daisy_seed.h:230 |
| D21 | PC4 | A6 | `constexpr Pin D21 = Pin(PORTC, 4);` | src/daisy_seed.h:231 |
| D22 | PA5 | A7 | `constexpr Pin D22 = Pin(PORTA, 5);` | src/daisy_seed.h:232 |
| D23 | PA4 | A8 | `constexpr Pin D23 = Pin(PORTA, 4);` | src/daisy_seed.h:233 |
| D24 | PA1 | A9 | `constexpr Pin D24 = Pin(PORTA, 1);` | src/daisy_seed.h:234 |
| D25 | PA0 | A10 | `constexpr Pin D25 = Pin(PORTA, 0);` | src/daisy_seed.h:235 |
| D26 | PD11 | not found in source | `constexpr Pin D26 = Pin(PORTD, 11);` | src/daisy_seed.h:236 |
| D27 | PG9 | not found in source | `constexpr Pin D27 = Pin(PORTG, 9);` | src/daisy_seed.h:237 |
| D28 | PA2 | A11 | `constexpr Pin D28 = Pin(PORTA, 2);` | src/daisy_seed.h:238 |
| D29 | PB14 | not found in source | `constexpr Pin D29 = Pin(PORTB, 14);` | src/daisy_seed.h:239 |
| D30 | PB15 | not found in source | `constexpr Pin D30 = Pin(PORTB, 15);` | src/daisy_seed.h:240 |
| D31 | PC2 | A12 | `constexpr Pin D31 = Pin(PORTC, 2);` | src/daisy_seed.h:257 |
| D32 | PC3 | A13 | `constexpr Pin D32 = Pin(PORTC, 3);` | src/daisy_seed.h:258 |

## Alternate functions the source supplies for Seed pins

Mapped from the peripheral pin tables (MCU pin to Seed D-number through the pin table above). Only entries whose MCU pin is a Seed D-pin are listed.

| Peripheral signal | MCU pin (Seed pin) | Source quote | Path |
| --- | --- | --- | --- |
| I2C1 SCL | PB6 (D13); PB8 (D11) | `{Pin(PORTB, 6), ... I2C_1, I2CPinType::SCL, GPIO_AF4_I2C1}` | src/per/i2c.cpp:26-29, 42-45 |
| I2C1 SDA | PB7 (D14); PB9 (D12) | `{Pin(PORTB, 7), ... I2C_1, I2CPinType::SDA, GPIO_AF4_I2C1}` | src/per/i2c.cpp:34-37, 50-53 |
| I2C4 SCL | PB6 (D13); PB8 (D11) | `GPIO_AF6_I2C4` | src/per/i2c.cpp:30-33, 46-49 |
| I2C4 SDA | PB7 (D14); PB9 (D12) | `GPIO_AF6_I2C4` | src/per/i2c.cpp:38-41, 54-57 |
| SPI1 SCLK | PG11 (D8); PA5 (D22) | `static pin_alt_spi spi1_pins_sclk[] = {{Pin(PORTG, 11), GPIO_AF5_SPI1},` | src/per/spi.cpp:717-718 |
| SPI1 MISO | PB4 (D9); PA6 (D19); PG9 (D27) | `static pin_alt_spi spi1_pins_miso[] = {{Pin(PORTB, 4), GPIO_AF5_SPI1},` | src/per/spi.cpp:721-723 |
| SPI1 MOSI | PB5 (D10); PA7 (D18) | `static pin_alt_spi spi1_pins_mosi[] = {{Pin(PORTB, 5), GPIO_AF5_SPI1},` | src/per/spi.cpp:725-727 |
| SPI1 NSS | PG10 (D7); PA4 (D23) | `static pin_alt_spi spi1_pins_nss[] = {{Pin(PORTG, 10), GPIO_AF5_SPI1},` | src/per/spi.cpp:729-731 |
| USART1 TX | PB6 (D13); PB14 (D29) | `pin_alt usart1_pins_tx[] = {{Pin(PORTB, 6), GPIO_AF7_USART1},` | src/per/uart.cpp:693-694 |
| USART1 RX | PB7 (D14); PB15 (D30) | `pin_alt usart1_pins_rx[] = {{Pin(PORTB, 7), GPIO_AF7_USART1},` | src/per/uart.cpp:696-697 |
| DAC1 | PA4 (D23) | `d1.Init(Pin(PORTA, 4), GPIO::Mode::ANALOG);` | src/per/dac.cpp:237 |
| DAC2 | PA5 (D22) | `d2.Init(Pin(PORTA, 5), GPIO::Mode::ANALOG);` | src/per/dac.cpp:243 |
| ADC channel 3 / 4 / 5 / 7 | PA6 (D19) / PC4 (D21) / PB1 (D17) / PA7 (D18) | `constexpr Pin PIN_CHN_3  = Pin(PORTA, 6); (and _4, _5, _7)` | src/per/adc.cpp:13-16 |
| ADC channel 10 / 11 / 12 / 13 | PC0 (D15) / PC1 (D20) / PC2 (D31) / PC3 (D32) | `constexpr Pin PIN_CHN_10 = Pin(PORTC, 0); (and _11 to _13)` | src/per/adc.cpp:19-22 |
| ADC channel 14 / 15 / 16 / 17 / 18 / 19 | PA2 (D28) / PA3 (D16) / PA0 (D25) / PA1 (D24) / PA4 (D23) / PA5 (D22) | `constexpr Pin PIN_CHN_14 = Pin(PORTA, 2); (and _15 to _19)` | src/per/adc.cpp:23-28 |

Further per-peripheral maps (SPI2 to SPI6, I2C2, other UARTs, timers) are in `src/per/spi.cpp`, `src/per/i2c.cpp` and `src/per/uart.cpp` and are not transcribed here. PWM timer pins: `src/per/pwm.cpp:44-45` returns `{PORTB, 6}` and `{PORTB, 7}` for TIM channels 1 and 2 (timer instance not transcribed).

## Fixed on-board pins

| Function | MCU pin | Quoted line | Path |
| --- | --- | --- | --- |
| User LED | PC7 | `constexpr GPIOPort SEED_LED_PORT = PORTC;` / `constexpr uint8_t  SEED_LED_PIN  = 7;` | src/daisy_seed.cpp:5-6 |
| Test point | PG14 | `constexpr GPIOPort SEED_TEST_POINT_PORT = PORTG;` / `...PIN  = 14;` | src/daisy_seed.cpp:8-9 |
| QSPI IO0 | PF8 | `qspi_config.pin_config.io0 = Pin(PORTF, 8);` | src/daisy_seed.cpp:245 |
| QSPI IO1 | PF9 | `qspi_config.pin_config.io1 = Pin(PORTF, 9);` | src/daisy_seed.cpp:246 |
| QSPI IO2 | PF7 | `qspi_config.pin_config.io2 = Pin(PORTF, 7);` | src/daisy_seed.cpp:247 |
| QSPI IO3 | PF6 | `qspi_config.pin_config.io3 = Pin(PORTF, 6);` | src/daisy_seed.cpp:248 |
| QSPI CLK | PF10 | `qspi_config.pin_config.clk = Pin(PORTF, 10);` | src/daisy_seed.cpp:249 |
| QSPI NCS | PG6 | `qspi_config.pin_config.ncs = Pin(PORTG, 6);` | src/daisy_seed.cpp:250 |
| SAI1 FS | PE4 | `sai_config.pin_config.fs   = Pin(PORTE, 4);` | src/daisy_seed.cpp:262 (also 273/275, 309/311) |
| SAI1 MCLK | PE2 | `sai_config.pin_config.mclk = Pin(PORTE, 2);` | src/daisy_seed.cpp:263 (also 273/275, 309/311) |
| SAI1 SCK | PE5 | `sai_config.pin_config.sck  = Pin(PORTE, 5);` | src/daisy_seed.cpp:264 (also 273/275, 309/311) |
| SAI1 SD A | PE6 | `sai_config.pin_config.sa = Pin(PORTE, 6);` | src/daisy_seed.cpp:294 (also 273/275, 309/311) |
| SAI1 SD B | PE3 | `sai_config.pin_config.sb = Pin(PORTE, 3);` | src/daisy_seed.cpp:296 (also 273/275, 309/311) |
| Codec reset (AK4556 path) | PB11 | `constexpr Pin codec_reset_pin = Pin(PORTB, 11);` | src/daisy_seed.cpp:313 |
| PCM3060 de-emphasis disable (Seed 2 DFM path) | PB11 | `deemp.Init(Pin(PORTB, 11), GPIO::Mode::OUTPUT);` | src/daisy_seed.cpp:299 |
| I2C2 SCL, WM8731 path (Seed 1.1) | PH4 | `i2c_config.pin_config.scl = Pin(PORTH, 4);` | src/daisy_seed.cpp:280 |
| I2C2 SDA, WM8731 path (Seed 1.1) | PB11 | `i2c_config.pin_config.sda = Pin(PORTB, 11);` | src/daisy_seed.cpp:281 |

## Board-revision detection pins

| Revision | Detection | Quoted line | Path |
| --- | --- | --- | --- |
| Daisy Seed (Rev4) | fall through | `* Fall through is Daisy Seed v1 (aka Daisy Seed rev4)` | src/daisy_seed.cpp:345 |
| Seed 1.1 (Rev5) | PD3 tied to GND | `* PD3 tied to GND is Daisy Seed 1.1 (aka Daisy Seed rev5)` | src/daisy_seed.cpp:346 |
| Seed 2 DFM | PD4 tied to GND | `* PD4 tied to GND is Daisy Seed2 DFM` | src/daisy_seed.cpp:347 |
| Seed 1.2 (Rev7) | PD5 tied to GND | `* PD5 tied to GND is Daisy Seed 1.2 (aka Daisy Seed rev7)` | src/daisy_seed.cpp:348 |
| Seed 3 | PH6 tied to GND | `* PH6 tied to GND is Daisy Seed 3` | src/daisy_seed.cpp:349 |

## Audio codec by board revision

| Revision | Codec named in source | Quoted line | Path |
| --- | --- | --- | --- |
| Daisy Seed (original, Rev4) | AK4556 (class `Ak4556 codec`); the `Init` doc comment also says AK4556 | `SDRAM, QSPI, 24-bit 48kHz Audio via AK4556, Internal USB,` | src/daisy_seed.h:31, src/daisy_seed.h:150 |
| Seed 1.1 (Rev5) | WM8731 | `that uses the WM8731 codec instead of the AK4430` (the source says AK4430 here and AK4556 elsewhere) | src/daisy_seed.h:164 |
| Seed 2 DFM | PCM3060 | `as well as an improved audio codec (PCM3060)` | src/daisy_seed.h:168-170 |
| Seed 1.2 (Rev7) | PCM3060 | `the PCM3060 audio codec` | src/daisy_seed.h:173, src/daisy_seed.h:175-178 |
| Seed 3 | TAC5242 | `the TAC5242, has a USB-C connector, and replaced` | src/daisy_seed.h:177-181 |

Init-code facts for the same revisions (`ConfigureAudio`): SAI1 at 48 kHz, 24-bit (`src/daisy_seed.cpp:257-259`); Seed 1.1 case constructs `Wm8731` over I2C2 at 400 kHz (`src/daisy_seed.cpp:278-287`); Seed 2 DFM case sets the PB11 line low and creates no codec object (`src/daisy_seed.cpp:290-300`); the `default` case, with the comment `Same configuration used for Seed Rev4, Seed Rev7 (1.2), and Seed3`, calls `codec.Init(codec_reset_pin);` on the `Ak4556` member (`src/daisy_seed.cpp:303-314`). Codec driver files in the tree: `src/dev/codec_ak4556.h`, `src/dev/codec_pcm3060.h`, `src/dev/codec_wm8731.h`. A TAC5242 driver: not found in source (`src/dev/` holds the three files above only). SAI data direction per case: Seed 1.1 A=RECEIVE, B=TRANSMIT (`src/daisy_seed.cpp:272-275`); Seed 2 DFM and default A=TRANSMIT, B=RECEIVE (`src/daisy_seed.cpp:292-296`, `src/daisy_seed.cpp:307-311`).

## Memory: internal RAM, flash and external memory

Linker script for the Seed target: `core/STM32H750IB_flash.lds` (target named `STM32H750IB` at line 2 of the same file). Variants: `core/STM32H750IB_qspi.lds`, `core/STM32H750IB_sram.lds`.

| Region | Origin | Length | Quoted line | Path |
| --- | --- | --- | --- | --- |
| FLASH (internal) | 0x08000000 | 128K | `FLASH       (RX)  : ORIGIN = 0x08000000, LENGTH = 128K` | core/STM32H750IB_flash.lds:10 |
| DTCMRAM | 0x20000000 | 128K | `DTCMRAM     (RWX) : ORIGIN = 0x20000000, LENGTH = 128K` | core/STM32H750IB_flash.lds:11 |
| SRAM (AXI) | 0x24000000 | 512K | `SRAM        (RWX) : ORIGIN = 0x24000000, LENGTH = 512K` | core/STM32H750IB_flash.lds:12 |
| RAM_D2 | 0x30000000 | 288K | `RAM_D2      (RWX) : ORIGIN = 0x30000000, LENGTH = 288K` | core/STM32H750IB_flash.lds:13 |
| RAM_D3 | 0x38000000 | 64K | `RAM_D3      (RWX) : ORIGIN = 0x38000000, LENGTH = 64K` | core/STM32H750IB_flash.lds:14 |
| BACKUP_SRAM | 0x38800000 | 4K | `BACKUP_SRAM (RWX) : ORIGIN = 0x38800000, LENGTH = 4K` | core/STM32H750IB_flash.lds:15 |
| ITCMRAM | 0x00000000 | 64K | `ITCMRAM     (RWX) : ORIGIN = 0x00000000, LENGTH = 64K` | core/STM32H750IB_flash.lds:16 |
| SDRAM (external) | 0xc0000000 | 64M | `SDRAM       (RWX) : ORIGIN = 0xc0000000, LENGTH = 64M` | core/STM32H750IB_flash.lds:17 |
| QSPIFLASH (external) | 0x90000000 | 8M | `QSPIFLASH   (RX)  : ORIGIN = 0x90000000, LENGTH = 8M` | core/STM32H750IB_flash.lds:18 |

Configured QSPI part: `qspi_config.device = QSPIHandle::Config::Device::IS25LP064A;` (`src/daisy_seed.cpp:243`); its size: `#define IS25LP064A_FLASH_SIZE` / `0x800000` (`src/dev/flash_IS25LP064A.h:9-10`). The physically fitted flash part per Seed revision: not found in source.

Variant lines: `core/STM32H750IB_qspi.lds:14-15` splits D2 into `RAM_D2_DMA` 32K at 0x30000000 and `RAM_D2` 256K at 0x30008000; `core/STM32H750IB_qspi.lds:20` has `QSPIFLASH ORIGIN = 0x90040000, LENGTH = 7936K`; `core/STM32H750IB_sram.lds:12` has `SRAM ... LENGTH = 512K - 32K`. Physical SDRAM chip size on each Seed revision: not found in source beyond the linker region above and the header comment `SDRAM for 32MB AS4C16M16SA (and 64MB equivalent).` (`src/dev/sdram.h:1`).

SDRAM controller configuration (`src/dev/sdram.cpp`):

| Item | Quoted line | Path |
| --- | --- | --- |
| Bank | `dsy_sdram.hsdram.Init.SDBank             = FMC_SDRAM_BANK1;` | src/dev/sdram.cpp:73 |
| Column bits | `...ColumnBitsNumber   = FMC_SDRAM_COLUMN_BITS_NUM_9;` | src/dev/sdram.cpp:74 |
| Row bits | `...RowBitsNumber      = FMC_SDRAM_ROW_BITS_NUM_13;` | src/dev/sdram.cpp:75 |
| Data width | `...MemoryDataWidth    = FMC_SDRAM_MEM_BUS_WIDTH_32;` | src/dev/sdram.cpp:76 |
| Internal banks | `...InternalBankNumber = FMC_SDRAM_INTERN_BANKS_NUM_4;` | src/dev/sdram.cpp:77 |
| CAS latency | `...CASLatency         = FMC_SDRAM_CAS_LATENCY_3;` | src/dev/sdram.cpp:78 |
| Clock period | `...SDClockPeriod   = FMC_SDRAM_CLOCK_PERIOD_2;` | src/dev/sdram.cpp:80 |
| Init called from board init | `sdram_handle.Init();` | src/daisy_seed.cpp:130 |

SDRAM pins (FMC), from the comment block `src/dev/sdram.cpp:208-264`: PE1 NBL1; PE0 NBL0; PI4 NBL2; PI5 NBL3; PG15 SDNCAS; PF11 SDNRAS; PC0 SDNWE; PH2 SDCKE0; PH3 SDNE0; PG8 SDCLK; PG4 BA0; PG5 BA1; PF0 A0; PF1 A1; PF2 A2; PF3 A3; PF4 A4; PF5 A5; PF12 A6; PF13 A7; PF14 A8; PF15 A9; PG0 A10; PG1 A11; PG2 A12; D0 PD14; D1 PD15; D2 PD0; D3 PD1; D4 PE7; D5 PE8; D6 PE9; D7 PE10; D8 PE11; D9 PE12; D10 PE13; D11 PE14; D12 PE15; D13 PD8; D14 PD9; D15 PD10; D16 PH8; D17 PH9; D18 PH10; D19 PH11; D20 PH12; D21 PH13; D22 PH14; D23 PH15; D24 PI0; D25 PI1; D26 PI2; D27 PI3; D28 PI6; D29 PI7; D30 PI9; D31 PI10. D9 is `PE12 ------> FMC_D9` (`src/dev/sdram.cpp:263`) and D12 is `PE15 ------> FMC_D12` (`src/dev/sdram.cpp:264`). The comment block is repeated for the de-init path at `src/dev/sdram.cpp:372-428`.

## Licence

| Item | Quoted line | Path |
| --- | --- | --- |
| libDaisy licence | `The MIT License (MIT)` | LICENSE:1 |
| Copyright | `Copyright (c) 2019 Electrosmith` | LICENSE:3 |
| Linker script generator note | `The file is provided under the BSD license.` | core/STM32H750IB_flash.lds:3 |

## Not found in source

| Question | Result | Path searched |
| --- | --- | --- |
| Alternate functions for Seed D-pins not in the alternate-function table (SPI2 to SPI6, I2C2 and others, remaining UARTs, timers) | not transcribed; maps are in the peripheral files | src/per/spi.cpp, src/per/i2c.cpp, src/per/uart.cpp |
| TAC5242 driver for Seed 3 | not found in source | src/dev/ |
| Physically fitted flash and SDRAM chip part per Seed revision | not found in source | src/daisy_seed.h, src/daisy_seed.cpp, src/dev/sdram.h |
