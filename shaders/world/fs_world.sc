$input v_texcoord0, v_world, v_shade, v_face, v_range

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

#include "frame_data.sh"
#include "clouds.sh"
#include "sky.sh"
#include "still_water.sh"
#include "water.sh"

// A lookup with the screen's slopes given. For OpenGL (GLSL 1.20) shaderc
// names it textureGradARB, which no driver knows, and the shader does not
// compile (ADR-0019); nor may the level be left to the lookup, inside
// branches it is undefined (the textures came out blurred). There the level
// is found from the same slopes, the texture's mip filtering without its
// anisotropy.
#if BGFX_SHADER_LANGUAGE_GLSL
float gradLevel(vec2 _dPdx, vec2 _dPdy, vec2 _size)
{
	vec2 across = _dPdx * _size;
	vec2 down = _dPdy * _size;
	return max(0.0, 0.5 * log2(max(max(dot(across, across), dot(down, down)), 1e-8)));
}
#define gradLookup(_sampler, _coord, _dPdx, _dPdy) \
	texture2DLod(_sampler, _coord, gradLevel(_dPdx, _dPdy, vec2(textureSize(_sampler, 0))))
#else
#define gradLookup(_sampler, _coord, _dPdx, _dPdy) texture2DGrad(_sampler, _coord, _dPdx, _dPdy)
#endif

#define MAX_LIGHTS 32
#define MAX_FIRE_LIGHTS 16

SAMPLER2D(s_texture, 0);
SAMPLER2DSHADOW(s_shadow0, 1);
SAMPLER2DSHADOW(s_shadow1, 2);
SAMPLER2DSHADOW(s_shadow2, 3);
SAMPLER2DSHADOW(s_shadow3, 4);
SAMPLER2D(s_reflection, 5);
SAMPLER2D(s_shore, 6);
SAMPLER2D(s_textureHeld, 8);  // s_texture held at its edges both ways
SAMPLER2D(s_textureHeldU, 9); // across u alone
SAMPLER2D(s_textureHeldV, 10); // across v alone
SAMPLER2DSHADOW(s_fireShadow, 11); // the depth round our fires (render/fire_shadows.h)
SAMPLER2D(s_bottom, 12); // still water's bottom: its pool's stone (u_uvOffset.w 1)
uniform vec4 u_color;
uniform vec4 u_uvOffset; // w: 1 for still water with a bottom of its own (s_bottom)
uniform vec4 u_lighting;                    // x: light count, y: 1 to light, z: depth of full darkness,
                                            // w: uniform darkness (0 or more) instead of the depth term
// The lights, their brightness and our fires' lights and colours: frame_data.sh.
uniform vec4 u_fireCount;                    // x: how many
uniform vec4 u_fireShadow;                   // x: how many of the first cast shadows, y: a texel of the atlas,
                                             // z: how far a side sees, w: 1 if the atlas's rows run from the bottom
uniform vec4 u_firePoint;                    // a sprite: xyz its middle, w its size (0: not a sprite)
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
// From the world to each square's texture and depth: frameShadowMtx (frame_data.sh).
uniform vec4 u_shadowPoint;                 // xyz: a sprite's point, w: 1 to take its shadow
uniform vec4 u_shade;                       // rgb: a sprite's tint in the shadow
uniform vec4 u_clip;                        // x: 1 to draw nothing below the height y (the mirrored world),
                                            // z: 1 to draw a face with a plane (v_face) only from its front
uniform vec4 u_shore;                       // x: 1 if s_shore holds how far the land is, y: its full value in map
                                            // units, z: half the terrain's width, w: 1 drawing the ground
                                            // (red: the distance from the water's edge, seaward above 0.5)
uniform vec4 u_reflect;                     // x: 1 if the mirrored world's picture is there, yz: 1 over the view's
                                            // size in pixels, w: the water's level it is mirrored at

// The shadowed fires (render::kShadowedFires, the atlas's rows) and the sides
// of each (its columns).
#define FIRE_SHADOW_ROWS 16
#define FIRE_SHADOW_SIDES 6

