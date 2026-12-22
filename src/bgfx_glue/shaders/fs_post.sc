$input v_color0, v_fog, v_texcoord0, v_lpos, v_lnormal, v_lrow, v_vpos

// The sun shadows' second picture (game_fs.sh), after the 3D picture: u_post.x 1 blurs it along u_post.yz (a texel),
// 2 gives what to multiply the 3D picture with, 3 copies it; 4, 5 and 6 copy it with ambient occlusion added to its
// darkness (SSAO, HBAO, GTAO; u_post.yz a pixel), which the blur after smooths. 7: the finished picture into the window,
// with the video page's gamma (u_post.y: the power, modern_dev.c).
#include <bgfx_shader.sh>

SAMPLER2D(s_texture, 0);
SAMPLER2D(s_mask, 4);   // u_post.x 2: the unblurred picture at the full size (a copy: u_post.x 3 makes it)
uniform vec4 u_post;
uniform vec4 u_lens;    // ModernRt.lens: view x / z = (pixel x - u_lens.y) * u_lens.x, y with w and z

// How far away a pixel of the picture is (game_fs.sh: g and its next 8 bits in b).
float farOf(vec4 c)
{
	return c.y + c.z / 255.0;
}

// ---- ambient occlusion ----

#define AO_RADIUS 0.15   // units of the game's world around a point that can close it

// The place in view space of the pixel at px (pixels from the top left), from its distance; w 0: it has none (the sky,
// the HUD).
vec4 viewAt(vec2 px)
{
	vec2 size = 1.0 / u_post.yz;
	vec4 c = texelFetch(s_texture, ivec2(clamp(px, vec2_splat(0.0), size - 1.0)), 0);
	float f = farOf(c);
	if (f <= 0.0 || c.w < 0.998)   // under smoke or the HUD: the blending spoilt its distance
		return vec4_splat(0.0);
	float d = (exp2(f * 20.0) - 1.0) / 16.0;
	vec3 ray = vec3((px.x - u_lens.y) * u_lens.x, (px.y - u_lens.w) * u_lens.z, 1.0);
	return vec4(normalize(ray) * d, 1.0);
}

// The view space direction of a step on the screen.
vec3 viewStep(vec2 dir)
{
	return normalize(vec3(dir.x * u_lens.x, dir.y * u_lens.z, 0.0));
}

// The normal of the surface at P (pixel px), from its neighbours across and down: on each side the nearer, so that an
// edge does not bend it. Turned to the eye.
vec3 normalAt(vec2 px, vec3 P)
{
	vec4 l = viewAt(px - vec2(1.0, 0.0));
	vec4 r = viewAt(px + vec2(1.0, 0.0));
	vec4 u = viewAt(px - vec2(0.0, 1.0));
	vec4 d = viewAt(px + vec2(0.0, 1.0));
	vec3 dx = (r.w > 0.0 && (l.w <= 0.0 || abs(r.z - P.z) < abs(P.z - l.z))) ? r.xyz - P : P - l.xyz;
	vec3 dy = (d.w > 0.0 && (u.w <= 0.0 || abs(d.z - P.z) < abs(P.z - u.z))) ? d.xyz - P : P - u.xyz;
	vec3 n = normalize(cross(dx, dy));
	return dot(n, P) > 0.0 ? -n : n;
}

// How much of the sample at Q counts: nothing beyond the radius.
float falloff(vec3 v)
{
	return clamp(1.0 - dot(v, v) / (AO_RADIUS * AO_RADIUS), 0.0, 1.0);
}

// SSAO: samples on a disc around the pixel; each one above the surface's plane closes it by its angle to it (the
// "Alchemy" form, with the normal: a flat floor seen at a slant is not darkened).
float aoSsao(vec2 px, vec3 P, vec3 n, float radius, float spin)
{
	float occ = 0.0;
	for (int i = 0; i < 16; i++) {
		float t = (float(i) + 0.5) / 16.0;
		float a = spin + float(i) * 2.3999632;
		vec4 Q = viewAt(px + vec2(cos(a), sin(a)) * radius * sqrt(t));
		if (Q.w <= 0.0)
			continue;
		vec3 v = Q.xyz - P;
		occ += max(dot(normalize(v), n) - 0.1, 0.0) * falloff(v);
	}
	return clamp(occ / 16.0 * 2.0, 0.0, 1.0) * 0.7;
}

