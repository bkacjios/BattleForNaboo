// Ray-traced sun shadows (modern_rt.c): does a ray from o toward the sun hit a triangle of the hierarchy in s_rt?
SAMPLER2D(s_rt, 2);
uniform vec4 u_shadow;   // x 1: sun shadows fall on this draw; y texel of the first triangle; z root node of its group;
                         // w 1: it is terrain, lit by the sun here (game_fs.sh)
uniform vec4 u_sun;      // xyz toward the sun, view space; w the terrain's mean brightness, < 0: how much shadows take
// The level's heights (modern_exec.c's RtHeights), 0.5 units apart from the level box's corner: terrain shadows.
SAMPLER2D(s_heights, 3);
uniform vec4 u_world[3];    // view -> world: rows of rotation and translation
uniform vec4 u_heightMap;   // x, y the corner (x, z); z 1: the heights shadow this draw; w 1 up is +y, -1 -y
uniform vec4 u_heightSize;  // x, y samples; z samples per unit; w > 0: the sun's shadows only from what is nearer
uniform vec4 u_heightTop;   // x the greatest height, y the least; z 1: s_shade holds for this draw's sun
// How high above each of the heights the ground's shadows reach (modern_shade.c), upwards: x for terrain, y for models.
SAMPLER2D(s_shade, 5);   // 4 is fs_post.sc's

vec4 rtTexel(int i)
{
	int row = i / 2048;
	return texelFetch(s_rt, ivec2(i - row * 2048, row), 0);
}

// Does the ray meet the box before tMax? (The ambient occlusion's rays are short: without it they would open every box
// on their line.)
bool rtBox(vec3 o, vec3 invD, vec3 lo, vec3 hi, float tMax)
{
	vec3 t0 = (lo - o) * invD;
	vec3 t1 = (hi - o) * invD;
	vec3 tn = min(t0, t1);
	vec3 tf = max(t0, t1);
	float a = max(max(tn.x, tn.y), max(tn.z, 0.0));
	float b = min(min(min(tf.x, tf.y), tf.z), tMax);
	return a <= b;
}

// front: the side of e1 x e2 (1) or the other (-1) that alone casts, 0 both. Hits between tMin and tMax count.
bool rtTri(vec3 o, vec3 d, vec3 a, vec3 b, vec3 c, float front, float tMin, float tMax)
{
	vec3 e1 = b - a;
	vec3 e2 = c - a;
	if (front * dot(cross(e1, e2), d) > 0.0)
		return false;            // the ray meets its back
	vec3 p = cross(d, e2);
	float det = dot(e1, p);
	if (abs(det) < 1e-12)
		return false;
	float inv = 1.0 / det;
	vec3 s = o - a;
	float u = dot(s, p) * inv;
	if (u < 0.0 || u > 1.0)
		return false;
	vec3 q = cross(s, e1);
	float v = dot(d, q) * inv;
	if (v < 0.0 || u + v > 1.0)
		return false;
	float t = dot(e2, q) * inv;
	return t > tMin && t < tMax;
}

float rtSample(ivec2 i)
{
	return texelFetch(s_heights, clamp(i, ivec2(0, 0), ivec2(u_heightSize.xy) - 1), 0).x;
}

// The ground's height as World_GetHeight has it, which the terrain drawn is: the two triangles of the quad, split where
// fx == fz. Filtered between the samples it would bulge over them on a curved slope, and shadow it in blotches.
float rtHeight(vec2 xz)
{
	vec2 g = (xz - u_heightMap.xy) * u_heightSize.z;
	vec2 c = floor(g);
	vec2 f = g - c;
	ivec2 i = ivec2(c);
	if (f.x - f.y >= 0.0) {
		float base = rtSample(i + ivec2(1, 0));
		return base + (1.0 - f.x) * (rtSample(i) - base) + f.y * (rtSample(i + ivec2(1, 1)) - base);
	}
	float base = rtSample(i + ivec2(0, 1));
	return base + f.x * (rtSample(i + ivec2(1, 1)) - base) + (1.0 - f.y) * (rtSample(i) - base);
}

vec3 rtWorld(vec3 o)
{
	return vec3(dot(u_world[0].xyz, o) + u_world[0].w, dot(u_world[1].xyz, o) + u_world[1].w, dot(u_world[2].xyz, o) + u_world[2].w);
}

vec3 rtWorldDir(vec3 d)
{
	return vec3(dot(u_world[0].xyz, d), dot(u_world[1].xyz, d), dot(u_world[2].xyz, d));
}