// Where in the atlas a point lies that fire `i` sees at `seen` (the point less
// the fire's place) on side `side` of its cube (+x, -x, +y, -y, +z, -z): the
// point across, up and along the side's way as the side's view sees it, through
// its perspective, into the side's square (render::fireShadowPlace has the same).
vec2 fireSquare(int i, int side, vec3 seen)
{
	vec3 way = side == 0 ? vec3(-seen.y, seen.z, seen.x)
	         : (side == 1 ? vec3(seen.y, seen.z, -seen.x)
	         : (side == 2 ? vec3(seen.x, seen.z, seen.y)
	         : (side == 3 ? vec3(-seen.x, seen.z, -seen.y)
	         : (side == 4 ? vec3(seen.y, seen.x, seen.z) : vec3(-seen.y, seen.x, -seen.z)))));
	vec2 seenAt = way.xy * (u_fireShadow.z / way.z);
	bool fromBottom = u_fireShadow.w > 0.5;
	float row = fromBottom ? float(FIRE_SHADOW_ROWS - 1 - i) : float(i);
	float flip = fromBottom ? 1.0 : -1.0;
	return vec2((float(side) + 0.5 + 0.5 * seenAt.x) / float(FIRE_SHADOW_SIDES),
	            (row + 0.5 + 0.5 * flip * seenAt.y) / float(FIRE_SHADOW_ROWS));
}

// 1 where fire `i` sees `world` (of a face `normal`, or zero), 0 in its
// shadow: the side of its cube the point lies on, four samples half a texel
// apart there of the distance kept, as a share of its reach (that of
// render::fireShadowReach), against the point's own; the same whichever
// side sees a point, so that no seam shows where two meet. The point is pushed off its face and towards
// the fire a little, the more the farther, so that a face does not shade
// itself.
float fireSeen(int i, vec3 world, vec3 normal)
{
	vec4 fire = frameFireLight(i);
	vec3 off = world - fire.xyz;
	float away = length(off);
	vec3 lifted = world - off / max(away, 0.001) * (1.0 + away * 0.01);
	if (dot(normal, normal) > 0.0001)
	{
		lifted += normalize(normal) * (1.0 + away * 0.006);
	}
	// The side by the point looked up, not the one on the face: pushed off
	// the face it can cross into the next side, and its samples would then
	// reach past its side's square into the next one's (thin dark lines
	// along where two sides meet).
	vec3 seen = lifted - fire.xyz;
	vec3 size = abs(seen);
	int side = size.x >= size.y && size.x >= size.z ? (seen.x >= 0.0 ? 0 : 1)
	         : (size.y >= size.z ? (seen.y >= 0.0 ? 2 : 3) : (seen.z >= 0.0 ? 4 : 5));
	vec3 at = vec3(fireSquare(i, side, seen), length(seen) / max(fire.w, 12.0));
	float t = u_fireShadow.y * 0.5;
	float lit = shadow2D(s_fireShadow, vec3(at.xy + vec2(-t, -t), at.z));
	lit += shadow2D(s_fireShadow, vec3(at.xy + vec2(t, -t), at.z));
	lit += shadow2D(s_fireShadow, vec3(at.xy + vec2(-t, t), at.z));
	lit += shadow2D(s_fireShadow, vec3(at.xy + vec2(t, t), at.z));
	return lit * 0.25;
}

