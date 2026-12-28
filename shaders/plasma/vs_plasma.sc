$input a_position
$output v_world

// The quad a ball of plasma is drawn on (render::FireEffects::drawBalls):
// positions in map units, projected by the world view's matrices; the
// fragment shader casts its ray through the ball from the eye to the point
// on the quad.

#include <bgfx_shader.sh>

void main()
{
	gl_Position = mul(u_viewProj, vec4(a_position, 1.0));
	v_world = a_position;
}
