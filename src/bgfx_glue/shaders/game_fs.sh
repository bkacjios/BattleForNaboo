// The body of fs_game.sc and fs_scene.sc: the texture stage, alpha test and fog of the Direct3D 7 driver (d3d_exec.c);
// lighting per pixel (lighting.sh) when the vertex shader left it to us (v_lrow >= 0); ray-traced sun shadows
// (raytrace.sh); fog by the depth (v_fog) or by the distance from the eye.
//
// With MODERN_MRT (fs_scene.sc, the 3D picture) the shadows are not drawn here: a second picture gets how much darker the
// pixel is in them, for modern_dev.c to blur and multiply the picture with. A blended polygon takes its share of what is
// under it out of that picture (modern_dev.c's blend), so that the HUD and smoke are not darkened.
#include <bgfx_shader.sh>
#include "lighting.sh"
#include "raytrace.sh"
#include "coverage.sh"

SAMPLER2D(s_texture, 0);
uniform vec4 u_env;      // x colour, y alpha: 0 vertex, 1 texture, 2 both multiplied; z 1 = drop alpha 0, 2 = coverage.sh; w 1 = fog
uniform vec4 u_fogColor;
uniform vec4 u_fogZ;     // z, w: fog "distance" (ModernDraw.fogZ): where it starts from the eye, 1 / its length; w 0: by
                         // the depth, as the vertex shader worked it out (v_fog)

