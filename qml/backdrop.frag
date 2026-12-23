#version 440
// Lebendige Druckbahnen im Hintergrund. Jede Seite hat ihr eigenes Muster.
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float time;
    float kind;
    float grow;
    vec2 size;
    vec2 mouse;
    vec4 ink;
};

float contour(float f, float w)
{
    return 1.0 - smoothstep(w, w + 1.0, abs(fract(f) - 0.5) / max(fwidth(f), 1e-5));
}

void main()
{
    vec2 p = qt_TexCoord0 * size;
    vec2 toMouse = p - mouse;
    float press = exp(-dot(toMouse, toMouse) / 26000.0); // der Zeiger drueckt das Muster ein
    float a = 0.0;
    int k = int(kind + 0.5);
    if (k == 0) { // Start: Hoehenlinien
        vec2 q = p / 300.0;
        float f = sin(q.x * 1.3 + time * 0.21) + sin(q.y * 1.9 - time * 0.17) + sin((q.x + q.y) * 1.1 + time * 0.13) + 0.6 * sin(length(q - 1.5) * 2.3 - time * 0.2);
        a = contour(f * 3.2 + press * 2.2, 0.9);
    } else if (k == 1) { // Platte: Linienfuellung, wechselt die Richtung
        float s = step(0.5, fract(p.y / 440.0 + time * 0.012)) * 2.0 - 1.0;
        a = contour((p.x + s * p.y) / 30.0 + press * 1.6 + time * 0.08, 0.8);
    } else if (k == 2) { // Material: Wicklung einer grossen Spule
        vec2 q = p - vec2(size.x * 0.17, size.y * 0.42);
        a = contour(length(q) / 21.0 + atan(q.y, q.x) / 6.28318 - time * 0.16 + press * 1.4, 1.0);
    } else if (k == 3) { // Rezept: Gyroid
        vec3 q = vec3((p + toMouse * press * 0.5) / 34.0, time * 0.24);
        float g = sin(q.x) * cos(q.y) + sin(q.y) * cos(q.z) + sin(q.z) * cos(q.x);
        a = 1.0 - smoothstep(1.4, 2.4, abs(g) / max(fwidth(g), 1e-5));
    } else if (k == 4) { // Vorschau: Schichtlinien
        a = contour(p.y / 17.0 + 0.7 * sin(p.x / 190.0 + time * 0.3) + 0.4 * sin(p.x / 83.0 - time * 0.22) + press * 1.8, 0.7);
    } else if (k == 5) { // Drucken: Wellen, die vom Drucker ausgehen
        float r = length(p - vec2(size.x * 0.2, size.y * 0.7));
        a = contour(r / 36.0 - time * 0.45 + press, 1.2) * (1.0 - smoothstep(200.0, 1250.0, r) * 0.75);
    } else if (k == 6) { // Feinschliff: Millimeterpapier mit Welle
        float r = length(toMouse);
        vec2 q = p + toMouse / max(r, 1.0) * sin(r / 20.0 - time * 3.0) * press * 7.0;
        a = max(max(contour(q.x / 12.0, 0.1), contour(q.y / 12.0, 0.1)) * 0.45, max(contour(q.x / 60.0, 0.5), contour(q.y / 60.0, 0.5)));
    } else if (k == 7) { // Doktor: Pulslinien
        float row = floor(p.y / 58.0);
        float x = fract(p.x / 470.0 - time * 0.11 + row * 0.37);
        float beat = exp(-pow((x - 0.5) * 34.0, 2.0)) * 1.0 - exp(-pow((x - 0.545) * 40.0, 2.0)) * 0.55 + exp(-pow((x - 0.68) * 16.0, 2.0)) * 0.22;
        float d = fract(p.y / 58.0) - 0.78 + beat * (0.55 + press * 0.2);
        a = 1.0 - smoothstep(1.2, 2.2, abs(d) / max(1.0 / 58.0, 0.7 * abs(dFdx(d)) + 1.0 / 58.0));
    } else { // Werkstatt: Waben, einzelne leuchten auf
        vec2 s = vec2(1.0, 1.7320508), q = p / 44.0;
        vec4 c = floor(vec4(q, q - vec2(0.5, 1.0)) / s.xyxy) + 0.5;
        vec4 h = vec4(q - c.xy * s, q - (c.zw + 0.5) * s);
        vec2 l = dot(h.xy, h.xy) < dot(h.zw, h.zw) ? h.xy : h.zw;
        vec2 id = dot(h.xy, h.xy) < dot(h.zw, h.zw) ? c.xy : c.zw + 9.4;
        vec2 e = abs(l);
        float d = 0.5 - max(dot(e, s * 0.5), e.x);
        a = 1.0 - smoothstep(1.0, 2.0, d * 44.0);
        float n = fract(sin(dot(id, vec2(12.9898, 78.233))) * 43758.5453);
        a = max(a, 0.75 * pow(max(0.0, sin(time * 0.5 + n * 6.283)), 26.0) + press * 0.5);
    }
    // Das Muster wird von links nach rechts aufgetragen.
    a *= smoothstep(0.0, 0.12, grow * 1.3 - qt_TexCoord0.x - 0.08 * sin(qt_TexCoord0.y * 40.0));
    a *= ink.a * qt_Opacity;
    fragColor = vec4(ink.rgb * a, a);
}
