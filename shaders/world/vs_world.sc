$input a_position, a_texcoord0, a_texcoord1
$output v_texcoord0, v_world, v_shade

// World geometry in map units, projected by the view matrices. Passes on the
// position in the world and, for the lighting, the view depth and the
// darkness of the sector (a_texcoord1).

#include <bgfx_shader.sh>

uniform vec4 u_uvOffset; // xy: added to the texture coordinates (flowing water)

void main()
{
	gl_Position = mul(u_modelViewProj, vec4(a_position, 1.0));
	vec4 view = mul(u_modelView, vec4(a_position, 1.0));
	v_texcoord0 = a_texcoord0 + u_uvOffset.xy;
	v_world = a_position;
	v_shade = vec2(-view.z, a_texcoord1); // the view looks along -z
}
