$input a_position, a_texcoord0
$output v_texcoord0

// A sprite's billboard a little wider than its picture, for the outline
// round it (render/sprite_billboards.h).

#include <bgfx_shader.sh>

void main()
{
	gl_Position = mul(u_modelViewProj, vec4(a_position, 1.0));
	v_texcoord0 = a_texcoord0;
}
