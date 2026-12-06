$input a_position, a_color0, a_texcoord0
$output v_texcoord0, v_texcoord1

// Lacquered pieces of the interface: positions in pixels, projected by the view
// matrices; v_texcoord0 is where in the piece's rectangle.

#include <bgfx_shader.sh>

void main()
{
	gl_Position = mul(u_viewProj, vec4(a_position.xy, 0.0, 1.0));
	v_texcoord0 = a_texcoord0;
	v_texcoord1 = a_texcoord0;
}
