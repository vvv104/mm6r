$input v_texcoord0, v_world, v_shade, v_face

// Original look: the texture as is; transparent texels are cut out. With
// u_lighting.y set, the original's indoor lighting darkens it
// (assets/indoor_lighting.h has the same formula). A light of a sector's
// list lights a face of that sector alone, and only from in front of its
// plane (read from the exe, 0x493a90; v_face: the plane's normal and the
// sector counted from 1, 0 for any). u_color tints the result
// (white for faces; debug lines use a white texture). Outdoors what lies
// beyond the square the party walks fades into the fog (assets/outdoor_lighting.h),
// and all into the map's own fog by the view depth (rules/weather.h).
// u_reach draws a red line where a sphere meets the face (a spell's reach).
// Outdoors with u_daylight.w set, our own light in place of the darkness of
// the hour: the sky's light, and the sun's or the moon's by how the face
// (v_face.xyz) turns to it (assets::daylit); the lights near add theirs.
// With u_shadow.x set, what something stands in front of towards that light
// takes none of its direct light (render/shadow_map.h): the depth of the
// first of the squares that holds the point, compared at four places a
// texel apart; the point is moved off its face by a texel or so along the
// face's normal and towards the light, so that a face does not shade itself.
// A sprite takes the shadow of one point (u_shadowPoint), between its tint
// in the shadow (u_shade) and in the light (u_color). With u_shadow.z set,
// the clouds of the sky (clouds.sh) shade that light too where they stand
// on its way: the ground under a cloud before the sun gets the sky's light
// alone, as under a house.

#include <bgfx_shader.sh>

#include "clouds.sh"
#include "sky.sh"
#include "water.sh"

#define MAX_LIGHTS 32

SAMPLER2D(s_texture, 0);
SAMPLER2DSHADOW(s_shadow0, 1);
SAMPLER2DSHADOW(s_shadow1, 2);
SAMPLER2DSHADOW(s_shadow2, 3);
SAMPLER2DSHADOW(s_shadow3, 4);
uniform vec4 u_color;
uniform vec4 u_lighting;                    // x: light count, y: 1 to light, z: depth of full darkness,
                                            // w: uniform darkness (0 or more) instead of the depth term
uniform vec4 u_lights[MAX_LIGHTS];          // xyz: position, w: radius
uniform vec4 u_lightBrightness[MAX_LIGHTS]; // x: brightness 0..31, y: its sector counted from 1 (0: any)
uniform vec4 u_fog;                         // rgb: the fog over the neighbouring maps, w: 1 to draw it
uniform vec4 u_fogEdge;                     // x: the edge, y: the depth (assets::fogShare)
uniform vec4 u_mist;                        // rgb: the map's fog, w: its share beyond its end (0: none)
uniform vec4 u_mistRange;                   // x: where it begins, y: where it is whole
uniform vec4 u_daylight;                    // xyz: towards the sun or the moon, w: 1 for our own light
uniform vec4 u_direct;                      // rgb: its light on a face turned to it
uniform vec4 u_ambient;                     // rgb: the sky's light
uniform vec4 u_reach;                       // xyz: a sphere's centre, w: its radius (0: none)
uniform vec4 u_reachWave;                   // x: the seconds its waves run by
uniform vec4 u_shadow;                      // x: 1 to shade, y: a texel in texture coordinates
uniform vec4 u_shadowTexel;                 // a texel of each square in map units
uniform mat4 u_shadowMtx[4];                // from the world to each square's texture and depth
uniform vec4 u_shadowPoint;                 // xyz: a sprite's point, w: 1 to take its shadow
uniform vec4 u_shade;                       // rgb: a sprite's tint in the shadow

bool withinSquare(vec4 at)
{
	const float edge = 0.01;
	return at.x > edge && at.x < 1.0 - edge && at.y > edge && at.y < 1.0 - edge && at.z < 1.0;
}

#define SHADOW_TAPS(s, at, d) (0.25 * ( \
	shadow2D(s, vec3(at.xy + vec2(-d, -d), at.z)) + shadow2D(s, vec3(at.xy + vec2(d, -d), at.z)) + \
	shadow2D(s, vec3(at.xy + vec2(-d, d), at.z)) + shadow2D(s, vec3(at.xy + vec2(d, d), at.z))))

// How much of the light the clouds let through to `world`: where its way
// up to the clouds' plane meets them (the plane taken at its height above
// the camera, the ground's own height small beside it).
float cloudLight(vec3 world)
{
	vec3 towards = u_daylight.xyz;
	vec2 at = world.xy + towards.xy * (u_skyPlane.x / max(towards.z, 0.05));
	return 1.0 - 0.92 * cloudDensity(at);
}

// 1 where the light reaches `world`, 0 in a shadow; `normal` of its face, or
// none.
float sunlit(vec3 world, vec3 normal)
{
	if (u_shadow.x < 0.5)
	{
		return 1.0;
	}
	vec3 n = dot(normal, normal) > 0.0001 ? normalize(normal) : vec3_splat(0.0);
	vec3 towards = u_daylight.xyz;
	float d = u_shadow.y;
	vec4 at = mul(u_shadowMtx[0], vec4(world + (n * 1.5 + towards * 1.5) * u_shadowTexel.x, 1.0));
	if (withinSquare(at))
	{
		return SHADOW_TAPS(s_shadow0, at, d);
	}
	at = mul(u_shadowMtx[1], vec4(world + (n * 1.5 + towards * 1.5) * u_shadowTexel.y, 1.0));
	if (withinSquare(at))
	{
		return SHADOW_TAPS(s_shadow1, at, d);
	}
	at = mul(u_shadowMtx[2], vec4(world + (n * 1.5 + towards * 1.5) * u_shadowTexel.z, 1.0));
	if (withinSquare(at))
	{
		return SHADOW_TAPS(s_shadow2, at, d);
	}
	at = mul(u_shadowMtx[3], vec4(world + (n * 1.5 + towards * 1.5) * u_shadowTexel.w, 1.0));
	if (withinSquare(at))
	{
		return SHADOW_TAPS(s_shadow3, at, d);
	}
	return 1.0;
}

