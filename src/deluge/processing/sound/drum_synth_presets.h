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

#pragma once
#include "definitions_cxx.hpp"
#include <cstdint>

// The built-in DrumSynth presets: complete starting points for the classic drum machine sounds and their modern
// EDM/techno descendants, loaded by the DrumSynth preset browser (Load + Synth while a DrumSynth sound is current).
// Every value is a menu user value (0-50), the same layer the knobs edit, so a preset lands exactly where turning
// the knobs to those positions would. See Sound::applyDrumSynthPreset() for what a preset writes.

/// The sound-type folders of the browser. One browser row per category, in this order top to bottom.
enum class DrumPresetCategory : uint8_t { KICK, SNARE, CLAP, HAT_CLOSED, HAT_OPEN, TOM, PERC, COUNT };

struct DrumSynthPreset {
	const char* name; // Short name for the OLED and 7SEG, e.g. "808 KICK"
	DrumPresetCategory category;
	int8_t tune;          // LOCAL_DRUM_TUNE: the drum's fundamental, -36..+12 semitones under/over the note
	int8_t decay;         // LOCAL_DRUM_DECAY: the tone's body decay
	int8_t noiseDecay;    // LOCAL_DRUM_NOISE_DECAY: the noise's own decay
	int8_t pitchDrop;     // LOCAL_DRUM_PITCH_DROP: how far the pitch glides down to the tune
	int8_t pitchDropTime; // LOCAL_DRUM_PDROP_TIME: how fast the glide is
	int8_t clickVolume;   // LOCAL_DRUM_CLICK_VOLUME: the transient click's level
	int8_t clickDecay;    // LOCAL_DRUM_CLICK_DECAY: the transient click's length
	int8_t transient;     // LOCAL_DRUM_TRANSIENT: the attack burst's amount, 0 = off
	int8_t noiseTone;     // LOCAL_DRUM_NOISE_TONE: the noise body's bandpass center (snare wire), 0 = off
	int8_t drive;         // LOCAL_DRUM_DRIVE: the output's saturation, 0 = off
	int8_t bodyTone;      // LOCAL_DRUM_BODY_TONE: the tone body's darkening, 0 = off
	int8_t clickTone;     // LOCAL_DRUM_CLICK_TONE: the click's noise-to-tone mix, 0 = pure noise
	int8_t oscVolume;     // LOCAL_OSC_A_VOLUME: the tone's level
	int8_t noiseVolume;   // LOCAL_NOISE_VOLUME: the noise's level
	OscType oscType;      // The tone's oscillator type
};

extern const DrumSynthPreset kDrumSynthPresets[];
extern const int32_t kNumDrumSynthPresets;

/// The browser's row for a category: KICK on the top pad row, PERC on the bottom.
inline constexpr int32_t drumPresetRowForCategory(DrumPresetCategory category) {
	return kDisplayHeight - 1 - static_cast<int32_t>(category);
}
