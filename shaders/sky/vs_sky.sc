$input a_position
$output v_ndc

// A triangle covering the screen; a_position is in normalized device
// coordinates.

#include <bgfx_shader.sh>

void main()
{
	gl_Position = vec4(a_position.xy, 0.0, 1.0);
	v_ndc = a_position.xy;
}