void main()
{
	vec4 color = texture2D(s_texture, v_texcoord0);
	if (color.a < 0.5)
	{
		discard;
	}
	// The water: its own colour under the waves, not its texture's pattern.
	if (u_water.x > 0.5)
	{
		color.rgb = u_waterColour.rgb;
	}
	if (u_lighting.y > 0.5)
	{
		bool daylit = u_daylight.w > 0.5;
		float level = daylit ? 31.0 : (u_lighting.w >= 0.0 ? u_lighting.w : v_shade.y * clamp(v_shade.x / u_lighting.z, 0.0, 1.0));
		for (int i = 0; i < MAX_LIGHTS; ++i)
		{
			if (float(i) >= u_lighting.x)
			{
				break;
			}
			bool otherSector = v_face.w > 0.5 && u_lightBrightness[i].y > 0.5 &&
			                   abs(v_face.w - u_lightBrightness[i].y) > 0.5;
			bool behind = dot(v_face.xyz, u_lights[i].xyz - v_world) < 0.0;
			float distanceToLight = distance(v_world, u_lights[i].xyz);
			if (!otherSector && !behind && distanceToLight < u_lights[i].w)
			{
				level = min(level, 31.0 - u_lightBrightness[i].x * (1.0 - distanceToLight / u_lights[i].w));
			}
		}
		float near = clamp((31.0 - level) / 31.0, 0.0, 1.0);
		if (daylit)
		{
			float facing = dot(v_face.xyz, v_face.xyz) > 0.0001 ? max(dot(normalize(v_face.xyz), u_daylight.xyz), 0.0) : 0.6;
			if (facing > 0.0)
			{
				facing *= sunlit(v_world, v_face.xyz);
				if (u_shadow.z > 0.5)
				{
					facing *= cloudLight(v_world);
				}
			}
			vec3 light = u_ambient.rgb + u_direct.rgb * facing;
			color.rgb *= max(light, vec3_splat(near));
			// Wet after rain: what faces up darker, as soaked ground is.
			if (u_clouds.z > 0.0 && u_water.x < 0.5 && dot(v_face.xyz, v_face.xyz) > 0.0001)
			{
				color.rgb *= 1.0 - 0.35 * u_clouds.z * smoothstep(0.3, 0.9, normalize(v_face.xyz).z);
			}
			// Water: the sea, the rivers, the wells and the fountains, under
			// waves that mirror the sky (water.sh).
			if (u_water.x > 0.5)
			{
				vec3 towardsEye = u_eye.xyz - v_world;
				float far = length(towardsEye);
				vec4 haze = vec4(u_mist.rgb, u_mist.w > 0.0 ? 1.0 : 0.0);
				color.rgb = waterSurface(color.rgb, v_world, towardsEye / max(far, 1.0), far, haze);
			}
		}
		else
		{
			color.rgb *= near;
		}
	}
	if (u_shadowPoint.w > 0.5)
	{
		float lit = sunlit(u_shadowPoint.xyz, vec3_splat(0.0));
		if (u_shadow.z > 0.5)
		{
			lit *= cloudLight(u_shadowPoint.xyz);
		}
		gl_FragColor = color * vec4(mix(u_shade.rgb, u_color.rgb, lit), u_color.a);
	}
	else
	{
		gl_FragColor = color * u_color;
	}
	// Where the sphere of a spell's reach meets the face: a green line some
	// two pixels wide at any distance; green waves run within it from its edge to its centre.
	if (u_reach.w > 0.0)
	{
		float away = distance(v_world, u_reach.xyz) - u_reach.w;
		float stroke = 1.0 - smoothstep(0.0, 2.0 * fwidth(away), abs(away));
		// Within it, green waves running from its edge in to its centre, one a
		// second, 256 apart.
		if (away < 0.0)
		{
			float crest = 0.5 + 0.5 * sin(6.2831853 * (-away / 256.0 - u_reachWave.x));
			gl_FragColor.rgb = mix(gl_FragColor.rgb, vec3(0.1, 1.0, 0.2), 0.04 + 0.2 * crest * crest);
		}
		gl_FragColor.rgb = mix(gl_FragColor.rgb, vec3(0.2, 1.0, 0.3), stroke);
	}
	float t = clamp((max(abs(v_world.x), abs(v_world.y)) - u_fogEdge.x) / u_fogEdge.y, 0.0, 1.0);
	gl_FragColor.rgb = mix(gl_FragColor.rgb, u_fog.rgb, t * t * (3.0 - 2.0 * t) * u_fog.w);
	if (u_mist.w > 0.0)
	{
		float m = clamp((v_shade.x - u_mistRange.x) / max(u_mistRange.y - u_mistRange.x, 1.0), 0.0, 1.0);
		gl_FragColor.rgb = mix(gl_FragColor.rgb, u_mist.rgb, m * u_mist.w);
	}
}
