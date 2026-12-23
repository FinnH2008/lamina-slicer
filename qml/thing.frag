VARYING vec3 vP;
void MAIN()
{
    // Beim Landen waechst das Teil Schicht fuer Schicht.
    float layer = floor(vP.y / 1.2) * 1.2;
    if (layer > top)
        discard;
    vec3 c = tint.rgb;
    if (vP.y > zoneLow + 0.02 && vP.y < zoneHigh)
        c = zoneTint.rgb;
    float hang = overhang * step(0.72, -normalize(NORMAL).y) * step(0.25, vP.y);
    c = mix(c, vec3(1.0, 0.12, 0.05), hang * (0.65 + 0.25 * sin(vP.x + vP.z)));
    BASE_COLOR = vec4(c, 1.0);
    ROUGHNESS = 0.6;
    METALNESS = 0.0;
    float hot = (top < 9000.0 ? 1.0 - smoothstep(0.0, 5.0, top - vP.y) : 0.0) + hang * 0.2;
    float blade = cut > 0.0 ? 1.0 - smoothstep(0.35, 0.8, abs(vP.y - cut)) : 0.0;
    EMISSIVE_COLOR = vec3(1.0, 0.32, 0.05) * hot + vec3(1.0, 0.8, 0.2) * blade * 1.5 + vec3(0.03) * chosen;
}