// Our fires' light on `world` of a face `normal` (zero: a sprite, by half),
// added over the rest (assets/fire_light.h has the same formula), in their
// shadows none; in w how deep in a fire's shadow it lies (its falloff where
// the fire does not see it), by which the rest of its light dims, so that a
// shadow stands out (the user's wish). A sprite's point (`reach` its size)
// is taken towards each fire by its size, so that its own shadow does not
// shade it.
vec4 fireLight(vec3 world, vec3 normal, float reach)
{
	vec3 sum = vec3_splat(0.0);
	float dark = 0.0;
	float length2 = dot(normal, normal);
	for (int i = 0; i < MAX_FIRE_LIGHTS; ++i)
	{
		if (float(i) >= u_fireCount.x)
		{
			break;
		}
		vec4 fire = frameFireLight(i);
		vec3 towards = fire.xyz - world;
		float away = length(towards);
		if (away < fire.w)
		{
			float fall = 1.0 - away / fire.w;
			float facing = length2 > 0.0001 ? max(dot(normal * inversesqrt(length2), towards / max(away, 0.001)), 0.0) : 0.5;
			if (facing > 0.0 && float(i) < u_fireShadow.x)
			{
				float seen = fireSeen(i, world + towards / max(away, 0.001) * min(reach, away * 0.8), normal);
				facing *= seen;
				dark = max(dark, sqrt(fall) * (1.0 - seen));
			}
			sum += frameFireColour(i).rgb * (fall * fall * facing);
		}
	}
	return vec4(sum, dark);
}

// How much of the rest of the light stays deep in a fire's shadow.
#define FIRE_SHADOW_KEEPS 0.3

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
	vec4 at = mul(frameShadowMtx(0), vec4(world + (n * 1.5 + towards * 1.5) * u_shadowTexel.x, 1.0));
	if (withinSquare(at))
	{
		return SHADOW_TAPS(s_shadow0, at, d);
	}
	at = mul(frameShadowMtx(1), vec4(world + (n * 1.5 + towards * 1.5) * u_shadowTexel.y, 1.0));
	if (withinSquare(at))
	{
		return SHADOW_TAPS(s_shadow1, at, d);
	}
	at = mul(frameShadowMtx(2), vec4(world + (n * 1.5 + towards * 1.5) * u_shadowTexel.z, 1.0));
	if (withinSquare(at))
	{
		return SHADOW_TAPS(s_shadow2, at, d);
	}
	at = mul(frameShadowMtx(3), vec4(world + (n * 1.5 + towards * 1.5) * u_shadowTexel.w, 1.0));
	if (withinSquare(at))
	{
		return SHADOW_TAPS(s_shadow3, at, d);
	}
	return 1.0;
}

// Where over s_shore the point `at` of the terrain lies.
vec2 shoreAcross(vec2 at)
{
	return vec2(at.x + u_shore.z, u_shore.z - at.y) / (2.0 * u_shore.z);
}

// The waves washing onto the shore at `edge` map units from the water's edge
// (seaward above 0, inland below), `seconds` on, at the point `at`: x how much
// foam, y how much the wash covers it. The wash runs up the land and back
// every few seconds, not all along the shore at once; its front is ragged and
// soft, the foam solid behind it and lacy farther out.
vec2 shoreWash(float edge, vec2 at, float seconds)
{
	float swell = 0.5 + 0.5 * sin(seconds * 1.25 + 6.2831853 * fbm(at / 700.0));
	float front = mix(-110.0, 10.0, swell);
	float d = edge + (fbm(at / 45.0 + vec2(seconds * 0.03, 0.0)) - 0.5) * 60.0;
	float covered = smoothstep(front - 25.0, front + 15.0, d);
	float width = 90.0 + 60.0 * (1.0 - swell);
	float lace = smoothstep(0.35, 0.6, fbm(at / 60.0 + vec2(seconds * 0.05, seconds * -0.04)));
	float rim = 1.0 - smoothstep(front + width * 0.4, front + width, d);
	float solid = 1.0 - smoothstep(front, front + width * 0.45, d);
	return vec2(covered * clamp(max(rim * lace, solid * 0.85), 0.0, 0.85), covered);
}

