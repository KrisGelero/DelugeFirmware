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
#include "gui/ui/ui.h"
#include "processing/sound/drum_synth_presets.h"

class InstrumentClip;
class Sound;
class SoundDrum;

namespace deluge::gui {

/// The built-in DrumSynth preset browser: Load + Synth while the current sound is in DrumSynth mode. One pad row
/// per sound type (kicks, snares, closed hats, ...), the presets of a type along their row, colour-coded by type.
/// The encoders and the pads move the selection, and every move writes the chosen preset onto the target sound
/// through the same parameter control a knob edit uses, so what is heard is what is selected. BACK leaves; the
/// sound keeps the last preset applied.
class LoadDrumSynthPresetUI final : public UI {
public:
	/// Aims the browser at @p targetSound - the synth clip's sound, or, with @p targetIsKitDrum, the kit's
	/// selected drum. The selection starts on the first preset without applying it.
	void setup(Sound* targetSound, InstrumentClip* clip, bool targetIsKitDrum);

	void focusRegained() override;
	ActionResult padAction(int32_t x, int32_t y, int32_t velocity) override;
	ActionResult buttonAction(deluge::hid::Button b, bool on, bool inCardRoutine) override;
	ActionResult horizontalEncoderAction(int32_t offset) override;
	ActionResult verticalEncoderAction(int32_t offset, bool inCardRoutine) override;

	bool renderMainPads(uint32_t whichRows, RGB image[][kDisplayWidth + kSideBarWidth],
	                    uint8_t occupancyMask[][kDisplayWidth + kSideBarWidth], bool drawUndefinedArea) override;
	void renderOLED(deluge::hid::display::oled_canvas::Canvas& canvas) override;

	UIType getUIType() override { return UIType::LOAD_DRUM_SYNTH_PRESET; }

private:
	void applyCurrent();
	void moveSelection(int32_t dx, int32_t dy);
	void showCurrentName();

	Sound* target = nullptr;
	InstrumentClip* targetClip = nullptr;
	bool targetIsKitDrum = false;
	int32_t selection = 0; // Index into kDrumSynthPresets
};

extern LoadDrumSynthPresetUI loadDrumSynthPresetUI;

} // namespace deluge::gui

using deluge::gui::LoadDrumSynthPresetUI;
using deluge::gui::loadDrumSynthPresetUI;
