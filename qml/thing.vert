VARYING vec3 vP;
VARYING vec3 vLocal;
VARYING vec2 vPaint;
void MAIN()
{
    vLocal = VERTEX;
    vPaint = UV0;
    vP = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
}
