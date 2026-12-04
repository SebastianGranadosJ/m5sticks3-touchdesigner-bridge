// Microphone bars: 16 bands (lows on the left, highs on the right).
// Input 0: 16 x 1 texture with each band's value (0..1) in the r channel.
// uBeat: 1 right on a beat, falls to 0 over ~0.35 s -> background flash.

uniform float uBeat;

out vec4 fragColor;

void main()
{
	vec2 res = uTDOutputInfo.res.zw;          // width, height in pixels
	vec2 px = vUV.st * res;

	const float NB = 16.0;
	float marginX = 16.0;
	float bottom = 14.0;
	float top = res.y - 44.0;                  // leaves room for the title

	vec3 bg = mix(vec3(0.06, 0.065, 0.085), vec3(0.42, 0.22, 0.65), uBeat * 0.85);
	vec3 col = bg;

	float x = (px.x - marginX) / (res.x - 2.0 * marginX);
	float y = (px.y - bottom) / (top - bottom);
	if (x >= 0.0 && x < 1.0 && y >= 0.0 && y < 1.0)
	{
		float i = floor(x * NB);
		float fx = fract(x * NB);
		if (fx > 0.12 && fx < 0.88)
		{
			float v = texelFetch(sTD2DInputs[0], ivec2(int(i), 0), 0).r;
			if (y < v)
				col = mix(vec3(0.15, 0.85, 0.55), vec3(1.0, 0.35, 0.2), y);   // green at the bottom, red at the top
			else
				col = bg + vec3(0.035);                                         // empty "lane"
		}
	}
	fragColor = TDOutputSwizzle(vec4(col, 1.0));
}
