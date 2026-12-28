$input a_position, a_texcoord0
$output v_texcoord0, v_world

// What casts a shadow round one of our fires (render/fire_shadows.h): the
// world's faces and the sprites turned to the fire, in map units, seen from
// one side of its cube.

#include <bgfx_shader.sh>

void main()
{
	gl_Position = mul(u_modelViewProj, vec4(a_position, 1.0));
	v_texcoord0 = a_texcoord0;
	v_world = mul(u_model[0], vec4(a_position, 1.0)).xyz;
}
