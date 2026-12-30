// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once
namespace Pollen { namespace Params {
enum class ShapeType : int { lp12 = 0, lp24, hp12, hp24, bandPass, notch, morph, vowel, combPos, combNeg, phaser };
enum class EchoFx : int { none = 0, diffuse, wobble, shimmerUp, shimmerFifth, subOctave, freqShift, texture };
} }
