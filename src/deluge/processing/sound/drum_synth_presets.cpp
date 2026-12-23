/*
 * Copyright © 2026 Synthstrom Audible Limited
 *
 * This file is part of The Synthstrom Audible Deluge Firmware.
 *
 * The Synthstrom Audible Deluge Firmware is free software: you can redistribute it and/or modify it under the
 * terms of the GNU General Public License as published by the Free Software Foundation,
 * either version 3 of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
 * without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along with this program.
 * If not, see <https://www.gnu.org/licenses/>.
 */

#include "processing/sound/drum_synth_presets.h"

// Grouped by category, in the browser's row order (top to bottom). Within a category the presets run left to
// right along their row. All values are menu user values (0-50), calibrated against the mappings in
// functions.cpp: TUNE semitones = -36 + 0.96u (so u8 ~ 52 Hz, u32 ~ 190 Hz, u50 = 524 Hz max); the four time
// params land on drumTauTable64 (u0 = 1 ms ... u30 ~ 112 ms ... u50 = 3 s); PITCH_DROP semitones = 0.96u;
// TRANSIENT's attack boost = u * 2 % on each body envelope (u50 = +100%); NOISE_TONE indexes the wire bandpass
// (u0 = off, u50 ~ 6 kHz, the snare's wire sitting around u25-35); DRIVE saturates the output (u0 = off,
// u50 = 2x into the curve); BODY_TONE darkens the tone body (u0 = off, u50 ~ 440 Hz); CLICK_TONE crossfades the
// click from noise (u0) to the tone's waveform (u50).
const DrumSynthPreset kDrumSynthPresets[] = {
    // Kicks: the transient is what makes a kick punch through a mix - the attack burst snaps, then settles into
    // the body decay; the drive adds the saturation that makes a sub kick sit in a mix
    {"808 KICK", DrumPresetCategory::KICK, 8, 40, 0, 7, 16, 12, 3, 24, 0, 20, 0, 0, 50, 0, OscType::SINE},
    {"909 KICK", DrumPresetCategory::KICK, 12, 32, 10, 15, 14, 30, 2, 22, 0, 18, 0, 0, 48, 12, OscType::SINE},
    {"EDM PUNCH", DrumPresetCategory::KICK, 10, 28, 12, 21, 12, 40, 2, 28, 0, 28, 0, 0, 50, 18, OscType::SINE},
    {"SUB KICK", DrumPresetCategory::KICK, 5, 45, 0, 8, 18, 0, 0, 20, 0, 22, 0, 5, 50, 0, OscType::SINE},
    {"TECHNO KICK", DrumPresetCategory::KICK, 11, 34, 8, 16, 13, 35, 3, 22, 0, 20, 8, 0, 50, 10, OscType::SINE},
    // Snares: a tone-forward body with the snare wire as a shorter, supporting sizzle. The tone is set about 1.5x
    // the noise's level (the tone renders twice as loud per user value), so a preset reads as a snare, not a noise
    // wash; the wire bandpass gives the noise its 808/909 snap instead of a flat hiss
    {"808 SNARE", DrumPresetCategory::SNARE, 32, 30, 27, 0, 25, 24, 2, 18, 35, 8, 0, 15, 38, 44, OscType::TRIANGLE},
    {"909 SNARE", DrumPresetCategory::SNARE, 34, 27, 25, 0, 25, 26, 2, 18, 30, 6, 0, 12, 34, 39, OscType::TRIANGLE},
    {"EDM SNARE", DrumPresetCategory::SNARE, 39, 28, 27, 0, 25, 30, 2, 20, 28, 10, 0, 15, 39, 45, OscType::TRIANGLE},
    {"TRAP SNARE", DrumPresetCategory::SNARE, 43, 24, 23, 0, 25, 32, 2, 20, 25, 12, 0, 10, 40, 46, OscType::TRIANGLE},
    // Claps: a sharp click crack over a short noise body. The noise decay is kept well under the old long wash so the
    // hit reads as a clap's attack and tail, not a splash; the tone is only a hint of low-mid body; a little wire
    // tightens the clap's body
    {"909 CLAP", DrumPresetCategory::CLAP, 40, 18, 25, 0, 25, 32, 4, 26, 20, 10, 0, 0, 10, 32, OscType::SINE},
    {"EDM CLAP", DrumPresetCategory::CLAP, 42, 18, 27, 0, 25, 34, 5, 28, 18, 12, 0, 0, 10, 36, OscType::SINE},
    // Closed hats: noise-dominant (the tone tops out at 524 Hz), short decays, a tick of click; the transient only
    // adds a little snap so the hats stay crisp rather than thumpy; a touch of wire gives the metallic sheen
    {"909 CHAT", DrumPresetCategory::HAT_CLOSED, 50, 16, 24, 0, 25, 38, 2, 10, 12, 0, 0, 0, 10, 48, OscType::SQUARE},
    {"TICK HAT", DrumPresetCategory::HAT_CLOSED, 48, 10, 12, 0, 25, 45, 1, 8, 10, 0, 0, 0, 8, 35, OscType::SQUARE},
    {"SOFT CHAT", DrumPresetCategory::HAT_CLOSED, 44, 18, 22, 0, 25, 25, 3, 6, 0, 0, 0, 0, 10, 40, OscType::SINE},
    {"TECHNO CHAT", DrumPresetCategory::HAT_CLOSED, 50, 12, 16, 0, 25, 48, 1, 8, 10, 0, 0, 0, 12, 50, OscType::SQUARE},
    // Open hats: the 909 OHAT is tone-forward - a ringing square with a sizzle underneath - so it is not just noise;
    // the CRASH WASH leans on a long noise decay with a little body for a wash
    {"909 OHAT", DrumPresetCategory::HAT_OPEN, 50, 34, 33, 0, 25, 24, 2, 6, 8, 0, 0, 0, 36, 26, OscType::SQUARE},
    {"CRASH WASH", DrumPresetCategory::HAT_OPEN, 44, 30, 42, 0, 25, 18, 3, 4, 0, 6, 0, 0, 14, 38, OscType::SINE},
    // Toms
    {"LOW TOM", DrumPresetCategory::TOM, 20, 40, 6, 15, 16, 15, 2, 20, 10, 15, 0, 0, 50, 5, OscType::SINE},
    {"MID TOM", DrumPresetCategory::TOM, 27, 37, 6, 13, 15, 15, 2, 18, 10, 12, 0, 0, 50, 5, OscType::SINE},
    {"HIGH TOM", DrumPresetCategory::TOM, 33, 34, 5, 12, 14, 12, 2, 16, 10, 10, 0, 0, 50, 5, OscType::SINE},
    // Percussion: the rimshot and the clave are pitched - their click carries the tone's waveform; the cowbell is
    // two squares, so a little body tone and a tonal click sharpen it
    {"RIMSHOT", DrumPresetCategory::PERC, 44, 12, 10, 0, 25, 40, 2, 14, 0, 0, 0, 35, 30, 25, OscType::TRIANGLE},
    {"COWBELL", DrumPresetCategory::PERC, 50, 36, 0, 0, 25, 0, 0, 12, 0, 0, 10, 20, 40, 0, OscType::SQUARE},
    {"CLAVE", DrumPresetCategory::PERC, 48, 10, 6, 0, 25, 30, 1, 16, 0, 0, 0, 40, 35, 10, OscType::SINE},
    {"SHAKER", DrumPresetCategory::PERC, 40, 8, 13, 0, 25, 20, 1, 0, 0, 0, 0, 0, 0, 30, OscType::SINE},
};

const int32_t kNumDrumSynthPresets = static_cast<int32_t>(sizeof(kDrumSynthPresets) / sizeof(kDrumSynthPresets[0]));
