/*
 * Copyright (c) 2014-2023 Synthstrom Audible Limited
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
#include "gui/l10n/l10n.h"
#include "integer.h"
#include "processing/sound/sound.h"

namespace deluge::gui::menu_item::patched_param {
/// One DrumSynth parameter, offered only while the sound is in the DRUM synth mode
class IntegerDrum : public Integer {
public:
	IntegerDrum(l10n::String shortName, l10n::String newName, int32_t newP)
	    : Integer(newName, newP), short_name_{shortName} {}

	bool isRelevant(ModControllableAudio* modControllable, int32_t whichThing) const override {
		Sound* sound = static_cast<Sound*>(modControllable);
		return sound->synthMode == ::SynthMode::DRUM;
	}

	[[nodiscard]] RenderingStyle getRenderingStyle() const override { return BAR; }

	void getColumnLabel(StringBuf& label) override { label.append(l10n::get(short_name_)); }

private:
	l10n::String short_name_;
};
} // namespace deluge::gui::menu_item::patched_param
