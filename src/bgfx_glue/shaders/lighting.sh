// light_ShadeVertices (hal/light.c) for one place: the lights in the row of s_lights that light_PackForGpu filled, applied to a
// colour of 0..255.
SAMPLER2D(s_lights, 1);
uniform vec4 u_lightMode;   // x: MODERN_LIGHT_* (1 per vertex, 2 per pixel, 3 per pixel with sun shadows)

vec4 lightTexel(int row, int x)
{
	return texelFetch(s_lights, ivec2(x, row), 0);
}

// sun: how much of the directional lights reaches the place (ray-traced shadows), 1 without them.
vec3 shadeLights(vec3 color, vec3 pos, vec3 n, float rowF, float sun)
{
	int row = int(rowF + 0.5);
	int count = int(lightTexel(row, 1).x);
	vec3 sum = vec3_splat(0.0);
	for (int i = 0; i < 32; i++) {
		if (i >= count)
			break;
		vec4 t = lightTexel(row, 2 + i * 4);   // type, rangeXf, -, has a range
		vec3 col = lightTexel(row, 5 + i * 4).xyz;
		if (t.x < 0.5) {                       // ambient; the original takes the green colour for blue
			sum += col * color.xyy;
			continue;
		}
		vec3 xf = lightTexel(row, 3 + i * 4).xyz;
		if (t.x < 1.5) {                       // directional
			sum += max(dot(xf, n), 0.0) * sun * col * color;
			continue;
		}
		vec3 diff = pos - xf;
		if (t.x < 2.5) {                       // point, falls off along its range
			float len = length(diff);
			if (!(len > 0.0) || (t.w > 0.5 && len >= t.y))
				continue;
			float d = max(dot(diff / len, n), 0.0);
			if (t.w > 0.5)
				d *= (t.y - len) / t.y;
			sum += d * col * color;
		} else {                               // radial, with no regard to the normal; t.y is the square of its radius
			float att = max(1.0 - dot(diff, diff) / t.y, 0.0);
			sum += att * col * (t.x < 3.5 ? color : vec3_splat(255.0));
		}
	}
	return min(sum, vec3_splat(255.0));
}
