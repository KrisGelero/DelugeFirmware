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

#include "gui/ui/load/load_drum_preset_ui.h"
#include "definitions_cxx.hpp"
#include "gui/colour/colour.h"
#include "gui/views/instrument_clip_view.h"
#include "hid/buttons.h"
#include "hid/display/display.h"
#include "hid/display/oled.h"
#include "model/clip/instrument_clip.h"
#include "model/instrument/kit.h"
#include "model/model_stack.h"
#include "model/song/song.h"
#include "processing/sound/sound.h"
#include "processing/sound/sound_drum.h"
#include <algorithm>
#include <cstdio>

namespace deluge::gui {

using namespace colours;

namespace {

/// The browser's row labels, in DrumPresetCategory order
constexpr char const* const kCategoryNames[] = {"KICKS", "SNARES", "CLAPS", "CHAT", "OHAT", "TOMS", "PERC"};

/// The pad colour of each sound type, in DrumPresetCategory order
RGB categoryColour(DrumPresetCategory category) {
	switch (category) {
	case DrumPresetCategory::KICK:
		return red;
	case DrumPresetCategory::SNARE:
		return orange;
	case DrumPresetCategory::CLAP:
		return yellow;
	case DrumPresetCategory::HAT_CLOSED:
		return green;
	case DrumPresetCategory::HAT_OPEN:
		return turquoise;
	case DrumPresetCategory::TOM:
		return darkblue;
	case DrumPresetCategory::PERC:
		return purple;
	case DrumPresetCategory::COUNT:
		break;
	}
	return grey;
}

/// The index of @p preset within its category's row
int32_t columnWithinCategory(int32_t preset) {
	int32_t column = 0;
	for (int32_t i = 0; i < preset; i++) {
		if (kDrumSynthPresets[i].category == kDrumSynthPresets[preset].category) {
			column++;
		}
	}
	return column;
}

/// The first preset of @p category in the table, or -1 when the category has none
int32_t firstIndexOfCategory(DrumPresetCategory category) {
	for (int32_t i = 0; i < kNumDrumSynthPresets; i++) {
		if (kDrumSynthPresets[i].category == category) {
			return i;
		}
	}
	return -1;
}

/// How many presets @p category has in the table
int32_t lengthOfCategory(DrumPresetCategory category) {
	int32_t length = 0;
	for (int32_t i = 0; i < kNumDrumSynthPresets; i++) {
		if (kDrumSynthPresets[i].category == category) {
			length++;
		}
	}
	return length;
}

} // namespace

void LoadDrumSynthPresetUI::setup(Sound* targetSound, InstrumentClip* clip, bool targetIsKitDrum) {
	target = targetSound;
	targetClip = clip;
	this->targetIsKitDrum = targetIsKitDrum;
	selection = 0;
}

void LoadDrumSynthPresetUI::focusRegained() {
	showCurrentName();
}

void LoadDrumSynthPresetUI::applyCurrent() {
	if (target == nullptr || targetClip == nullptr) {
		return;
	}
	char modelStackMemory[MODEL_STACK_MAX_SIZE];
	ModelStackWithThreeMainThings* modelStack;
	if (targetIsKitDrum) {
		modelStack = getModelStackFromSoundDrum(modelStackMemory, static_cast<SoundDrum*>(target));
	}
	else {
		modelStack = currentSong->setupModelStackWithCurrentClip(modelStackMemory)
		                 ->addOtherTwoThingsButNoNoteRow(target, &targetClip->paramManager);
	}
	if (modelStack == nullptr) {
		return;
	}
	target->applyDrumSynthPreset(kDrumSynthPresets[selection], modelStack);
}

void LoadDrumSynthPresetUI::showCurrentName() {
	if (display->have7SEG()) {
		display->setText(kDrumSynthPresets[selection].name);
	}
	if (display->haveOLED()) {
		renderUIsForOled();
	}
}

void LoadDrumSynthPresetUI::moveSelection(int32_t dx, int32_t dy) {
	DrumPresetCategory category = kDrumSynthPresets[selection].category;
	if (dy != 0) {
		// Another row, keeping the position within the row, wrapping at both ends
		int32_t categoryCount = static_cast<int32_t>(DrumPresetCategory::COUNT);
		int32_t newCategoryIndex = (static_cast<int32_t>(category) + dy) % categoryCount;
		if (newCategoryIndex < 0) {
			newCategoryIndex += categoryCount;
		}
		DrumPresetCategory newCategory = static_cast<DrumPresetCategory>(newCategoryIndex);
		int32_t first = firstIndexOfCategory(newCategory);
		if (first < 0) {
			return; // The built-in table fills every row, so this cannot happen
		}
		int32_t column = selection - firstIndexOfCategory(category);
		selection = first + std::min(column, lengthOfCategory(newCategory) - 1);
	}
	else if (dx != 0) {
		// Along the current row, wrapping
		int32_t first = firstIndexOfCategory(category);
		int32_t length = lengthOfCategory(category);
		int32_t column = (selection - first + dx) % length;
		if (column < 0) {
			column += length;
		}
		selection = first + column;
	}
	else {
		return;
	}
	applyCurrent();
	showCurrentName();
	uiNeedsRendering(this, 0xFFFFFFFF, 0xFFFFFFFF);
}

ActionResult LoadDrumSynthPresetUI::padAction(int32_t x, int32_t y, int32_t velocity) {
	if (velocity > 0 && x >= 0 && x < kDisplayWidth && y >= 0 && y < kDisplayHeight) {
		for (int32_t i = 0; i < kNumDrumSynthPresets; i++) {
			if (drumPresetRowForCategory(kDrumSynthPresets[i].category) == y && columnWithinCategory(i) == x) {
				selection = i;
				applyCurrent();
				showCurrentName();
				uiNeedsRendering(this, 0xFFFFFFFF, 0xFFFFFFFF);
				return ActionResult::DEALT_WITH;
			}
		}
	}
	// Everything else - empty cells, the mute and audition columns - is swallowed while the browser is open
	return ActionResult::DEALT_WITH;
}

ActionResult LoadDrumSynthPresetUI::buttonAction(deluge::hid::Button b, bool on, bool inCardRoutine) {
	if (b == deluge::hid::button::BACK && on) {
		closeUI(this);
		return ActionResult::DEALT_WITH;
	}
	if (b == deluge::hid::button::LOAD) {
		// Swallow the release of the button that opened the browser, so the clip view underneath doesn't see it
		return ActionResult::DEALT_WITH;
	}
	return ActionResult::NOT_DEALT_WITH;
}

ActionResult LoadDrumSynthPresetUI::horizontalEncoderAction(int32_t offset) {
	moveSelection(offset, 0);
	return ActionResult::DEALT_WITH;
}

ActionResult LoadDrumSynthPresetUI::verticalEncoderAction(int32_t offset, bool inCardRoutine) {
	moveSelection(0, offset > 0 ? 1 : -1);
	return ActionResult::DEALT_WITH;
}

bool LoadDrumSynthPresetUI::renderMainPads(uint32_t whichRows, RGB image[][kDisplayWidth + kSideBarWidth],
                                           uint8_t occupancyMask[][kDisplayWidth + kSideBarWidth],
                                           bool drawUndefinedArea) {
	if (image == nullptr) {
		return true;
	}
	for (int32_t i = 0; i < kNumDrumSynthPresets; i++) {
		RGB colour = categoryColour(kDrumSynthPresets[i].category);
		image[drumPresetRowForCategory(kDrumSynthPresets[i].category)][columnWithinCategory(i)] =
		    (i == selection) ? colour : colour.dim(1);
	}
	return true;
}

void LoadDrumSynthPresetUI::renderOLED(deluge::hid::display::oled_canvas::Canvas& canvas) {
	canvas.drawScreenTitle("DRUM PRESETS");
	const DrumSynthPreset& preset = kDrumSynthPresets[selection];
	char buffer[40];
	snprintf(buffer, sizeof(buffer), "%s: %s", kCategoryNames[static_cast<int32_t>(preset.category)], preset.name);
	int32_t y = OLED_MAIN_TOPMOST_PIXEL + 14;
	if (y + kTextSpacingY <= OLED_MAIN_HEIGHT_PIXELS) {
		canvas.drawString(buffer, 0, y, kTextSpacingX, kTextSpacingY);
	}
}

LoadDrumSynthPresetUI loadDrumSynthPresetUI;

} // namespace deluge::gui
