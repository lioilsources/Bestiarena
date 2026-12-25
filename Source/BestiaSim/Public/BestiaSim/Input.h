// Input is one bit mask per player and frame (plan ch. 2.3). The AI and replays use the same shape.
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
	IN_BUTTONS = IN_LP | IN_RP | IN_LK | IN_RK,
};

} // namespace bestia
