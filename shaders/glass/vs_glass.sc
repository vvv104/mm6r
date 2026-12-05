$input a_position, a_color0, a_texcoord0
$output v_color0, v_texcoord0, v_texcoord1

// Glass of the interface: positions in pixels, projected by the view matrices;
// the colour is the glass's tint; v_texcoord1 is where the pixel is in the
// world's picture.

#include <bgfx_shader.sh>

uniform vec4 u_glass;      // xy: 1 / the frame's size
uniform vec4 u_glassScene; // x: 1 when the world's picture runs from the bottom up

void main()
{
	gl_Position = mul(u_viewProj, vec4(a_position.xy, 0.0, 1.0));
	v_color0 = a_color0;
	v_texcoord0 = a_texcoord0;
	vec2 inFrame = a_position.xy * u_glass.xy;
	v_texcoord1 = vec2(inFrame.x, mix(inFrame.y, 1.0 - inFrame.y, u_glassScene.x));
}
