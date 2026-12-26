//------------------------------------------------------------------------------
// Film (JoyStickEngine)
//------------------------------------------------------------------------------

// One value per grain and frame, triangular distribution in [-1..1].
// An integer hash: a hash of fractions shows lines once the noise is strong enough to be seen.
float filmNoise(const highp vec2 grain, const highp float temporalNoise01) {
    highp uvec2 g = uvec2(grain);
    highp uint h = g.x * 374761393u + g.y * 668265263u + uint(temporalNoise01 * 65535.0) * 2246822519u;
    h = (h ^ (h >> 13u)) * 1274126177u;
    h = h ^ (h >> 16u);
    return (float(h & 0xffffu) + float(h >> 16u)) / 65535.0 - 1.0;
}

// Adds grain to a color in the output color space.
// film: strength, 1 / size in pixels, response (and the strength of the color fringes)
vec3 filmGrain(const vec3 color, const highp vec4 film, const highp float temporalNoise01) {
    float noise = filmNoise(floor(gl_FragCoord.xy * film.y), temporalNoise01);
    float amount = film.x * (1.0 - film.z * saturate(luminance(color)));
    return max(color + noise * amount, vec3(0.0));
}
