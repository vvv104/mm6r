#pragma once

#include "mm6r/core/types.h"
#include "mm6r/game/world.h"
#include "mm6r/platform/window.h"

namespace mm6r::app {

// What the keys and the mouse ask of the party in the game (08-gameplay-
// systems.md; the final layout is an open question): W and S or the up and
// down arrows walk forward and back, A and D strafe, the left and right
// arrows turn, X jumps, Space acts on what is ahead; the mouse turns and
// looks while its right button is held.
class Controls {
public:
    // Radians of turn per pixel the mouse moves.
    static constexpr float kLookSpeed = 0.004f;

    void handle(const platform::Event& event);

    // While the party does nothing of itself (in a house): lets go of the
    // keys and buttons let go and follows the pointer, but presses nothing
    // and does not look.
    void release(const platform::Event& event);

    // The motion asked for by the keys held now.
    [[nodiscard]] game::MotionInput motion() const;

    // Act as Space does (the Action button).
    void act() { m_act = true; }

    // Whether Space was pressed since the last call.
    [[nodiscard]] bool takeAct();

    // The turn (x, left positive) and look (y, up positive) the mouse asked
    // for since the last call, in radians.
    [[nodiscard]] Vec2 takeLook();

private:
    bool m_forward = false;
    bool m_back = false;
    bool m_upArrow = false;
    bool m_downArrow = false;
    bool m_left = false;
    bool m_right = false;
    bool m_turnLeft = false;
    bool m_turnRight = false;
    bool m_jump = false;
    bool m_act = false;
    bool m_looking = false;
    bool m_hasMouse = false;
    Vec2 m_mouse{0.0f};
    Vec2 m_look{0.0f};
};

} // namespace mm6r::app
