$input a_position, a_color0, a_texcoord0
$output v_texcoord0, v_texcoord1

// A glass tube of the interface: positions in pixels, projected by the view
// matrices; v_texcoord0 is where in the tube's rectangle, v_texcoord1 where
// in the world's picture.

#include <bgfx_shader.sh>

uniform vec4 u_tubePlace; // xy: 1 / the frame's size
uniform vec4 u_tubeScene; // x: 1 when the world's picture runs from the bottom up

void main()
{
	gl_Position = mul(u_viewProj, vec4(a_position.xy, 0.0, 1.0));
	v_texcoord0 = a_texcoord0;
	vec2 inFrame = a_position.xy * u_tubePlace.xy;
	v_texcoord1 = vec2(inFrame.x, mix(inFrame.y, 1.0 - inFrame.y, u_tubeScene.x));
}
