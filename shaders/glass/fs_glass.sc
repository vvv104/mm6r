$input v_color0, v_texcoord0, v_texcoord1

// A coloured glass stone of flat facets (render::Canvas::glass). The facet
// map gives each pixel the slope of its facet (rg: x and y of the facet's
// normal, 0.5 flat), the lines of the facets' edges and of the outline (b) and
// the stone's cover (a). Clear glass of one light colour all over: what lies
// under the stone shows as it is, a little bent by each facet's slope, tinted
// alike; the edges are thin light lines.

#include <bgfx_shader.sh>

SAMPLER2D(s_texture, 0); // the facet map
SAMPLER2D(s_scene, 1);   // the world under the interface
uniform vec4 u_glass;    // xy: 1 / the frame's size; zw: the stone's size / the frame's

void main()
{
	vec4 facet = texture2D(s_texture, v_texcoord0);
	if (facet.a < 0.004)
	{
		discard;
	}
	vec2 slope = facet.xy * 2.0 - 1.0;
	vec3 tint = v_color0.rgb;

	// Through the glass: the world under it, each facet shifting it a little.
	vec2 bent = v_texcoord1 - slope * 0.25 * u_glass.zw;
	vec3 behind = texture2D(s_scene, bent).rgb;
	vec3 colour = behind * (vec3_splat(1.0) - 0.45 * (vec3_splat(1.0) - tint));

	// The edges: thin light lines.
	colour = mix(colour, tint * 0.3 + vec3_splat(0.7), facet.b * 0.7);

	gl_FragColor = vec4(colour, facet.a);
}
