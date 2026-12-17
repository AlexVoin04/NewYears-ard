#version 330

in vec2 fragTexCoord;

uniform sampler2D texture0;
uniform vec2 uDirection; /* (1/width, 0) or (0, 1/height) scaled by blur spread */

out vec4 finalColor;

void main()
{
    /* Normalized 9-tap separable Gaussian using bilinear taps */
    vec4 sum = texture(texture0, fragTexCoord) * 0.22702703;
    sum += texture(texture0, fragTexCoord + uDirection * 1.38461538) * 0.31621622;
    sum += texture(texture0, fragTexCoord - uDirection * 1.38461538) * 0.31621622;
    sum += texture(texture0, fragTexCoord + uDirection * 3.23076923) * 0.07027027;
    sum += texture(texture0, fragTexCoord - uDirection * 3.23076923) * 0.07027027;
    finalColor = sum;
}
