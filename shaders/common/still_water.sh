#ifndef MM6R_STILL_WATER_SH
#define MM6R_STILL_WATER_SH

// The still water of the dungeons (assets/still_water.h, 05-rendering.md,
// the user's design): no waves; the surface sways a little, slow and broad,
// and now and then a drop falls into it and rings spread from where it fell,
// fading as they widen. The drops fall within the pools only, where the
// program puts them (assets::stillDrops, frameDrop), with the rings stirred
// under a fireball flying low over the water or by it.

#include "frame_data.sh"

// frameDrop(i): xy where a drop fell, z how long ago (seconds; below 0: none), w how strong.
#define STILL_DROPS 32

// How fast a ring widens (map units a second) and how long between its crests.
#define STILL_SPEED 90.0
#define STILL_CRESTS 0.22

// The surface at `at` (map units on the floor) `seconds` on: xy how it leans
// (a slope each way), z the glint on the rings' crests.
vec3 stillWater(vec2 at, float seconds)
{
	vec2 lean = 0.06 * vec2(sin(at.x * 0.006 + seconds * 0.5 + 1.7 * sin(at.y * 0.004 + seconds * 0.3)),
		sin(at.y * 0.007 - seconds * 0.45 + 1.7 * sin(at.x * 0.005 - seconds * 0.35)));
	float glint = 0.0;
	for (int i = 0; i < STILL_DROPS; ++i)
	{
		vec4 drop = frameDrop(i);
		float age = drop.z;
		if (age < 0.0)
		{
			continue;
		}
		vec2 off = at - drop.xy;
		float d = length(off);
		float x = d - age * STILL_SPEED;
		if (x > 30.0 || x < -150.0 || d < 0.001)
		{
			continue;
		}
		// A train of crests behind the front, the rings fading as they go.
		float train = exp(-x * x / 2400.0);
		float fade = exp(-age * 0.8) * smoothstep(0.0, 0.15, age) * 80.0 / (80.0 + d) * drop.w;
		lean += (off / d) * cos(x * STILL_CRESTS) * train * fade * 1.2;
		glint += max(sin(x * STILL_CRESTS), 0.0) * train * fade * 0.5;
	}
	return vec3(lean, glint);
}

#endif // MM6R_STILL_WATER_SH
