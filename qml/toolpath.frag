VARYING vec2 vT;
VARYING vec2 vS;

vec3 roleColor(int r)
{
    if (r == 0) return cOuter.rgb;
    if (r == 1) return cInner.rgb;
    if (r == 2) return cSparse.rgb;
    if (r == 3) return cSolid.rgb;
    if (r == 4) return cTop.rgb;
    if (r == 5) return cBottom.rgb;
    if (r == 6) return cBridge.rgb;
    if (r == 7) return cSupport.rgb;
    if (r == 9) return cIroned.rgb;
    return cTower.rgb;
}

vec3 slotColor(int s)
{
    if (s == 0) return slot0.rgb;
    if (s == 1) return slot1.rgb;
    if (s == 2) return slot2.rgb;
    return slot3.rgb;
}

void MAIN()
{
    if (vT.x > progress || vT.x < start)
        discard;
    vec3 c;
    if (mode < 0.5)
        c = slotColor(int(vS.y + 0.5));
    else if (mode < 1.5)
        c = roleColor(int(vT.y + 0.02));
    else if (mode > 2.5) {
        float w = fract(vT.y + 0.02) / 0.9; // Waerme der Schicht
        c = w < 0.5 ? mix(vec3(0.16, 0.30, 0.75), vec3(0.98, 0.72, 0.25), w * 2.0) : mix(vec3(0.98, 0.72, 0.25), vec3(1.0, 0.16, 0.10), w * 2.0 - 1.0);
    } else
        c = mix(cSlow.rgb, mix(cMid.rgb, cFast.rgb, clamp(vS.x * 2.0 - 1.0, 0.0, 1.0)), clamp(vS.x * 2.0, 0.0, 1.0));
    BASE_COLOR = vec4(c, 1.0);
    ROUGHNESS = 0.55;
    METALNESS = 0.0;
    // Frisch gelegtes Material glueht kurz nach.
    float heat = glow * smoothstep(progress - 0.004, progress, vT.x);
    EMISSIVE_COLOR = vec3(1.0, 0.32, 0.05) * heat * 1.4;
}
