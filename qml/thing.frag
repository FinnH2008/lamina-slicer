VARYING vec3 vP;
VARYING vec3 vLocal;
VARYING vec2 vPaint;
vec3 spool(float n, vec3 own)
{
    int i = int(n + 0.5);
    if (i < 1 || i > int(spools + 0.5))
        return own;
    return i == 1 ? spoolA.rgb : i == 2 ? spoolB.rgb : i == 3 ? spoolC.rgb : spoolD.rgb;
}
void MAIN()
{
    // Beim Landen waechst das Teil Schicht fuer Schicht.
    float layer = floor(vP.y / 1.2) * 1.2;
    if (layer > top)
        discard;
    vec3 c = tint.rgb;
    if (vP.y > zoneLow + 0.02 && vP.y < zoneHigh)
        c = zoneTint.rgb;
    // Frisch gegossene Farbe laeuft vom Klickpunkt aus ueber das Teil.
    float front = flow - distance(vLocal, spot);
    vec3 own = c;
    c = spool(front > 0.0 ? vPaint.x : vPaint.y, own);
    float wet = flow < 9000.0 && abs(vPaint.x - vPaint.y) > 0.5 && front > 0.0 ? 1.0 - smoothstep(0.0, spill, front) : 0.0;
    float hang = overhang * step(0.72, -normalize(NORMAL).y) * step(0.25, vP.y);
    c = mix(c, vec3(1.0, 0.12, 0.05), hang * (0.65 + 0.25 * sin(vP.x + vP.z)));
    BASE_COLOR = vec4(c, 1.0);
    ROUGHNESS = mix(0.6, 0.15, wet);
    METALNESS = 0.0;
    float hot = (top < 9000.0 ? 1.0 - smoothstep(0.0, 5.0, top - vP.y) : 0.0) + hang * 0.2;
    float blade = cut > 0.0 ? 1.0 - smoothstep(0.35, 0.8, abs(vP.y - cut)) : 0.0;
    EMISSIVE_COLOR = vec3(1.0, 0.32, 0.05) * hot + vec3(1.0, 0.8, 0.2) * blade * 1.5 + vec3(0.03) * chosen + (c * 0.5 + vec3(0.25)) * wet;
}
