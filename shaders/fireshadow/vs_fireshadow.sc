$input a_position, a_texcoord0
$output v_texcoord0, v_world

// What casts a shadow round one of our fires (render/fire_shadows.h): the
// world's faces and the sprites turned to the fire, in map units, seen from
// one side of its cube. They are drawn with no transform of their own, so
// the point is where it lies in the world: bgfx's u_model is an array of 32
// matrices, and Vulkan would copy all of it for each draw (05-rendering.md).

#include <bgfx_shader.sh>

void main()
{
	gl_Position = mul(u_modelViewProj, vec4(a_position, 1.0));
	v_texcoord0 = a_texcoord0;
	v_world = a_position;
}
