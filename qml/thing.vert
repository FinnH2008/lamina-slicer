VARYING vec3 vP;
void MAIN()
{
    vP = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
}
