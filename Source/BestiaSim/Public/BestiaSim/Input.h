// Input is one bit mask per player and frame (plan ch. 2.3). The AI, the test bots and replays use the same shape.
// Directions are relative to the fighter: FORWARD is towards the opponent, UP is a sidestep to the fighter's own left.
// The engine maps screen directions onto these bits.
#pragma once
#include <cstdint>

namespace bestia {

using InputMask = uint16_t;

enum InputBit : InputMask {
	IN_BACK = 1u << 0,
	IN_FORWARD = 1u << 1,
	IN_UP = 1u << 2,
	IN_DOWN = 1u << 3,
	IN_LP = 1u << 4, // left punch (LR)
	IN_RP = 1u << 5, // right punch (PR)
	IN_LK = 1u << 6, // left kick (LN)
	IN_RK = 1u << 7, // right kick (PN)
	IN_BLOCK = 1u << 8, // optional block button for beginners (plans/ROZHODNUTI.md, 5)
	IN_BUTTONS = IN_LP | IN_RP | IN_LK | IN_RK,
	IN_DIRS = IN_BACK | IN_FORWARD | IN_UP | IN_DOWN,
	IN_ALL = IN_DIRS | IN_BUTTONS | IN_BLOCK,
};

/** Move inputs: one button or the throw pair. */
enum MoveInput : int32_t { MI_LP, MI_RP, MI_LK, MI_RK, MI_THROW, MI_COUNT };

} // namespace bestia