// Does the ground rise above the ray from o along d (view space)? By more than 0.05 units and half a percent of the way:
// the steps lengthen (to about 930 units in all), and one between two samples would slip past a ridge.
bool rtTerrain(vec3 o, vec3 d)
{
	if (u_heightMap.z < 0.5)
		return false;
	vec3 ow = rtWorld(o);
	vec3 dw = rtWorldDir(d);
	// Terrain starts 1.5 units out (3 samples): nearer, its triangles turned from the sun would shadow themselves, where
	// the light over its smooth normals has them lit. Its slope's own light darkens those.
	float t = u_shadow.w > 0.5 ? 1.5 : 0.25;
	float dt = 0.25;
	// The ground only counts once the ray has been above it: models of hills and rocks lie on the heights, and where they
	// dip under them a ray from them starts below. Not for terrain, which is on them: one 1.5 units out under the ground
	// is at the foot of a slope rising to the sun, in its shadow (it came out lit, a light seam along the slope's foot).
	bool above = u_shadow.w > 0.5;
	// Above the highest ground and not falling: nothing more to meet (most rays to the sun, after a few steps).
	float top = u_heightMap.w > 0.0 ? u_heightTop.x : -u_heightTop.y;   // the highest, up as u_heightMap.w has it
	bool rising = dw.y * u_heightMap.w >= 0.0;
	for (int i = 0; i < 128; i++) {
		vec3 q = ow + dw * t;
		if (rising && q.y * u_heightMap.w > top)
			break;
		float under = (rtHeight(q.xz) - q.y) * u_heightMap.w;
		if (above && under > 0.005 * t + 0.05)
			return true;
		if (under < 0.0)
			above = true;
		t += dt;
		dt *= 1.04;
	}
	return false;
}

vec2 rtShade(ivec2 i)
{
	return texelFetch(s_shade, clamp(i, ivec2(0, 0), ivec2(u_heightSize.xy) - 1), 0).xy;
}

// The same as rtTerrain, worked out ahead: is o lower than the shadow over it reaches?
bool rtTerrainMap(vec3 o)
{
	vec3 w = rtWorld(o);
	vec2 g = (w.xz - u_heightMap.xy) * u_heightSize.z;
	vec2 c = floor(g);
	vec2 f = g - c;
	ivec2 i = ivec2(c);
	vec2 reach;   // over the triangle the ground has there (rtHeight)
	if (f.x - f.y >= 0.0) {
		vec2 base = rtShade(i + ivec2(1, 0));
		reach = base + (1.0 - f.x) * (rtShade(i) - base) + f.y * (rtShade(i + ivec2(1, 1)) - base);
	} else {
		vec2 base = rtShade(i + ivec2(0, 1));
		reach = base + f.x * (rtShade(i + ivec2(1, 1)) - base) + (1.0 - f.y) * (rtShade(i) - base);
	}
	float y = w.y * u_heightMap.w;
	if (u_shadow.w > 0.5)
		return y < reach.x;
	// A model's part under the ground is in the shadow if the ground over it is.
	float ground = rtHeight(w.xz) * u_heightMap.w;
	return y >= ground ? y < reach.y : ground < reach.x;
}

// tMin: hits nearer do not count; tTerrain the same for terrain on terrain; none beyond tMax.
bool rtOccluded(vec3 o, vec3 d, float tMin, float tTerrain, float object, float tMax)
{
	vec3 safe = vec3(abs(d.x) < 1e-8 ? 1e-8 : d.x, abs(d.y) < 1e-8 ? 1e-8 : d.y, abs(d.z) < 1e-8 ? 1e-8 : d.z);
	vec3 invD = vec3_splat(1.0) / safe;
	int tris = int(u_shadow.y + 0.5);
	int stack[32];
	if (u_shadow.z < -0.5)
		return false;            // no triangles: the heights alone (rtTerrain)
	int sp = 1;
	stack[0] = int(u_shadow.z + 0.5);
	for (int step = 0; step < 4096; step++) {
		if (sp == 0)
			break;
		sp--;
		int n = stack[sp];
		vec4 lo = rtTexel(n * 3);
		vec4 hi = rtTexel(n * 3 + 1);
		if (!rtBox(o, invD, lo.xyz, hi.xyz, tMax))
			continue;
		// All of one object, which casts no shadow on itself: skipped whole (terrain shadows itself; its nodes are -1).
		if (u_shadow.w < 0.5 && abs(rtTexel(n * 3 + 2).x - object) < 0.5)
			continue;
		int first = int(lo.w + 0.5);
		int count = int(hi.w + 0.5);
		if (count > 0) {
			for (int i = 0; i < 64; i++) {
				if (i >= count)
					break;
				int t = tris + (first + i) * 3;
				vec4 a = rtTexel(t);
				vec4 b = rtTexel(t + 1);
				vec4 c = rtTexel(t + 2);
				// No object shadows itself, its shading being its artist's; terrain, lit here, does.
				if ((u_shadow.w > 0.5 || abs(c.w - object) > 0.5) &&
				    rtTri(o, d, a.xyz, b.xyz, c.xyz, b.w, a.w > 0.5 ? tTerrain : tMin, tMax))
					return true;
			}
		} else if (sp < 31) {
			stack[sp] = first + 1;
			stack[sp + 1] = first;
			sp += 2;
		}
	}
	return false;
}

