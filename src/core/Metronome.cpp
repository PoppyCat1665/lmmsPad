/*
 * Metronome.cpp
 *
 * Copyright (c) 2024 saker
 *
 * This file is part of LMMS - https://lmms.io
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public
 * License along with this program (see COPYING); if not, write to the
 * Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA 02110-1301 USA.
 *
 */

#include "Metronome.h"

#include "Engine.h"
#include "SamplePlayHandle.h"

#ifdef __EMSCRIPTEN__
#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <vector>

#include "AudioEngine.h"
#include "Sample.h"
#include "SampleBuffer.h"
#endif

namespace lmms {

#ifdef __EMSCRIPTEN__
namespace {

std::shared_ptr<const SampleBuffer> makeClickBuffer(bool accented, sample_rate_t sampleRate)
{
	static std::shared_ptr<const SampleBuffer> s_accented;
	static std::shared_ptr<const SampleBuffer> s_regular;
	static sample_rate_t s_cachedRate = 0;

	if (sampleRate == 0) { sampleRate = 44100; }

	if (sampleRate != s_cachedRate || !s_accented || !s_regular)
	{
		s_cachedRate = sampleRate;
		auto synth = [sampleRate](float durationSec, float freqHz, float peak, float tauSec, float harmonicGain) {
			const size_t numFrames = static_cast<size_t>(std::max(1.0f, durationSec * static_cast<float>(sampleRate)));
			const float attackSec = 0.001f;
			const float twoPi = 2.0f * std::numbers::pi_v<float>;
			std::vector<SampleFrame> frames;
			frames.reserve(numFrames);
			for (size_t i = 0; i < numFrames; ++i)
			{
				const float t = static_cast<float>(i) / static_cast<float>(sampleRate);
				const float attack = t < attackSec ? (t / attackSec) : 1.0f;
				const float env = attack * std::exp(-t / tauSec);
				const float sig = std::sin(twoPi * freqHz * t) + harmonicGain * std::sin(twoPi * (2.0f * freqHz) * t);
				const float v = peak * env * sig;
				frames.emplace_back(v, v);
			}
			return std::make_shared<const SampleBuffer>(std::move(frames), static_cast<int>(sampleRate));
		};

		s_accented = synth(0.028f, 1320.0f, 0.55f, 0.0055f, 0.35f);
		s_regular = synth(0.024f, 880.0f, 0.38f, 0.0045f, 0.30f);
	}

	return accented ? s_accented : s_regular;
}

} // namespace
#endif

void Metronome::playClick(bool accented, size_t bufferOffset)
{
#ifdef __EMSCRIPTEN__
	auto buf = makeClickBuffer(accented, Engine::audioEngine()->outputSampleRate());
	auto* handle = new SamplePlayHandle(new Sample(std::move(buf)), true);
#else
	auto* handle = new SamplePlayHandle(accented ? "misc/metronome02.ogg" : "misc/metronome01.ogg");
#endif
	handle->setOffset(bufferOffset);
	Engine::audioEngine()->addPlayHandle(handle);
}

void Metronome::processTick(int currentTick, int ticksPerBar, int beatsPerBar, size_t bufferOffset)
{
	const auto ticksPerBeat = ticksPerBar / beatsPerBar;
	if (currentTick % ticksPerBeat != 0 || !m_active) { return; }

	playClick(currentTick % ticksPerBar == 0, bufferOffset);
}
} // namespace lmms