// HBAO: along 4 directions the highest horizon over the surface's plane (sine of its elevation), each step farther out.
float aoHbao(vec2 px, vec3 P, vec3 n, float radius, float spin)
{
	float occ = 0.0;
	for (int i = 0; i < 4; i++) {
		float a = spin + float(i) * 1.5707963;
		vec2 dir = vec2(cos(a), sin(a));
		float top = 0.0;
		for (int k = 0; k < 4; k++) {
			float t = (float(k) + fract(spin * 7.0) * 0.5 + 0.5) / 4.0;
			vec4 Q = viewAt(px + dir * radius * t);
			if (Q.w <= 0.0)
				continue;
			vec3 v = Q.xyz - P;
			top = max(top, (dot(normalize(v), n) - 0.1) * falloff(v));
		}
		occ += top;
	}
	return clamp(occ / 4.0 * 1.4, 0.0, 1.0) * 0.7;
}

// GTAO (Jimenez et al. 2016): in 2 slices through the eye, the horizons on both sides, and the part of the visible arc
// between them that the normal (projected into the slice) sees, cosine weighted. 1 - that.
float aoGtao(vec2 px, vec3 P, vec3 n, float radius, float spin)
{
	vec3 V = normalize(-P);
	float visible = 0.0;
	for (int i = 0; i < 2; i++) {
		float a = spin + float(i) * 1.5707963;
		vec2 omega = vec2(cos(a), sin(a));
		vec3 dirV = viewStep(omega);
		vec3 ortho = dirV - dot(dirV, V) * V;
		vec3 axis = normalize(cross(ortho, V));
		vec3 pn = n - axis * dot(n, axis);
		float pnLen = length(pn);
		if (pnLen < 0.0001)
			continue;
		float cosN = clamp(dot(pn, V) / pnLen, 0.0, 1.0);
		float nAngle = (dot(ortho, pn) < 0.0 ? -1.0 : 1.0) * acos(cosN);
		float low0 = cos(nAngle + 1.5707963);
		float low1 = cos(nAngle - 1.5707963);
		float h0c = low0;
		float h1c = low1;
		for (int k = 0; k < 4; k++) {
			float t = (float(k) + fract(spin * 7.0) * 0.5 + 0.5) / 4.0;
			vec2 o = omega * radius * t;
			vec4 Q0 = viewAt(px + o);
			vec4 Q1 = viewAt(px - o);
			if (Q0.w > 0.0) {
				vec3 v = Q0.xyz - P;
				h0c = max(h0c, mix(low0, dot(normalize(v), V), falloff(v)));
			}
			if (Q1.w > 0.0) {
				vec3 v = Q1.xyz - P;
				h1c = max(h1c, mix(low1, dot(normalize(v), V), falloff(v)));
			}
		}
		float h0 = -acos(clamp(h1c, -1.0, 1.0));
		float h1 = acos(clamp(h0c, -1.0, 1.0));
		h0 = nAngle + clamp(h0 - nAngle, -1.5707963, 1.5707963);
		h1 = nAngle + clamp(h1 - nAngle, -1.5707963, 1.5707963);
		float sinN = sin(nAngle);
		float arc0 = (cosN + 2.0 * h0 * sinN - cos(2.0 * h0 - nAngle)) * 0.25;
		float arc1 = (cosN + 2.0 * h1 * sinN - cos(2.0 * h1 - nAngle)) * 0.25;
		visible += pnLen * (arc0 + arc1);
	}
	return clamp(1.0 - visible * 0.5, 0.0, 1.0) * 0.8;
}

