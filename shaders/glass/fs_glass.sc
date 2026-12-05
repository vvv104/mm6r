$input v_color0, v_texcoord0, v_texcoord1

// A coloured glass stone of flat facets (render::Canvas::glass). The facet
// map gives each pixel the slope of its facet (rg: x and y of the facet's
// normal, 0.5 flat), the lines of the facets' edges and of the outline (b) and
// the stone's cover (a). Each facet shows the world under the stone bent by
// its slope and tinted; the light that comes in at the top left leaves
// through the facets on the other side, glowing; the facets turned to the
// light catch it, the slanted ones reflect more (Fresnel); the edges facing
// the light are bright, the others dark.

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
	vec3 normal = normalize(vec3(slope, sqrt(max(0.0, 1.0 - dot(slope, slope)))));
	vec3 light = normalize(vec3(-1.0, -1.4, 1.2)); // from the top left, towards the viewer; y down
	float turned = dot(normal, light) - light.z;    // to the light (above 0) or from it, against a flat face
	vec3 tint = v_color0.rgb;

	// Through the glass: the world from across the stone, each facet its own
	// piece of it, the table a little magnified; its colours mostly the
	// stone's.
	vec2 middle = v_texcoord0 - 0.5;
	vec2 bent = v_texcoord1 - (slope * 0.9 + middle * 0.25) * u_glass.zw;
	vec3 behind = texture2D(s_scene, bent).rgb;
	float bright = dot(behind, vec3(0.299, 0.587, 0.114));
	vec3 colour = mix(behind, vec3_splat(bright), 0.6) * tint * 1.35 + tint * 0.12;
	// The light that came in at the top left leaves through the facets on
	// the other side: they glow in the stone's colour.
	colour += tint * clamp(-turned * 2.5, 0.0, 1.0) * 0.4;

	// Off the glass: the light the facets catch, a sharp glint, and the
	// slanted facets' reflection.
	vec3 halfway = normalize(light + vec3(0.0, 0.0, 1.0));
	float glint = pow(max(dot(normal, halfway), 0.0), 60.0);
	float fresnel = pow(1.0 - normal.z, 4.0);
	float shine = clamp(max(turned, 0.0) * 1.8 + glint * 1.2 + fresnel * 0.25, 0.0, 1.0);
	colour = mix(colour, vec3_splat(1.0), shine * 0.7);

	// The edges: bright where they face the light, dark where they turn away.
	vec2 at = middle * vec2(64.0, 104.0);
	float facing = dot(at / max(length(at), 0.001), normalize(vec2(-1.0, -1.4)));
	vec3 edge = facing > 0.0 ? vec3_splat(1.0) : tint * 0.2;
	colour = mix(colour, edge, facet.b * (0.5 + 0.5 * abs(facing)));

	gl_FragColor = vec4(colour, facet.a);
}