// Lighting "dynamic": the models as the sun sees them (modern_dev.c's SunMap). In each texel the place nearest to the sun:
// x how far toward it, y its object + 1, 0 nothing.
SAMPLER2D(s_sunMap, 6);
uniform vec4 u_sunAxes[3];    // ModernRt.sunAxes, sunTiles
uniform vec4 u_sunTiles[4];
uniform vec4 u_sunMap;        // x 1: it shadows this draw; y the side of a square in texels

float sunTap(ivec2 i, float z, float object, float reach)
{
	vec2 c = texelFetch(s_sunMap, i, 0).xy;
	return c.y > 0.5 && abs(c.y - 1.0 - object) > 0.5 && c.x > z && c.x < z + reach ? 0.0 : 1.0;   // no object shadows itself
}

vec3 sunPlace(vec3 p)
{
	vec4 q = vec4(p, 1.0);
	return vec3(dot(u_sunAxes[0], q), dot(u_sunAxes[1], q), dot(u_sunAxes[2], q));
}

// How much of the sun reaches p past the models, 0..1: the four texels around it in the finest square that has it. n: the
// polygon's side that is seen; p is moved off it by about a texel, else what lies flat on it or beside it shadowed it.
float sunMapLit(vec3 p, vec3 n, float object, float reach)
{
	vec3 l = sunPlace(p);
	for (int i = 0; i < 4; i++) {
		vec4 t = u_sunTiles[i];
		vec2 d = abs(l.xy - t.xy);
		if (max(d.x, d.y) > t.z * 0.98)
			continue;
		l = sunPlace(p + n * (t.w * 1.5));
		vec2 at = clamp(((l.xy - t.xy) / t.z * 0.5 + 0.5) * u_sunMap.y - 0.5, vec2_splat(0.0), vec2_splat(u_sunMap.y - 1.001));
		vec2 c = floor(at);
		vec2 f = at - c;
		int row = i / 2;
		ivec2 k = ivec2(c) + ivec2(i - row * 2, row) * int(u_sunMap.y + 0.5);
		float z = l.z + t.w * 0.5 + 0.0005 * length(p);
		return mix(mix(sunTap(k, z, object, reach), sunTap(k + ivec2(1, 0), z, object, reach), f.x),
		           mix(sunTap(k + ivec2(0, 1), z, object, reach), sunTap(k + ivec2(1, 1), z, object, reach), f.x), f.y);
	}
	return 1.0;
}

// How much of the sun reaches p, 0 to 1, or -1: no shadows here. One ray (modern_dev.c blurs the shadows). A side turned
// away from the sun is tested too: the small slopes of a dune do not darken it, and a shadow across them had holes. Its
// own object, or terrain on terrain, cannot shadow it from behind (rtOccluded). Hits nearer than a hundredth of the distance from the
// camera are not counted: else a polygon is shadowed by its neighbours (terrain) where they meet at a small angle.
// The side of p the camera sees, from the polygon's slope on the screen.
vec3 seenNormal(vec3 p)
{
	vec3 n = normalize(cross(dFdx(p), dFdy(p)));
	return dot(n, p) > 0.0 ? -n : n;
}

// How much a shadow darkens a polygon lit by its artist: all where it faces the sun, fading out as it turns away (it is
// in its own shadow, which terrain does not cast on terrain: a shadow across it stood out).
float sunFacing(vec3 p)
{
	return smoothstep(-0.25, 0.1, dot(seenNormal(p), u_sun.xyz));
}

float sunVisible(vec3 p, float object)
{
	if (u_shadow.x < 0.5)
		return -1.0;
	vec3 n = seenNormal(p);
	vec3 s = u_sun.xyz;
	float dist = length(p);
	// No object shadows itself and terrain is not among the triangles (the heights are, rtTerrain): a hair's breadth is
	// all a hit must be away.
	vec3 o = p + n * (0.002 * dist + 0.002);
	float tMin = 0.0005 * dist;
	float reach = u_heightSize.w > 0.0 ? u_heightSize.w : 1e30;
	if (u_heightMap.z > 0.5 && u_heightTop.z > 0.5) {   // the ground first: it takes one look
		if (rtTerrainMap(o))
			return 0.0;
		if (u_sunMap.x > 0.5)
			return sunMapLit(p, n, object, reach);
		return rtOccluded(o, s, tMin, tMin, object, reach) ? 0.0 : 1.0;
	}
	if (u_sunMap.x > 0.5)
		return rtTerrain(o, s) ? 0.0 : sunMapLit(p, n, object, reach);
	return rtOccluded(o, s, tMin, tMin, object, reach) || rtTerrain(o, s) ? 0.0 : 1.0;
}
