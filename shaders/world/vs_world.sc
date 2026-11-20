$input a_position, a_texcoord0
$output v_texcoord0

// World geometry in map units, projected by the view matrices.

#include <bgfx_shader.sh>

void main()
{
	gl_Position = mul(u_modelViewProj, vec4(a_position, 1.0));
	v_texcoord0 = a_texcoord0;
}
