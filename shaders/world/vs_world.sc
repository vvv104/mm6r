$input a_position, a_texcoord0, a_texcoord1, a_texcoord2, a_texcoord3
$output v_texcoord0, v_world, v_shade, v_face, v_range

// World geometry in map units, projected by the view matrices. Passes on the
// position in the world and, for the lighting, the view depth and the
// darkness of the sector (a_texcoord1), and the face's plane and sector
// (a_texcoord2), and the range of its texture coordinates (a_texcoord3,
// assets::WorldVertex).

#include <bgfx_shader.sh>

uniform vec4 u_uvOffset; // xy: added to the texture coordinates (flowing water), z: depth push (terrain)

void main()
{
	vec4 view = mul(u_modelView, vec4(a_position, 1.0));
	// Terrain is pushed away from the eye by a fraction of its distance, so
	// that faces lying on it win the depth test, as when drawn after it.
	gl_Position = mul(u_proj, vec4(view.xyz * (1.0 + u_uvOffset.z), 1.0));
	v_texcoord0 = a_texcoord0 + u_uvOffset.xy;
	v_world = a_position;
	v_shade = vec2(-view.z, a_texcoord1); // the view looks along -z
	v_face = a_texcoord2;
	v_range = a_texcoord3 + u_uvOffset.xyxy;
}