void main()
{
	// Smoothed, the texture is taken from no farther than the face's own
	// range of it: no line of its other edge, nor of a part of it past the
	// face, where the face ends. The coordinates are kept inside the range by
	// the reach of the pixel's filtering there, from their slopes (the mip
	// level and the slant: half the pixel's footprint, half a texel at the
	// least); and
	// along an axis over which the face lies within one copy of the texture,
	// that copy is held at its edges by the sampler too; a face over more
	// than one copy along an axis repeats it there (assets::heldAxes,
	// assets::findTextureSeams). The sampler is picked by the face, the
	// slopes taken before it.
	vec2 uv = v_texcoord0;
	vec2 slopeX = dFdx(uv);
	vec2 slopeY = dFdy(uv);
	// Still water (indoors, u_water.x 3): its sway and the rings of drops
	// bend what is seen through it, some texels at most (still_water.sh).
	bool stillFace = u_water.x > 2.5;
	vec3 still = vec3_splat(0.0);
	if (stillFace)
	{
		still = stillWater(v_world.xy, u_water.y);
		uv += still.xy * 8.0 / vec2(textureSize(s_texture, 0));
	}
	vec4 color;
	if (v_range.x <= v_range.z)
	{
		vec2 reach = 0.5 * max(max(abs(slopeX), abs(slopeY)), 1.0 / vec2(textureSize(s_texture, 0)));
		vec2 least = min(v_range.xy + reach, (v_range.xy + v_range.zw) * 0.5);
		vec2 most = max(v_range.zw - reach, least);
		vec2 kept = clamp(uv, least, most);
		const float slack = 0.001;
		vec2 copy = floor(v_range.xy + slack);
		bool holdU = v_range.z <= copy.x + 1.0 + slack;
		bool holdV = v_range.w <= copy.y + 1.0 + slack;
		vec2 within = vec2(holdU ? clamp(kept.x - copy.x, 0.0, 1.0) : kept.x,
		                   holdV ? clamp(kept.y - copy.y, 0.0, 1.0) : kept.y);
		if (holdU && holdV)
		{
			color = gradLookup(s_textureHeld, within, slopeX, slopeY);
		}
		else if (holdU)
		{
			color = gradLookup(s_textureHeldU, within, slopeX, slopeY);
		}
		else if (holdV)
		{
			color = gradLookup(s_textureHeldV, within, slopeX, slopeY);
		}
		else
		{
			color = gradLookup(s_texture, kept, slopeX, slopeY);
		}
	}
	else
	{
		color = gradLookup(s_texture, uv, slopeX, slopeY);
	}
	// A fountain's falling water, marked in its picture (u_water.x 2;
	// water_sprites.h): drawn as water at the end.
	vec3 painted = color.rgb;
	float falling = u_water.x > 1.5 && u_water.x < 2.5 ? clamp((0.95 - color.a) / 0.15, 0.0, 1.0) : 0.0;
	bool waterFace = u_water.x > 0.5 && u_water.x < 1.5;
	// A pixel's sides on the face in map units (for the water's waves),
	// taken before any branch.
	vec2 sideX = dFdx(v_world.xy);
	vec2 sideY = dFdy(v_world.xy);
	if (color.a < 0.5)
	{
		discard;
	}
	// The mirrored world: nothing under the water.
	if (u_clip.x > 0.5 && v_world.z < u_clip.y - 1.0)
	{
		discard;
	}
	// A face seen from behind its plane is not there (indoors): the eye is
	// where the view's inverse takes the origin.
	if (u_clip.z > 0.5 && dot(v_face.xyz, v_face.xyz) > 0.25)
	{
		vec3 eye = mul(u_invView, vec4(0.0, 0.0, 0.0, 1.0)).xyz;
		if (dot(v_face.xyz, eye - v_world) < 0.0)
		{
			discard;
		}
	}
	// The water: its own colour under the waves, not its texture's pattern.
	if (waterFace)
	{
		color.rgb = u_waterColour.rgb;
	}
	// Still water: its bottom seen through it, of its pool's stone where it
	// has one (laid flat by the map's units, bent by the surface), else its
	// own texture; tinted by the water and darker for the depth; lighter
	// where the surface leans toward the eye, darker away, the rings'
	// crests glinting.
	if (stillFace)
	{
		if (u_uvOffset.w > 0.5)
		{
			vec2 size = vec2(textureSize(s_bottom, 0));
			vec2 at = v_world.xy / size;
			color.rgb = gradLookup(s_bottom, at + still.xy * 6.0 / size, dFdx(at), dFdy(at)).rgb;
		}
		vec2 toEye = u_eye.xy - v_world.xy;
		float facing = dot(still.xy, toEye / max(length(toEye), 1.0));
		color.rgb *= vec3(0.58, 0.72, 0.74) * (1.0 + 1.5 * facing + still.z);
	}
	if (u_lighting.y > 0.5)
	{
		vec3 unlit = color.rgb;
		bool daylit = u_daylight.w > 0.5;
		float level = daylit ? 31.0 : (u_lighting.w >= 0.0 ? u_lighting.w : v_shade.y * clamp(v_shade.x / u_lighting.z, 0.0, 1.0));
		for (int i = 0; i < MAX_LIGHTS; ++i)
		{
			if (float(i) >= u_lighting.x)
			{
				break;
			}
			vec4 light = frameLight(i);
			vec4 brightness = frameBrightness(i);
			bool otherSector = v_face.w > 0.5 && brightness.y > 0.5 &&
			                   abs(v_face.w - brightness.y) > 0.5;
			// In front of the plane or on it, as the exe (0x493a90): a light
			// on a wall's plane (a torch on it) lights it; a unit of slack,
			// else the point's rounding draws stripes of light and dark.
			bool behind = dot(v_face.xyz, light.xyz - v_world) < -1.0;
			float distanceToLight = distance(v_world, light.xyz);
			if (!otherSector && !behind && distanceToLight < light.w)
			{
				level = min(level, 31.0 - brightness.x * (1.0 - distanceToLight / light.w));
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
			// The shore of the open water: wet by it, and the waves washing
			// onto it (the water's side is drawn with the water).
			if (u_shore.x > 0.5 && u_shore.w > 0.5 && v_world.z < 96.0)
			{
				vec4 shoreAt = texture2DLod(s_shore, shoreAcross(v_world.xy), 0.0);
				float edge = (shoreAt.r * 2.0 - 1.0) * u_shore.y;
				float open = smoothstep(1100.0, 1800.0, shoreAt.g * u_shore.y);
				if (edge > -240.0 && open > 0.0)
				{
					vec3 lit = u_ambient.rgb + u_direct.rgb * max(u_daylight.z, 0.0);
					vec2 wash = shoreWash(edge, v_world.xy, u_water.y) * open;
					wash.x *= foamShare();
					color.rgb *= 1.0 - 0.3 * open * (1.0 - smoothstep(-220.0, -60.0, edge));
					color.rgb = mix(color.rgb, u_waterColour.rgb * lit * 1.2, wash.y * 0.55);
					color.rgb = mix(color.rgb, lit * 1.05, wash.x);
				}
			}
			// Wet after rain: what faces up darker, as soaked ground is.
			if (u_clouds.z > 0.0 && !waterFace && dot(v_face.xyz, v_face.xyz) > 0.0001)
			{
				color.rgb *= 1.0 - 0.35 * u_clouds.z * smoothstep(0.3, 0.9, normalize(v_face.xyz).z);
			}
			// Water: the sea, the rivers, the wells and the fountains, under
			// waves that mirror the sky (water.sh).
			if (waterFace)
			{
				vec3 towardsEye = u_eye.xyz - v_world;
				float far = length(towardsEye);
				vec4 haze = vec4(u_mist.rgb, u_mist.w > 0.0 ? 1.0 : 0.0);
				// By the shore (the sea's and the rivers' water, not a well's): the
				// shallow water lighter; where the water about is open (the sea,
				// not a river), the waves' foam running in to the land and a
				// broken line of it where they break; in a river, its current.
				vec3 lit = u_ambient.rgb + u_direct.rgb * max(u_daylight.z, 0.0);
				float shallow = 0.0;
				float foam = 0.0;
				float river = 0.0;
				vec2 down = vec2(1.0, 0.0);
				if (u_shore.x > 0.5 && abs(v_world.z) < 16.0)
				{
					vec4 shoreAt = texture2DLod(s_shore, shoreAcross(v_world.xy), 0.0);
					float edge = (shoreAt.r * 2.0 - 1.0) * u_shore.y;
					float land = max(edge, 0.0);
					float open = smoothstep(1100.0, 1800.0, shoreAt.g * u_shore.y);
					shallow = 1.0 - smoothstep(0.0, 1400.0, land);
					foam = shoreWash(edge, v_world.xy, u_water.y).x * open * foamShare();
					vec2 flow = shoreAt.ba * 2.0 - 1.0;
					river = (1.0 - open) * smoothstep(0.3, 0.6, length(flow));
					down = length(flow) > 0.001 ? normalize(flow) : down;
				}
				vec4 waves = seaWaves(v_world.xy, sideX, sideY, down, river);
				// A fountain's water falling into its pool.
				vec3 splash = splashes(v_world);
				waves.xy += splash.xy;
				foam = max(foam, splash.z);
				vec3 normal = wavesNormal(waves);
				// The shores, the houses and the trees mirrored, where the water
				// lies at the level they were mirrored at (not a well's), shaken
				// by the waves; the picture is upside down.
				vec4 near = vec4_splat(0.0);
				if (u_reflect.x > 0.5 && abs(v_world.z - u_reflect.w) < 16.0)
				{
					vec2 uv = gl_FragCoord.xy * u_reflect.yz + normal.xy * 0.05;
					near = texture2DLod(s_reflection, vec2(uv.x, 1.0 - uv.y), 0.0);
				}
				color.rgb = mix(color.rgb, color.rgb * 1.4 + vec3(0.03, 0.08, 0.07) * lit, shallow * 0.55);
				color.rgb = waterSurface(color.rgb, v_world, towardsEye / max(far, 1.0), normal, haze, near);
				float sunOn = sunlit(v_world, v_face.xyz) * cloudLight(v_world) * (1.0 - 0.7 * clamp(u_mist.w, 0.0, 1.0));
				color.rgb += sunOnWater(towardsEye / max(far, 1.0), waves, sunOn) * (1.0 - near.a * 0.5);
				color.rgb = mix(color.rgb, lit * 1.05, foam);
			}
		}
		else
		{
			color.rgb *= near;
		}
		vec4 fire = fireLight(v_world, v_face.xyz, 0.0);
		color.rgb = color.rgb * mix(1.0, FIRE_SHADOW_KEEPS, fire.w) + unlit * fire.rgb;
		// Still water: the world mirrored in it over the bottom (the walls,
		// the fires, what stands by), shaken by the surface; the more, the
		// lower the eye looks across it.
		if (stillFace && u_reflect.x > 0.5 && abs(v_world.z - u_reflect.w) < 16.0)
		{
			vec3 toEye = normalize(u_eye.xyz - v_world);
			float mirrors = 0.35 + 0.6 * pow(1.0 - max(toEye.z, 0.0), 4.0);
			vec2 uv = gl_FragCoord.xy * u_reflect.yz + still.xy * 0.04;
			vec4 seen = texture2DLod(s_reflection, vec2(uv.x, 1.0 - uv.y), 0.0);
			color.rgb = mix(color.rgb, seen.rgb, mirrors * seen.a);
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
	// A sprite: our fires' light at its middle, shadowed.
	if (u_firePoint.w > 0.0)
	{
		vec4 fire = fireLight(u_firePoint.xyz, vec3_splat(0.0), u_firePoint.w);
		gl_FragColor.rgb = gl_FragColor.rgb * mix(1.0, FIRE_SHADOW_KEEPS, fire.w) + color.rgb * fire.rgb;
	}
	if (falling > 0.0)
	{
		gl_FragColor.rgb = mix(gl_FragColor.rgb, fallingWater(painted, u_color.rgb, v_world), falling);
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