void main()
{
	// In the shadow a lit polygon goes without its directional lights; one lit by its artist goes down to the shadow's
	// brightness, in a shadow or turned from the sun.
	float sun = sunVisible(v_vpos.xyz, v_vpos.w);
	vec4 vertex = v_color0;
	float turned = 0.0;   // RE_RT_DEBUG=3: how far it turns from the sun, 0..1
	float dark = 0.0;
	if (v_lrow > -0.5) {
		vec3 base = floor(v_color0.xyz * 255.0 + 0.5);
#ifdef MODERN_MRT
		vec3 lit = floor(shadeLights(base, v_lpos, v_lnormal, v_lrow, 1.0));
		if (sun > -0.5 && sun < 1.0) {
			vec3 unlit = floor(shadeLights(base, v_lpos, v_lnormal, v_lrow, sun));
			dark = 1.0 - (unlit.x + unlit.y + unlit.z) / max(lit.x + lit.y + lit.z, 1.0);
		}
		vertex.xyz = lit / 255.0;
#else
		vertex.xyz = floor(shadeLights(base, v_lpos, v_lnormal, v_lrow, max(sun, 0.0) + step(sun, -0.5))) / 255.0;
#endif
	} else if (u_shadow.w > 0.5 && sun > -0.5) {
		// Terrain: the brightness its artist painted in goes (the hue stays; kept in part, it stood out in the shadows as
		// bands), and the sun lights it, over smooth normals (modern_exec.c's DrawHeightmap), its shadows included.
		float lum = dot(vertex.xyz, vec3(0.299, 0.587, 0.114));
		vertex.xyz *= u_sun.w / max(lum, 0.02);
		vec3 n = normalize(v_lnormal);
		if (dot(n, seenNormal(v_vpos.xyz)) < 0.0)
			n = -n;
		// All of it in the shadows' picture (modern_dev.c blurs it): drawn in the full sun, darker by as much as the slope
		// turns from the sun and the shadows take. A slope turned away and a shadow at its foot are then the same there,
		// and the blur draws no edge between them (it did, when the slope's was in its colour).
		float direct = 0.7 * max(dot(n, u_sun.xyz), 0.0);
		turned = 1.0 - direct / 0.7;
		vertex.xyz *= 1.15;
		dark = 1.0 - (0.45 + direct * sun) / 1.15;
#ifndef MODERN_MRT
		vertex.xyz *= 1.0 - dark;
		dark = 0.0;
#endif
	} else if (sun > -0.5) {
		// Lit by its artist: in a shadow it comes down to the brightness of terrain in the shadow (its ambient, 0.45 of
		// the terrain's mean), no darker. What the artist painted as darker already stays as it is: the two meet without
		// an edge, as Source's shadows meet its lightmaps. Turned from the sun, it is in a shadow of its own, as dark: else
		// a cliff's face, painted lighter, stood out from the shadow it casts.
		float lum = max(dot(vertex.xyz, vec3(0.299, 0.587, 0.114)), 0.001);
		float away = 1.0 - smoothstep(-0.15, 0.15, dot(seenNormal(v_vpos.xyz), u_sun.xyz));
		turned = away;
		// u_sun.w < 0: a sun of our own (the hangar's) says how much its shadows take.
		float most = u_sun.w < 0.0 ? -u_sun.w : clamp(1.0 - 0.45 * u_sun.w / lum, 0.0, 0.6);
		dark = most * max(1.0 - sun, away);
#ifndef MODERN_MRT
		vertex.xyz *= 1.0 - dark;
		dark = 0.0;
#endif
	}
	vec4 texel = texture2D(s_texture, v_texcoord0);
	vec3 color = u_env.x < 0.5 ? vertex.xyz : (u_env.x < 1.5 ? texel.xyz : texel.xyz * vertex.xyz);
	float alpha = u_env.y < 0.5 ? vertex.w : (u_env.y < 1.5 ? texel.w : texel.w * vertex.w);
	if (u_env.z > 1.5)
		alpha = keyCoverage(texel.w);
	if (u_env.z > 0.5 && alpha <= 0.0)
		discard;
#ifdef MODERN_MRT   // the 3D picture only: fs_game.sc draws it to the screen after
	if (u_lightMode.y > 1.5 && u_lightMode.y < 2.5 && u_shadow.w > 0.5)   // RE_RT_DEBUG=2: no terrain
		discard;
	if (u_lightMode.y > 0.5 && u_lightMode.y < 2.5) {   // RE_RT_DEBUG: red terrain lit here, green lit by its artist, blue by the game's lights
		vec3 tint = vec3(0.25, 1.0, 0.25);
		if (v_lrow > -0.5)
			tint = vec3(0.25, 0.25, 1.0);
		if (u_shadow.w > 0.5)
			tint = vec3(1.0, 0.25, 0.25);
		color = tint * dot(color, vec3(0.299, 0.587, 0.114));
	}
	if (u_lightMode.y > 2.5 && u_lightMode.y < 3.5) {   // RE_RT_DEBUG=3: blue cast shadow, yellow turned away
		float shade = sun > -0.5 ? 1.0 - sun : 0.0;
		color = vec3_splat(0.35 * dot(color, vec3(0.299, 0.587, 0.114)) + 0.15) + shade * vec3(0.0, 0.1, 0.8) +
		        turned * vec3(0.7, 0.55, 0.0);
		dark = 0.0;
	}
	if (u_lightMode.y > 3.5 && u_lightMode.y < 4.5)   // RE_RT_DEBUG=4: white, for the shadows' darkness alone
		color = vec3_splat(1.0);
#endif
	// Fog by the depth, as Direct3D 7 has it, is the same over a plane across the view: turning the eye, what was in
	// the fog straight ahead comes out of it at the edge of the picture. By the distance from the eye it stays.
	float fog = 1.0;
	if (u_env.w > 0.5) {
		fog = v_fog;
		if (u_fogZ.w > 0.0 && v_vpos.z != 0.0)
			fog = clamp(1.0 - (length(v_vpos.xyz) - u_fogZ.z) * u_fogZ.w, 0.0, 1.0);
		color = mix(u_fogColor.xyz, color, fog);
		dark *= fog;
	}
#ifdef MODERN_MRT
	gl_FragData[0] = vec4(color, alpha);
	// g: how far away, on a log scale (fs_post.sc's blur keeps to the pixels as far): 0 for what has no place; b: its
	// next 8 bits (in 8 bits alone a model far away and the ground behind it were as far)
	float far = clamp(log2(length(v_vpos.xyz) * 16.0 + 1.0) / 20.0, 0.0, 1.0) * 255.0;
	// Blended, it takes the darkness under it out as much as its alpha (modern_dev.c); a soft edge, mostly see-through,
	// keeps it: else the ground behind a model's edge lost its shadow, a light ring a pixel or two wide. Solid, the
	// ambient occlusion (fs_post.sc) takes as much of it as the fog leaves.
	gl_FragData[1] = vec4(dark, floor(far) / 255.0, fract(far), smoothstep(0.5, 1.0, alpha) * fog);
#else
	gl_FragColor = vec4(color, alpha);
#endif
}
