// The edges of see-through textures under antialiasing: how much of the pixel the texture covers, its edge (alpha a half) made
// one pixel wide. The card turns it into samples (BGFX_STATE_BLEND_ALPHA_TO_COVERAGE, modern_dev.c).
float keyCoverage(float alpha)
{
	return clamp((alpha - 0.5) / max(fwidth(alpha), 0.0001) + 0.5, 0.0, 1.0);
}