// The pixel of the second picture with its ambient occlusion: how much darker, with the sun shadows' darkness.
vec4 withAmbientOcclusion(vec2 uv, float method)
{
	vec2 size = 1.0 / u_post.yz;
	vec2 px = floor(uv * size) + 0.5;
	vec4 own = texelFetch(s_texture, ivec2(px), 0);
	vec4 P = viewAt(px);
	if (P.w <= 0.0)
		return own;
	// The radius on the screen; too small far away, where the fog is too.
	float radius = min(AO_RADIUS / (P.z * abs(u_lens.x)), size.y * 0.08);
	if (radius < 1.5)
		return own;
	vec3 n = normalAt(px, P.xyz);
	float spin = 6.2831853 * fract(52.9829189 * fract(dot(px, vec2(0.06711056, 0.00583715))));
	float dark;
	if (method < 4.5)
		dark = aoSsao(px, P.xyz, n, radius, spin);
	else if (method < 5.5)
		dark = aoHbao(px, P.xyz, n, radius, spin);
	else
		dark = aoGtao(px, P.xyz, n, radius, spin);
	// Faded in from a few pixels, and as the pixel's own (a = coverage and fog, game_fs.sh).
	dark *= smoothstep(1.5, 4.0, radius) * own.w;
	return vec4(1.0 - (1.0 - own.x) * (1.0 - dark), own.yzw);
}

void main()
{
	if (u_post.x < 1.5) {
		// Only the pixels about as far away as this one (g, game_fs.sh) count: a droid in front of a shadow does not
		// light a ring of it, nor the shadow darken the droid's edge.
		vec2 step = u_post.yz;
		vec4 c = texture2D(s_texture, v_texcoord0);
		float far = farOf(c);
		float d = c.x * 0.227027;
		float sum = 0.227027;
		float w[4];
		w[0] = 0.1945946; w[1] = 0.1216216; w[2] = 0.054054; w[3] = 0.016216;
		for (int i = 0; i < 4; i++) {
			vec2 s = step * float(i + 1);
			vec4 a = texture2D(s_texture, v_texcoord0 + s);
			vec4 b = texture2D(s_texture, v_texcoord0 - s);
			float wa = w[i] * clamp(1.0 - abs(farOf(a) - far) * 200.0, 0.0, 1.0);
			float wb = w[i] * clamp(1.0 - abs(farOf(b) - far) * 200.0, 0.0, 1.0);
			d += a.x * wa + b.x * wb;
			sum += wa + wb;
		}
		gl_FragColor = vec4(d / sum, c.y, c.z, 1.0);
	} else if (u_post.x > 6.5) {
		vec4 c = texture2D(s_texture, v_texcoord0);
		gl_FragColor = vec4(pow(max(c.rgb, vec3_splat(0.0)), vec3_splat(u_post.y)), c.a);
	} else if (u_post.x > 3.5) {
		gl_FragColor = withAmbientOcclusion(v_texcoord0, u_post.x);
	} else if (u_post.x > 2.5) {
		gl_FragColor = texture2D(s_texture, v_texcoord0);
	} else {
		// The blurred picture is half the size: of its four texels around this pixel, only those about as far away count
		// (as in the blur), else a model's edge took the darkness or the light of the ground behind it, a ring a pixel
		// wide. u_post.yz: a texel of the blurred picture. None as far: the pixel's own darkness, unblurred.
		vec4 own = texture2D(s_mask, v_texcoord0);
		float far = farOf(own);
		vec2 at = v_texcoord0 / u_post.yz - 0.5;
		vec2 f = fract(at);
		vec2 base = (floor(at) + 0.5) * u_post.yz;
		float d = 0.0;
		float sum = 0.0;
		for (int i = 0; i < 4; i++) {
			vec2 o = vec2(float(i - (i / 2) * 2), float(i / 2));
			vec4 s = texture2D(s_texture, base + o * u_post.yz);
			float w = mix(1.0 - f.x, f.x, o.x) * mix(1.0 - f.y, f.y, o.y);
			w *= clamp(1.0 - abs(farOf(s) - far) * 200.0, 0.0, 1.0);   // stricter than the blur: within about 7%
			d += s.x * w;
			sum += w;
		}
		d = sum > 0.001 ? d / sum : own.x;
		gl_FragColor = vec4(1.0 - d, 1.0 - d, 1.0 - d, 1.0);
	}
}
