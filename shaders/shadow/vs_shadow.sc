$input a_position, a_texcoord0
$output v_texcoord0

// What casts a shadow, seen from the light (render/shadow_map.h): the world's
// faces and the sprites turned to the light, in map units.

#include <bgfx_shader.sh>

void main()
{
	gl_Position = mul(u_modelViewProj, vec4(a_position, 1.0));
	v_texcoord0 = a_texcoord0;
}
